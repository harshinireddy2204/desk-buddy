// eyes.h: Zoro's two eyes. Each emotion is a set of shape numbers (EyeShape);
// every frame the current shape moves a little toward the target shape, so
// changes look smooth. On top of that: blinking, looking around, trembling.
#pragma once
#include <stdint.h>

enum class Emotion : uint8_t { NEUTRAL, HAPPY, ANGRY, SURPRISED, SLEEPY, SCARED, LOVE };

namespace eyes {

void begin(uint16_t color);
void setColor(uint16_t color);          // eye colour (Settings screen)
uint16_t color();

void show(Emotion e, float speed = 0.12f);   // speed 0.05 slow morph .. 0.4 snap
Emotion current();

void look(float x, float y);            // -1..1, where the eyes look
void blink();
void shake(int16_t px, uint32_t ms);    // tremble, fading out

void update(uint32_t now);              // animate
void draw();                            // clears the screen and draws the eyes

}  // namespace eyes
