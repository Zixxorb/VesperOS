// src/vesper/Activity: packets per hour for 24 hours, and how busy the channel is.
#include "check.h"
#include "Activity.h"

using namespace vesper;

static MeshActivity::Totals g_tot;
static int g_reads = 0;
static MeshActivity::Totals totals() { g_reads++; return g_tot; }

TEST(activity_counting) {
  MeshActivity a;
  g_tot = {1000, 50000, 20000};  // (the radio's totals since boot: a base, not counted)
  g_reads = 0;
  uint32_t t = 100000;
  a.loop(t, totals);
  CHECK_EQ(g_reads, 1);
  CHECK_EQ(a.dayPackets(), 0);
  CHECK_EQ(a.hours(), 1);
  g_tot = {1010, 56000, 21000};
  a.loop(t + 59999, totals);  // read once a minute only
  CHECK_EQ(g_reads, 1);
  CHECK_EQ(a.dayPackets(), 0);
  a.loop(t + 60000, totals);
  CHECK_EQ(g_reads, 2);
  CHECK_EQ(a.dayPackets(), 10);
  CHECK_EQ(a.packets(ACT_HOURS - 1), 10);
  CHECK_EQ(a.lastHourPackets(t + 60000), 10);  // (one hour so far: just this one)
  // busy: 7 s of 60 on air in the first hour; its first minute: too early to say
  CHECK_EQ(a.busyPercentNow(t + 60000), 11);
  CHECK_EQ(a.busyPercentNow(t + 30000), -1);
  CHECK_EQ(a.busyPercentNow(t + 59999), -1);
  CHECK_EQ(a.busyPercentNow(t + 70000), 10);  // (7 s of 70)
}

TEST(activity_too_early) {
  MeshActivity a;
  g_tot = {0, 0, 0};
  a.loop(5000, totals);
  CHECK_EQ(a.busyPercentNow(5000), -1);
  CHECK_EQ(a.busyPercentNow(5000 + 59999), -1);
  CHECK(a.busyPercentNow(5000 + 60000) == 0);
}

TEST(activity_hours) {
  MeshActivity a;
  g_tot = {0, 0, 0};
  uint32_t t0 = 1000;
  a.loop(t0, totals);
  // 30 packets and 36 s on air in the first hour, then 10 in the next 30 min
  g_tot = {30, 36000, 0};
  a.loop(t0 + 60000, totals);
  a.loop(t0 + ACT_BUCKET_MS, totals);  // a new hour (nothing more yet)
  CHECK_EQ(a.hours(), 2);
  CHECK_EQ(a.packets(ACT_HOURS - 2), 30);
  CHECK_EQ(a.packets(ACT_HOURS - 1), 0);
  // the first minutes of an hour: the hour before's share (36 s of 3600)
  CHECK_EQ(a.busyPercentNow(t0 + ACT_BUCKET_MS + 60000), 1);
  g_tot = {40, 36000 + 360000, 0};
  a.loop(t0 + ACT_BUCKET_MS + 30 * 60000, totals);
  // the last 60 min: these 10 and the part of the 30 before still inside it
  CHECK_EQ(a.lastHourPackets(t0 + ACT_BUCKET_MS + 30 * 60000), 10 + 15);
  CHECK_EQ(a.lastHourPackets(t0 + ACT_BUCKET_MS + 15 * 60000), 10 + 22);  // (three quarters of it)
  CHECK_EQ(a.dayPackets(), 40);
  CHECK_EQ(a.busyPercentNow(t0 + ACT_BUCKET_MS + 30 * 60000), 20);  // 360 s of 1800
  // a long gap: the hours in between are empty
  g_tot = {45, 0, 0};
  a.loop(t0 + 5 * ACT_BUCKET_MS + 1, totals);
  CHECK_EQ(a.hours(), 6);
  CHECK_EQ(a.packets(ACT_HOURS - 1), 0);
  CHECK_EQ(a.packets(ACT_HOURS - 5), 15);  // (the 5 read after the gap: counted in the hour that was open, then moved on)
  CHECK_EQ(a.packets(ACT_HOURS - 6), 30);
  // 24 hours kept, the oldest dropped
  for (int h = 6; h < 30; h++) { g_tot.recv += 1; a.loop(t0 + h * ACT_BUCKET_MS + 1, totals); }
  CHECK_EQ(a.hours(), ACT_HOURS);
  CHECK_EQ(a.dayPackets(), 23);  // (the 24 hours: this new one, empty, and 23 with one each)
}

TEST(activity_millis_wrap) {
  MeshActivity a;
  g_tot = {0, 0, 0};
  uint32_t t0 = 0xFFFFFFFFu - 30 * 60000;  // 30 min before millis() wraps
  a.loop(t0, totals);
  g_tot = {7, 0, 0};
  a.loop(t0 + 60000, totals);
  for (uint32_t m = 2; m <= 70; m++) a.loop(t0 + m * 60000, totals);  // past the wrap, past the hour
  CHECK_EQ(a.hours(), 2);
  CHECK_EQ(a.packets(ACT_HOURS - 2), 7);
  g_tot = {9, 0, 0};
  a.loop(t0 + 71 * 60000, totals);
  CHECK_EQ(a.packets(ACT_HOURS - 1), 2);
  // just before the wrap: still read once a minute, not every time
  MeshActivity w;
  g_reads = 0;
  uint32_t t1 = 0xFFFFFFFFu - 30000;
  w.loop(t1, totals);
  w.loop(t1 + 10000, totals);
  w.loop(t1 + 25000, totals);
  CHECK_EQ(g_reads, 1);
  w.loop(t1 + 60000, totals);  // (past the wrap)
  CHECK_EQ(g_reads, 2);
  // the radio's own counter wrapping: still the difference
  MeshActivity b;
  g_tot = {0xFFFFFFF0u, 0, 0};
  b.loop(0, totals);
  g_tot = {0x10, 0, 0};
  b.loop(60000, totals);
  CHECK_EQ(b.dayPackets(), 0x20);
}
