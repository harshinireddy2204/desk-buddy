#include "audio/audio.h"

#include <Arduino.h>
#include <ESP_I2S.h>
#include <esp_heap_caps.h>
#include <freertos/stream_buffer.h>

#include "audio/codecs.h"
#include "config.h"
#include "core/log.h"

namespace {

I2SClass i2s;
SemaphoreHandle_t tx_lock = nullptr;   // the sound, voice and radio tasks share the speaker
TaskHandle_t sound_task = nullptr;
volatile bool ready = false;

// Ring buffers in PSRAM: producer and consumer run in different tasks.
StreamBufferHandle_t voice_sb = nullptr, mic_sb = nullptr, mirror_sb = nullptr;
volatile bool voice_on = false, voice_ending = false, mic_on = false, mirror_on = false, music_on = false;
// A FreeRTOS stream buffer may only be emptied by its reader, so other tasks
// raise these flags and the reading task throws the old sound away.
volatile bool voice_flush = false, mirror_flush = false;
volatile float voice_level = 0;
volatile int32_t mic_peak = 0;

// Request for the sound task
volatile bool sound_busy = false;
volatile int8_t sfx_id = -1;                   // -1 = play the melody instead
const audio::Note* mel = nullptr;
volatile uint16_t mel_count = 0;
volatile bool mel_loop = false, mel_on = false, mel_stop = false;

StreamBufferHandle_t makeStream(size_t bytes) {
  auto* mem = (uint8_t*)heap_caps_malloc(bytes + 1, MALLOC_CAP_SPIRAM);
  auto* st = (StaticStreamBuffer_t*)heap_caps_malloc(sizeof(StaticStreamBuffer_t), MALLOC_CAP_SPIRAM);
  return (mem && st) ? xStreamBufferCreateStatic(bytes, 2, mem, st) : nullptr;
}

// Sends stereo frames to the speaker (and a mono copy to the mirror).
void speakerWrite(const int16_t* frames, size_t count) {
  xSemaphoreTake(tx_lock, portMAX_DELAY);
  i2s.write((const uint8_t*)frames, count * 4);
  xSemaphoreGive(tx_lock);
  if (!mirror_on) return;
  int16_t mono[256];
  for (size_t off = 0; off < count; off += 256) {
    const size_t n = min((size_t)256, count - off);
    for (size_t i = 0; i < n; i++) mono[i] = frames[2 * (off + i)];
    xStreamBufferSend(mirror_sb, mono, n * 2, 0);   // dropped if the PC is slow
  }
}

// --- Sound synthesis ----------------------------------------------------------
// Robot sounds are built from short "segments": a tone that glides from f0 to
// f1, optionally with vibrato. Research on robot sounds says: happy = high,
// rising chirps; surprised = steep rise; scared = high trembling; sad and
// sleepy = low, slow, falling; angry = low and buzzy; love = warm "aww".
struct Seg { uint16_t f0, f1, ms; uint8_t buzzy, vib_hz; uint16_t vib_depth; uint8_t vol; };

const Seg S_HAPPY[] = {{900,1400,80,0,0,0,80},{0,0,30,0,0,0,0},{1200,1800,90,0,0,0,85},{1600,2200,70,0,0,0,75}};
const Seg S_LOVE[]  = {{700,950,200,0,6,25,70},{950,760,380,0,6,30,70}};
const Seg S_SURPR[] = {{450,2100,140,0,0,0,85},{2100,2000,70,0,0,0,70}};
const Seg S_SCARE[] = {{1500,1700,380,0,18,140,70},{1600,1050,160,0,18,80,60}};
const Seg S_SLEEP[] = {{600,880,300,0,0,0,45},{880,340,750,0,3,15,40}};
const Seg S_ANGRY[] = {{230,190,220,1,0,0,55},{0,0,60,0,0,0,0},{210,160,260,1,0,0,55}};
const Seg S_DIZZY[] = {{820,820,900,0,4,320,60}};
const Seg S_LISTN[] = {{1300,1700,70,0,0,0,55}};
const Seg S_DONE[]  = {{1500,1100,70,0,0,0,45}};
const Seg S_SAD[]   = {{700,520,380,0,5,10,55},{560,380,520,0,5,10,45}};
const Seg S_CHIME[] = {{1047,1047,150,0,0,0,90},{1319,1319,300,0,0,0,80}};

struct SfxDef { const Seg* segs; uint8_t n; };
#define SFX(a) {a, sizeof(a) / sizeof(a[0])}
const SfxDef SFX_TABLE[] = {SFX(S_HAPPY), SFX(S_LOVE),  SFX(S_SURPR), SFX(S_SCARE),
                            SFX(S_SLEEP), SFX(S_ANGRY), SFX(S_DIZZY), SFX(S_LISTN),
                            SFX(S_DONE),  SFX(S_SAD),   SFX(S_CHIME)};

void playSegments(const Seg* segs, size_t n) {
  int16_t buf[256 * 2];
  float phase = 0;
  for (size_t s = 0; s < n; s++) {
    const Seg& g = segs[s];
    const uint32_t total = AUDIO_RATE * g.ms / 1000;
    for (uint32_t i = 0; i < total;) {
      size_t k = 0;
      for (; k < 256 && i < total; k++, i++) {
        float v = 0;
        if (g.f0) {
          float f = g.f0 + (g.f1 - g.f0) * (float)i / total;
          if (g.vib_hz) f += g.vib_depth * sinf(TWO_PI * g.vib_hz * i / AUDIO_RATE);
          phase = fmodf(phase + TWO_PI * f / AUDIO_RATE, TWO_PI);
          float w = sinf(phase);
          if (g.buzzy) w = tanhf(5 * w) * 0.6f + 0.25f * sinf(3 * phase);
          const float env = fminf(1, i / (AUDIO_RATE * 0.008f)) * fminf(1, (total - i) / (AUDIO_RATE * 0.015f));
          v = w * env * g.vol * 90;
        }
        buf[2 * k] = buf[2 * k + 1] = (int16_t)v;
      }
      speakerWrite(buf, k);
      if (voice_on) return;                    // the AI voice has the speaker: stop the effect
    }
  }
}

// "Music box" note: sine plus a little 2nd and 3rd harmonic, quick attack,
// gentle decay. Checks mel_stop often so stopping feels instant.
void playNote(uint16_t hz, uint16_t ms) {
  int16_t buf[256 * 2];
  const uint32_t total = AUDIO_RATE * ms / 1000;
  float phase = 0;
  const float step = TWO_PI * hz / AUDIO_RATE;
  for (uint32_t i = 0; i < total && !mel_stop;) {
    size_t k = 0;
    for (; k < 256 && i < total; k++, i++) {
      float v = 0;
      if (hz) {
        const float env = fminf(1, i / (AUDIO_RATE * 0.006f)) * fminf(1, (total - i) / (AUDIO_RATE * 0.02f)) *
                          (0.35f + 0.65f * expf(-3.0f * i / total));
        v = (sinf(phase) + 0.25f * sinf(2 * phase) + 0.1f * sinf(3 * phase)) * env * 7000;
        phase = fmodf(phase + step, TWO_PI);
      }
      buf[2 * k] = buf[2 * k + 1] = (int16_t)v;
    }
    speakerWrite(buf, k);
  }
}

// --- Tasks ----------------------------------------------------------------------

// Starts the hardware (done inside the task, on core 1, like Waveshare's
// demo), then plays whatever sound or melody is requested.
void soundTask(void* arg) {
  const uint8_t volume = (uint8_t)(uintptr_t)arg;
  i2s.setPins(I2S_BCK, I2S_WS, I2S_DOUT, I2S_DIN, I2S_MCK);
  if (!i2s.begin(I2S_MODE_STD, AUDIO_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH) ||
      !i2s.configureRX(AUDIO_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO) ||
      !codecs::beginSpeaker(volume)) {
    zlog("[audio] speaker start failed");
    vTaskDelete(nullptr);
  }
  codecs::beginMics();
  ready = true;
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (sfx_id >= 0) {
      playSegments(SFX_TABLE[sfx_id].segs, SFX_TABLE[sfx_id].n);
    } else {
      do {
        for (uint16_t i = 0; i < mel_count && !mel_stop; i++) playNote(mel[i].hz, mel[i].ms);
        if (mel_loop && !mel_stop) playNote(0, 600);
      } while (mel_loop && !mel_stop);
      mel_on = false;
    }
    sound_busy = false;
  }
}

