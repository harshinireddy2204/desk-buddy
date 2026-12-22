// url.h: makes text safe to put in a web address ("Naatu Naatu" -> "Naatu%20Naatu").
#pragma once
#include <Arduino.h>

inline String urlEncode(const String& s) {
  String out;
  for (char c : s) {
    if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.') { out += c; continue; }
    char b[4];
    snprintf(b, sizeof(b), "%%%02X", (uint8_t)c);
    out += b;
  }
  return out;
}
