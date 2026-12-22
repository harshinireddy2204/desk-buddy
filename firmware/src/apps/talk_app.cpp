// Talk screen: a big microphone, the conversation caption, the "Hey Zoro"
// switch and a connection test. Hold the screen to talk.
#include "ai/talk.h"
#include "apps/apps.h"
#include "audio/audio.h"
#include "core/prefs.h"
#include "face/eyes.h"
#include "hal/display.h"
#include "net/net.h"

namespace {

void drawTalk(uint32_t now) {
  gfx->fillScreen(BLACK);
  const int16_t c = 233;
  const talk::State s = talk::state();
  uint16_t ring = DARK;
  const char* label = "Hold to talk";
  if (s == talk::State::LISTENING) { ring = (now / 300) % 2 ? RED : 0xB000; label = talk::connecting() ? "Connecting..." : "Listening..."; }
  if (s == talk::State::THINKING)  { ring = eyes::color(); label = "Thinking..."; }
  if (s == talk::State::SPEAKING)  { ring = GREEN; label = "Zoro is talking"; }
  if (s == talk::State::MESSAGE)   { ring = CYAN; label = "Zoro says"; }
  const int16_t r = 70 + (s == talk::State::SPEAKING ? audio::voiceLevel() * 25 : 0);
  gfx->fillCircle(c, 170, r, PANEL);
  gfx->fillArc(c, 170, r, r - 8, 0, 360, ring);
  gfx->fillRoundRect(c - 16, 130, 32, 52, 16, WHITE);         // microphone
  gfx->drawArc(c, 170, 30, 27, 20, 160, WHITE);
  gfx->fillRect(c - 2, 198, 4, 14, WHITE);
  display::text(label, c, 268, 3, WHITE);

  if (s != talk::State::IDLE) {
    display::caption(talk::caption(), 300, s == talk::State::MESSAGE && talk::messageIsError() ? ORANGE : WHITE, 5);
    return;
  }
  if (!net::online())      display::caption(net::configured() ? "Wi-Fi connecting..." : "Set up Wi-Fi first (Wi-Fi app)", 310, ORANGE);
  else if (!net::hasKey()) display::caption("Add your OpenAI key on the settings page", 310, ORANGE);
  else                     display::caption(talk::wakeWord() ? "Say \"Hey Zoro\" or hold the screen" : "Hold the screen and talk", 310, GREY);
  const bool on = talk::wakeWord();
  display::pill(c, 362, 190, 40, on ? "Hey Zoro: ON" : "Hey Zoro: OFF", on ? GREEN : DARK, on ? BLACK : WHITE);
  display::pill(c, 412, 120, 38, "Test", BUTTON, WHITE);
}

void talkInput(Gesture g, int16_t x, int16_t y) {
  if (g != Gesture::TAP || talk::state() != talk::State::IDLE) return;
  if (display::inBox(x, y, 233, 362, 200, 46)) {
    talk::setWakeWord(!talk::wakeWord());
    prefs::setWakeWord(talk::wakeWord());
  } else if (display::inBox(x, y, 233, 412, 140, 44)) {
    talk::test();
  }
}

}  // namespace

const App talkApp = {drawTalk, talkInput, Screen::LAUNCHER};
