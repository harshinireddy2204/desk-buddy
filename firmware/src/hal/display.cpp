#include "hal/display.h"

#include "config.h"
#include "core/clock.h"
#include "core/prefs.h"

namespace {
Arduino_DataBus* bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);
Arduino_CO5300* panel = new Arduino_CO5300(bus, LCD_RESET, 0, LCD_W, LCD_H, 6, 0, 0, 0);

constexpr uint8_t LEVELS[5] = {30, 80, 140, 200, 255};
constexpr uint8_t NIGHT_MAX = 25;
bool night = false;
}  // namespace

Arduino_Canvas* gfx = new Arduino_Canvas(LCD_W, LCD_H, panel);

namespace display {

bool begin() {
  if (!gfx->begin()) return false;
  gfx->setRotation(LCD_ROTATION);
  night = clk::isNightTime();
  applyBrightness();
  return true;
}

void flush() { gfx->flush(); }
void off()   { panel->displayOff(); }

void applyBrightness() {
  uint8_t b = LEVELS[prefs::brightness() % 5];
  if (night && b > NIGHT_MAX) b = NIGHT_MAX;
  panel->setBrightness(b);
}

void setFullBrightness() { panel->setBrightness(255); }
bool isNight() { return night; }

void tickNight(uint32_t now, bool force) {
  static uint32_t next = 0;
  if (now < next && !force) return;
  next = now + 30000;
  const bool n = clk::isNightTime();
  if (n != night) { night = n; applyBrightness(); }
}

void text(const char* s, int16_t cx, int16_t cy, uint8_t size, uint16_t color) {
  gfx->setTextSize(size);
  gfx->setTextColor(color);
  gfx->setCursor(cx - (int16_t)strlen(s) * 3 * size, cy - 4 * size);
  gfx->print(s);
}

// Splits s into lines of at most 24 characters and draws the LAST max_lines
// of them, so a long answer scrolls up while Zoro speaks.
void caption(const String& s, int16_t y, uint16_t color, int max_lines) {
  constexpr int WIDTH = 24, MAX = 8;
  String lines[MAX];                // ring buffer of the newest lines
  int count = 0;
  String cur;
  auto push = [&](const String& l) { lines[count % MAX] = l; count++; };
  int start = 0;
  while (start < (int)s.length()) {
    int sp = s.indexOf(' ', start);
    if (sp < 0) sp = s.length();
    const String word = s.substring(start, sp);
    start = sp + 1;
    if (!word.length()) continue;
    if (cur.length() && cur.length() + 1 + word.length() > WIDTH) { push(cur); cur = ""; }
    cur += (cur.length() ? " " : "") + word;
  }
  if (cur.length()) push(cur);
  const int shown = min(count, min(max_lines, MAX));
  for (int i = 0; i < shown; i++)
    text(lines[(count - shown + i) % MAX].c_str(), LCD_W / 2, y + i * 24, 2, color);
}

void pill(int16_t cx, int16_t cy, int16_t w, int16_t h, const char* label, uint16_t bg, uint16_t fg) {
  gfx->fillRoundRect(cx - w / 2, cy - h / 2, w, h, h / 2, bg);
  text(label, cx, cy, 2, fg);
}

// Arc around the screen edge. Angles in degrees, 0 = 3 o'clock, clockwise.
void ring(int16_t r_out, int16_t r_in, float from, float to, uint16_t color) {
  const int16_t c = LCD_W / 2;
  const float len = to - from;
  from = fmodf(from, 360.0f);
  to = from + len;
  if (to <= 360.0f) {
    gfx->fillArc(c, c, r_out, r_in, from, to, color);
  } else {                                   // wraps past 360
    gfx->fillArc(c, c, r_out, r_in, from, 360.0f, color);
    gfx->fillArc(c, c, r_out, r_in, 0.0f, to - 360.0f, color);
  }
}

bool inCircle(int16_t x, int16_t y, int16_t cx, int16_t cy, int16_t r) {
  const int32_t dx = x - cx, dy = y - cy;
  return dx * dx + dy * dy <= (int32_t)r * r;
}

bool inBox(int16_t x, int16_t y, int16_t cx, int16_t cy, int16_t w, int16_t h) {
  return x >= cx - w / 2 && x <= cx + w / 2 && y >= cy - h / 2 && y <= cy + h / 2;
}

}  // namespace display
