// voice_dsp.h: cleans up the microphone sound before it goes to OpenAI.
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>

// Turns raw stereo mic frames into clean mono speech:
//  1. removes the DC offset (a constant bias) from each mic,
//  2. mixes both mics, or uses only the stronger one if the other is much weaker,
//  3. automatic gain: makes speech loud but never amplifies quiet room noise
//     so much that it sounds like speech to OpenAI.
class MicCleaner {
 public:
  void reset() { *this = MicCleaner(); }

  // Processes n frames in place: stereo in, n mono samples out (front of buf).
  void process(int16_t* buf, size_t n) {
    float el = 0, er = 0;
    for (size_t i = 0; i < n; i++) {
      const float l = dcl_.run(buf[2 * i]), r = dcr_.run(buf[2 * i + 1]);
      buf[2 * i] = clip(l);
      buf[2 * i + 1] = clip(r);
      el += l * l;
      er += r * r;
    }
    energy_l_ = energy_l_ * 0.9f + el * 0.1f;
    energy_r_ = energy_r_ * 0.9f + er * 0.1f;
    const float ratio = (energy_l_ + 1) / (energy_r_ + 1);
    float peak = 1, sum2 = 0;
    for (size_t i = 0; i < n; i++) {
      const float l = buf[2 * i], r = buf[2 * i + 1];
      const float m = ratio > 4 ? l : ratio < 0.25f ? r : 0.5f * (l + r);
      buf[i] = clip(m);                       // safe: i <= 2i, already read
      peak = fmaxf(peak, fabsf(m));
      sum2 += m * m;
    }
    // Gain: aim for strong speech (peak 14000), at most x20, and keep the
    // room noise level under ~250 after amplification.
    const float rms = sqrtf(sum2 / n);
    noise_ = rms < noise_ ? noise_ * 0.7f + rms * 0.3f : noise_ * 0.995f + rms * 0.005f;
    float target = fminf(14000.0f / peak, 20.0f);
    target = fminf(target, fmaxf(250.0f / fmaxf(noise_, 10.0f), 1.0f));
    target = fmaxf(target, 0.5f);
    gain_ = target < gain_ ? target : gain_ * 0.7f + target * 0.3f;   // drop fast, rise slowly
    for (size_t i = 0; i < n; i++) buf[i] = clip(buf[i] * gain_);
  }

 private:
  struct DcBlock {
    float x1 = 0, y1 = 0;
    float run(float x) { y1 = x - x1 + 0.995f * y1; x1 = x; return y1; }
  };
  static int16_t clip(float v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : (int16_t)v; }
  DcBlock dcl_, dcr_;
  float energy_l_ = 0, energy_r_ = 0, noise_ = 200, gain_ = 8;
};
