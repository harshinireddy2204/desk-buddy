// youtube.h: songs from YouTube, played by the browser that has the PC
// speaker page open (Zoro's ESP32 cannot decode YouTube itself).
//
//   "Hey Zoro, play Naatu Naatu"
//   -> the AI calls play_music -> find() gets up to 8 matching videos
//      (YouTube Data API if a key is saved, otherwise OpenAI web search)
//   -> queued until Zoro stops talking -> startQueued() leaves the command
//      for the page, which asks for it at /yt about once a second
//   -> the page's official YouTube player plays it, signed in as you,
//      and reports back at /yt/state: loading, playing, ended, error.
//   -> if YouTube blocks every candidate outside youtube.com (code 150, common
//      for label music), the page plays it in its "Zoro's YouTube" tab on
//      youtube.com instead ("external"). Zoro gets no feedback from there, so
//      his mic stays on and "Hey Zoro, stop the music" works.
#pragma once
#include <Arduino.h>

namespace youtube {

void begin();
bool available();                    // the PC speaker page is open (it polls /yt)
bool pageReady();                    // ...and its YouTube player has loaded
bool find(const String& query, String& title, String& err);   // blocking, 1-8 s; keeps the result
void queueFound();                   // play the last find() after Zoro speaks
bool hasQueued();
void startQueued();
void stop();
bool playing();                      // loading or playing in the page (mic muted)
String title();
bool takeError();                    // true once if the page could not play it

}  // namespace youtube
