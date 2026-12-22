// touch.h: the CST9217 touch controller. Turns raw finger positions into
// simple gestures: a tap, or a swipe in one of four directions.
// A long press is not an event: read held() / heldMs() for that.
#pragma once
#include <stdint.h>

enum class Gesture : uint8_t { NONE, TAP, SWIPE_LEFT, SWIPE_RIGHT, SWIPE_UP, SWIPE_DOWN };

namespace touch {

bool begin();
void tick(uint32_t now);

Gesture take();          // returns the newest gesture once, then NONE
int16_t x();             // finger position (or where the last tap was)
int16_t y();
bool held();             // finger is on the screen right now
uint32_t heldMs();       // how long the finger has been down
bool stillSinceDown();   // finger has not moved more than ~30 px

inline bool isSwipeSide(Gesture g) { return g == Gesture::SWIPE_LEFT || g == Gesture::SWIPE_RIGHT; }

}  // namespace touch
