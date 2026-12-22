// clock.h: small helpers for the local (Massachusetts) time.
#pragma once
#include <Arduino.h>
#include <time.h>

namespace clk {

bool valid();                 // false until the time is known (RTC or internet)
struct tm now();              // local time
void format12(int hour, int minute, char* out, size_t n);   // "7:05 PM"
bool isNightTime();           // NIGHT_FROM_HOUR .. NIGHT_TO_HOUR

}  // namespace clk
