// imu.h: the QMI8658 motion sensor (accelerometer). Recognises three things
// a person does to Zoro: a pat on the head, picking him up, and shaking.
#pragma once
#include <stdint.h>

enum class Motion : uint8_t { NONE, PATTED, PICKED_UP, SHAKEN };

namespace imu {

bool begin();
void tick(uint32_t now);
Motion take();                      // newest event once, then NONE
void tilt(float& x, float& y);      // how far Zoro leans now vs. usual (in g)

}  // namespace imu
