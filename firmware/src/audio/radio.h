// radio.h: free internet radio. "Hey Zoro, play jazz" -> the AI calls the
// play_radio tool -> find() looks up a live MP3 station on radio-browser.info
// -> the station is queued and starts after Zoro finishes speaking.
#pragma once
#include <Arduino.h>

namespace radio {

void begin();
bool find(const String& query, String& name, String& url, String& err);   // blocking, 1-5 s
void queue(const String& name, const String& url);
bool hasQueued();
void startQueued();
void stop();
bool playing();
String station();

}  // namespace radio
