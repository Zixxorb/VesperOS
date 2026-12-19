#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): sunrise and sunset from a
// location and the date (the usual sunrise equation, NOAA's simplified one: within a minute or two
// away from the poles), and the moon: where it is and how full (a low-precision lunar formula with
// its main terms, good to a fraction of a degree: moonrise and moonset within a few minutes). No
// network needed. The board shows them (the Sun and Info clock faces) for the node's location.

#include <stdint.h>

namespace vesper {

struct SunTimes {
  enum Kind : uint8_t { NONE, NORMAL, ALL_DAY, ALL_NIGHT } kind = NONE;  // NONE: no location
  uint32_t rise = 0, set = 0;  // UTC
};

// for the local date `local_day` (days since 1970 in local time) at lat/lon (degrees, east +);
// 0, 0: no location (NONE)
SunTimes sunTimesFor(long local_day, double lat, double lon);

// today's times, worked out once per day and location
class SunToday {
public:
  SunTimes get(long local_day, double lat, double lon);

private:
  long _day = -1;
  double _lat = 0, _lon = 0;
  SunTimes _st;
};

// the moon's height above the horizon (degrees) at a UTC time; elong (if given): its elongation
// from the sun (degrees, 0..360: 0 new, 180 full), for the phase
double moonAltDeg(double unix_s, double lat, double lon, double* elong);

struct MoonNow {
  bool known = false, up = false;  // up: above the horizon now
  float f = 0;                     // up: how far from its rise (0) to its set (1)
  float lit = 0;                   // how much of it is lit, 0 new .. 1 full
  bool waxing = true;              // growing (lit on the right, seen from the north)
};

// the moon now; where it rises and sets is worked out again every 10 minutes (or a new location).
// 0, 0: no location (not known)
class MoonTracker {
public:
  MoonNow at(uint32_t now, double lat, double lon);

private:
  MoonNow _cached;
  uint32_t _at = 0, _rise = 0, _set = 0;
  double _lat = 0, _lon = 0;
};

}  // namespace vesper