// Plays the AI voice from voice_sb and measures its loudness for the mouth.
void voiceTask(void*) {
  while (!ready) vTaskDelay(pdMS_TO_TICKS(50));
  int16_t mono[256], st[512];
  for (;;) {
    if (voice_flush) {                             // interrupted: drop what was queued
      while (xStreamBufferReceive(voice_sb, mono, sizeof(mono), 0)) {}
      voice_flush = false;
    }
    const size_t n = xStreamBufferReceive(voice_sb, mono, sizeof(mono), pdMS_TO_TICKS(30)) / 2;
    if (n && !voice_on) continue;                  // stopped while this block was waiting
    if (!n) {
      if (voice_ending && xStreamBufferIsEmpty(voice_sb)) { voice_on = false; voice_ending = false; }
      voice_level = voice_level * 0.8f;
      continue;
    }
    int32_t peak = 0;
    for (size_t i = 0; i < n; i++) {
      st[2 * i] = st[2 * i + 1] = mono[i];
      peak = max(peak, (int32_t)abs(mono[i]));
    }
    voice_level = voice_level * 0.6f + fminf(1, peak / 14000.0f) * 0.4f;
    speakerWrite(st, n);
  }
}

// Reads the microphones all the time (for loudness); keeps the audio only
// while someone is listening (mic_on).
void micTask(void*) {
  while (!ready) vTaskDelay(pdMS_TO_TICKS(50));
  int16_t buf[256 * 2];
  for (;;) {
    const size_t bytes = i2s.readBytes((char*)buf, sizeof(buf));
    if (!bytes) { vTaskDelay(1); continue; }
    if (mic_on) xStreamBufferSend(mic_sb, buf, bytes, 0);
    int32_t peak = 0;
    for (size_t i = 0; i < bytes / 2; i++) peak = max(peak, (int32_t)abs(buf[i]));
    mic_peak = peak;
  }
}

}  // namespace

