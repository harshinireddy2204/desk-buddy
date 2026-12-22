// heard.h: judging the text transcripts of what the microphones heard.
#pragma once
#include <Arduino.h>

namespace heard {

// "Hey Zoro" in any of the ways speech-to-text writes it (Zorro, Zora, Soro,
// "hey zero", "hi sorrow"...). Punctuation and extra spaces are ignored.
bool hasWakeWord(const String& text);

// Mostly the same words Zoro just said: his own voice coming back.
bool isEcho(const String& text, const String& last_reply);

// Empty, a typical speech-to-text "phantom" ("Thank you.", "Bye"), or mostly
// non-English letters from background talk.
bool isNoise(const String& text);

// The screen font is plain ASCII: turn curly quotes, degree signs, dashes and
// ellipses into ASCII, drop anything else.
String plainAscii(const char* s, size_t n);

}  // namespace heard
