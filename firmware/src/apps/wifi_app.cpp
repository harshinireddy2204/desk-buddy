// Wi-Fi screen: how to reach Zoro's settings page, and the button that
// restarts Zoro as the "Zoro-Setup" hotspot.
#include "apps/apps.h"
#include "config.h"
#include "hal/display.h"
#include "net/net.h"

namespace {

void drawWifi(uint32_t) {
  gfx->fillScreen(BLACK);
  display::text("WI-FI", 233, 62, 3, 0x5DDF);
  display::text("Zoro " ZORO_VERSION, 233, 88, 2, GREY);
  if (net::setupMode()) {
    display::text("SETUP MODE", 233, 115, 3, YELLOW);
    display::text("1. On your phone, join Wi-Fi:", 233, 160, 2, LIGHT);
    display::text("Zoro-Setup", 233, 195, 3, WHITE);
    display::text("password: zoro1234", 233, 232, 2, WHITE);
    display::text("2. A page opens. If not, go to", 233, 280, 2, LIGHT);
    display::text("192.168.4.1", 233, 312, 3, WHITE);
    display::text("3. Enter Wi-Fi + OpenAI key", 233, 356, 2, LIGHT);
    return;
  }
  char b[48];
  if (net::online()) {
    snprintf(b, sizeof(b), "On: %.20s", net::cfg().ssid.c_str());
    display::text(b, 233, 120, 2, GREEN);
    display::text("Settings page, from a phone", 233, 165, 2, LIGHT);
    display::text("or PC on the same Wi-Fi:", 233, 189, 2, LIGHT);
    display::text(net::ip().c_str(), 233, 228, 3, WHITE);
    display::text("login: zoro", 233, 262, 2, GREY);
    display::text("PC speaker: add /speaker", 233, 352, 2, CYAN);
  } else {
    snprintf(b, sizeof(b), "Connecting to %.16s", net::cfg().ssid.c_str());
    display::text(b, 233, 150, 2, ORANGE);
    display::text("Wrong password? Use Setup mode", 233, 200, 2, LIGHT);
  }
  snprintf(b, sizeof(b), "AI key: %s", net::keyHint().c_str());
  display::text(b, 233, 318, 2, net::hasKey() ? GREEN : ORANGE);
  display::pill(233, 400, 170, 48, "Setup mode", BUTTON, WHITE);
}

void wifiInput(Gesture g, int16_t x, int16_t y) {
  if (g != Gesture::TAP || net::setupMode() || !display::inBox(x, y, 233, 400, 180, 56)) return;
  gfx->fillScreen(BLACK);
  display::text("Restarting in", 233, 200, 3, WHITE);
  display::text("setup mode...", 233, 240, 3, WHITE);
  display::flush();
  net::restartInSetupMode();
}

}  // namespace

const App wifiApp = {drawWifi, wifiInput, Screen::LAUNCHER};
