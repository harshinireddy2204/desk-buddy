// Timer and Alarm screens (the logic lives in timers.cpp).
#include "apps/apps.h"
#include "apps/timers.h"
#include "audio/audio.h"
#include "core/prefs.h"
#include "hal/display.h"

namespace {

// --- Timer: +1m +5m +10m buttons, Start/Pause, Reset ----------------------------
const uint32_t ADD_SECONDS[3] = {60, 300, 600};
const char* ADD_LABELS[3] = {"+1m", "+5m", "+10m"};

void drawTimer(uint32_t) {
  gfx->fillScreen(BLACK);
  display::text("TIMER", 233, 70, 3, YELLOW);
  const uint32_t left = timers::remaining();
  char b[16];
  snprintf(b, sizeof(b), "%02lu:%02lu", (unsigned long)(left / 60), (unsigned long)(left % 60));
  display::text(b, 233, 180, 9, timers::running() ? WHITE : LIGHT);
  for (int i = 0; i < 3; i++) {
    gfx->fillCircle(133 + i * 100, 290, 42, PANEL);
    display::text(ADD_LABELS[i], 133 + i * 100, 290, 2, YELLOW);
  }
  display::pill(175, 380, 100, 50, timers::running() ? "Pause" : "Start", timers::running() ? ORANGE : GREEN, BLACK);
  display::pill(295, 380, 100, 50, "Reset", DARK, WHITE);
}

void timerInput(Gesture g, int16_t x, int16_t y) {
  if (g != Gesture::TAP) return;
  for (int i = 0; i < 3; i++) {
    if (display::inCircle(x, y, 133 + i * 100, 290, 46)) {
      timers::add(ADD_SECONDS[i]);
      audio::sfx(audio::Sfx::LISTEN);
    }
  }
  if (display::inBox(x, y, 175, 380, 104, 56)) {
    if (timers::running()) timers::pause();
    else if (timers::remaining()) { timers::resume(); audio::sfx(audio::Sfx::CHIME); }
  }
  if (display::inBox(x, y, 295, 380, 104, 56)) timers::cancel();
}

// --- Alarm: arrows above/below hour and minute, AM/PM, ON/OFF ---------------------

void drawAlarm(uint32_t) {
  gfx->fillScreen(BLACK);
  display::text("ALARM", 233, 62, 3, ORANGE);
  const bool on = prefs::alarmOn();
  const int h = prefs::alarmHour();
  char b[8];
  snprintf(b, sizeof(b), "%d", h % 12 ? h % 12 : 12);
  display::text(b, 150, 210, 8, on ? WHITE : GREY);
  display::text(":", 233, 210, 8, GREY);
  snprintf(b, sizeof(b), "%02d", prefs::alarmMinute());
  display::text(b, 316, 210, 8, on ? WHITE : GREY);
  for (int16_t x : {150, 316}) {
    gfx->fillTriangle(x - 22, 150, x + 22, 150, x, 120, ORANGE);   // up
    gfx->fillTriangle(x - 22, 268, x + 22, 268, x, 298, ORANGE);   // down
  }
  display::pill(233, 330, 90, 40, h < 12 ? "AM" : "PM", BUTTON, WHITE);
  display::pill(233, 392, 120, 50, on ? "ON" : "OFF", on ? GREEN : DARK, on ? BLACK : WHITE);
}

void alarmInput(Gesture g, int16_t x, int16_t y) {
  if (g != Gesture::TAP) return;
  int h = prefs::alarmHour(), m = prefs::alarmMinute();
  bool on = prefs::alarmOn();
  if (y >= 100 && y < 310) {                       // an arrow: upper half = up
    const bool up = y < 210;
    if (x < 233) h = (h / 12) * 12 + (h % 12 + (up ? 1 : 11)) % 12;   // keeps AM/PM
    else m = (m + (up ? 5 : 55)) % 60;
    on = true;
  } else if (display::inBox(x, y, 233, 330, 120, 44)) {
    h = (h + 12) % 24;
  } else if (display::inBox(x, y, 233, 392, 140, 56)) {
    on = !on;
    if (on) audio::sfx(audio::Sfx::CHIME);
  } else {
    return;
  }
  timers::setAlarm(on, h, m);
}

}  // namespace

const App timerApp = {drawTimer, timerInput, Screen::LAUNCHER};
const App alarmApp = {drawAlarm, alarmInput, Screen::LAUNCHER};
