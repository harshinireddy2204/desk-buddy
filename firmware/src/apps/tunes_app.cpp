// Tunes screen: tap a song, Zoro plays it and dances.
#include "apps/apps.h"
#include "audio/tunes.h"
#include "face/face.h"
#include "hal/display.h"

namespace {

void drawTunes(uint32_t) {
  gfx->fillScreen(BLACK);
  display::text("TUNES", 233, 62, 3, PURPLE);
  for (int i = 0; i < tunes::COUNT; i++) {
    const int16_t y = 115 + i * 52;
    gfx->fillRoundRect(233 - 150, y - 21, 300, 42, 21, PANEL);
    display::text(tunes::LIST[i].title, 233, y, 2, WHITE);
  }
  display::text("tap the face to stop", 233, 430, 2, GREY);
}

void tunesInput(Gesture g, int16_t x, int16_t y) {
  if (g != Gesture::TAP) return;
  for (int i = 0; i < tunes::COUNT; i++)
    if (display::inBox(x, y, 233, 115 + i * 52, 300, 48)) face::playTune(i);
}

}  // namespace

const App tunesApp = {drawTunes, tunesInput, Screen::LAUNCHER};
