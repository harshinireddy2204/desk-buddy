// log.h: zlog() prints to the USB serial port AND keeps the last lines in
// memory, so they can be read at http://<zoro>/log without a cable.
#pragma once
#include <Arduino.h>

void zlog(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
String zlogText();
