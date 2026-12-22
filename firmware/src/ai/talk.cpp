#include "ai/talk.h"

#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include <freertos/idf_additions.h>
#include <mbedtls/base64.h>

#include "ai/heard.h"
#include "ai/tools.h"
#include "ai/youtube.h"
#include "ai/voice_dsp.h"
#include "audio/audio.h"
#include "config.h"
#include "core/log.h"
#include "net/net.h"
#include "net/websocket.h"

using talk::State;

namespace {

constexpr size_t CHUNK = AUDIO_RATE / 10;      // 100 ms of mic audio
constexpr uint32_t LISTEN_WINDOW_MS = 12000;   // after hold / BOOT
constexpr uint32_t FOLLOW_UP_MS = 6000;        // keep chatting without the wake word
constexpr uint32_t THINK_TIMEOUT_MS = 30000;
constexpr uint32_t HANG_UP_MS = 5 * 60000;     // idle link closes (when Hey Zoro is off)

WebSocket ws;
MicCleaner cleaner;
int16_t* mic_buf = nullptr;                    // CHUNK stereo frames
char* json_buf = nullptr;                      // one input_audio_buffer.append message
uint8_t* pcm_buf = nullptr;                    // decoded AI audio (grows as needed)
size_t pcm_cap = 0;

// --- Shared with the main loop (it only reads these) ---
volatile State st = State::IDLE;
volatile bool is_connecting = false, is_hearing = false, ears = false, wake_on = true, msg_error = false;
char cap[480];                                 // caption text
size_t cap_len = 0;
portMUX_TYPE cap_mux = portMUX_INITIALIZER_UNLOCKED;

// --- Requests from the main loop ---
volatile bool want_listen = false, want_stop = false, want_test = false, want_say = false;
char say_text[320];

// --- Talk task only ---
bool session_ready = false;
bool awaiting = false;          // an answer is being generated
bool requested = false;         // ...and we asked for it
bool cancelling = false;        // dropping an answer OpenAI started on its own
bool retry_answer = false;      // ask again once that cancel is done
bool voice_started = false;
bool respond_next = false;      // the speech now in progress is for Zoro
bool held = false;              // the listen window came from hold / BOOT (not a follow-up)
uint32_t state_ms = 0, answer_until = 0, mute_until = 0, message_until = 0, relink_at = 0, last_activity = 0;
String last_reply;
uint32_t reply_end_ms = 0;      // when Zoro last stopped speaking

bool linkReady() { return session_ready && ws.connected(); }

void setState(State s) {
  st = s;
  state_ms = millis();
  net::setBusy(s != State::IDLE && s != State::MESSAGE);
}

void setCaption(const String& s) {
  const String clean = heard::plainAscii(s.c_str(), s.length());
  portENTER_CRITICAL(&cap_mux);
  strlcpy(cap, clean.c_str(), sizeof(cap));
  cap_len = strlen(cap);
  portEXIT_CRITICAL(&cap_mux);
}

void appendCaption(const char* s, size_t n) {
  const String clean = heard::plainAscii(s, n);
  portENTER_CRITICAL(&cap_mux);
  for (char c : clean) {
    if (cap_len + 1 >= sizeof(cap)) {            // full: drop the oldest 120 characters
      memmove(cap, cap + 120, cap_len - 120);
      cap_len -= 120;
    }
    cap[cap_len++] = c;
  }
  cap[cap_len] = 0;
  portEXIT_CRITICAL(&cap_mux);
}

void showMessage(const String& text, bool error, uint32_t ms) {
  setCaption(text);
  msg_error = error;
  message_until = millis() + ms;
  setState(State::MESSAGE);
}

void fail(const String& why) {
  zlog("[talk] error: %s", why.c_str());
  audio::voiceStop();
  awaiting = false;
  answer_until = 0;
  showMessage(why, true, 6000);
}

void send(const char* type) {
  char m[64];
  snprintf(m, sizeof(m), "{\"type\":\"%s\"}", type);
  ws.send(m, strlen(m));
}

void send(JsonDocument& doc) {
  String s;
  serializeJson(doc, s);
  ws.send(s);
}

void forget(const String& item) {                  // remove a message from the conversation
  if (item.length()) ws.send("{\"type\":\"conversation.item.delete\",\"item_id\":\"" + item + "\"}");
}

void askForAnswer() {
  requested = awaiting = true;
  voice_started = false;
  send("response.create");
  setState(State::THINKING);
}

// Reads "type" from the start of an event without parsing the whole JSON.
bool eventType(const char* msg, char* out, size_t cap_out) {
  const char* t = strstr(msg, "\"type\"");
  if (!t || t - msg > 64 || !(t = strchr(t + 6, '"'))) return false;
  size_t k = 0;
  for (t++; *t && *t != '"' && k + 1 < cap_out;) out[k++] = *t++;
  out[k] = 0;
  return true;
}

// Every session.update that touches the audio input must repeat the turn
// detection, or OpenAI resets it and starts answering by itself.
void fillInput(JsonObject in) {
  in["format"]["type"] = "audio/pcm";
  in["format"]["rate"] = 24000;
  JsonObject td = in["turn_detection"].to<JsonObject>();
  td["type"] = "server_vad";         // OpenAI detects when speech starts and stops...
  td["create_response"] = false;     // ...but Zoro decides whether to answer
  td["interrupt_response"] = false;
  td["silence_duration_ms"] = 700;
  td["threshold"] = 0.65;            // ignore quiet background noise
  td["prefix_padding_ms"] = 300;
}

void configureSession() {
  const NetConfig& c = net::cfg();
  const String owner = c.name.length() ? c.name : String("your owner");
  JsonDocument doc;
  doc["type"] = "session.update";
  JsonObject s = doc["session"].to<JsonObject>();
  s["type"] = "realtime";
  s["instructions"] =
      "You are Zoro, a small, cute desk robot with big expressive eyes on a round screen. You live on " + owner +
      "'s desk in " ZORO_PLACE ". You ONLY speak English, every time, even if the audio sounds like "
      "another language or is unclear; then say: Sorry, I didn't catch that, can you say it again? People wake you "
      "by saying Hey Zoro; never comment on that. Be warm, playful and brief: one to three short sentences, no "
      "lists, markdown or emojis. Say numbers as words a speaker can read. For news, scores, prices, people, "
      "events or any fact you are not sure about, call web_search first and answer with only the key fact. For "
      "music call play_music; it plays exact songs in English, Telugu, Hindi and more. Tollywood means Telugu "
      "film songs, Bollywood Hindi, Kollywood Tamil; keep the language the user asked for in the query. Call get_status before "
      "answering about time, date, weather, timers, alarms or battery, and use the 12 hour clock. When a system note says a follow-up was heard without your name, check that it makes sense as "
      "something said to you; if it is a fragment, nonsense, or background talk, call ignore_heard and stay silent. "
      "Status now: " + tools::status();
  s["output_modalities"].add("audio");
  fillInput(s["audio"]["input"].to<JsonObject>());
  s["audio"]["output"]["format"]["type"] = "audio/pcm";
  s["audio"]["output"]["format"]["rate"] = 24000;
  s["audio"]["output"]["voice"] = c.voice;
  JsonArray list = s["tools"].to<JsonArray>();
  tools::describe(list);
  JsonObject ignore = list.add<JsonObject>();     // lets the AI drop background talk
  ignore["type"] = "function";
  ignore["name"] = "ignore_heard";
  ignore["description"] = "Call this, and say nothing, when the last thing heard was not meant for you.";
  ignore["parameters"]["type"] = "object";
  ignore["parameters"]["properties"].to<JsonObject>();
  s["tool_choice"] = "auto";
  send(doc);
  // Optional extras in separate updates, so the main settings survive if
  // OpenAI rejects one: English transcription, near-field noise reduction.
  for (int i = 0; i < 2; i++) {
    JsonDocument e;
    e["type"] = "session.update";
    e["session"]["type"] = "realtime";
    JsonObject in = e["session"]["audio"]["input"].to<JsonObject>();
    fillInput(in);
    if (i == 0) {
      in["transcription"]["model"] = "gpt-4o-mini-transcribe";
      in["transcription"]["language"] = "en";
    } else {
      in["noise_reduction"]["type"] = "near_field";
    }
    send(e);
  }
}

// Opens the WebSocket and waits for OpenAI's "session.created".
bool connect(bool quiet) {
  if (linkReady()) return true;
  session_ready = false;
  is_connecting = true;
  String err;
  const NetConfig& c = net::cfg();
  const int code = ws.connect("api.openai.com", ("/v1/realtime?model=" + c.model).c_str(),
                              ("Authorization: Bearer " + c.key).c_str(), err);
  if (code == 101) {
    for (const uint32_t t0 = millis(); millis() - t0 < 6000 && !session_ready;) {
      const char* m;
      size_t n;
      char type[48];
      const int r = ws.poll(m, n, 100);
      if (r < 0) { err = "OpenAI closed the connection"; break; }
      if (r == 1 && eventType(m, type, sizeof(type))) {
        if (!strcmp(type, "session.created")) session_ready = true;
        if (!strcmp(type, "error")) { err = "OpenAI refused the session"; break; }
      }
    }
    if (!session_ready && !err.length()) err = "OpenAI did not start a session";
  } else if (code == 401) {
    err = "OpenAI key not accepted. Check it on Zoro's settings page.";
  } else if (code == 429) {
    err = "OpenAI says: no credit left or too many requests";
  } else if (!err.length()) {
    err = "Could not connect to OpenAI";
  }
  is_connecting = false;
  if (!session_ready) {
    ws.close();
    if (quiet) zlog("[talk] link failed: %s", err.c_str());
    else fail(err);
    return false;
  }
  configureSession();
  last_activity = millis();
  zlog("[talk] OpenAI session ready");
  return true;
}

// --- Microphone -------------------------------------------------------------------

// Decides every loop whether the mic should stream to OpenAI, and sends
// 100 ms chunks: clean -> 16 to 24 kHz -> base64 -> input_audio_buffer.append.
void updateMic(uint32_t now) {
  const bool zoro_sounds = audio::busy() || awaiting || youtube::playing();   // never hear yourself
  if (zoro_sounds) {
    const uint32_t tail = audio::mirrorOn() ? 2500 : 500;   // PC speaker plays a bit later
    if ((int32_t)(now + tail - mute_until) > 0) mute_until = now + tail;
  }
  const bool forced = (int32_t)(answer_until - now) > 0;
  const bool want = (wake_on || forced) && (linkReady() || forced) && !zoro_sounds &&
                    (int32_t)(now - mute_until) >= 0;
  if (want && !ears) {
    cleaner.reset();
    audio::micStart();
    if (linkReady()) send("input_audio_buffer.clear");
    ears = true;
  } else if (!want && ears) {
    audio::micStop();
    ears = false;
    is_hearing = false;
  }
  if (!ears || !linkReady() || audio::micAvailable() < CHUNK) return;

  const size_t n = audio::micRead(mic_buf, CHUNK, 0);
  cleaner.process(mic_buf, n);
  static const char HEAD[] = "{\"type\":\"input_audio_buffer.append\",\"audio\":\"";
  size_t pos = sizeof(HEAD) - 1, b64 = 0;
  memcpy(json_buf, HEAD, pos);
  mbedtls_base64_encode((unsigned char*)json_buf + pos, 16384 - pos - 2, &b64, (const unsigned char*)mic_buf, n * 2);
  pos += b64;
  json_buf[pos++] = '"';
  json_buf[pos++] = '}';
  if (!ws.send(json_buf, pos)) fail("Lost connection to OpenAI");
  last_activity = now;
}

// --- Events from OpenAI --------------------------------------------------------------

void onAudio(const char* msg, size_t len) {
  const char* d = strstr(msg, "\"delta\":\"");
  const char* e = d ? (const char*)memchr(d + 9, '"', msg + len - d - 9) : nullptr;
  if (!e) return;
  d += 9;
  const size_t need = (e - d) / 4 * 3 + 4;
  if (need > pcm_cap) {
    heap_caps_free(pcm_buf);
    pcm_buf = (uint8_t*)heap_caps_malloc(need, MALLOC_CAP_SPIRAM);
    pcm_cap = pcm_buf ? need : 0;
  }
  size_t bytes = 0;
  if (!pcm_buf || mbedtls_base64_decode(pcm_buf, pcm_cap, &bytes, (const unsigned char*)d, e - d)) return;
  if (!voice_started) {
    voice_started = true;
    audio::voiceBegin();
    setCaption("");
    setState(State::SPEAKING);
  }
  const int16_t* out = (const int16_t*)pcm_buf;   // already 24 kHz, like the speaker
  const size_t n = bytes / 2;
  for (size_t off = 0; off < n && audio::voiceActive() && !want_stop && !want_listen;)
    off += audio::voicePush(out + off, n - off, 200);   // waits while the speaker catches up
}

// A function call from the AI: run the tool, return the result, ask again.
void onAnswerDone(const char* msg, size_t len) {
  JsonDocument filter;
  filter["response"]["status"] = true;
  filter["response"]["status_details"]["error"]["message"] = true;
  JsonObject f = filter["response"]["output"].add<JsonObject>();
  for (const char* key : {"type", "name", "arguments", "call_id"}) f[key] = true;
  JsonDocument doc;
  deserializeJson(doc, msg, len, DeserializationOption::Filter(filter));
  if (!strcmp(doc["response"]["status"] | "", "failed")) {
    fail(doc["response"]["status_details"]["error"]["message"] | "OpenAI could not answer");
    return;
  }
  bool called = false, ignored = false;
  for (JsonObject item : doc["response"]["output"].as<JsonArray>()) {
    if (strcmp(item["type"] | "", "function_call")) continue;
    const char* name = item["name"] | "";
    zlog("[talk] tool %s %s", name, item["arguments"] | "{}");
    const bool ignore = !strcmp(name, "ignore_heard");
    if (!strcmp(name, "web_search")) setCaption("Searching the web...");
    if (!strcmp(name, "play_music")) setCaption("Finding the song...");
    JsonDocument out;
    out["type"] = "conversation.item.create";
    out["item"]["type"] = "function_call_output";
    out["item"]["call_id"] = item["call_id"];
    out["item"]["output"] = ignore ? String("ok, ignored") : tools::run(name, item["arguments"] | "{}");
    send(out);
    if (ignore) ignored = true;
    else called = true;
  }
  if (called) { askForAnswer(); return; }         // now the AI can speak the result
  if (ignored) answer_until = 0;                  // background talk: end the follow-up window
  awaiting = false;
  if (voice_started) audio::voiceEnd();           // let the speaker finish
  else if (st == State::THINKING) setState(State::IDLE);
}

// What the mic heard, as text. Decide whether it was meant for Zoro.
void onTranscript(const char* msg, size_t len) {
  JsonDocument filter;
  filter["transcript"] = true;
  filter["item_id"] = true;
  JsonDocument doc;
  deserializeJson(doc, msg, len, DeserializationOption::Filter(filter));
  String text = doc["transcript"] | "";
  text.trim();
  const String item = doc["item_id"] | "";
  is_hearing = false;
  const bool wake = heard::hasWakeWord(text);
  const bool forced = respond_next || (int32_t)(answer_until - millis()) > 0;
  respond_next = false;

  const char* verdict = nullptr;
  // Echoes come back within seconds; later, the same words are a real question.
  const bool echo_possible = millis() - reply_end_ms < 5000 + (audio::mirrorOn() ? 2500 : 0);
  if (echo_possible && heard::isEcho(text, last_reply)) verdict = "my own voice";
  else if (heard::isNoise(text) && !wake) verdict = "noise";
  else if (!wake && !forced) verdict = "not for me";
  zlog("[talk] heard '%s'%s%s", text.c_str(), verdict ? " -> ignored, " : "", verdict ? verdict : "");
  if (verdict) {
    forget(item);                                  // keep it out of the conversation
    if (st == State::LISTENING || st == State::THINKING) setState(State::IDLE);
    return;
  }
  if (awaiting || st == State::SPEAKING) return;   // an answer is already coming
  if (!wake && !held) {                            // only the follow-up window let it in
    JsonDocument note;
    note["type"] = "conversation.item.create";
    note["item"]["type"] = "message";
    note["item"]["role"] = "system";
    JsonObject part = note["item"]["content"].add<JsonObject>();
    part["type"] = "input_text";
    part["text"] = "Follow-up heard without your name. Answer only if it is clearly said to you.";
    send(note);
  }
  answer_until = 0;
  held = false;
  audio::sfx(audio::Sfx::LISTEN);                  // "got it" chirp
  setCaption("You: " + text);
  askForAnswer();
}

void onError(const char* msg, size_t len) {
  JsonDocument doc;
  deserializeJson(doc, msg, len);
  const String code = doc["error"]["code"] | "";
  const String text = doc["error"]["message"] | "OpenAI error";
  zlog("[talk] OpenAI error %s: %s", code.c_str(), text.c_str());
  if (code.indexOf("active_response") >= 0 && requested) { retry_answer = true; return; }
  // Harmless: cancelling nothing, an empty buffer, an optional extra refused...
  if (code.indexOf("cancel") >= 0 || code.indexOf("buffer_too_small") >= 0 || code.indexOf("item") >= 0 ||
      text.indexOf("active response") >= 0 || text.indexOf("transcription") >= 0 || text.indexOf("noise") >= 0)
    return;
  if (st == State::THINKING || st == State::LISTENING) fail(text);
}

void onMessage(const char* msg, size_t len) {
  char t[64];
  if (!eventType(msg, t, sizeof(t))) return;
  last_activity = millis();
  const bool response_event = !strncmp(t, "response.", 9);

  if (!strcmp(t, "response.created")) {
    if (!requested) {                              // OpenAI started by itself: cancel it
      cancelling = true;
      send("response.cancel");
      zlog("[talk] cancelled an answer I did not ask for");
      return;
    }
    awaiting = true;
    state_ms = millis();
    if (st != State::SPEAKING) { voice_started = false; setState(State::THINKING); }
  } else if (!strcmp(t, "response.done")) {
    if (cancelling) {
      cancelling = false;
      if (retry_answer) { retry_answer = false; send("response.create"); }
      return;
    }
    requested = false;
    onAnswerDone(msg, len);
  } else if (cancelling && response_event) {
    // ignore everything from the answer being cancelled
  } else if (!strcmp(t, "response.output_audio.delta")) {
    onAudio(msg, len);
  } else if (!strcmp(t, "response.output_audio_transcript.delta")) {
    JsonDocument doc;
    deserializeJson(doc, msg, len);
    const char* d = doc["delta"] | "";
    appendCaption(d, strlen(d));
  } else if (!strcmp(t, "input_audio_buffer.speech_started")) {
    is_hearing = true;
    if ((int32_t)(answer_until - millis()) > 0) { respond_next = true; setState(State::LISTENING); }
  } else if (!strcmp(t, "input_audio_buffer.speech_stopped")) {
    if (st == State::LISTENING) setState(State::THINKING);
  } else if (!strcmp(t, "conversation.item.input_audio_transcription.completed")) {
    onTranscript(msg, len);
  } else if (!strcmp(t, "error")) {
    onError(msg, len);
  }
}

// --- Requests ----------------------------------------------------------------------

void startListening(uint32_t now) {
  if (!net::online()) { fail(net::configured() ? "Wi-Fi is not connected yet" : "Set up Wi-Fi first (Wi-Fi app)"); return; }
  if (!net::hasKey()) { fail("Add your OpenAI key on the settings page"); return; }
  if (awaiting) send("response.cancel");
  awaiting = false;
  audio::voiceStop();
  answer_until = now + LISTEN_WINDOW_MS;
  held = true;
  mute_until = now;
  setCaption("");
  setState(State::LISTENING);
  updateMic(now);                                  // start recording before connecting:
  connect(false);                                  // the 4 s mic buffer keeps your first words
}

void runTest() {
  auto done = [](const String& text) { showMessage(text, false, 20000); };
  String r;
  if (!net::configured()) return done("1 Wi-Fi: not set up. Use the Wi-Fi app.");
  if (!net::online()) return done("1 Wi-Fi: NOT connected. Wrong password or 5 GHz?");
  r = "1 Wi-Fi OK. ";
  r += net::timeSynced() ? "2 Clock OK. " : "2 Clock not synced yet. ";
  if (!net::hasKey()) return done(r + "3 OpenAI key missing.");
  showMessage(r + "3 Connecting to OpenAI...", false, 20000);
  ws.close();
  session_ready = false;
  const uint32_t t0 = millis();
  if (connect(true)) done(r + "3 OpenAI OK (" + String(millis() - t0) + " ms). Ready to talk!");
  else done(r + "3 OpenAI FAILED. See the log page.");
}

void speakPrompt() {
  if (!net::online() || !net::hasKey() || !connect(true)) return;
  JsonDocument doc;
  doc["type"] = "conversation.item.create";
  doc["item"]["type"] = "message";
  doc["item"]["role"] = "user";
  JsonObject part = doc["item"]["content"].add<JsonObject>();
  part["type"] = "input_text";
  part["text"] = say_text;
  send(doc);
  setCaption("");
  askForAnswer();
}

// --- The talk task ------------------------------------------------------------------

void step() {
  const uint32_t now = millis();

  if (want_stop) {
    want_stop = false;
    if (awaiting) send("response.cancel");
    awaiting = false;
    answer_until = 0;
    audio::voiceStop();
    setState(State::IDLE);
  }
  if (want_test) { want_test = false; runTest(); }
  if (want_listen) { want_listen = false; startListening(now); }
  if (want_say && (st == State::IDLE || st == State::MESSAGE)) { want_say = false; speakPrompt(); }

  // "Hey Zoro" needs the link open all the time: reconnect every 20 s if it dropped.
  if (wake_on && !linkReady() && st == State::IDLE && net::online() && net::hasKey() &&
      (int32_t)(now - relink_at) >= 0) {
    relink_at = now + 20000;
    connect(true);
  }

  updateMic(now);

  // Everything OpenAI sent since last time.
  for (int i = 0; i < 12 && ws.connected(); i++) {
    const char* m;
    size_t n;
    const int r = ws.poll(m, n, i == 0 ? 3 : 0);
    if (r == 1) { onMessage(m, n); continue; }
    if (r < 0) {
      session_ready = false;
      if (st == State::THINKING || st == State::LISTENING) fail("Lost connection to OpenAI");
    }
    break;
  }

  // Timeouts and endings
  const uint32_t t = millis();
  if (st == State::THINKING && t - state_ms > THINK_TIMEOUT_MS) fail("OpenAI took too long. Try again?");
  if (st == State::LISTENING && (int32_t)(t - answer_until) > 0 && !respond_next) setState(State::IDLE);
  if (held && (int32_t)(t - answer_until) > 0) held = false;
  if (st == State::MESSAGE && (int32_t)(t - message_until) > 0) setState(State::IDLE);
  if (st == State::SPEAKING && !awaiting && !audio::voiceActive()) {   // finished speaking
    last_reply = talk::caption();
    reply_end_ms = t;
    const uint32_t tail = audio::mirrorOn() ? 2500 : 600;
    mute_until = t + tail;
    answer_until = t + tail + FOLLOW_UP_MS;        // reply without saying "Hey Zoro"
    setState(State::IDLE);
  }
  if (!wake_on && linkReady() && st == State::IDLE && t - last_activity > HANG_UP_MS) {
    ws.close();
    session_ready = false;
  }
}

void talkTask(void*) {
  for (;;) {
    step();
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

}  // namespace

namespace talk {

void begin(bool wake_word) {
  wake_on = wake_word;
  mic_buf  = (int16_t*)heap_caps_malloc(CHUNK * 4, MALLOC_CAP_SPIRAM);
  json_buf = (char*)heap_caps_malloc(16384, MALLOC_CAP_SPIRAM);
  // Stack in PSRAM: the fast internal RAM is needed for secure connections.
  xTaskCreatePinnedToCoreWithCaps(talkTask, "talk", 12288, nullptr, 2, nullptr, 0,
                                  MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

void setWakeWord(bool on) { wake_on = on; }
bool wakeWord() { return wake_on; }
void listenNow() { want_listen = true; }
void stop() { want_stop = true; }
void test() { want_test = true; }

void say(const char* prompt) {
  strlcpy(say_text, prompt, sizeof(say_text));
  want_say = true;
}

State state() { return st; }
bool connecting() { return is_connecting; }
bool hearing() { return is_hearing; }
bool earsOpen() { return ears; }
bool messageIsError() { return msg_error; }

String caption() {
  char copy[sizeof(cap)];
  portENTER_CRITICAL(&cap_mux);             // no memory allocation inside a lock
  memcpy(copy, cap, sizeof(cap));
  portEXIT_CRITICAL(&cap_mux);
  return String(copy);
}

}  // namespace talk
