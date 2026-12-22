#include "net/net.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_sntp.h>

#include "config.h"
#include "core/log.h"
#include "net/pc_speaker.h"
#include "net/root_cas.h"
#include "net/web.h"

namespace {
NetConfig config;
bool ap = false;
volatile bool synced = false, sync_event = false, busy = false;
Weather wx;
portMUX_TYPE wx_mux = portMUX_INITIALIZER_UNLOCKED;
uint32_t weather_due = 0;
bool announced = false;

void loadConfig() {
  Preferences p;
  p.begin("zoro_net", true);
  config.ssid       = p.getString("ssid", "");
  config.pass       = p.getString("pass", "");
  config.key        = p.getString("key", "");
  config.yt_key     = p.getString("ytkey", "");
  config.name       = p.getString("name", "");
  config.voice      = p.getString("voice", config.voice);
  config.model      = p.getString("model", config.model);
  config.page_pass  = p.getString("ppass", config.page_pass);
  config.lat        = p.getFloat("lat", config.lat);
  config.lon        = p.getFloat("lon", config.lon);
  config.fahrenheit = p.getBool("degF", true);
  p.end();
}

bool takeForceSetupFlag() {
  Preferences p;
  p.begin("zoro_net", false);
  const bool f = p.getBool("force_ap", false);
  if (f) p.putBool("force_ap", false);
  p.end();
  return f;
}

void fetchWeather() {
  NetworkClientSecure tls;
  tls.setCACert(ZORO_ROOT_CAS);
  HTTPClient http;
  char url[300];
  snprintf(url, sizeof(url),
           "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,weather_code&daily=temperature_2m_max,temperature_2m_min"
           "&temperature_unit=%s&timezone=%s&forecast_days=1",
           config.lat, config.lon, config.fahrenheit ? "fahrenheit" : "celsius", ZORO_TZ_URL);
  http.setTimeout(8000);
  http.begin(tls, url);
  const int code = http.GET();
  JsonDocument doc;
  if (code == 200 && !deserializeJson(doc, http.getString())) {
    Weather w;
    w.valid = true;
    w.temp = doc["current"]["temperature_2m"] | 0.0f;
    w.code = doc["current"]["weather_code"] | 0;
    w.hi   = doc["daily"]["temperature_2m_max"][0] | 0.0f;
    w.lo   = doc["daily"]["temperature_2m_min"][0] | 0.0f;
    portENTER_CRITICAL(&wx_mux); wx = w; portEXIT_CRITICAL(&wx_mux);
    zlog("[net] weather %.0f, %s", w.temp, net::weatherText(w.code));
  } else {
    zlog("[net] weather download failed (%d)", code);
  }
  http.end();
}

// Background task (core 0): web server, plus weather every 15 minutes.
void netTask(void*) {
  for (;;) {
    web::handle();
    if (!ap && net::online()) {
      if (!announced) { announced = true; zlog("[net] online at %s", WiFi.localIP().toString().c_str()); }
      if (!busy && (int32_t)(millis() - weather_due) >= 0) {
        fetchWeather();
        weather_due = millis() + (wx.valid ? 15 * 60000UL : 60000UL);
      }
    }
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}
}  // namespace

namespace net {

void begin() {
  loadConfig();
  WiFi.persistent(false);
  ap = !configured() || takeForceSetupFlag();
  if (ap) {
    WiFi.mode(WIFI_AP_STA);                // STA part lets the page list nearby networks
    web::scanNearbyNetworks();
    WiFi.softAP("Zoro-Setup", "zoro1234");
    zlog("[net] setup hotspot Zoro-Setup at %s", WiFi.softAPIP().toString().c_str());
  } else {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname("zoro");
    WiFi.setAutoReconnect(true);
    WiFi.begin(config.ssid.c_str(), config.pass.c_str());
    // Keep the radio awake. In the default power save it naps between router
    // beacons, so sound for the PC speaker arrives in bursts, 100-300 ms late.
    WiFi.setSleep(false);
    sntp_set_time_sync_notification_cb([](struct timeval*) { synced = true; sync_event = true; });
    configTzTime(ZORO_TZ, "pool.ntp.org", "time.nist.gov", "time.google.com");
    weather_due = millis() + 4000;
    pcspeaker::begin();
  }
  web::begin(ap);
  xTaskCreatePinnedToCore(netTask, "net", 8192, nullptr, 1, nullptr, 0);
}

const NetConfig& cfg() { return config; }
bool setupMode()  { return ap; }
bool configured() { return config.ssid.length() > 0; }
bool online()     { return !ap && WiFi.status() == WL_CONNECTED; }
bool hasKey()     { return config.key.length() > 10; }
String ip()       { return ap ? WiFi.softAPIP().toString() : WiFi.localIP().toString(); }

String keyHint() {
  if (!hasKey()) return "not set";
  return config.key.substring(0, 3) + "..." + config.key.substring(config.key.length() - 4);
}

bool timeSynced() { return synced; }
bool takeTimeSync() { const bool e = sync_event; sync_event = false; return e; }

Weather weather() {
  portENTER_CRITICAL(&wx_mux);
  const Weather w = wx;
  portEXIT_CRITICAL(&wx_mux);
  return w;
}

const char* weatherText(int c) {
  if (c == 0) return "Clear";
  if (c <= 2) return "Partly cloudy";
  if (c == 3) return "Cloudy";
  if (c == 45 || c == 48) return "Foggy";
  if (c >= 51 && c <= 57) return "Drizzle";
  if (c >= 61 && c <= 67) return "Rain";
  if (c >= 71 && c <= 77) return "Snow";
  if (c >= 80 && c <= 82) return "Showers";
  if (c == 85 || c == 86) return "Snow showers";
  if (c >= 95) return "Thunderstorm";
  return "Mixed";
}

void restartInSetupMode() {
  Preferences p;
  p.begin("zoro_net", false);
  p.putBool("force_ap", true);
  p.end();
  delay(200);
  ESP.restart();
}

void setBusy(bool b) { busy = b; }

int openaiPost(const char* path, const String& json, String& reply, uint32_t timeout_ms) {
  NetworkClientSecure tls;
  tls.setCACert(ZORO_ROOT_CAS);
  HTTPClient http;
  http.setTimeout(timeout_ms);
  http.setConnectTimeout(10000);
  if (!http.begin(tls, String("https://api.openai.com") + path)) return -1;
  http.addHeader("Authorization", "Bearer " + config.key);
  http.addHeader("Content-Type", "application/json");
  const int code = http.POST(json);
  reply = code > 0 ? http.getString() : String();
  http.end();
  return code;
}

}  // namespace net
