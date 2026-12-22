// web.h: Zoro's little web server (port 80).
//   /          settings page (Wi-Fi, OpenAI key, name, voice, weather place)
//   /log       last 60 log lines, for troubleshooting
//   /speaker   PC speaker page: plays Zoro's sound in the browser
//   /update    upload a new firmware .bin over Wi-Fi
// At home every page except /speaker asks for user "zoro" + the page password.
#pragma once
#include <Arduino.h>

namespace web {

void scanNearbyNetworks();     // setup mode, before the hotspot starts
void begin(bool setup_mode);
// Extra page: handler gets nothing, reads arguments with arg(), returns JSON.
void route(const char* path, String (*handler)());
String arg(const char* name);
void handle();                 // called often from the net task

}  // namespace web
