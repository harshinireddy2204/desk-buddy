// main.cpp: starts every part of Zoro and runs the main loop (~50 frames/s).
//
// Who runs where:
//   main loop (core 1)   touch, motion, screens, face; the only place that
//                        draws or saves settings
//   sound/voice/mic      audio tasks (core 1)        -> audio/audio.cpp
//   talk task (core 0)   OpenAI conversation         -> ai/talk.cpp
//   net task (core 0)    web pages, weather          -> net/net.cpp
//   radio, PC speaker    (core 0)                    -> audio/radio.cpp, net/pc_speaker.cpp
#include <Arduino.h>
#include <Wire.h>

#include "ai/talk.h"
#include "ai/tools.h"
#include "ai/youtube.h"
#include "apps/apps.h"
#include "apps/games.h"
#include "apps/timers.h"
#include "audio/audio.h"
#include "audio/radio.h"
#include "config.h"
#include "core/log.h"
#include "core/prefs.h"
#include "face/face.h"
#include "hal/display.h"
#include "hal/imu.h"
#include "hal/power.h"
#include "hal/touch.h"
#include "net/net.h"

namespace {

// Carries out what the AI's tools asked for (see ai/tools.h).
void doAction(const Action& a) {
  char msg[24];
  switch (a.type) {
    case Action::SET_TIMER:
      timers::start(a.a);
      snprintf(msg, sizeof(msg), "Timer %ld:%02ld", (long)(a.a / 60), (long)(a.a % 60));
      face::toast(msg, 3000);
      break;
    case Action::CANCEL_TIMER: timers::cancel(); face::toast("Timer off", 2000); break;
    case Action::SET_ALARM:    timers::setAlarm(true, a.a, a.b); face::toast("Alarm set", 2000); break;
    case Action::CANCEL_ALARM: timers::setAlarm(false, prefs::alarmHour(), prefs::alarmMinute()); break;
    case Action::PLAY_TUNE:    break;   // started below, once Zoro stops talking
    case Action::STOP_SOUND:   timers::stopRinging(); face::stopMusic(); break;
    case Action::SET_VOLUME:   prefs::setVolume(a.a); audio::setVolume(a.a); break;
    case Action::EMOTION:      face::feel((Emotion)a.a, 3500, 0.3f, false); break;
    case Action::ROLL_DICE:    games::rollDice(a.a); break;
  }
}

void handleActions() {
  static int8_t tune = -1;
  Action a;
  while (tools::takeAction(a)) {
    if (a.type == Action::PLAY_TUNE) tune = a.a;
    doAction(a);
  }
  // Music waits until Zoro has finished speaking.
  const bool quiet = talk::state() == talk::State::IDLE && !audio::voiceActive();
  if (quiet && (youtube::hasQueued() || radio::hasQueued())) face::startMusic();
  if (youtube::takeError()) face::toast("YouTube won't play it", 3000);
  if (quiet && tune >= 0) { face::playTune(tune); tune = -1; }
}

// Hold the face (or the Talk screen) still for a moment, or press BOOT:
// Zoro answers whatever you say next.
void pushToTalk(uint32_t now) {
  static bool boot_was_down = false, triggered = false;
  const bool boot = digitalRead(BOOT_BTN) == LOW;
  bool start = boot && !boot_was_down;
  boot_was_down = boot;

  const Screen s = apps::current();
  const uint32_t hold_ms = s == Screen::TALK ? 250 : 600;
  if (!touch::held()) triggered = false;
  else if (!triggered && (s == Screen::FACE || s == Screen::TALK) && touch::heldMs() > hold_ms &&
           touch::stillSinceDown()) {
    triggered = start = true;
  }
  if (!start) return;
  face::activity();
  if (timers::ringing()) { timers::stopRinging(); return; }
  face::stopMusic();                                 // so the mic can hear you
  audio::sfx(audio::Sfx::LISTEN);
  talk::listenNow();
}

// On battery, idle on the face for 5 minutes: deep sleep. A touch wakes Zoro
// (the board restarts); he also wakes a minute before the alarm.
void sleepIfIdle(uint32_t now) {
  const power::Status p = power::read();
  if (!p.valid || p.usb || apps::current() != Screen::FACE || face::idleMs() < SLEEP_AFTER_MS) return;
  if (timers::running() || timers::ringing() || face::musicPlaying() || talk::state() != talk::State::IDLE) return;
  zlog("[sleep] going to sleep");
  gfx->fillScreen(BLACK);
  display::text("Zzz", LCD_W / 2, LCD_H / 2, 6, DARK);
  display::flush();
  delay(1200);
  display::off();
  digitalWrite(AMP_EN, LOW);
  const int32_t alarm = timers::secondsUntilAlarm();
  if (alarm > 90) esp_sleep_enable_timer_wakeup((uint64_t)(alarm - 60) * 1000000ULL);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)TOUCH_INT, 0);
  esp_deep_sleep_start();
}

}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(AMP_EN, OUTPUT);
  digitalWrite(AMP_EN, HIGH);                        // speaker amplifier on (before I2C, as Waveshare does)
  pinMode(BOOT_BTN, INPUT_PULLUP);
  Wire.begin(I2C_SDA, I2C_SCL);
  prefs::begin();
  setenv("TZ", ZORO_TZ, 1);                          // Massachusetts time
  tzset();

  if (!display::begin()) { Serial.println("display failed (PSRAM?)"); for (;;) delay(1000); }
  gfx->fillScreen(BLACK);
  display::text("ZORO", LCD_W / 2, 205, 7, WHITE);
  display::text("hello!", LCD_W / 2, 285, 3, prefs::eyeColor());
  display::flush();

  power::begin();
  power::loadTimeFromRtc();
  touch::begin();
  imu::begin();
  audio::begin(prefs::volume());
  face::begin(esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0);
  net::begin();
  radio::begin();
  tools::begin();
  youtube::begin();
  talk::begin(prefs::wakeWord());
  if (net::setupMode()) apps::go(Screen::WIFI);
  zlog("[zoro] %s started", ZORO_VERSION);
  delay(800);
}

void loop() {
  const uint32_t now = millis();
  touch::tick(now);
  imu::tick(now);

  const Gesture g = touch::take();
  if (g != Gesture::NONE) {
    face::activity();
    if (timers::ringing()) timers::stopRinging();    // any touch stops the alarm
    else apps::input(g);
  }

  const Motion m = imu::take();
  if (m == Motion::SHAKEN && apps::current() == Screen::DICE) games::rollDice();
  else if (m != Motion::NONE && apps::current() != Screen::DICE) face::onMotion(m);

  pushToTalk(now);
  handleActions();
  timers::tick(now);
  face::update(now);
  display::tickNight(now);
  if (net::takeTimeSync()) { power::saveTimeToRtc(); display::tickNight(now, true); }
  static bool was_online = false;
  if (net::online() && !was_online) face::toast("Wi-Fi connected!", 2500);
  was_online = net::online();

  apps::draw(now);
  display::flush();
  sleepIfIdle(now);

  static uint32_t last_frame = 0;                    // about 50 frames per second
  const uint32_t spent = millis() - last_frame;
  if (spent < 20) delay(20 - spent);
  last_frame = millis();
}
