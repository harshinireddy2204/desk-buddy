// timers.h: the countdown timer and the daily alarm, and the "ringing" state
// when one of them goes off (looping melody, bright screen; any tap stops it).
#pragma once
#include <stdint.h>

namespace timers {

void start(uint32_t seconds);
void pause();
void resume();
void cancel();
void add(uint32_t seconds);
uint32_t remaining();          // seconds left (also when paused)
bool running();

void setAlarm(bool on, uint8_t hour, uint8_t minute);
int32_t secondsUntilAlarm();   // -1 when off

bool ringing();
void stopRinging();

void tick(uint32_t now);       // main loop

}  // namespace timers
