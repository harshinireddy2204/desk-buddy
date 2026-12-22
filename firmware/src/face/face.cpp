#include "face/face.h"

#include <Arduino.h>

#include "ai/talk.h"
#include "ai/youtube.h"
#include "apps/apps.h"
#include "apps/timers.h"
#include "audio/audio.h"
#include "audio/radio.h"
#include "audio/tunes.h"
#include "config.h"
#include "core/clock.h"
#include "core/prefs.h"
#include "hal/display.h"
#include "hal/power.h"

namespace {

uint32_t emotion_until = 0, last_activity = 0, last_sound = 0;
uint32_t dizzy_until = 0, look_hold_until = 0, next_idle_look = 0;
bool dancing = false;
uint32_t dance_start = 0;
char toast_text[40] = "";
uint32_t toast_until = 0;

void emotionSound(Emotion e) {
  using audio::Sfx;
  static const Sfx SOUND[] = {Sfx::DONE, Sfx::HAPPY, Sfx::ANGRY, Sfx::SURPRISED, Sfx::SLEEPY, Sfx::SCARED, Sfx::LOVE};
  if (e == Emotion::NEUTRAL || talk::state() != talk::State::IDLE || millis() - last_sound < 1200) return;
  last_sound = millis();
  audio::sfx(SOUND[(int)e]);
}

// --- Reactions ------------------------------------------------------------------

void reactToPower() {
  static bool had_usb = true, first = true;
  const power::Status p = power::read();
  if (!p.valid) return;
  if (!first && had_usb != p.usb) {
    apps::go(Screen::FACE);
    if (p.usb) {
      face::feel(Emotion::LOVE, 3000, 0.5f);                    // plugged in: hearts
    } else {
      face::feel(Emotion::ANGRY, 3000, 1.0f);                   // unplugged: grumpy
      eyes::shake(4, 2500);
    }
  }
  had_usb = p.usb;
  first = false;
}

void reactToTalk(uint32_t now) {
  static talk::State last = talk::State::IDLE;
  const talk::State s = talk::state();
  if (s == last) return;
  if (s == talk::State::SPEAKING) face::feel(Emotion::HAPPY, 600000, 0.12f, false);
  if (last == talk::State::SPEAKING) emotion_until = now + 800;   // smile fades after speaking
  if (s == talk::State::MESSAGE && talk::messageIsError()) audio::sfx(audio::Sfx::SAD);
  if (s != talk::State::IDLE) face::activity();
  last = s;
}

// Back to the resting mood when an emotion has run its time. At night (or
// with a low battery) Zoro dozes off after a minute without attention.
void settleMood(uint32_t now) {
  const power::Status p = power::read();
  const bool low_battery = p.valid && !p.charging && p.percent <= LOW_BATTERY_PCT;
  const Emotion rest = low_battery || (display::isNight() && now - last_activity > 60000) ? Emotion::SLEEPY
                                                                                          : Emotion::NEUTRAL;
  const Emotion cur = eyes::current();
  const bool resting = cur == Emotion::NEUTRAL || cur == Emotion::SLEEPY;
  if ((resting || (int32_t)(now - emotion_until) >= 0) && cur != rest) eyes::show(rest, 0.06f);
}

// --- Where the eyes look (first matching rule wins) -------------------------------

bool followSounds(uint32_t now) {
  if (audio::busy()) return false;                 // that is our own sound
  static float average = 400;
  static uint32_t last_beat = 0, last_glance = 0, beats[10] = {}, music_until = 0;
  static uint8_t bi = 0;
  const float peak = audio::micPeak();
  average += (peak - average) * 0.02f;
  // Music nearby: 8 sharp beats within 5 s -> dance along.
  if (peak > average * 1.6f && peak > 1500 && now - last_beat > 280) {
    last_beat = beats[bi++ % 10] = now;
    int recent = 0;
    for (uint32_t b : beats) recent += b && now - b < 5000;
    if (recent >= 8) {
      if (now > music_until + 20000) face::toast("I love this song!", 2500);
      music_until = now + 2500;
    }
    if (now < music_until) {
      eyes::look((bi % 2) ? 0.35f : -0.35f, -0.15f);
      if (eyes::current() == Emotion::NEUTRAL) face::feel(Emotion::HAPPY, 3000, 0.2f, false);
      return true;
    }
  }
  // A voice or a bang nearby: glance up as if noticing you.
  if (peak > 2500 && peak > average * 3 && now - last_glance > 5000 && now > music_until) {
    last_glance = now;
    eyes::look((esp_random() % 2) ? 0.3f : -0.3f, -0.2f);
    eyes::blink();
    look_hold_until = now + 1500;
    return true;
  }
  return false;
}

void steerEyes(uint32_t now) {
  const talk::State ts = talk::state();
  if (now < dizzy_until) {                                       // eyes roll around
    eyes::look(cosf(now / 111.0f) * 0.7f, sinf(now / 111.0f) * 0.3f);
  } else if (ts == talk::State::LISTENING || talk::hearing()) {
    eyes::look(0, -0.25f);                                       // look up at you
  } else if (ts == talk::State::THINKING) {
    eyes::look((now / 900) % 2 ? 0.45f : -0.45f, -0.35f);        // pondering
  } else if (timers::ringing()) {
    eyes::look((now / 300) % 2 ? 0.4f : -0.4f, -0.1f);
  } else if (dancing) {
    static uint32_t next = 0;
    if (now >= next) {
      next = now + 420;
      const bool right = (now / 420) % 2;
      eyes::look(right ? 0.45f : -0.45f, right ? -0.15f : -0.05f);
      if (esp_random() % 5 == 0) eyes::blink();
    }
  } else if (apps::current() == Screen::FACE && touch::held()) {   // follow the finger
    eyes::look((touch::x() - LCD_W / 2) / 190.0f, (touch::y() - LCD_H / 2 + 30) / 190.0f);
    look_hold_until = now + 1200;
  } else {
    float tx, ty;
    imu::tilt(tx, ty);
    if (fabsf(tx) > 0.12f || fabsf(ty) > 0.12f) {                // roll toward the low side
      eyes::look(-tx * 3, ty * 2);
      look_hold_until = now + 800;
    } else if (!followSounds(now) && now > look_hold_until && now >= next_idle_look &&
               eyes::current() == Emotion::NEUTRAL) {
      // Idle: glance somewhere random (40 % back to the middle), often with a blink.
      if (esp_random() % 100 < 40) eyes::look(0, 0);
      else eyes::look((int)(esp_random() % 1401 - 700) / 1000.0f, (int)(esp_random() % 601 - 300) / 1000.0f);
      if (esp_random() % 100 < 60) eyes::blink();
      next_idle_look = now + 1500 + esp_random() % 3500;
    }
  }
}

// --- Drawing -------------------------------------------------------------------------

void drawMouth(float level) {
  const int16_t w = 64 + level * 20, h = 8 + level * 34;
  gfx->fillRoundRect(LCD_W / 2 - w / 2, 312 - h / 2, w, h, max(h / 2, 4), eyes::color());
}

void drawTalk(uint32_t now) {
  const int16_t c = LCD_W / 2;
  switch (talk::state()) {
    case talk::State::LISTENING:
      display::ring(232, 222, 0, 360, (now / 300) % 2 ? RED : 0xB000);
      display::text("Listening...", c, 350, 3, WHITE);
      if (talk::connecting()) display::text("connecting to OpenAI", c, 385, 2, LIGHT);
      break;
    case talk::State::THINKING: {
      const float a = (now / 4) % 360;
      display::ring(232, 224, a, a + 70, eyes::color());
      display::ring(232, 224, a + 180, a + 250, eyes::color());
      display::text("Thinking...", c, 330, 3, LIGHT);
      display::caption(talk::caption(), 362, CYAN);
      break;
    }
    case talk::State::SPEAKING:
      drawMouth(audio::voiceLevel());
      display::caption(talk::caption(), 350, WHITE);
      break;
    case talk::State::MESSAGE:
      display::caption(talk::caption(), 330, talk::messageIsError() ? ORANGE : WHITE, 4);
      break;
    case talk::State::IDLE:
      if (talk::hearing()) display::ring(232, 226, 0, 360, (now / 250) % 2 ? CYAN : 0x03EF);
      break;
  }
}

void drawFace(uint32_t now) {
  eyes::update(now);
  eyes::draw();
  const bool quiet = talk::state() == talk::State::IDLE;
  if (quiet && prefs::faceClock() && clk::valid()) {
    const struct tm t = clk::now();
    char b[12];
    clk::format12(t.tm_hour, t.tm_min, b, sizeof(b));
    display::text(b, LCD_W / 2, 46, 2, GREY);
  }
  if (quiet && talk::earsOpen()) gfx->fillCircle(LCD_W / 2, 18, 5, CYAN);   // "I'm listening"
  if (quiet && (radio::playing() || youtube::playing())) {
    const String name = youtube::playing() ? youtube::title() : radio::station();
    display::text(name.substring(0, 24).c_str(), LCD_W / 2, 400, 2, CYAN);
    display::text("tap to stop", LCD_W / 2, 424, 2, GREY);
  }
  if (now < toast_until) display::text(toast_text, LCD_W / 2, 392, 3, WHITE);
  drawTalk(now);
}

// --- Touch on the face ------------------------------------------------------------------

void faceInput(Gesture g, int16_t, int16_t) {
  if (eyes::current() == Emotion::ANGRY) return;                // sulking: ignores you
  switch (g) {
    case Gesture::SWIPE_LEFT:
    case Gesture::SWIPE_RIGHT: apps::go(Screen::LAUNCHER); break;
    case Gesture::SWIPE_UP: apps::go(Screen::CLOCK); break;
    case Gesture::SWIPE_DOWN: {                                  // next brightness level
      prefs::setBrightness((prefs::brightness() + 1) % 5);
      display::applyBrightness();
      char msg[24];
      snprintf(msg, sizeof(msg), "Light %u/5%s", prefs::brightness() + 1, display::isNight() ? " (night)" : "");
      face::toast(msg, 1500);
      break;
    }
    case Gesture::TAP: {
      if (face::musicPlaying()) { face::stopMusic(); break; }
      static uint32_t last_tap = 0;
      static uint8_t streak = 0;
      streak = millis() - last_tap < 700 ? streak + 1 : 1;
      last_tap = millis();
      if (streak >= 5) {                                         // lots of pats: love
        streak = 0;
        face::feel(Emotion::LOVE, 3000, 0.5f);
        eyes::shake(4, 2500);
      } else {
        face::feel(Emotion::HAPPY, 2000);
      }
      break;
    }
    default: break;
  }
}

}  // namespace

