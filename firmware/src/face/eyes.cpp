#include "face/eyes.h"

#include <Arduino.h>

#include "config.h"
#include "hal/display.h"

namespace {

// Everything that describes how the eyes look. No pupils: expressions come
// from the capsule shape, eyelids (openness), angled brows and position.
struct EyeShape {
  float rx = 45, ry = 65;          // half width / half height of each eye
  float spacing = 170;             // distance between the eye centres
  float y_off = 0;                 // up (-) / down (+)
  float top = 1, bottom = 1;       // eyelids: 1 = open, 0 = closed
  float brow = 0;                  // angry brow: 0 none .. 1 deep
  float look_x = 0, look_y = 0;
  bool heart = false;
  uint16_t color = 0x5DDF;
};

constexpr int16_t BASE_Y = -30;    // eyes sit a bit above the screen centre
constexpr uint32_t BLINK_MS = 220;

EyeShape cur, target;
Emotion emotion = Emotion::NEUTRAL;
uint16_t eye_color = 0x5DDF;
float speed = 0.12f;
uint32_t last_ms = 0, blink_start = 0, next_blink = 0;
bool blinking = false;
int16_t shake_px = 0;
uint32_t shake_start = 0, shake_ms = 0;

EyeShape presetFor(Emotion e) {
  EyeShape p;
  p.color = eye_color;
  switch (e) {
    case Emotion::NEUTRAL: break;
    case Emotion::HAPPY:     p.bottom = 0.40f; p.y_off = -8; break;               // ^_^
    case Emotion::ANGRY:     p.ry = 60; p.brow = 0.55f; p.color = RED; break;
    case Emotion::SURPRISED: p.rx = 55; p.ry = 72; p.spacing = 186; break;
    case Emotion::SLEEPY:    p.top = 0.28f; p.bottom = 0.82f; p.y_off = 8; break;
    case Emotion::SCARED:    p.rx = 62; p.ry = 88; p.spacing = 205; p.y_off = -8; break;
    case Emotion::LOVE:      p.spacing = 160; p.heart = true; break;
  }
  return p;
}

float mix(float a, float b, float t) { return a + (b - a) * t; }
float smooth(float t) { t = constrain(t, 0.0f, 1.0f); return t * t * (3 - 2 * t); }

void scheduleBlink(uint32_t now) { next_blink = now + 1500 + esp_random() % 2000; }

// Heart = two circles + a triangle.
void drawHeart(int16_t cx, int16_t cy) {
  constexpr uint16_t HEART = 0xF8B2;
  gfx->fillCircle(cx - 24, cy - 14, 27, HEART);
  gfx->fillCircle(cx + 24, cy - 14, 27, HEART);
  gfx->fillTriangle(cx - 50, cy - 4, cx + 50, cy - 4, cx, cy + 50, HEART);
}

void drawEye(int16_t cx, int16_t cy, const EyeShape& p, bool left) {
  if (p.heart) { drawHeart(cx, cy); return; }
  const int16_t rx = p.rx, ry = p.ry;
  gfx->fillRoundRect(cx - rx, cy - ry, 2 * rx, 2 * ry, min(rx, ry), p.color);   // capsule
  // Eyelids: black bars over the top and bottom of the capsule.
  const int16_t lid_x = cx - rx - 2, lid_w = 2 * rx + 4;
  const int16_t top_h = (1 - p.top) * 2 * ry, bot_h = (1 - p.bottom) * 2 * ry;
  if (top_h > 0) gfx->fillRect(lid_x, cy - ry, lid_w, top_h, BLACK);
  if (bot_h > 0) gfx->fillRect(lid_x, cy + ry - bot_h, lid_w, bot_h, BLACK);
  // Angry brow: a black triangle sloping down toward the nose.
  if (p.brow > 0.01f) {
    const int16_t top = cy - ry - 2, reach = p.brow * ry * 1.3f;
    const int16_t r = lid_x + lid_w;
    if (left) gfx->fillTriangle(lid_x, top, r, top, r, top + reach, BLACK);
    else      gfx->fillTriangle(lid_x, top, r, top, lid_x, top + reach, BLACK);
  }
}

}  // namespace

namespace eyes {

void begin(uint16_t c) {
  eye_color = c;
  cur = target = presetFor(Emotion::NEUTRAL);
  last_ms = millis();
  scheduleBlink(last_ms);
}

void setColor(uint16_t c) { eye_color = c; show(emotion, 0.4f); }
uint16_t color() { return eye_color; }

void show(Emotion e, float s) {
  const float lx = target.look_x, ly = target.look_y;
  emotion = e;
  target = presetFor(e);
  target.look_x = lx;                // keep looking where we looked
  target.look_y = ly;
  speed = s;
}

Emotion current() { return emotion; }

void look(float x, float y) {
  target.look_x = constrain(x, -1.0f, 1.0f);
  target.look_y = constrain(y, -1.0f, 1.0f);
  speed = 0.25f;                     // eye movements are quick
}

void blink() { blinking = true; blink_start = millis(); }

void shake(int16_t px, uint32_t ms) { shake_px = px; shake_start = millis(); shake_ms = ms; }

void update(uint32_t now) {
  if (!blinking && now >= next_blink) blink();
  // Frame-rate independent smoothing (tuned for 60 fps steps).
  const float a = constrain(speed * (now - last_ms) / 16.67f, 0.0f, 1.0f);
  last_ms = now;
  cur.rx      = mix(cur.rx, target.rx, a);
  cur.ry      = mix(cur.ry, target.ry, a);
  cur.spacing = mix(cur.spacing, target.spacing, a);
  cur.y_off   = mix(cur.y_off, target.y_off, a);
  cur.brow    = mix(cur.brow, target.brow, a);
  cur.look_x  = mix(cur.look_x, target.look_x, a);
  cur.look_y  = mix(cur.look_y, target.look_y, a);
  cur.heart   = target.heart;
  cur.color   = target.color;
  if (!blinking) {
    cur.top    = mix(cur.top, target.top, a);
    cur.bottom = mix(cur.bottom, target.bottom, a);
    return;
  }
  // Blink: lids close to a thin line (openness 0.52 each) and open again.
  const float t = (float)(now - blink_start) / BLINK_MS;
  if (t >= 1) { blinking = false; scheduleBlink(now); return; }
  const float closed = t < 0.5f ? smooth(t * 2) : smooth((1 - t) * 2);
  cur.top    = mix(target.top, min(target.top, 0.52f), closed);
  cur.bottom = mix(target.bottom, min(target.bottom, 0.52f), closed);
}

void draw() {
  gfx->fillScreen(BLACK);
  int16_t dx = 0, dy = 0;
  const uint32_t t = millis() - shake_start;
  if (shake_px && t < shake_ms) {
    const int16_t amp = shake_px * (1.0f - (float)t / shake_ms);
    if (amp > 0) {
      dx = (int16_t)(esp_random() % (2 * amp + 1)) - amp;
      dy = (int16_t)(esp_random() % (2 * amp + 1)) - amp;
    }
  }
  const int16_t cx = LCD_W / 2 + dx + cur.look_x * 32;
  const int16_t cy = LCD_H / 2 + BASE_Y + cur.y_off + dy + cur.look_y * 20;
  const int16_t half = cur.spacing / 2;
  drawEye(cx - half, cy, cur, true);
  drawEye(cx + half, cy, cur, false);
}

}  // namespace eyes
