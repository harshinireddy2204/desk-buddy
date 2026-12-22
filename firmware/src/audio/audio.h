// audio.h: everything Zoro hears and says.
//
// One I2S port runs full duplex at 24 kHz (AUDIO_RATE), 16-bit stereo:
//   OUT  speaker:  emotion sounds, melodies, the AI voice, internet radio
//   IN   two mics: streamed to OpenAI while Zoro listens
// Three background tasks do the work so the screen never stutters:
//   sound task (sounds + melodies), voice task (AI voice), mic task.
// Every sample sent to the speaker is also copied to the "mirror" stream,
// which the PC speaker page plays in a browser.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace audio {

bool begin(uint8_t volume);
void setVolume(uint8_t v);              // 0..100

// Short robot sounds. Skipped while Zoro is already making a sound.
enum class Sfx : uint8_t { HAPPY, LOVE, SURPRISED, SCARED, SLEEPY, ANGRY, DIZZY, LISTEN, DONE, SAD, CHIME };
void sfx(Sfx s);

struct Note { uint16_t hz, ms; };       // hz 0 = rest
void melody(const Note* notes, uint16_t count, bool loop);
void stopMelody();
bool melodyPlaying();

// AI voice: mono samples straight from OpenAI, pushed by the talk task.
void   voiceBegin();
size_t voicePush(const int16_t* s, size_t n, uint32_t wait_ms);
void   voiceEnd();                      // no more data, play what is queued
void   voiceStop();                     // stop now
bool   voiceActive();
float  voiceLevel();                    // 0..1, drives the mouth animation

// Internet radio: decoded music as stereo frames (blocks while playing).
void playStereo(const int16_t* frames, size_t count);
void setMusicPlaying(bool on);

bool busy();                            // Zoro is making any sound right now

// Microphones: raw stereo frames (left = MIC1, right = MIC2).
void   micStart();
void   micStop();
size_t micAvailable();                  // frames waiting
size_t micRead(int16_t* frames, size_t max, uint32_t wait_ms);
int32_t micPeak();                      // loudness of the last block (always updated)

// Copy of the speaker sound (mono) for the PC speaker page.
void   mirror(bool on);
bool   mirrorOn();
size_t mirrorRead(int16_t* dst, size_t max, uint32_t wait_ms);
bool   mirrorTakeFlush();               // true once after Zoro was interrupted (reader task only)

}  // namespace audio
