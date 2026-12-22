// Clock screen: big time, date and today's weather. Tap = clock on the face on/off.
#include "apps/apps.h"
#include "core/clock.h"
#include "core/prefs.h"
#include "face/eyes.h"
#include "hal/display.h"
#include "net/net.h"

namespace {

void drawClock(uint32_t) {
  gfx->fillScreen(BLACK);
  const int16_t c = 233;
  if (!clk::valid()) {
    display::caption("Clock not set. Connect Wi-Fi and Zoro sets it automatically.", 200, WHITE);
    return;
  }
  const struct tm t = clk::now();
  char b[40];
  snprintf(b, sizeof(b), "%d:%02d", t.tm_hour % 12 ? t.tm_hour % 12 : 12, t.tm_min);
  display::text(b, c - 20, 160, 11, WHITE);
  display::text(t.tm_hour < 12 ? "AM" : "PM", c + strlen(b) * 33 - 8, 186, 3, eyes::color());
  strftime(b, sizeof(b), "%a, %b %d", &t);
  display::text(b, c, 250, 3, LIGHT);

  const Weather w = net::weather();
  if (w.valid) {
    snprintf(b, sizeof(b), "%.0f %s", w.temp, net::cfg().fahrenheit ? "F" : "C");
    display::text(b, c, 312, 4, CYAN);
    gfx->drawCircle(c + strlen(b) * 12 - 30, 300, 4, CYAN);   // degree sign
    display::text(net::weatherText(w.code), c, 356, 2, WHITE);
    snprintf(b, sizeof(b), "High %.0f  Low %.0f", w.hi, w.lo);
    display::text(b, c, 384, 2, GREY);
  } else {
    display::text(net::online() ? "Getting weather..." : "No Wi-Fi: no weather", c, 330, 2, GREY);
  }
  display::text(prefs::faceClock() ? "tap: clock on face ON" : "tap: clock on face OFF", c, 420, 2, DARK);
}

void clockInput(Gesture g, int16_t, int16_t) {
  if (g == Gesture::TAP) prefs::setFaceClock(!prefs::faceClock());
  if (g == Gesture::SWIPE_DOWN) apps::go(Screen::FACE);   // came here with a swipe up
}

}  // namespace

const App clockApp = {drawClock, clockInput, Screen::LAUNCHER};