namespace audio {

bool begin(uint8_t volume) {
  tx_lock = xSemaphoreCreateMutex();
  voice_sb  = makeStream(AUDIO_RATE * 2 * 20);   // 20 s of AI voice
  mic_sb    = makeStream(AUDIO_RATE * 4 * 4);    // 4 s of stereo mic audio
  mirror_sb = makeStream(AUDIO_RATE * 2 * 2);    // 2 s for the PC speaker
  if (!voice_sb || !mic_sb || !mirror_sb) return false;
  xTaskCreatePinnedToCore(soundTask, "sound", 4096, (void*)(uintptr_t)volume, 1, &sound_task, 1);
  xTaskCreatePinnedToCore(voiceTask, "voice", 4096, nullptr, 2, nullptr, 1);
  xTaskCreatePinnedToCore(micTask, "mic", 4096, nullptr, 1, nullptr, 1);
  return true;
}

void setVolume(uint8_t v) { codecs::setVolume(min(v, (uint8_t)100)); }

void sfx(Sfx s) {
  if (!ready || sound_busy || voice_on || music_on) return;
  sound_busy = true;
  sfx_id = (int8_t)s;
  xTaskNotifyGive(sound_task);
}

void melody(const Note* notes, uint16_t count, bool loop) {
  if (!ready) return;
  stopMelody();
  for (int i = 0; i < 60 && sound_busy; i++) vTaskDelay(pdMS_TO_TICKS(10));   // let the old one end
  mel = notes; mel_count = count; mel_loop = loop; mel_stop = false;
  mel_on = true;
  sound_busy = true;
  sfx_id = -1;
  xTaskNotifyGive(sound_task);
}
void stopMelody()    { mel_stop = true; }
bool melodyPlaying() { return mel_on; }

void voiceBegin() {
  stopMelody();                                    // one sound at a time: the voice wins
  for (int i = 0; i < 20 && voice_flush; i++) vTaskDelay(pdMS_TO_TICKS(5));   // old answer gone
  voice_ending = false;
  voice_on = true;
}
size_t voicePush(const int16_t* s, size_t n, uint32_t wait_ms) {
  return voice_on ? xStreamBufferSend(voice_sb, s, n * 2, pdMS_TO_TICKS(wait_ms)) / 2 : 0;
}
void voiceEnd()    { voice_ending = true; }
void voiceStop() {
  if (voice_on && mirror_on) mirror_flush = true;  // the PC page drops its queued voice too
  voice_on = false;
  voice_ending = false;
  voice_flush = true;
}
bool voiceActive() { return voice_on; }
float voiceLevel() { return voice_level; }

void playStereo(const int16_t* frames, size_t count) { if (ready) speakerWrite(frames, count); }
void setMusicPlaying(bool on) { music_on = on; }
bool busy() { return sound_busy || voice_on || music_on; }

void micStart() { xStreamBufferReset(mic_sb); mic_on = true; }
void micStop()  { mic_on = false; }
size_t micAvailable() { return xStreamBufferBytesAvailable(mic_sb) / 4; }
size_t micRead(int16_t* frames, size_t max, uint32_t wait_ms) {
  return xStreamBufferReceive(mic_sb, frames, max * 4, pdMS_TO_TICKS(wait_ms)) / 4;
}
int32_t micPeak() { return mic_peak; }

void mirror(bool on) {
  if (on && !mirror_on) xStreamBufferReset(mirror_sb);
  mirror_on = on;
}
bool mirrorOn() { return mirror_on; }
bool mirrorTakeFlush() {
  if (!mirror_flush) return false;
  mirror_flush = false;
  int16_t junk[256];
  while (xStreamBufferReceive(mirror_sb, junk, sizeof(junk), 0)) {}
  return true;
}
size_t mirrorRead(int16_t* dst, size_t max, uint32_t wait_ms) {
  return xStreamBufferReceive(mirror_sb, dst, max * 2, pdMS_TO_TICKS(wait_ms)) / 2;
}

}  // namespace audio
