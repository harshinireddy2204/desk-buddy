#include "ai/tools.h"
#include "config.h"

#include "apps/timers.h"
#include "ai/youtube.h"
#include "audio/radio.h"
#include "audio/tunes.h"
#include "core/clock.h"
#include "core/log.h"
#include "core/prefs.h"
#include "face/eyes.h"
#include "hal/power.h"
#include "net/net.h"

namespace {

QueueHandle_t actions = nullptr;
const char* MOODS[] = {"neutral", "happy", "angry", "surprised", "sleepy", "scared", "love"};   // = Emotion order

void push(Action::Type type, int32_t a = 0, int32_t b = 0) {
  Action act{type, a, b};
  xQueueSend(actions, &act, 0);
}

int indexOf(const char* value, const char* const* names, int count) {
  for (int i = 0; i < count; i++) if (!strcmp(value, names[i])) return i;
  return -1;
}

// Short spoken-style answer for the web_search tool.
String webSearch(const char* query) {
  const String text = tools::askWeb("You help a small voice robot on a desk in " ZORO_PLACE ". " +
                                    tools::status() +
                                    " Search the web and reply with just the key facts in 1 or 2 short plain "
                                    "sentences. No markdown, lists, links or citations. Request: " + String(query));
  zlog("[search] '%s' -> %.90s", query, text.c_str());
  return text.length() ? text : String("Search did not work, please try again later.");
}

}  // namespace

