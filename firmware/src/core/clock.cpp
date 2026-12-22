#include "core/clock.h"

#include "config.h"

namespace clk {

struct tm now() {
  time_t t = time(nullptr);
  struct tm tm_v;
  localtime_r(&t, &tm_v);
  return tm_v;
}

bool valid() { return now().tm_year + 1900 >= 2025; }

void format12(int h, int m, char* out, size_t n) {
  snprintf(out, n, "%d:%02d %s", (h % 12) ? h % 12 : 12, m, h < 12 ? "AM" : "PM");
}

bool isNightTime() {
  if (!valid()) return false;
  const int h = now().tm_hour;
  return h >= NIGHT_FROM_HOUR || h < NIGHT_TO_HOUR;
}

}  // namespace clk
