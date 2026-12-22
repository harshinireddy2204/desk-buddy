#include "hal/power.h"

#include <Arduino.h>
#include <Wire.h>
#include <sys/time.h>

#define XPOWERS_CHIP_AXP2101
#include "SensorPCF85063.hpp"
#include "XPowersLib.h"
#include "config.h"

namespace {
XPowersPMU pmu;
SensorPCF85063 rtc;
bool pmu_ok = false, rtc_ok = false;
power::Status cached;
uint32_t next_read = 0;
}  // namespace

namespace power {

bool begin() {
  pmu_ok = pmu.begin(Wire, AXP2101_SLAVE_ADDRESS, I2C_SDA, I2C_SCL);
  if (pmu_ok) {
    pmu.enableBattDetection();
    pmu.enableBattVoltageMeasure();
    pmu.enableVbusVoltageMeasure();
  }
  rtc_ok = rtc.begin(Wire, I2C_SDA, I2C_SCL);
  return pmu_ok;
}

Status read() {
  if (pmu_ok && millis() >= next_read) {
    next_read = millis() + 1500;
    cached.valid = true;
    cached.percent = pmu.getBatteryPercent();
    cached.charging = pmu.isCharging();
    cached.usb = pmu.isVbusIn();
  }
  return cached;
}

void loadTimeFromRtc() {
  if (!rtc_ok) return;
  RTC_DateTime dt = rtc.getDateTime();
  if (dt.getYear() < 2025 || dt.getYear() > 2099) return;   // RTC never set
  struct tm t = {};
  t.tm_year = dt.getYear() - 1900;
  t.tm_mon  = dt.getMonth() - 1;
  t.tm_mday = dt.getDay();
  t.tm_hour = dt.getHour();
  t.tm_min  = dt.getMinute();
  t.tm_sec  = dt.getSecond();
  t.tm_isdst = -1;                       // RTC holds local time; let libc decide DST
  struct timeval tv = {mktime(&t), 0};
  settimeofday(&tv, nullptr);
}

void saveTimeToRtc() {
  if (!rtc_ok) return;
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  rtc.setDateTime(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
}

}  // namespace power
