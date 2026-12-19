#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): the clock's rules.
// Daylight saving (the companion protocol has no time zone, so it can't come from the phone;
// with a rule set, NodePrefs' tz_offset is the standard-time offset), time zone offsets, and
// hours of the day (the night hours). Plain functions of their inputs: no board, clock or screen,
// so every board uses them (one without a screen too) and tests/host checks them on a PC.

#include <stddef.h>
#include <stdint.h>

namespace vesper {

enum DstRule : uint8_t { DST_OFF, DST_US, DST_EU, DST_RULES };
extern const char* const DST_NAMES[DST_RULES];  // "Off", "US", "EU"

// Daylight saving in effect at utc (rule: DstRule; the standard offset in minutes)
bool dstActive(uint8_t rule, int std_offset_m, uint32_t utc);
// Local time minus UTC at utc, in seconds: the standard offset (minutes) plus an hour in summer
int32_t localOffsetSecs(int std_offset_m, uint8_t rule, uint32_t utc);

// Time zone offsets, in minutes. NodePrefs tz_offset is hours, a float since MeshCore 1.19 (a
// whole number before): half-hour and 45-minute zones.
int tzMins(float hours);
// The next offset up (dir > 0) or down that places use (every whole hour, and the :30 / :45 ones:
// Newfoundland, India, Nepal, Adelaide, Chatham...), wrapping round (+14 <-> -12)
int tzStep(int mins, int dir);
// "UTC", "UTC+10", "UTC-3:30"; utc false: without "UTC" ("+5:30": where the full one won't fit)
void tzText(char* out, size_t n, int mins, bool utc = true);

// The local hour (0-23) at utc
int localHour(uint32_t utc, int32_t offset_secs);
// hour in from..until (until not included), wrapping midnight (22..7); from == until: never
bool inHours(int hour, int from, int until);

}  // namespace vesper
