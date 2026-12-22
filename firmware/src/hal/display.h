// display.h: the round 466x466 AMOLED screen plus small drawing helpers.
// Everything is drawn into an off-screen canvas (in PSRAM) and pushed to the
// screen once per frame with display::flush(), so nothing flickers.
#pragma once
#include <Arduino_GFX_Library.h>

// Colours (RGB565)
constexpr uint16_t BLACK  = 0x0000;
constexpr uint16_t WHITE  = 0xFFFF;
constexpr uint16_t GREY   = 0x8410;
constexpr uint16_t LIGHT  = 0xC618;
constexpr uint16_t DARK   = 0x4208;
constexpr uint16_t PANEL  = 0x18E3;   // dark tile background
constexpr uint16_t BUTTON = 0x2945;
constexpr uint16_t RED    = 0xF800;
constexpr uint16_t ORANGE = 0xFD20;
constexpr uint16_t YELLOW = 0xFFE0;
constexpr uint16_t GREEN  = 0x07E0;
constexpr uint16_t CYAN   = 0x07FF;
constexpr uint16_t PURPLE = 0x841F;
constexpr uint16_t PINK   = 0xF81F;

extern Arduino_Canvas* gfx;   // draw here

namespace display {

bool begin();
void flush();
void off();                    // before deep sleep

// Brightness: user level 0..4, automatically dimmed at night.
void applyBrightness();
void setFullBrightness();      // alarm ringing
bool isNight();
void tickNight(uint32_t now, bool force = false);   // re-checks the clock every 30 s

// Text with the built-in 6x8 font, centred on (cx, cy). size = scale.
void text(const char* s, int16_t cx, int16_t cy, uint8_t size, uint16_t color);
// Word-wrapped caption, up to max_lines lines of 24 characters (newest kept).
void caption(const String& s, int16_t y, uint16_t color, int max_lines = 3);
void pill(int16_t cx, int16_t cy, int16_t w, int16_t h, const char* label, uint16_t bg, uint16_t fg);
void ring(int16_t r_out, int16_t r_in, float from_deg, float to_deg, uint16_t color);

bool inCircle(int16_t x, int16_t y, int16_t cx, int16_t cy, int16_t r);
bool inBox(int16_t x, int16_t y, int16_t cx, int16_t cy, int16_t w, int16_t h);

}  // namespace display