namespace tools {

void begin() { actions = xQueueCreate(8, sizeof(Action)); }

void describe(JsonArray list) {
  // Adds one function tool; returns its "properties" object for parameters.
  auto tool = [&](const char* name, const char* what) {
    JsonObject t = list.add<JsonObject>();
    t["type"] = "function";
    t["name"] = name;
    t["description"] = what;
    t["parameters"]["type"] = "object";
    return t["parameters"]["properties"].to<JsonObject>();
  };
  auto required = [&](const char* field) { list[list.size() - 1]["parameters"]["required"].add(field); };

  tool("get_status", "Current local date and time, weather, timer, alarm, battery and volume.");
  JsonObject p = tool("set_timer", "Start a countdown timer.");
  p["minutes"]["type"] = "number";
  p["seconds"]["type"] = "number";
  tool("cancel_timer", "Stop the countdown timer.");
  p = tool("set_alarm", "Set the daily alarm clock (24 hour time).");
  p["hour"]["type"] = "integer";
  p["minute"]["type"] = "integer";
  required("hour");
  required("minute");
  tool("cancel_alarm", "Turn the daily alarm off.");
  p = tool("play_tune", "Play a short tune on Zoro's speaker after speaking.");
  p["tune"]["type"] = "string";
  for (const Tune& t : tunes::LIST) p["tune"]["enum"].add(t.id);
  required("tune");
  p = tool("play_music", "Play a song from YouTube on the PC: a specific song, an artist, or a kind of music, in "
                         "English, Telugu, Hindi or any language. Put the song name plus the movie or artist and the "
                         "language in the query, e.g. 'Naatu Naatu RRR Telugu song' or 'Arijit Singh Hindi hits'.");
  p["query"]["type"] = "string";
  required("query");
  tool("stop_music", "Stop the radio, a tune, or a ringing alarm.");
  p = tool("set_volume", "Set speaker volume in percent (10 to 100).");
  p["percent"]["type"] = "integer";
  required("percent");
  p = tool("show_emotion", "Show a feeling with Zoro's eyes.");
  p["emotion"]["type"] = "string";
  for (int i = 1; i < 7; i++) p["emotion"]["enum"].add(MOODS[i]);
  required("emotion");
  tool("roll_dice", "Roll a six sided die and show it on the screen.");
  p = tool("web_search", "Search the internet for anything current or factual: news, sports scores, weather "
                         "details, prices, people, places, events, facts you are not sure about.");
  p["query"]["type"] = "string";
  required("query");
}

String run(const char* name, const char* args_json) {
  JsonDocument a;
  deserializeJson(a, args_json ? args_json : "{}");
  char out[96];

  if (!strcmp(name, "get_status")) return status();

  if (!strcmp(name, "set_timer")) {
    const int32_t s = constrain((int32_t)((a["minutes"] | 0.0f) * 60 + (a["seconds"] | 0.0f) + 0.5f), 1, 86400);
    push(Action::SET_TIMER, s);
    snprintf(out, sizeof(out), "Timer started for %ld min %ld s", (long)(s / 60), (long)(s % 60));
    return out;
  }
  if (!strcmp(name, "cancel_timer")) { push(Action::CANCEL_TIMER); return "Timer stopped"; }
  if (!strcmp(name, "set_alarm")) {
    const int h = constrain(a["hour"] | 7, 0, 23), m = constrain(a["minute"] | 0, 0, 59);
    push(Action::SET_ALARM, h, m);
    char t[12];
    clk::format12(h, m, t, sizeof(t));
    return String("Daily alarm set for ") + t;
  }
  if (!strcmp(name, "cancel_alarm")) { push(Action::CANCEL_ALARM); return "Alarm turned off"; }
  if (!strcmp(name, "play_tune")) {
    int i = 0;
    for (int k = 0; k < tunes::COUNT; k++) if (!strcmp(a["tune"] | "", tunes::LIST[k].id)) i = k;
    push(Action::PLAY_TUNE, i);
    return String(tunes::LIST[i].title) + " will play after you finish talking";
  }
  if (!strcmp(name, "play_music")) {
    const String query = a["query"] | "pop music";
    String title, url, err;
    if (youtube::available() && !youtube::pageReady())
      return "The YouTube player on the PC speaker page has not loaded. Ask the user to reload that page with "
             "Control F5, press Start, then ask again.";
    if (youtube::pageReady()) {                    // the PC page plays YouTube
      if (!youtube::find(query, title, err)) return "Could not find it on YouTube: " + err;
      youtube::queueFound();
      return "Found '" + title + "' on YouTube. It plays on the PC right after you finish talking; say so in a "
             "few words. Tapping Zoro's face stops it.";
    }
    // No PC page open: fall back to an internet radio station of that kind.
    if (!radio::find(query, title, url, err))
      return "The PC speaker page is not open, so YouTube cannot play, and no radio station matched: " + err;
    radio::queue(title, url);
    return "The PC speaker page is not open, so instead of YouTube a radio station plays: " + title +
           ". Say so briefly.";
  }
  if (!strcmp(name, "stop_music")) { push(Action::STOP_SOUND); return "Stopped"; }
  if (!strcmp(name, "set_volume")) {
    const int v = constrain(a["percent"] | 50, 10, 100);
    push(Action::SET_VOLUME, v);
    snprintf(out, sizeof(out), "Volume set to %d percent", v);
    return out;
  }
  if (!strcmp(name, "show_emotion")) {
    const int i = max(1, indexOf(a["emotion"] | "happy", MOODS, 7));
    push(Action::EMOTION, i);
    return String("Showing ") + MOODS[i] + " eyes";
  }
  if (!strcmp(name, "roll_dice")) {
    const int v = 1 + esp_random() % 6;
    push(Action::ROLL_DICE, v);
    snprintf(out, sizeof(out), "The die shows %d", v);
    return out;
  }
  if (!strcmp(name, "web_search")) return webSearch(a["query"] | "");
  return "unknown tool";
}

bool takeAction(Action& out) { return actions && xQueueReceive(actions, &out, 0) == pdTRUE; }

// Asks OpenAI (Responses API with its web_search tool). Blocking: 3 to 20 s.
// Returns "" on failure (the reason goes to the log).
String askWeb(const String& prompt) {
  JsonDocument req;
  req["model"] = "gpt-5.4-mini";
  req["tools"][0]["type"] = "web_search";
  req["reasoning"]["effort"] = "low";
  req["max_output_tokens"] = 800;
  req["input"] = prompt;
  String body, reply;
  serializeJson(req, body);
  const int code = net::openaiPost("/v1/responses", body, reply, 45000);

  JsonDocument filter;
  filter["output"][0]["type"] = true;
  filter["output"][0]["content"][0]["text"] = true;
  filter["error"]["message"] = true;
  JsonDocument doc;
  deserializeJson(doc, reply, DeserializationOption::Filter(filter));
  String text;
  for (JsonObject item : doc["output"].as<JsonArray>())
    if (!strcmp(item["type"] | "", "message"))
      for (JsonObject c : item["content"].as<JsonArray>()) text += c["text"] | "";
  for (int p; (p = text.indexOf("([")) >= 0;) {     // drop link markup like ([site](url))
    const int e = text.indexOf("))", p);
    if (e < 0) break;
    text.remove(p, e - p + 2);
  }
  text.trim();
  if (code != 200) zlog("[web] OpenAI error %d: %s", code, doc["error"]["message"] | "");
  return code == 200 ? text : String();
}

String status() {
  String s;
  char b[96];
  if (clk::valid()) {
    struct tm t = clk::now();
    strftime(b, sizeof(b), "%A, %B %d, %Y", &t);
    s += String("Date: ") + b + ". ";
    clk::format12(t.tm_hour, t.tm_min, b, sizeof(b));
    s += String("Time: ") + b + " (local time in " ZORO_PLACE "). ";
  } else {
    s += "The clock is not set yet. ";
  }
  const Weather w = net::weather();
  if (w.valid) {
    snprintf(b, sizeof(b), "Weather: %.0f%s, %s, high %.0f, low %.0f. ", w.temp, net::cfg().fahrenheit ? "F" : "C",
             net::weatherText(w.code), w.hi, w.lo);
    s += b;
  }
  const uint32_t left = timers::remaining();
  if (left) {
    snprintf(b, sizeof(b), "Timer: %lu min %lu s left%s. ", (unsigned long)(left / 60), (unsigned long)(left % 60),
             timers::running() ? "" : " (paused)");
    s += b;
  }
  if (prefs::alarmOn()) {
    clk::format12(prefs::alarmHour(), prefs::alarmMinute(), b, sizeof(b));
    s += String("Alarm: daily at ") + b + ". ";
  }
  const power::Status p = power::read();
  if (p.valid) {
    snprintf(b, sizeof(b), "Battery: %u%%%s. ", p.percent, p.charging ? ", charging" : "");
    s += b;
  }
  snprintf(b, sizeof(b), "Volume: %u%%.", prefs::volume());
  return s + b;
}

}  // namespace tools
