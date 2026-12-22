// Settings screen: battery, volume, screen brightness and eye colour.
#include "apps/apps.h"
#include "audio/audio.h"
#include "core/prefs.h"
#include "face/eyes.h"
#include "hal/display.h"
#include "hal/power.h"

namespace {

const uint16_t EYE_COLORS[6] = {0x5DDF, CYAN, GREEN, YELLOW, ORANGE, PINK};

// A "-  value  +" row
void stepper(int16_t y, const char* label, const char* value) {
  display::text(label, 233, y - 34, 2, GREY);
  display::pill(123, y, 70, 46, "-", BUTTON, WHITE);
  display::text(value, 233, y, 3, WHITE);
  display::pill(343, y, 70, 46, "+", BUTTON, WHITE);
}

void drawSettings(uint32_t) {
  gfx->fillScreen(BLACK);
  display::text("SETTINGS", 233, 58, 3, LIGHT);
  const power::Status p = power::read();
  char b[32];
  if (p.valid) snprintf(b, sizeof(b), "Battery %u%%%s", p.percent, p.usb ? (p.charging ? " charging" : " USB") : "");
  else strcpy(b, "Battery: unknown");
  display::text(b, 233, 96, 2, p.valid && p.percent <= 20 && !p.usb ? ORANGE : GREEN);

  snprintf(b, sizeof(b), "%u%%", prefs::volume());
  stepper(176, "Volume", b);
  snprintf(b, sizeof(b), "%u/5", prefs::brightness() + 1);
  stepper(276, "Brightness", b);

  display::text("Eye colour", 233, 336, 2, GREY);
  for (int i = 0; i < 6; i++) {
    const int16_t x = 108 + i * 50;
    gfx->fillCircle(x, 380, 20, EYE_COLORS[i]);
    if (EYE_COLORS[i] == eyes::color()) gfx->drawCircle(x, 380, 25, WHITE);
  }
}

void settingsInput(Gesture g, int16_t x, int16_t y) {
  if (g != Gesture::TAP) return;
  const int dir = abs(x - 123) < 45 ? -1 : abs(x - 343) < 45 ? 1 : 0;   // which button column
  if (dir && abs(y - 176) < 30) {
    const uint8_t v = constrain(prefs::volume() + dir * 10, 0, 100);
    prefs::setVolume(v);
    audio::setVolume(v);
    audio::sfx(audio::Sfx::LISTEN);                 // hear the new volume
  } else if (dir && abs(y - 276) < 30) {
    prefs::setBrightness(constrain(prefs::brightness() + dir, 0, 4));
    display::applyBrightness();
  } else if (abs(y - 380) < 28) {
    for (int i = 0; i < 6; i++) {
      if (abs(x - (108 + i * 50)) >= 25) continue;
      prefs::setEyeColor(EYE_COLORS[i]);
      eyes::setColor(EYE_COLORS[i]);
    }
  }
}

}  // namespace

const App settingsApp = {drawSettings, settingsInput, Screen::LAUNCHER};
