// codecs.h: register setup for the two audio chips on the board.
//   ES8311 = speaker side (digital -> analog, drives the amplifier)
//   ES7210 = microphone side (two mics -> digital)
// Both get their clock (MCLK = 256 x 24 kHz = 6.144 MHz) from the ESP32's I2S port.
#pragma once
#include <stdint.h>

namespace codecs {

bool beginSpeaker(uint8_t volume);   // ES8311
bool beginMics();                    // ES7210, 36 dB gain
void setVolume(uint8_t volume);      // 0..100

}  // namespace codecs
