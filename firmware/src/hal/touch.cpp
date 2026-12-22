#include "hal/touch.h"

#include <Arduino.h>
#include <Wire.h>

#include "TouchDrvCSTXXX.hpp"
#include "config.h"

namespace {
TouchDrvCSTXXX cst;
bool ready = false;

constexpr uint32_t TAP_MAX_MS   = 250;   // short press
constexpr int16_t  TAP_DRIFT    = 20;    // barely moved
constexpr int16_t  SWIPE_MIN    = 80;    // pixels
constexpr uint32_t SWIPE_MAX_MS = 700;

bool down = false;
uint32_t down_ms = 0;
int16_t down_x = 0, down_y = 0, cur_x = 0, cur_y = 0;
Gesture pending = Gesture::NONE;

// The panel is mounted rotated (LCD_ROTATION = 1): turn raw panel
// coordinates into screen coordinates.
void rotate(int16_t& x, int16_t& y) {
  const int16_t rx = x, ry = y;
  x = LCD_H - 1 - ry;
  y = rx;
}

Gesture classify(uint32_t dur, int16_t dx, int16_t dy) {
  const int16_t ax = abs(dx), ay = abs(dy);
  if (dur <= SWIPE_MAX_MS && ax >= SWIPE_MIN && ax > 2 * ay) return dx < 0 ? Gesture::SWIPE_LEFT : Gesture::SWIPE_RIGHT;
  if (dur <= SWIPE_MAX_MS && ay >= SWIPE_MIN && ay > 2 * ax) return dy < 0 ? Gesture::SWIPE_UP : Gesture::SWIPE_DOWN;
  if (dur <= TAP_MAX_MS && ax <= TAP_DRIFT && ay <= TAP_DRIFT) return Gesture::TAP;
  return Gesture::NONE;   // a long press or a messy drag
}
}  // namespace

namespace touch {

bool begin() {
  pinMode(TOUCH_RST, OUTPUT);            // pulse reset, or the chip stays silent
  digitalWrite(TOUCH_RST, LOW);
  delay(10);
  digitalWrite(TOUCH_RST, HIGH);
  delay(50);
  ready = cst.begin(Wire, 0x5A, I2C_SDA, I2C_SCL);
  if (ready) cst.setMaxCoordinates(LCD_W, LCD_H);
  return ready;
}

void tick(uint32_t now) {
  if (!ready) return;
  int16_t px[1], py[1];
  const bool touched = cst.getPoint(px, py, 1) > 0;
  if (touched) {
    rotate(px[0], py[0]);
    if (!down) { down_ms = now; down_x = px[0]; down_y = py[0]; }
    cur_x = px[0];
    cur_y = py[0];
  } else if (down) {
    const Gesture g = classify(now - down_ms, cur_x - down_x, cur_y - down_y);
    if (g != Gesture::NONE) pending = g;
  }
  down = touched;
}

Gesture take() { const Gesture g = pending; pending = Gesture::NONE; return g; }
int16_t x() { return cur_x; }
int16_t y() { return cur_y; }
bool held() { return down; }
uint32_t heldMs() { return down ? millis() - down_ms : 0; }
bool stillSinceDown() { return abs(cur_x - down_x) < 30 && abs(cur_y - down_y) < 30; }

}  // namespace touch
