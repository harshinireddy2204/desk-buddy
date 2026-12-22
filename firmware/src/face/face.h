// face.h: Zoro's personality on the home screen. Decides which emotion to
// show and where the eyes look, reacts to touch, motion, USB and the
// conversation, and draws the extras over the eyes (clock, captions, toasts).
#pragma once
#include <stdint.h>

#include "face/eyes.h"
#include "hal/imu.h"

namespace face {

void begin(bool woke_by_touch);

// Show an emotion for ms milliseconds (with its sound unless sound = false).
void feel(Emotion e, uint32_t ms, float speed = 0.12f, bool sound = true);
void toast(const char* text, uint32_t ms);   // short line of text on the face

void playTune(int index);      // a song from the Tunes list, eyes dance
void startMusic();             // start the song or station the AI found, eyes dance
void stopMusic();
bool musicPlaying();

void onMotion(Motion m);
void activity();               // someone interacted (keeps Zoro awake)
uint32_t idleMs();

void update(uint32_t now);     // every frame

}  // namespace face
