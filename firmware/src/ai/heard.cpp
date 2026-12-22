#include "ai/heard.h"

namespace {

// Lower case, letters/digits only, single spaces, padded with a space at both
// ends: "Hey, Zero!" -> " hey zero ". Makes matching whole words easy.
String words(const String& text) {
  String out = " ";
  for (char c : text) {
    c = tolower((unsigned char)c);
    if (isalnum((unsigned char)c) || c == '\'') out += c;
    else if (!out.endsWith(" ")) out += ' ';
  }
  if (!out.endsWith(" ")) out += ' ';
  return out;
}

}  // namespace

namespace heard {

bool hasWakeWord(const String& text) {
  const String w = words(text);
  for (const char* name : {"zoro", "zorro", "zora", "zorah", "soro", "sorro", "zoru", "zolo"})
    if (w.indexOf(String(" ") + name + " ") >= 0) return true;
  // Real words only count right after a greeting: "hey zero", "hi sorrow".
  for (const char* greet : {"hey", "hi", "hello", "ok", "okay", "hej"})
    for (const char* name : {"zero", "sorrow"})
      if (w.indexOf(String(" ") + greet + " " + name + " ") >= 0) return true;
  return false;
}

bool isEcho(const String& text, const String& last_reply) {
  const String w = words(text), reply = words(last_reply);
  int total = 0, found = 0;
  for (int start = 1; start < (int)w.length();) {
    const int end = w.indexOf(' ', start);
    const String word = w.substring(start, end);
    start = end + 1;
    if (word.length() < 3) continue;
    total++;
    if (reply.indexOf(" " + word + " ") >= 0) found++;
  }
  return total >= 2 && found * 10 >= total * 6;     // 60 % of the words match
}

bool isNoise(const String& text) {
  int non_ascii = 0;
  for (char c : text) if ((uint8_t)c >= 0x80) non_ascii++;
  if (non_ascii * 3 > (int)text.length()) return true;
  const String w = words(text);
  if (w.length() < 4) return true;                  // nothing or one letter
  for (const char* p : {"thank you", "thanks", "thanks for watching", "bye", "you", "okay", "oh", "uh", "um",
                        "hmm", "so", "yeah", "the", "a"})
    if (w == String(" ") + p + " ") return true;
  return false;
}

String plainAscii(const char* in, size_t n) {
  String o;
  for (size_t i = 0; i < n;) {
    const uint8_t c = in[i];
    if (c < 0x80) { o += (c == '\n' || c == '\t') ? ' ' : (char)c; i++; continue; }
    const size_t len = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
    if (len == 1) { i++; continue; }                // stray byte
    if (i + len > n) break;                         // cut off at the end
    uint32_t cp = c & (0x7F >> len);
    for (size_t k = 1; k < len; k++) cp = (cp << 6) | (in[i + k] & 0x3F);
    i += len;
    switch (cp) {
      case 0x00B0: o += " degrees "; break;
      case 0x2018: case 0x2019: o += '\''; break;
      case 0x201C: case 0x201D: o += '"'; break;
      case 0x2013: case 0x2014: o += " - "; break;
      case 0x2026: o += "..."; break;
      case 0x00A0: o += ' '; break;
      case 0x00E9: o += 'e'; break;
    }
  }
  return o;
}

}  // namespace heard
