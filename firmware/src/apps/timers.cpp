#include "apps/timers.h"

#include <Arduino.h>

#include "ai/talk.h"
#include "apps/apps.h"
#include "audio/tunes.h"
#include "core/clock.h"
#include "core/prefs.h"
#include "face/face.h"
#include "hal/display.h"
#include "net/net.h"

namespace {
uint32_t end_ms = 0;          // running if != 0
uint32_t paused_s = 0;        // value while paused
enum class Ring : uint8_t { NONE, TIMER, ALARM } ring = Ring::NONE;
uint32_t ring_start = 0;
int32_t alarm_fired_minute = -1;   // so the alarm rings once per minute match

void startRinging(Ring what) {
  ring = what;
  ring_start = millis();
  talk::stop();
  face::stopMusic();
  apps::go(Screen::FACE);
  display::setFullBrightness();
  const Tune& t = what == Ring::ALARM ? tunes::RING_ALARM : tunes::RING_TIMER;
  audio::melody(t.notes, t.count, true);
  face::feel(what == Ring::ALARM ? Emotion::LOVE : Emotion::SURPRISED, 4000, 0.5f, false);
  face::toast(what == Ring::ALARM ? "Wake up! Tap me" : "Time's up! Tap me", 120000);
}
}  // namespace

namespace timers {

void start(uint32_t s) { paused_s = s; end_ms = millis() + s * 1000UL; }
void pause()  { paused_s = remaining(); end_ms = 0; }
void resume() { if (paused_s) start(paused_s); }
void cancel() { end_ms = 0; paused_s = 0; }
void add(uint32_t s) {
  const uint32_t total = min(remaining() + s, 359999UL);
  if (running()) start(total); else paused_s = total;
}
bool running() { return end_ms != 0; }

uint32_t remaining() {
  if (!end_ms) return paused_s;
  const int32_t left = end_ms - millis();
  return left > 0 ? (left + 999) / 1000 : 0;
}

void setAlarm(bool on, uint8_t h, uint8_t m) { prefs::setAlarm(on, h, m); }

int32_t secondsUntilAlarm() {
  if (!prefs::alarmOn() || !clk::valid()) return -1;
  const struct tm t = clk::now();
  int32_t d = (prefs::alarmHour() * 3600 + prefs::alarmMinute() * 60) - (t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec);
  return d <= 0 ? d + 86400 : d;
}

bool ringing() { return ring != Ring::NONE; }

void stopRinging() {
  if (!ringing()) return;
  const bool was_alarm = ring == Ring::ALARM;
  ring = Ring::NONE;
  audio::stopMelody();
  display::applyBrightness();
  face::toast("", 0);
  face::feel(Emotion::HAPPY, 2500);
  if (was_alarm && net::online() && net::hasKey())
    talk::say("My alarm just went off and I tapped you to stop it. Call get_status, then wish me a cheerful "
              "good morning in two short sentences that mention the day and the weather.");
}

void tick(uint32_t now) {
  if (end_ms && (int32_t)(now - end_ms) >= 0) { cancel(); startRinging(Ring::TIMER); }
  if (prefs::alarmOn() && clk::valid()) {
    const struct tm t = clk::now();
    const int32_t minute_key = t.tm_yday * 1440 + t.tm_hour * 60 + t.tm_min;
    if (t.tm_hour == prefs::alarmHour() && t.tm_min == prefs::alarmMinute() && minute_key != alarm_fired_minute) {
      alarm_fired_minute = minute_key;
      startRinging(Ring::ALARM);
    }
  }
  if (ringing() && now - ring_start > 120000) stopRinging();   // give up after 2 minutes
}

}  // namespace timers
