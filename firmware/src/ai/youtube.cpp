#include "ai/youtube.h"

#include <mutex>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>

#include "ai/heard.h"
#include "ai/tools.h"
#include "core/log.h"
#include "core/url.h"
#include "net/net.h"
#include "net/pc_speaker.h"
#include "net/web.h"
#include "net/root_cas.h"

namespace {

enum class State : uint8_t { IDLE, LOADING, PLAYING, ON_YOUTUBE };   // ON_YOUTUBE = in the youtube.com tab, no feedback
volatile State state = State::IDLE;
volatile bool failed = false, queued = false;
uint32_t loading_since = 0;
volatile uint32_t last_poll = 0;    // when the page last asked for a command
volatile bool page_has_player = false;
String outbox;                      // next command for the page (guarded by mux)
String found_cmd, found_title;      // result of the last find() (talk task)
std::mutex mux;                     // guards the queue: talk task -> main loop
String queued_cmd, queued_title;    // waiting for Zoro to finish speaking
String now_title;

bool validId(const String& id) {
  if (id.length() != 11) return false;
  for (char c : id) if (!isalnum((unsigned char)c) && c != '-' && c != '_') return false;
  return true;
}

String plainTitle(String t, const String& fallback) {
  t.replace("&amp;", "&");
  t.replace("&#39;", "'");
  t.replace("&quot;", "\"");
  t = heard::plainAscii(t.c_str(), t.length());     // the screen font is ASCII only
  t.trim();
  return t.length() > 2 ? t : fallback;
}

// YouTube Data API: reliable, and asks only for videos that allow embedding.
// Up to 8 results: many official label videos still refuse to play on other
// sites, and the page skips those in about a second each.
// Costs 100 of the free 10,000 daily quota units per search.
bool searchApi(const String& q, JsonArray ids, String& title, String& err) {
  NetworkClientSecure tls;
  tls.setCACert(ZORO_ROOT_CAS);
  HTTPClient http;
  http.setTimeout(10000);
  http.begin(tls, "https://www.googleapis.com/youtube/v3/search?part=snippet&type=video&videoEmbeddable=true"
                  "&maxResults=8&q=" + urlEncode(q) + "&key=" + net::cfg().yt_key);
  const int code = http.GET();
  JsonDocument filter;
  filter["items"][0]["id"]["videoId"] = true;
  filter["items"][0]["snippet"]["title"] = true;
  filter["error"]["message"] = true;
  JsonDocument doc;
  deserializeJson(doc, http.getString(), DeserializationOption::Filter(filter));
  http.end();
  for (JsonObject it : doc["items"].as<JsonArray>()) {
    if (!ids.size()) title = it["snippet"]["title"] | "";
    ids.add(String(it["id"]["videoId"] | ""));      // String = a real copy: `doc` is gone soon
  }
  if (ids.size()) return true;
  err = code == 200 ? String("nothing found") : String("YouTube error ") + code + ": " + (doc["error"]["message"] | "");
  return false;
}

// Without a key: let OpenAI's web search find the videos.
bool searchWeb(const String& q, JsonArray ids, String& title, String& err) {
  const String reply = tools::askWeb(
      "Find up to 5 YouTube videos of this song, official or most popular first: " + q +
      ". Reply with one line per video: the 11 character video ID, a | character, then the title. Nothing else.");
  for (int start = 0; start < (int)reply.length() && ids.size() < 5;) {
    int end = reply.indexOf('\n', start);
    if (end < 0) end = reply.length();
    const String line = reply.substring(start, end);
    start = end + 1;
    const int bar = line.indexOf('|');
    String id = line.substring(0, bar < 0 ? line.length() : bar);
    const int v = id.indexOf("v=");
    if (v >= 0) id = id.substring(v + 2, v + 13);
    id.trim();
    if (!validId(id)) continue;
    if (!ids.size() && bar >= 0) title = line.substring(bar + 1);
    ids.add(id);
  }
  if (ids.size()) return true;
  err = "web search found no video";
  return false;
}

// GET /yt?ready=1 : the page asks (about once a second) for its next command.
String onPoll() {
  last_poll = millis();
  page_has_player = web::arg("ready") == "1";
  std::lock_guard<std::mutex> lock(mux);
  String cmd = outbox.length() ? outbox : String("{}");
  outbox = "";
  return cmd;
}

// GET /yt/state?s=...&d=... : the page reports loading, playing, paused, ended,
// stopped, blocked or error (d = details). Every change is logged.
String onState() {
  const String s = web::arg("s");
  static String last;
  if (last != s || s == "error") zlog("[youtube] page: %s %s", s.c_str(), web::arg("d").c_str());
  last = s;
  if (s == "playing") state = State::PLAYING;
  else if (s == "loading" || s == "blocked") state = State::LOADING;
  else if (s == "external") state = State::ON_YOUTUBE;
  else if (s == "error") { failed = true; state = State::IDLE; }
  else if (s == "ended" || s == "paused" || s == "stopped") state = State::IDLE;
  return "{}";
}

void send(const String& cmd) {
  {
    std::lock_guard<std::mutex> lock(mux);
    outbox = cmd;
  }
  pcspeaker::nudge();                // a background tab polls slowly: wake it now
}

}  // namespace

namespace youtube {

void begin() {
  web::route("/yt", onPoll);
  web::route("/yt/state", onState);
}

bool available() { return millis() - last_poll < 4000; }
bool pageReady() { return available() && page_has_player; }

bool find(const String& query, String& title, String& err) {
  JsonDocument cmd;
  cmd["cmd"] = "play";
  JsonArray ids = cmd["ids"].to<JsonArray>();
  String raw;
  const bool ok = net::cfg().yt_key.length() ? searchApi(query, ids, raw, err) : searchWeb(query, ids, raw, err);
  zlog("[youtube] '%s' -> %s", query.c_str(), ok ? raw.c_str() : err.c_str());
  if (!ok) return false;
  title = plainTitle(raw, query);
  cmd["title"] = title;
  found_title = title;                 // found_* belong to the talk task alone
  found_cmd = "";
  serializeJson(cmd, found_cmd);
  return true;
}

void queueFound() {
  std::lock_guard<std::mutex> lock(mux);
  queued_cmd = found_cmd;
  queued_title = found_title;
  queued = true;
}

bool hasQueued() { return queued; }

void startQueued() {
  String cmd;
  {
    std::lock_guard<std::mutex> lock(mux);
    queued = false;
    cmd = queued_cmd;
    now_title = queued_title;
  }
  failed = false;
  state = State::LOADING;
  loading_since = millis();
  zlog("[youtube] sent to the PC page: %s", now_title.c_str());
  send(cmd);
}

void stop() {
  if (state == State::IDLE) return;
  send("{\"cmd\":\"stop\"}");
  state = State::IDLE;
}

bool playing() {
  if (!available()) return false;
  if (state == State::LOADING && millis() - loading_since > 20000) state = State::IDLE;   // page never answered
  return state == State::LOADING || state == State::PLAYING;   // ON_YOUTUBE: mic stays on for "stop"
}

String title() { return now_title; }

bool takeError() {
  const bool f = failed;
  failed = false;
  return f;
}

}  // namespace youtube
