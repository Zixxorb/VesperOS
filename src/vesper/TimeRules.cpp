// The clock's rules (TimeRules.h). Moved from src/companion_ui/ui_widgets.inc and ui_power.inc
// (2026-12-19), unchanged.

#include "TimeRules.h"

#include <math.h>
#include <stdio.h>
#include <time.h>

namespace vesper {

const char* const DST_NAMES[DST_RULES] = {"Off", "US", "EU"};

static int64_t daysFromCivil(int y, int m, int d) {  // days since 1970-01-01
  y -= m <= 2;
  int era = (y >= 0 ? y : y - 399) / 400;
  int yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (int64_t)era * 146097 + doe - 719468;
}
static int weekday(int y, int m, int d) { return (int)((daysFromCivil(y, m, d) + 4) % 7); }  // 0 = Sunday
static int nthSunday(int y, int m, int n) { return 1 + (7 - weekday(y, m, 1)) % 7 + 7 * (n - 1); }
static int lastSunday(int y, int m) {
  static const int mdays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int last = mdays[m - 1];
  return last - weekday(y, m, last);
}
static int64_t utcAt(int y, int m, int d, int h) { return daysFromCivil(y, m, d) * 86400 + h * 3600; }

bool dstActive(uint8_t rule, int std_offset_m, uint32_t utc) {
  if (rule == DST_OFF) return false;
  time_t lt = (time_t)(utc + std_offset_m * 60);  // (added unsigned, as localHour: a wrong clock may be at the end of 32 bits)
  struct tm tm;
  gmtime_r(&lt, &tm);
  int y = tm.tm_year + 1900;
  int64_t start, end;
  if (rule == DST_US) {  // 2nd Sunday of March 02:00 local -> 1st Sunday of November 02:00 local (DST)
    start = utcAt(y, 3, nthSunday(y, 3, 2), 2) - std_offset_m * 60;
    end = utcAt(y, 11, nthSunday(y, 11, 1), 2) - (std_offset_m + 60) * 60;
  } else {               // EU: last Sunday of March -> last Sunday of October, 01:00 UTC
    start = utcAt(y, 3, lastSunday(y, 3), 1);
    end = utcAt(y, 10, lastSunday(y, 10), 1);
  }
  return (int64_t)utc >= start && (int64_t)utc < end;
}

int32_t localOffsetSecs(int std_offset_m, uint8_t rule, uint32_t utc) {
  return std_offset_m * 60 + (dstActive(rule, std_offset_m, utc) ? 3600 : 0);
}

static const int16_t TZ_STEPS[] = {
  -720, -660, -600, -570, -540, -480, -420, -360, -300, -240, -210, -180, -120, -60, 0,
  60, 120, 180, 210, 240, 270, 300, 330, 345, 360, 390, 420, 480, 525, 540, 570, 600, 630,
  660, 720, 765, 780, 840};

int tzMins(float hours) { return (int)lroundf(hours * 60); }

int tzStep(int mins, int dir) {
  const int n = sizeof(TZ_STEPS) / sizeof(TZ_STEPS[0]);
  if (dir > 0) {
    for (int i = 0; i < n; i++) if (TZ_STEPS[i] > mins) return TZ_STEPS[i];
    return TZ_STEPS[0];
  }
  for (int i = n - 1; i >= 0; i--) if (TZ_STEPS[i] < mins) return TZ_STEPS[i];
  return TZ_STEPS[n - 1];
}

void tzText(char* out, size_t n, int mins, bool utc) {
  if (mins == 0) { snprintf(out, n, "UTC"); return; }
  int a = mins < 0 ? -mins : mins;
  if (a % 60) snprintf(out, n, "%s%c%d:%02d", utc ? "UTC" : "", mins < 0 ? '-' : '+', a / 60, a % 60);
  else snprintf(out, n, "%s%c%d", utc ? "UTC" : "", mins < 0 ? '-' : '+', a / 60);
}

int localHour(uint32_t utc, int32_t offset_secs) {
  time_t lt = (time_t)(utc + offset_secs);  // (as the night hours always worked it out)
  struct tm tm;
  gmtime_r(&lt, &tm);
  return tm.tm_hour;
}

bool inHours(int hour, int from, int until) {
  if (from == until) return false;
  return from < until ? (hour >= from && hour < until) : (hour >= from || hour < until);  // e.g. 22..7 wraps midnight
}

}  // namespace vesper