const App faceApp = {drawFace, faceInput, Screen::FACE};

namespace face {

void begin(bool woke_by_touch) {
  eyes::begin(prefs::eyeColor());
  last_activity = millis();
  if (woke_by_touch) feel(Emotion::SURPRISED, 1500, 1.0f);
}

void feel(Emotion e, uint32_t ms, float speed, bool sound) {
  if (sound) emotionSound(e);
  eyes::show(e, speed);
  emotion_until = millis() + ms;
  activity();
}

void toast(const char* text, uint32_t ms) {
  strlcpy(toast_text, text, sizeof(toast_text));
  toast_until = millis() + ms;
}

void playTune(int i) {
  const Tune& t = tunes::LIST[constrain(i, 0, tunes::COUNT - 1)];
  radio::stop();
  youtube::stop();
  audio::melody(t.notes, t.count, false);
  dancing = true;
  dance_start = millis();
  apps::go(Screen::FACE);
  feel(Emotion::HAPPY, 4000, 0.12f, false);
  toast(t.title, 2500);
}

void startMusic() {
  audio::stopMelody();
  if (youtube::hasQueued()) { radio::stop(); youtube::startQueued(); }
  else { youtube::stop(); radio::startQueued(); }
  dancing = true;
  dance_start = millis();
  apps::go(Screen::FACE);
  feel(Emotion::HAPPY, 4000, 0.12f, false);
}

void stopMusic() {
  audio::stopMelody();
  radio::stop();
  youtube::stop();
  dancing = false;
  eyes::look(0, 0);
}

bool musicPlaying() { return dancing || audio::melodyPlaying() || radio::playing() || youtube::playing(); }

void onMotion(Motion m) {
  const uint32_t now = millis();
  activity();
  if (m == Motion::PATTED && apps::current() == Screen::FACE) {
    static uint32_t pats[3] = {};
    pats[0] = pats[1];
    pats[1] = pats[2];
    pats[2] = now;
    if (pats[0] && now - pats[0] < 4000) feel(Emotion::LOVE, 3000, 0.5f);   // 3 pats in 4 s
    else feel(Emotion::HAPPY, 2000);
  } else if (m == Motion::PICKED_UP) {
    apps::go(Screen::FACE);
    feel(Emotion::SCARED, 2000, 1.0f);
    eyes::shake(14, 1200);
  } else if (m == Motion::SHAKEN) {
    apps::go(Screen::FACE);
    feel(Emotion::SURPRISED, 3000, 1.0f, false);
    eyes::shake(6, 900);
    dizzy_until = now + 2600;
    toast("Whoa... dizzy", 2000);
    audio::sfx(audio::Sfx::DIZZY);
  }
}

void activity() { last_activity = millis(); }
uint32_t idleMs() { return millis() - last_activity; }

void update(uint32_t now) {
  reactToPower();
  reactToTalk(now);
  if (dancing && !audio::melodyPlaying() && !radio::playing() && !youtube::playing() && now - dance_start > 8000) {
    dancing = false;                                             // the music has ended
    eyes::look(0, 0);
  }
  settleMood(now);
  steerEyes(now);
}

}  // namespace face
