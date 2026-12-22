#include "hal/imu.h"

#include <Arduino.h>
#include <Wire.h>

#include "SensorQMI8658.hpp"
#include "config.h"

// How it works: we read the acceleration 50 times a second. At rest its size
// is 1 g (gravity). "delta" is how far the size jumps away from a slow running
// average. Each burst of movement is then judged by how long it lasts:
//   short jolt that settles at once  -> PATTED
//   movement that keeps going        -> PICKED_UP
//   4 strong jolts within 1.2 s      -> SHAKEN
namespace {
SensorQMI8658 qmi;
bool ready = false;
Motion pending = Motion::NONE;

uint32_t next_sample = 0, cooldown_until = 0;
float avg = 1.0f;                       // running average of |acceleration|
float base_x = 0, base_y = 0, tilt_x = 0, tilt_y = 0;
bool  has_baseline = false;

uint32_t burst_start = 0, burst_last = 0;
float    burst_peak = 0;
uint8_t  shakes = 0;
uint32_t shake_window = 0, shake_last = 0;

void emit(Motion m, uint32_t now, uint32_t cooldown) {
  pending = m;
  cooldown_until = now + cooldown;
}
}  // namespace

namespace imu {

bool begin() {
  ready = qmi.begin(Wire, QMI8658_L_SLAVE_ADDRESS, I2C_SDA, I2C_SCL) ||
          qmi.begin(Wire, QMI8658_H_SLAVE_ADDRESS, I2C_SDA, I2C_SCL);
  if (!ready) return false;
  qmi.configAccelerometer(SensorQMI8658::ACC_RANGE_4G, SensorQMI8658::ACC_ODR_250Hz,
                          SensorQMI8658::LPF_MODE_0);
  qmi.enableAccelerometer();
  return true;
}

void tick(uint32_t now) {
  if (!ready || now < next_sample) return;
  next_sample = now + 20;
  float ax, ay, az;
  if (!qmi.getDataReady() || !qmi.getAccelerometer(ax, ay, az)) return;
  const float mag = sqrtf(ax * ax + ay * ay + az * az);
  if (!has_baseline) { avg = mag; base_x = ax; base_y = ay; has_baseline = true; return; }

  base_x += (ax - base_x) * 0.004f;     // "usual" posture, adapts over ~5 s
  base_y += (ay - base_y) * 0.004f;
  tilt_x = ax - base_x;
  tilt_y = ay - base_y;

  const float delta = fabsf(mag - avg);
  const bool free = now >= cooldown_until;

  // Pat or pick-up
  if (delta >= 0.10f) {
    if (!burst_start) { burst_start = now; burst_peak = 0; }
    burst_last = now;
    burst_peak = max(burst_peak, delta);
    if (now - burst_start >= 160 && burst_peak >= 0.20f && free) {
      emit(Motion::PICKED_UP, now, 1500);
      burst_start = 0;
    }
  } else if (burst_start && now - burst_last >= 80) {      // burst is over
    if (burst_last - burst_start < 160 && burst_peak >= 0.12f && free) emit(Motion::PATTED, now, 400);
    burst_start = 0;
  }

  // Shake
  if (delta >= 0.8f && now - shake_last > 120) {
    if (now - shake_window > 1200) { shake_window = now; shakes = 0; }
    shake_last = now;
    if (++shakes >= 4 && free) { emit(Motion::SHAKEN, now, 3000); shakes = 0; }
  }

  avg += 0.03f * (mag - avg);           // update after the check, so peaks stand out
}

Motion take() { const Motion m = pending; pending = Motion::NONE; return m; }
void tilt(float& x, float& y) { x = tilt_x; y = tilt_y; }

}  // namespace imu
