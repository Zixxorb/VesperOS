// src/vesper/SunMoon: sunrise and sunset, the moon. Public places and dates only.
#include "check.h"
#include "SunMoon.h"

using namespace vesper;

static const double GC_LAT = 36.0544, GC_LON = -112.1401;  // Grand Canyon Village
static const long JUN21_2026 = 20625, DEC21_2026 = 20808;  // days since 1970

static int minutes(uint32_t s) { return (int)(s / 60); }

TEST(sun_times) {
  CHECK_EQ(sunTimesFor(JUN21_2026, 0, 0).kind, SunTimes::NONE);
  SunTimes jun = sunTimesFor(JUN21_2026, GC_LAT, GC_LON);
  CHECK_EQ(jun.kind, SunTimes::NORMAL);
  CHECK(jun.rise < jun.set);
  // the longest day there: about 14 h 37 min; the shortest: about 9 h 42 min
  int jun_len = minutes(jun.set - jun.rise);
  CHECK(jun_len > 14 * 60 + 32 && jun_len < 14 * 60 + 42);
  SunTimes dec = sunTimesFor(DEC21_2026, GC_LAT, GC_LON);
  int dec_len = minutes(dec.set - dec.rise);
  CHECK(dec_len > 9 * 60 + 37 && dec_len < 9 * 60 + 47);
  // noon there: about 19:29 UTC (112.14 degrees west), give or take the equation of time
  long noon = ((long)(jun.rise + jun.set) / 2) % 86400;
  CHECK(noon > 19 * 3600 + 15 * 60 && noon < 19 * 3600 + 45 * 60);
  // the right day: sunrise on June 21 (local), not a day off
  CHECK_EQ((long)((jun.rise - 7 * 3600) / 86400), JUN21_2026);
  // the far north: no sunset in June, no sunrise in December; the far south the other way round
  CHECK_EQ(sunTimesFor(JUN21_2026, 80, 15).kind, SunTimes::ALL_DAY);
  CHECK_EQ(sunTimesFor(DEC21_2026, 80, 15).kind, SunTimes::ALL_NIGHT);
  CHECK_EQ(sunTimesFor(JUN21_2026, -80, 15).kind, SunTimes::ALL_NIGHT);
  // today's: the same, and new with a new day or place
  SunToday t;
  SunTimes a = t.get(JUN21_2026, GC_LAT, GC_LON);
  CHECK_EQ(a.rise, jun.rise);
  CHECK_EQ(t.get(DEC21_2026, GC_LAT, GC_LON).rise, dec.rise);
  CHECK(t.get(DEC21_2026, GC_LAT, GC_LON + 1).rise != dec.rise);
  CHECK(t.get(DEC21_2026, GC_LAT + 1, GC_LON + 1).rise != t.get(DEC21_2026, GC_LAT, GC_LON + 1).rise);
  CHECK_EQ(t.get(DEC21_2026, 0, 0).kind, SunTimes::NONE);
}

TEST(moon_phase) {
  // January 2024: new moon the 11th 11:57 UTC, first quarter the 18th 03:53, full the 25th 17:54,
  // last quarter February 2nd 23:18
  double el;
  moonAltDeg(1704974220.0, GC_LAT, GC_LON, &el);
  CHECK(el < 0.5 || el > 359.5);  // (the formula: within 0.15 degrees of these)
  moonAltDeg(1705549980.0, GC_LAT, GC_LON, &el);
  CHECK(el > 89.5 && el < 90.5);
  moonAltDeg(1706205240.0, GC_LAT, GC_LON, &el);
  CHECK(el > 179.5 && el < 180.5);
  moonAltDeg(1706915880.0, GC_LAT, GC_LON, &el);
  CHECK(el > 269.5 && el < 270.5);
  MoonTracker m;
  MoonNow full = m.at(1706205240u, GC_LAT, GC_LON);
  CHECK(full.known);
  CHECK(full.lit > 0.99f);
  MoonTracker m2;
  MoonNow fq = m2.at(1705549980u, GC_LAT, GC_LON);
  CHECK(fq.lit > 0.45f && fq.lit < 0.55f);
  CHECK(fq.waxing);
  MoonTracker m3;
  MoonNow lq = m3.at(1706915880u, GC_LAT, GC_LON);
  CHECK(lq.lit > 0.45f && lq.lit < 0.55f);
  CHECK(!lq.waxing);
  MoonTracker m4;
  CHECK(m4.at(1704974220u, GC_LAT, GC_LON).lit < 0.01f);
  CHECK(!MoonTracker().at(1706205240u, 0, 0).known);
}

TEST(moon_rise_to_set) {
  // a day at the Grand Canyon, every 5 minutes: when it's up, f goes from 0 at its rise to 1 at
  // its set, only forwards; when it's down, f is 0 (up or not: worked out every 10 minutes)
  MoonTracker m;
  uint32_t t0 = 1706205240u;
  float last = -1;
  bool was_up = false;
  int ups = 0, downs = 0, rises = 0;
  for (uint32_t t = t0; t < t0 + 2 * 86400; t += 300) {
    MoonNow n = m.at(t, GC_LAT, GC_LON);
    CHECK(n.known);
    if (n.up) {
      ups++;
      CHECK(n.f >= 0 && n.f <= 1);
      if (was_up) CHECK(n.f >= last);
      else { rises++; CHECK(t == t0 || n.f < 0.05f); }
      last = n.f;
    } else {
      downs++;
      CHECK(n.f == 0);
    }
    was_up = n.up;
  }
  CHECK(ups > 100 && downs > 100);
  CHECK(rises >= 2);
  // far north in summer: a moon that's up all day sits at the top of the arc
  MoonTracker north;
  int tops = 0;
  for (uint32_t t = t0; t < t0 + 30 * 86400; t += 3 * 3600) {
    MoonNow n = north.at(t, 85, 15);
    if (n.up && n.f == 0.5f) tops++;
  }
  CHECK(tops > 0);
}
