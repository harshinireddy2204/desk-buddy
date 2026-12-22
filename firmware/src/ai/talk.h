// talk.h: live voice conversation with the OpenAI Realtime API.
//
// How a conversation works (one path for everything):
//  1. The mic streams to OpenAI over a WebSocket: all the time when "Hey Zoro"
//     is on, or for 12 s after you hold Zoro's face / press BOOT.
//  2. OpenAI notices when someone starts and stops talking (server VAD) and
//     sends back a text transcript of what it heard.
//  3. Zoro decides whether that was meant for him: the wake word was said, you
//     held the face, or you are still chatting (6 s follow-up window).
//     Echoes of his own voice and noise ("Thank you.", foreign words) are dropped.
//  4. If yes, Zoro asks OpenAI to answer; the spoken answer streams back to
//     the speaker. The AI may call tools (timer, radio, web search...) first.
#pragma once
#include <Arduino.h>

namespace talk {

enum class State : uint8_t { IDLE, LISTENING, THINKING, SPEAKING, MESSAGE };

void begin(bool wake_word);
void setWakeWord(bool on);
bool wakeWord();

void listenNow();               // hold face / BOOT: answer what is said next
void say(const char* prompt);   // make Zoro speak (alarm greeting)
void stop();                    // cancel everything
void test();                    // step by step connection test

State state();
bool connecting();
bool hearing();                 // someone is talking (not yet known if to Zoro)
bool earsOpen();                // mic is streaming to OpenAI
bool messageIsError();          // MESSAGE state: error (orange) or info (white)
String caption();               // what Zoro says, or the message text

}  // namespace talk
