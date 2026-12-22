// net.h: Wi-Fi, internet time, weather and the saved network settings.
//
// First start (or "Setup mode" on the Wi-Fi screen): Zoro becomes a hotspot
// "Zoro-Setup" (password zoro1234). Join it with a phone; the settings page
// opens (or go to 192.168.4.1). Enter home Wi-Fi + OpenAI key, save.
// Afterwards the same page is at http://<Zoro's IP> (user "zoro").
#pragma once
#include <Arduino.h>

struct NetConfig {
  String ssid, pass;
  String key;                  // OpenAI API key
  String yt_key;               // YouTube Data API key (optional, better song search)
  String name;                 // what Zoro calls you
  String voice = "marin";      // OpenAI voice
  String model = "gpt-realtime-2.1-mini";
  String page_pass = "zoro1234";
  float lat = 42.6334f, lon = -71.3162f;   // Lowell, MA
  bool fahrenheit = true;
};

struct Weather {
  bool valid = false;
  float temp = 0, hi = 0, lo = 0;
  int code = 0;                // WMO weather code
};

namespace net {

void begin();
const NetConfig& cfg();
bool setupMode();              // running as the "Zoro-Setup" hotspot
bool configured();
bool online();
bool hasKey();
String ip();
String keyHint();              // "sk-...wxyz"

bool timeSynced();
bool takeTimeSync();           // true once after each internet time sync
Weather weather();
const char* weatherText(int code);

void restartInSetupMode();
void setBusy(bool busy);       // a conversation is running: postpone weather downloads

// HTTPS POST to api.openai.com with the saved key. Returns the HTTP status.
int openaiPost(const char* path, const String& json, String& reply, uint32_t timeout_ms);

}  // namespace net
