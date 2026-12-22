// power.h: battery and USB status (AXP2101 power chip) and the battery clock
// chip (PCF85063 RTC) that keeps time while Zoro is off.
#pragma once
#include <stdint.h>

namespace power {

struct Status {
  bool    valid = false;
  uint8_t percent = 0;
  bool    charging = false;
  bool    usb = false;          // USB cable plugged in
};

bool begin();
Status read();                  // cached, refreshed every 1.5 s

void loadTimeFromRtc();         // at boot: system clock <- RTC
void saveTimeToRtc();           // after an internet time sync

}  // namespace power
