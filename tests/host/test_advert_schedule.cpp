// src/vesper/AdvertSchedule: when the scheduled adverts are due (it never sends: the board does).
#include "check.h"
#include "AdvertSchedule.h"

using namespace vesper;

static const uint32_t H = 3600000UL;  // an hour in ms

// the settings' indexes: ADV_NEARBY_HOURS = {0, 1, 3, 6, 12}, ADV_MESH_HOURS = {0, 12, 24, 48}
TEST(advert_schedule_off) {
  AdvertSchedule s;
  for (uint32_t t = 0; t < 100 * H; t += H / 4) CHECK_EQ(s.tick(t, 0, 0), AdvertSchedule::NONE);
}

TEST(advert_schedule_nearby) {
  AdvertSchedule s;
  const uint32_t boot = 5000;
  CHECK_EQ(s.tick(boot, 2, 0), AdvertSchedule::NONE);  // 3 h: armed, a full interval from now
  CHECK_EQ(s.tick(boot + 3 * H - 1, 2, 0), AdvertSchedule::NONE);
  CHECK_EQ(s.tick(boot + 3 * H, 2, 0), AdvertSchedule::NEARBY);
  CHECK_EQ(s.tick(boot + 3 * H + 1, 2, 0), AdvertSchedule::NONE);  // (once)
  CHECK_EQ(s.tick(boot + 6 * H - 1, 2, 0), AdvertSchedule::NONE);
  CHECK_EQ(s.tick(boot + 6 * H, 2, 0), AdvertSchedule::NEARBY);
  // changed to 1 h at +7 h: re-armed from then
  CHECK_EQ(s.tick(boot + 7 * H, 1, 0), AdvertSchedule::NONE);
  CHECK_EQ(s.tick(boot + 8 * H - 1, 1, 0), AdvertSchedule::NONE);
  CHECK_EQ(s.tick(boot + 8 * H, 1, 0), AdvertSchedule::NEARBY);
  // off: never again
  for (uint32_t t = boot + 8 * H + 1; t < boot + 40 * H; t += H / 2) CHECK_EQ(s.tick(t, 0, 0), AdvertSchedule::NONE);
}

TEST(advert_schedule_mesh_covers_nearby) {
  AdvertSchedule s;
  CHECK_EQ(s.tick(0, 4, 1), AdvertSchedule::NONE);  // nearby 12 h, mesh 12 h: both due at +12 h
  CHECK_EQ(s.tick(12 * H, 4, 1), AdvertSchedule::MESH);  // the mesh one (it reaches nearby too)...
  CHECK_EQ(s.tick(12 * H + 1, 4, 1), AdvertSchedule::NONE);  // ...and the nearby one waits
  CHECK_EQ(s.tick(24 * H - 1, 4, 1), AdvertSchedule::NONE);
  CHECK_EQ(s.tick(24 * H, 4, 1), AdvertSchedule::MESH);
  // nearby 6 h, mesh 24 h
  AdvertSchedule t;
  int nearby = 0, mesh = 0;
  for (uint32_t m = 0; m <= 48 * H; m += 60000) {
    AdvertSchedule::Due d = t.tick(m, 3, 2);
    if (d == AdvertSchedule::NEARBY) nearby++;
    if (d == AdvertSchedule::MESH) mesh++;
  }
  CHECK_EQ(mesh, 2);    // at 24 h and 48 h
  CHECK_EQ(nearby, 6);  // at 6, 12, 18, then 30, 36, 42 h (24 h's mesh one covered it)
}

TEST(advert_schedule_millis_wrap) {
  // millis() wraps after 49.7 days. Armed before the wrap with the next one due after it: not early
  // while millis() hasn't wrapped yet (a plain "now >= due" fired at once there), and on time after.
  AdvertSchedule s;
  const uint32_t start = 0xFFFFFFFFu - 4 * H;
  CHECK_EQ(s.tick(start, 2, 0), AdvertSchedule::NONE);  // 3 h
  CHECK_EQ(s.tick(start + 3 * H, 2, 0), AdvertSchedule::NEARBY);  // (before the wrap; the next is due past it)
  CHECK_EQ(s.tick(start + 3 * H + 1, 2, 0), AdvertSchedule::NONE);
  CHECK_EQ(s.tick(start + 4 * H - 1, 2, 0), AdvertSchedule::NONE);  // just before the wrap
  CHECK_EQ(s.tick(start + 4 * H, 2, 0), AdvertSchedule::NONE);      // 0: just after it
  CHECK_EQ(s.tick(start + 6 * H - 1, 2, 0), AdvertSchedule::NONE);
  CHECK_EQ(s.tick(start + 6 * H, 2, 0), AdvertSchedule::NEARBY);
}

TEST(advert_schedule_labels) {
  char b[8];
  advHoursLabel(b, 0);
  CHECK_STR(b, "Off");
  advHoursLabel(b, 12);
  CHECK_STR(b, "12 h");
  CHECK_EQ(NUM_ADV_NEARBY, 5);
  CHECK_EQ(NUM_ADV_MESH, 4);
}
