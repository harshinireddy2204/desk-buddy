#include "core/prefs.h"

#include <Preferences.h>

// Two flash namespaces are kept from older versions so nothing is lost on
// update: "zoro" (volume, colour, brightness) and "zoro_app" (alarm, toggles).
namespace {
Preferences ui, app;
struct {
  uint8_t vol, bri, al_h, al_m;
  uint16_t color;
  bool wake, face_clk, al_on;
} v;
}  // namespace

namespace prefs {

void begin() {
  ui.begin("zoro", false);
  app.begin("zoro_app", false);
  v.vol      = ui.getUChar("vol", 35);
  v.bri      = ui.getUChar("bri", 3);
  v.color    = ui.getUShort("color", 0x5DDF);
  v.wake     = app.getBool("wake", true);
  v.face_clk = app.getBool("face_clk", true);
  v.al_on    = app.getBool("al_on", false);
  v.al_h     = app.getUChar("al_h", 7);
  v.al_m     = app.getUChar("al_m", 0);
}

uint8_t  volume()      { return v.vol; }
uint8_t  brightness()  { return v.bri; }
uint16_t eyeColor()    { return v.color; }
bool     wakeWord()    { return v.wake; }
bool     faceClock()   { return v.face_clk; }
bool     alarmOn()     { return v.al_on; }
uint8_t  alarmHour()   { return v.al_h; }
uint8_t  alarmMinute() { return v.al_m; }

void setVolume(uint8_t x)     { if (x != v.vol)   { v.vol = x;   ui.putUChar("vol", x); } }
void setBrightness(uint8_t x) { if (x != v.bri)   { v.bri = x;   ui.putUChar("bri", x); } }
void setEyeColor(uint16_t x)  { if (x != v.color) { v.color = x; ui.putUShort("color", x); } }
void setWakeWord(bool x)      { v.wake = x;     app.putBool("wake", x); }
void setFaceClock(bool x)     { v.face_clk = x; app.putBool("face_clk", x); }

void setAlarm(bool on, uint8_t h, uint8_t m) {
  v.al_on = on; v.al_h = h; v.al_m = m;
  app.putBool("al_on", on);
  app.putUChar("al_h", h);
  app.putUChar("al_m", m);
}

}  // namespace prefs
