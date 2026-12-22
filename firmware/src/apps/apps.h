// apps.h: Zoro's screens. Exactly one is shown at a time. Each screen is an
// App: a draw function (called every frame), an input function (taps and
// swipes) and the screen a sideways swipe goes back to.
//
//   FACE (eyes) --swipe--> LAUNCHER --tap--> TALK, CLOCK, TIMER, ALARM,
//                                           GAMES (DICE, XO, RPS, QUICK),
//                                           TUNES, WIFI, SETTINGS
#pragma once
#include <stdint.h>

#include "hal/touch.h"

enum class Screen : uint8_t { FACE, LAUNCHER, TALK, CLOCK, TIMER, ALARM, GAMES, DICE, XO, RPS, QUICK, TUNES, WIFI,
                              SETTINGS, COUNT };

struct App {
  void (*draw)(uint32_t now);
  void (*input)(Gesture g, int16_t x, int16_t y);   // x, y = where the tap was
  Screen back;                                       // where a sideways swipe leads
  void (*open)() = nullptr;                          // optional: called when shown
};

namespace apps {

void go(Screen s);
Screen current();
void draw(uint32_t now);
void input(Gesture g);

}  // namespace apps

// The screens (defined in the apps/*.cpp files)
extern const App faceApp, launcherApp, talkApp, clockApp, timerApp, alarmApp, gamesApp, diceApp, xoApp, rpsApp,
    quickApp, tunesApp, wifiApp, settingsApp;
