// prefs.h: Zoro's saved settings (kept in flash, survive restarts).
// Only the main loop may call the set...() functions (flash writes).
#pragma once
#include <Arduino.h>

namespace prefs {

void begin();

uint8_t  volume();              // 0..100
uint8_t  brightness();          // level 0..4
uint16_t eyeColor();            // RGB565
bool     wakeWord();            // "Hey Zoro" always listening
bool     faceClock();           // small clock on the face
bool     alarmOn();
uint8_t  alarmHour();           // 0..23
uint8_t  alarmMinute();

void setVolume(uint8_t v);
void setBrightness(uint8_t level);
void setEyeColor(uint16_t c);
void setWakeWord(bool on);
void setFaceClock(bool on);
void setAlarm(bool on, uint8_t hour, uint8_t minute);

}  // namespace prefs
