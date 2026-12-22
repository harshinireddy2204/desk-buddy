// tunes.h: the six public-domain songs on the Tunes screen, plus the two
// ring patterns used by the alarm and the timer.
#pragma once
#include "audio/audio.h"

struct Tune { const char* title; const char* id; const audio::Note* notes; uint16_t count; };

namespace tunes {
constexpr int COUNT = 6;
extern const Tune LIST[COUNT];      // id is the name the AI uses, e.g. "ode_to_joy"
extern const Tune RING_ALARM, RING_TIMER;
}  // namespace tunes
