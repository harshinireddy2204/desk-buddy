#include "audio/codecs.h"

#include <Arduino.h>
#include <Wire.h>

#include "config.h"
#include "core/log.h"
extern "C" {
#include "es8311.h"
}

namespace {
es8311_handle_t es8311 = nullptr;

void write8(uint8_t addr, uint8_t reg, uint8_t val, bool* ok = nullptr) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(val);
  const bool good = Wire.endTransmission() == 0;
  if (ok) *ok &= good;
}

uint8_t read8(uint8_t addr, uint8_t reg) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom((int)addr, 1) != 1) return 0;
  return Wire.read();
}
}  // namespace

namespace codecs {

bool beginSpeaker(uint8_t volume) {
  es8311 = es8311_create(0, ES8311_ADDRRES_0);
  if (!es8311) return false;
  const es8311_clock_config_t clk = {
      .mclk_inverted = false,
      .sclk_inverted = false,
      .mclk_from_mclk_pin = true,
      .mclk_frequency = AUDIO_RATE * 256,
      .sample_frequency = AUDIO_RATE,
  };
  if (es8311_init(es8311, &clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) != ESP_OK) return false;
  es8311_sample_frequency_config(es8311, clk.mclk_frequency, clk.sample_frequency);
  es8311_voice_volume_set(es8311, volume, nullptr);
  // The ES8311 also has a mic input we don't use. Switch it off and release
  // the shared data line, so the ES7210 can send the microphone audio.
  write8(0x18, 0x14, 0x00);   // no mic input selected
  write8(0x18, 0x0E, 0xFF);   // power down its ADC
  write8(0x18, 0x0A, 0x4C);   // mute its serial output
  return true;
}

void setVolume(uint8_t v) {
  if (es8311) es8311_voice_volume_set(es8311, v, nullptr);
}

// Full ES7210 start-up sequence (same as Espressif's esp_codec_dev and
// ESPHome). Every register matters: without 0x04/0x05 (the LRCK divider) the
// chip delivered only 1 in 8 samples and speech was unintelligible.
bool beginMics() {
  constexpr uint8_t A = 0x40;
  bool ok = true;
  auto wr = [&](uint8_t reg, uint8_t val) { write8(A, reg, val, &ok); };
  auto upd = [&](uint8_t reg, uint8_t mask, uint8_t val) { wr(reg, (read8(A, reg) & ~mask) | (val & mask)); };

  wr(0x00, 0xFF); wr(0x00, 0x32); wr(0x01, 0x3F);                  // reset, clocks
  wr(0x09, 0x30); wr(0x0A, 0x30);                                  // timing
  wr(0x23, 0x2A); wr(0x22, 0x0A); wr(0x20, 0x0A); wr(0x21, 0x2A);  // high-pass filters
  upd(0x08, 0x01, 0x00);                                           // I2S slave
  wr(0x40, 0xC3); wr(0x41, 0x70); wr(0x42, 0x70);                  // analog power, mic bias
  wr(0x11, 0x60); wr(0x12, 0x00);                                  // 16-bit I2S, MIC1+MIC2
  // Clock: MCLK = 256 x sample rate. Espressif's table uses the same values for
  // every rate with that ratio (16 kHz @ 4.096 MHz, 24 kHz @ 6.144 MHz, 48 kHz @ 12.288 MHz).
  wr(0x02, 0xC1); wr(0x07, 0x20); wr(0x04, 0x01); wr(0x05, 0x00);

  constexpr uint8_t GAIN = 13;                                     // 36 dB: the mics are quiet
  for (uint8_t i = 0; i < 4; i++) upd(0x43 + i, 0x10, 0x00);
  wr(0x4B, 0xFF); wr(0x4C, 0xFF);
  for (uint8_t i = 0; i < 4; i++) {
    upd(0x01, i < 2 ? 0x0B : 0x15, 0x00);
    wr(i < 2 ? 0x4B : 0x4C, 0x00);
    upd(0x43 + i, 0x10, 0x10);
    upd(0x43 + i, 0x0F, GAIN);
  }
  wr(0x47, 0x08); wr(0x48, 0x08); wr(0x49, 0x08); wr(0x4A, 0x08);  // power on
  wr(0x06, 0x04);
  wr(0x4B, 0x0F); wr(0x4C, 0x0F);
  wr(0x00, 0x71); wr(0x00, 0x41);                                  // start
  if (!ok) zlog("[audio] ES7210 mic chip did not answer");
  return ok;
}

}  // namespace codecs
