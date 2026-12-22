#include "core/log.h"

#include <esp_heap_caps.h>
#include <stdarg.h>
#include <time.h>

namespace {
constexpr int LINES = 60;
constexpr int WIDTH = 160;
char (*ring)[WIDTH] = nullptr;   // allocated in PSRAM on first use
int head = 0, count = 0;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
}  // namespace

void zlog(const char* fmt, ...) {
  char line[WIDTH - 12];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(line, sizeof(line), fmt, ap);
  va_end(ap);
  Serial.println(line);

  if (!ring) ring = (char(*)[WIDTH])heap_caps_calloc(LINES, WIDTH, MALLOC_CAP_SPIRAM);
  if (!ring) return;
  char stamp[12];
  time_t t = time(nullptr);
  struct tm tm_v;
  localtime_r(&t, &tm_v);
  strftime(stamp, sizeof(stamp), "%H:%M:%S ", &tm_v);
  portENTER_CRITICAL(&mux);
  snprintf(ring[head], WIDTH, "%s%s", stamp, line);
  head = (head + 1) % LINES;
  if (count < LINES) count++;
  portEXIT_CRITICAL(&mux);
}

String zlogText() {
  String out;
  if (!ring) return out;
  char tmp[WIDTH];
  for (int i = 0; i < count; i++) {
    portENTER_CRITICAL(&mux);
    memcpy(tmp, ring[(head - count + i + LINES) % LINES], WIDTH);
    portEXIT_CRITICAL(&mux);
    out += tmp;
    out += '\n';
  }
  return out;
}
