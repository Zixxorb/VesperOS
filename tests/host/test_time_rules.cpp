// src/vesper/TimeRules: daylight saving, time zones, the night hours.
// (The switch times: worked out in Python's datetime, not by this code.)
#include "check.h"
#include "TimeRules.h"

using namespace vesper;

TEST(time_rules_dst_us) {
  // 2026: from 2nd Sunday of March (8th) 02:00 local to 1st Sunday of November (1st) 02:00 local
  const int est = -300;  // US Eastern, minutes
  CHECK(!dstActive(DST_US, est, 1772953200u - 1));  // 2026-03-08 06:59:59Z (01:59:59 EST)
  CHECK(dstActive(DST_US, est, 1772953200u));       // 07:00Z: 02:00 EST -> 03:00 EDT
  CHECK(dstActive(DST_US, est, 1793512800u - 1));   // 2026-11-01 05:59:59Z (01:59:59 EDT)
  CHECK(!dstActive(DST_US, est, 1793512800u));      // 06:00Z: back to EST
  CHECK(!dstActive(DST_US, est, 1805007600u - 1));  // 2027: the 14th of March
  CHECK(dstActive(DST_US, est, 1805007600u));
  CHECK(!dstActive(DST_OFF, est, 1782907200u));     // no rule: never
}

TEST(time_rules_dst_eu) {
  // 2026: last Sunday of March (29th) to last Sunday of October (25th), 01:00 UTC, every zone
  static const int zones[] = {0, 60, 120};
  for (int zone : zones) {
    CHECK(!dstActive(DST_EU, zone, 1774746000u - 1));
    CHECK(dstActive(DST_EU, zone, 1774746000u));
    CHECK(dstActive(DST_EU, zone, 1792890000u - 1));
    CHECK(!dstActive(DST_EU, zone, 1792890000u));
  }
}

TEST(time_rules_offsets) {
  CHECK_EQ(localOffsetSecs(-300, DST_US, 1782907200u), -4 * 3600);  // July: EDT
  CHECK_EQ(localOffsetSecs(-300, DST_US, 1797658200u), -5 * 3600);  // December: EST
  CHECK_EQ(localOffsetSecs(-300, DST_OFF, 1782907200u), -5 * 3600);
  CHECK_EQ(localOffsetSecs(330, DST_OFF, 1782907200u), 330 * 60);   // India
  CHECK_EQ(localOffsetSecs(60, DST_EU, 1782907200u), 2 * 3600);     // Central Europe, summer
}

TEST(time_rules_zones) {
  CHECK_EQ(tzMins(5.5f), 330);
  CHECK_EQ(tzMins(-3.5f), -210);
  CHECK_EQ(tzMins(5.75f), 345);
  CHECK_EQ(tzMins(-6.0f), -360);
  CHECK_EQ(tzStep(330, 1), 345);
  CHECK_EQ(tzStep(345, -1), 330);
  CHECK_EQ(tzStep(840, 1), -720);   // +14 -> -12
  CHECK_EQ(tzStep(-720, -1), 840);  // and back
  CHECK_EQ(tzStep(-300, 1), -240);
  char b[16];
  tzText(b, sizeof(b), 0);
  CHECK_STR(b, "UTC");
  tzText(b, sizeof(b), 600);
  CHECK_STR(b, "UTC+10");
  tzText(b, sizeof(b), -210);
  CHECK_STR(b, "UTC-3:30");
  tzText(b, sizeof(b), 330, false);
  CHECK_STR(b, "+5:30");
  tzText(b, sizeof(b), -360, false);
  CHECK_STR(b, "-6");
}

TEST(time_rules_hours) {
  CHECK_EQ(localHour(1797658200u, -6 * 3600), 23);  // 2026-12-19 05:30Z, UTC-6: 23:30 the day before
  CHECK_EQ(localHour(1797658200u, 0), 5);
  CHECK_EQ(localHour(1797658200u, 330 * 60), 11);   // 11:00 in India
  // 22..7 wraps midnight
  CHECK(inHours(22, 22, 7));
  CHECK(inHours(23, 22, 7));
  CHECK(inHours(0, 22, 7));
  CHECK(inHours(6, 22, 7));
  CHECK(!inHours(7, 22, 7));
  CHECK(!inHours(21, 22, 7));
  CHECK(!inHours(12, 22, 7));
  // 9..17 doesn't
  CHECK(inHours(9, 9, 17));
  CHECK(inHours(16, 9, 17));
  CHECK(!inHours(17, 9, 17));
  CHECK(!inHours(8, 9, 17));
  // from == until: never
  for (int h = 0; h < 24; h++) CHECK(!inHours(h, 7, 7));
}
