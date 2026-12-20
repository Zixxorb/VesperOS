// src/vesper/RandomEvents: the Starlit's random events: earning a roll, what a roll comes up, the
// phases' timing, the rewards, the free roll, the lines, the saved journal's format.
#include "check.h"
#include "RandomEvents.h"

#include <initializer_list>

using namespace vesper;

static uint8_t g_file[100];
static int g_file_len = -1, g_reads = 0, g_writes = 0;  // (-1: no file)
static int evRead(void* into, size_t len) {
  g_reads++;
  if (g_file_len < 0) return 0;
  int n = g_file_len < (int)len ? g_file_len : (int)len;
  memcpy(into, g_file, n);
  return n;
}
static void evWrite(const void* from, size_t len) { memcpy(g_file, from, len); g_file_len = (int)len; g_writes++; }

// the random numbers: what the test queues, in order (none left: lo); each call noted
static uint32_t g_q[16], g_calls[32][2];
static int g_qn = 0, g_qi = 0, g_ncalls = 0;
static uint32_t evRand(uint32_t lo, uint32_t hi) {
  if (g_ncalls < 32) { g_calls[g_ncalls][0] = lo; g_calls[g_ncalls][1] = hi; }
  g_ncalls++;
  return g_qi < g_qn ? g_q[g_qi++] : lo;
}
static void queue(std::initializer_list<uint32_t> v) { g_qn = g_qi = g_ncalls = 0; for (uint32_t x : v) g_q[g_qn++] = x; }

// the pet's side
static int g_boops = 0, g_greets = 0, g_treats = 0, g_happy = 0, g_curious = 0;
static void evBoop() { g_boops++; }
static void evGreet() { g_greets++; }
static void evTreat(int h, int c) { g_treats++; g_happy = h; g_curious = c; }

static const RandomEvents::Board BOARD = {evRead, evWrite, evRand, evBoop, evGreet, evTreat};
static void fresh() {
  memset(g_file, 0, sizeof(g_file));
  g_file_len = -1;
  g_reads = g_writes = 0;
  g_boops = g_greets = g_treats = g_happy = g_curious = 0;
  queue({});
}

// a roll (n: its number, the random numbers queued after it) played through from the page's frame
static void rollTo(RandomEvents& e, uint32_t& now, int n, std::initializer_list<uint32_t> more) {
  e.freq();  // (read by now: the board's loop ticks it from the start)
  uint32_t v[16];
  int k = 0;
  v[k++] = (uint32_t)n;
  v[k++] = 12345;  // (its look)
  for (uint32_t x : more) v[k++] = x;
  g_qn = g_qi = g_ncalls = 0;
  for (int i = 0; i < k; i++) g_q[g_qn++] = v[i];
  e.forceRoll(0);  // (held: a roll)
  e.start(now);
  e.advance(now += 1899);
  CHECK_EQ(e.phase(), RandomEvents::DIE);
  e.advance(now += 1);  // lands
}

TEST(events_saved_format) {
  CHECK_EQ(sizeof(EventSave), 48);
  CHECK_EQ(sizeof(EventSaveV1), 36);
  CHECK_EQ(offsetof(EventSave, freq), 4);
  CHECK_EQ(offsetof(EventSave, seasons), 5);
  CHECK_EQ(offsetof(EventSave, last_free), 8);
  CHECK_EQ(offsetof(EventSave, seen), 12);
  CHECK_EQ(offsetof(EventSave, shiny), 34);
  CHECK_EQ(offsetof(EventSave, rolls), 36);
  CHECK_EQ(offsetof(EventSave, flops), 38);
  CHECK_EQ(offsetof(EventSave, caught), 40);
  CHECK_EQ(offsetof(EventSave, free_rolls), 42);
  CHECK_EQ(offsetof(EventSaveV1, seen), 8);
  CHECK_EQ(offsetof(EventSaveV1, shiny), 28);
  CHECK_EQ(offsetof(EventSaveV1, caught), 34);
  CHECK_EQ(EV_COUNT, 11);
  CHECK_EQ(EV_MIMIC, 10);
  fresh();
  RandomEvents e(BOARD);
  CHECK_EQ(g_reads, 0);  // (nothing read until it's used)
  CHECK_EQ(e.freq(), 2);  // no file: Normal, seasons on
  CHECK_EQ(g_reads, 1);
  CHECK(e.seasons());
  CHECK_EQ(g_writes, 0);  // (the defaults aren't written until something changes)
  e.setFreq(7);  // (% 4: Often)
  CHECK_EQ(g_writes, 1);
  CHECK_EQ(g_file_len, 48);
  CHECK(memcmp(g_file, "EVT2", 4) == 0);
  CHECK_EQ(g_file[4], 3);
  CHECK_EQ(g_file[5], 1);
  e.setSeasons(false);
  CHECK_EQ(g_file[5], 0);
  // the free roll taken with the clock known: its time at 8
  e.useFree(5000, true, 0x61626364);
  CHECK(memcmp(g_file + 8, "dcba", 4) == 0);
  CHECK_EQ(g_file[42], 1);  // free_rolls
  CHECK_EQ(g_reads, 1);  // (read once)
  // a roll before anything read it (a debug roll before the first tick): read then, over it (quirk, kept)
  RandomEvents q(BOARD);
  q.forceRoll(1);
  q.start(10);
  q.advance(1910);
  CHECK_EQ(q.phase(), RandomEvents::FLOP);
  CHECK_EQ(q.stats().rolls, 0);
  CHECK_EQ(q.stats().flops, 0);
  // read back as it was written
  RandomEvents f(BOARD);
  CHECK_EQ(f.freq(), 3);
  CHECK(!f.seasons());
  CHECK_EQ(f.stats().last_free, 0x61626364);
  CHECK_EQ(f.stats().free_rolls, 1);
  // its padding (the last 2 bytes) kept as read
  g_file[46] = 0xAB;
  g_file[47] = 0xCD;
  RandomEvents g(BOARD);
  g.setFreq(1);
  CHECK_EQ(g_file[46], 0xAB);
  CHECK_EQ(g_file[47], 0xCD);
  CHECK_EQ(g_file[4], 1);
}

TEST(events_old_and_bad_files) {
  // EVT1 (36 bytes): carried over, seasons on, no free roll taken
  fresh();
  memcpy(g_file, "EVT1", 4);
  g_file[4] = 3;
  for (int i = 0; i < 10; i++) { g_file[8 + 2 * i] = (uint8_t)(i + 1); g_file[9 + 2 * i] = 0; }
  g_file[28] = 5; g_file[30] = 6; g_file[32] = 7; g_file[34] = 8;
  g_file_len = 36;
  RandomEvents e(BOARD);
  const EventSave& s = e.stats();
  CHECK_EQ(s.magic, EVENTS_MAGIC);
  CHECK_EQ(s.freq, 3);
  CHECK_EQ(s.seasons, 1);
  CHECK_EQ(s.last_free, 0);
  for (int i = 0; i < 10; i++) CHECK_EQ(s.seen[i], i + 1);
  CHECK_EQ(s.seen[EV_MIMIC], 0);
  CHECK_EQ(s.shiny, 5);
  CHECK_EQ(s.rolls, 6);
  CHECK_EQ(s.flops, 7);
  CHECK_EQ(s.caught, 8);
  CHECK_EQ(s.free_rolls, 0);
  CHECK_EQ(g_writes, 0);  // (moved over when read; written with the next change)
  // not ours, the wrong size, an EVT1 too long, an EVT2 too short: the defaults
  const int lens[] = {48, 47, 37, 36, 35, 0};
  const char* magics[] = {"EVTX", "EVT2", "EVT1", "EVT2", "EVT1", "EVT2"};
  for (int k = 0; k < 6; k++) {
    fresh();
    memset(g_file, 3, sizeof(g_file));
    memcpy(g_file, magics[k], 4);
    g_file_len = lens[k];
    RandomEvents f(BOARD);
    CHECK_EQ(f.freq(), 2);
    CHECK(f.seasons());
    CHECK_EQ(f.stats().rolls, 0);
  }
  // longer than ours: its first 48 bytes
  fresh();
  memset(g_file, 0, sizeof(g_file));
  memcpy(g_file, "EVT2", 4);
  g_file[4] = 1;
  g_file[36] = 9;
  g_file_len = 60;
  RandomEvents f(BOARD);
  CHECK_EQ(f.freq(), 1);
  CHECK_EQ(f.stats().rolls, 9);
  // a damaged freq (4 or more): Normal, the rest kept (2026-12-20: it read past the table of 4)
  for (uint8_t bad : {4, 9, 255}) {
    for (int v1 = 0; v1 < 2; v1++) {
      fresh();
      memset(g_file, 0, sizeof(g_file));
      memcpy(g_file, v1 ? "EVT1" : "EVT2", 4);
      g_file[4] = bad;
      g_file[v1 ? 30 : 36] = 9;  // (rolls)
      g_file_len = v1 ? 36 : 48;
      RandomEvents d(BOARD);
      CHECK_EQ(d.freq(), 2);
      CHECK_EQ(d.stats().rolls, 9);
      for (int m = 0; m <= 12; m++) d.tick(true, 1000 + m * 60000);  // (ASan: inside EVERY)
      CHECK(d.pending());
    }
  }
}

TEST(events_earning) {
  fresh();
  RandomEvents e(BOARD);
  uint32_t now = 0xFFFFFFFFu - 4 * 60000;  // (across millis() wrapping)
  e.tick(true, now);  // the first tick: nothing earned yet
  for (int m = 1; m <= 9; m++) e.tick(true, now + m * 60000);
  CHECK(!e.pending());
  e.tick(false, now + 30 * 60000);  // screen off for 20 min: not counted
  CHECK(!e.pending());
  e.tick(true, now + 30 * 60000 + 59999);
  CHECK(!e.pending());
  e.tick(true, now + 30 * 60000 + 60000);  // the 10th minute on (Normal)
  CHECK(e.pending());
  // one held at a time: nothing banked meanwhile
  e.tick(true, now + 50 * 60000);
  e.tick(true, now + 70 * 60000);
  CHECK(e.pending());
  uint32_t t = now + 70 * 60000;
  queue({7, 1, 2});
  e.start(t);
  CHECK(!e.pending());
  CHECK_EQ(e.phase(), RandomEvents::DIE);
  e.tick(true, t + 1000);  // busy: nothing banked
  e.advance(t + 1900);
  CHECK_EQ(e.phase(), RandomEvents::EVENT);
  CHECK_EQ(e.event(), EV_STAR);
  e.tick(true, t + 3000);
  e.advance(t + 6100);
  CHECK_EQ(e.phase(), RandomEvents::IDLE);
  e.tick(true, t + 6100);  // (3.1 s since the last tick: banked)
  e.tick(true, t + 6100 + 596899);
  CHECK(!e.pending());
  e.tick(true, t + 6100 + 596900);
  CHECK(e.pending());
  // Rare: 20 min; Often: 5; Off: never
  const uint32_t every[4] = {0, 20, 10, 5};
  for (int f = 0; f < 4; f++) {
    fresh();
    RandomEvents g(BOARD);
    g.setFreq((uint8_t)f);
    uint32_t n = 1000;
    g.tick(true, n);
    int got = 0;
    for (int m = 1; m <= 60; m++) {
      g.tick(true, n + m * 60000);
      if (g.pending()) { got++; if (got == 1) CHECK_EQ((uint32_t)m, every[f]); g.forceRoll(0); queue({3, 9}); g.start(n + m * 60000); g.advance(n + m * 60000 + 1900); g.advance(n + m * 60000 + 3700); }
    }
    CHECK_EQ(got, f ? 60 / (int)every[f] : 0);
  }
}

TEST(events_rolls) {
  fresh();
  RandomEvents e(BOARD);
  uint32_t now = 50000;
  // a 1: the flop (the die bonks it), 2.6 s
  rollTo(e, now, 1, {});
  CHECK_EQ(e.phase(), RandomEvents::FLOP);
  CHECK_EQ(g_boops, 1);
  CHECK_EQ(e.stats().flops, 1);
  CHECK_EQ(e.stats().rolls, 1);
  CHECK_EQ(g_ncalls, 2);
  CHECK_EQ(g_calls[0][0], 1); CHECK_EQ(g_calls[0][1], 21);
  CHECK_EQ(g_calls[1][0], 1); CHECK_EQ(g_calls[1][1], 0x7FFFFFFF);
  CHECK_EQ(e.seed(), 12345);
  int w = g_writes;
  e.advance(now + 2599);
  CHECK_EQ(e.phase(), RandomEvents::FLOP);
  e.advance(now + 2600);
  CHECK_EQ(e.phase(), RandomEvents::IDLE);
  CHECK_EQ(g_writes, w + 1);  // (saved: the counts)
  CHECK_EQ(g_treats, 0);
  // 2-5: nothing, 1.8 s
  for (int r = 2; r <= 5; r++) {
    rollTo(e, now, r, {});
    CHECK_EQ(e.phase(), RandomEvents::DUD);
    CHECK_EQ(g_ncalls, 2);
    e.advance(now + 1799);
    CHECK_EQ(e.phase(), RandomEvents::DUD);
    e.advance(now + 1800);
    CHECK_EQ(e.phase(), RandomEvents::IDLE);
  }
  CHECK_EQ(g_boops, 1);
  CHECK_EQ(e.stats().rolls, 5);
  // 6-12: common; 13-16 uncommon; 17-18 rare; 19 legendary (shiny: 1 in 64)
  struct { int roll; uint32_t shiny, pick; uint8_t ev; uint32_t count; } cases[] = {
    {6, 5, 0, EV_STAR, 4}, {12, 1, 3, EV_BUBBLES, 4}, {13, 63, 0, EV_COMET, 3}, {16, 9, 2, EV_UFO, 3},
    {17, 2, 0, EV_AURORA, 2}, {18, 2, 1, EV_SHOWER, 2}, {19, 4, 0, EV_WANDERER, 1}};
  for (auto& c : cases) {
    rollTo(e, now, c.roll, {c.shiny, c.pick});
    CHECK_EQ(e.phase(), RandomEvents::EVENT);
    CHECK_EQ(e.event(), c.ev);
    CHECK(!e.shiny());
    CHECK_EQ(g_ncalls, 4);
    CHECK_EQ(g_calls[2][0], 0); CHECK_EQ(g_calls[2][1], 64);
    CHECK_EQ(g_calls[3][0], 0); CHECK_EQ(g_calls[3][1], c.count);
  }
  // shiny 1 in 64 (a 0)
  rollTo(e, now, 8, {0, 1});
  CHECK(e.shiny());
  CHECK_EQ(e.event(), EV_PEBBLE);
  // a 20: shiny (no 1-in-64 asked), any kind
  for (uint32_t tier = 0; tier < 4; tier++) {
    rollTo(e, now, 20, {tier, 0});
    CHECK(e.shiny());
    CHECK_EQ(g_ncalls, 4);
    CHECK_EQ(g_calls[2][0], 0); CHECK_EQ(g_calls[2][1], 4);
    const uint8_t first[4] = {EV_STAR, EV_COMET, EV_AURORA, EV_WANDERER};
    CHECK_EQ(e.event(), first[tier]);
  }
  CHECK_EQ(g_greets, 12);  // (an event: a wiggle as it starts)
}

TEST(events_rewards) {
  fresh();
  RandomEvents e(BOARD);
  uint32_t now = 1000;
  const struct { int roll; uint32_t shiny; uint8_t ev; int happy, curious; } cases[] = {
    {6, 5, EV_STAR, 4, 6}, {13, 5, EV_COMET, 6, 10}, {17, 5, EV_AURORA, 10, 14}, {19, 5, EV_WANDERER, 15, 20},
    {19, 0, EV_WANDERER, 25, 20}};
  for (auto& c : cases) {
    rollTo(e, now, c.roll, {c.shiny, 0});
    CHECK_EQ(e.event(), c.ev);
    int w = g_writes;
    e.advance(now + EV_MS[c.ev] - 1);
    CHECK_EQ(e.phase(), RandomEvents::EVENT);
    CHECK_EQ(g_treats, 0);
    e.advance(now + EV_MS[c.ev]);
    CHECK_EQ(e.phase(), RandomEvents::IDLE);
    CHECK(!e.shiny());
    CHECK_EQ(g_treats, 1);
    CHECK_EQ(g_happy, c.happy);
    CHECK_EQ(g_curious, c.curious);
    CHECK_EQ(g_writes, w + 1);
    g_treats = 0;
  }
  CHECK_EQ(e.stats().seen[EV_WANDERER], 2);
  CHECK_EQ(e.stats().seen[EV_STAR], 1);
  CHECK_EQ(e.stats().shiny, 1);
  // the counts stop at 65535; rolls and bonks go round (quirk, kept)
  fresh();
  memcpy(g_file, "EVT2", 4);
  g_file[4] = 2;
  g_file_len = 48;
  for (int k = 12; k < 46; k++) g_file[k] = 0xFF;
  RandomEvents f(BOARD);
  f.freq();
  rollTo(f, now, 20, {0, 0});
  f.advance(now + EV_MS[EV_STAR]);
  CHECK_EQ(f.stats().seen[EV_STAR], 0xFFFF);
  CHECK_EQ(f.stats().shiny, 0xFFFF);
  CHECK_EQ(f.stats().rolls, 0);
  rollTo(f, now, 1, {});
  CHECK_EQ(f.stats().flops, 0);
  CHECK_EQ(f.stats().rolls, 1);
}

TEST(events_catching) {
  fresh();
  RandomEvents e(BOARD);
  uint32_t now = 1000;
  rollTo(e, now, 7, {5, 3});
  CHECK_EQ(e.event(), EV_BUBBLES);
  CHECK(!e.caught());
  e.pop(2);
  e.catchIt(now + 700);
  CHECK(e.caught());
  CHECK_EQ(e.caughtMs(), now + 700);
  CHECK_EQ(e.popped(), 4);
  CHECK_EQ(e.stats().caught, 1);
  CHECK_EQ(g_treats, 1);
  CHECK_EQ(g_happy, 6);
  CHECK_EQ(g_curious, 2);
  CHECK_EQ(g_greets, 2);
  CHECK_STR(e.line(now + 800, false, 0), "Pop!");
  e.pop(0);
  CHECK_EQ(e.popped(), 5);
  // the next roll: nothing caught or popped yet
  e.advance(now + 7000);
  rollTo(e, now, 6, {5, 0});
  CHECK(!e.caught());
  CHECK_EQ(e.popped(), 0);
  e.catchIt(now + 10);
  CHECK_STR(e.line(now + 10, false, 0), "Caught it!");
  // capped
  fresh();
  memcpy(g_file, "EVT2", 4);
  g_file[4] = 2;
  g_file[40] = g_file[41] = 0xFF;
  g_file_len = 48;
  RandomEvents f(BOARD);
  f.freq();
  f.catchIt(5);
  CHECK_EQ(f.stats().caught, 0xFFFF);
}

TEST(events_free_roll) {
  fresh();
  RandomEvents e(BOARD);
  char t[32];
  // with the clock: ready (none taken yet)
  CHECK(e.freeReady(1000, true, 1700000000));
  e.freeText(t, sizeof(t), 1000, true, 1700000000);
  CHECK_STR(t, "ready");
  queue({3});  // (not the mimic)
  e.useFree(1000, true, 1700000000);
  CHECK_EQ(g_ncalls, 1);
  CHECK_EQ(g_calls[0][0], 0); CHECK_EQ(g_calls[0][1], 8);
  CHECK(e.pending());  // a roll, as any other
  CHECK_EQ(e.phase(), RandomEvents::IDLE);
  CHECK_EQ(e.stats().free_rolls, 1);
  CHECK_EQ(e.stats().last_free, 1700000000);
  CHECK(!e.freeReady(1000, true, 1700000000 + 12 * 3600 - 1));
  e.freeText(t, sizeof(t), 1000, true, 1700000000);
  CHECK_STR(t, "in 12 h");
  e.freeText(t, sizeof(t), 1000, true, 1700000000 + 9 * 3600 + 1799);
  CHECK_STR(t, "in 3 h");  // (2 h 30 min 1 s: rounded)
  e.freeText(t, sizeof(t), 1000, true, 1700000000 + 9 * 3600 + 1800);
  CHECK_STR(t, "in 3 h");  // (2 h 30 min)
  e.freeText(t, sizeof(t), 1000, true, 1700000000 + 9 * 3600 + 1801);
  CHECK_STR(t, "in 2 h");
  e.freeText(t, sizeof(t), 1000, true, 1700000000 + 11 * 3600 + 1);
  CHECK_STR(t, "in 60 min");  // (3599 s: under an hour, rounded up)
  e.freeText(t, sizeof(t), 1000, true, 1700000000 + 12 * 3600 - 1);
  CHECK_STR(t, "in 1 min");
  CHECK(e.freeReady(1000, true, 1700000000 + 12 * 3600));
  CHECK(e.freeReady(1000, true, 1700000000 - 1));  // the clock set back: ready
  e.freeText(t, sizeof(t), 1000, true, 1700000000 + 11 * 3600);
  CHECK_STR(t, "in 1 h");  // (3600 s: an hour)
  // set back across the clock's own wrap (taken at its last seconds): ready too
  fresh();
  RandomEvents c(BOARD);
  queue({3});
  c.useFree(10, true, 0xFFFFF000u);
  CHECK(!c.freeReady(10, true, 0xFFFFF000u + 100));
  CHECK(c.freeReady(10, true, 5));
  // the free rolls' count stops at 65535
  fresh();
  memcpy(g_file, "EVT2", 4);
  g_file[4] = 2;
  g_file[42] = g_file[43] = 0xFF;
  g_file_len = 48;
  RandomEvents k(BOARD);
  k.freq();
  queue({3});
  k.useFree(10, false, 0);
  CHECK_EQ(k.stats().free_rolls, 0xFFFF);
  // without the clock: 12 h of running from when it was taken
  CHECK(!e.freeReady(1000 + 12 * 3600000UL - 2, false, 0));  // (taken at 1001: millis() | 1)
  CHECK(e.freeReady(1001 + 12 * 3600000UL, false, 0));
  e.freeText(t, sizeof(t), 1001 + 12 * 3600000UL - 60000, false, 0);
  CHECK_STR(t, "in 1 min");
  e.freeText(t, sizeof(t), 1001 + 12 * 3600000UL - 61000, false, 0);
  CHECK_STR(t, "in 2 min");
  // after a restart without the clock: one waiting at once; taken without the clock: kept as
  // UTC 1, so once the clock is known it's ready
  fresh();
  RandomEvents f(BOARD);
  CHECK(f.freeReady(0, false, 0));
  queue({1});
  f.useFree(0, false, 0);
  CHECK_EQ(f.stats().last_free, 1);
  CHECK(!f.freeReady(12 * 3600000UL, false, 0));
  CHECK(f.freeReady(12 * 3600000UL + 1, false, 0));
  CHECK(f.freeReady(5, true, 1700000000));
  // across millis() wrapping
  fresh();
  RandomEvents g(BOARD);
  queue({1});
  g.useFree(0xFFFFFF00u, false, 0);
  CHECK(!g.freeReady((uint32_t)(0xFFFFFF01u + 12 * 3600000UL - 1), false, 0));
  CHECK(g.freeReady((uint32_t)(0xFFFFFF01u + 12 * 3600000UL), false, 0));
}

TEST(events_mimic) {
  fresh();
  RandomEvents e(BOARD);
  e.freq();
  queue({0});  // 1 in 8: the mimic
  int w = g_writes;
  e.useFree(3000, false, 0);
  CHECK_EQ(e.phase(), RandomEvents::MIMIC);
  CHECK_EQ(e.event(), EV_MIMIC);
  CHECK(!e.shiny());
  CHECK_EQ(e.t0(), 3000);
  CHECK(!e.pending());
  CHECK_EQ(g_writes, w + 1);
  CHECK_STR(e.line(3000, false, 0), "It was never a die! A mimic!");
  e.advance(3000 + 5599);
  CHECK_EQ(e.phase(), RandomEvents::MIMIC);
  e.advance(3000 + 5600);
  CHECK_EQ(e.phase(), RandomEvents::IDLE);
  CHECK_EQ(g_happy, 6);  // (tier 1)
  CHECK_EQ(g_curious, 10);
  CHECK_EQ(e.stats().seen[EV_MIMIC], 1);
  CHECK_EQ(e.stats().rolls, 0);  // (no roll)
  // forced (debug): no random number asked
  e.forceMimic();
  queue({5});
  e.useFree(9000, false, 0);
  CHECK_EQ(g_ncalls, 0);
  CHECK_EQ(e.phase(), RandomEvents::MIMIC);
  e.advance(9000 + 5600);
  queue({5});
  e.useFree(20000, false, 0);
  CHECK_EQ(e.phase(), RandomEvents::IDLE);  // (only the once)
  CHECK(e.pending());
}

TEST(events_lines) {
  fresh();
  RandomEvents e(BOARD);
  uint32_t now = 100000;
  // one free roll waiting: said now and then (4 s in every 12)
  CHECK(e.line(now, false, 0) == NULL);  // (now / 4000 % 3: 1)
  CHECK(e.line(104000, false, 0) == NULL);
  CHECK_STR(e.line(108000, false, 0), "A free roll: tap the die");  // (108000 / 4000: 27)
  CHECK_STR(e.line(111999, false, 0), "A free roll: tap the die");
  CHECK(e.line(112000, false, 0) == NULL);
  queue({2});
  e.useFree(1, false, 0);
  CHECK(e.line(108000, false, 0) == NULL);  // pending
  e.start(108000);
  CHECK_STR(e.line(108000 + 1299, false, 0), "Rolling...");
  CHECK(e.roll() >= 1);
  e.advance(108000 + 1900);
  e.forceRoll(0);
  // (the roll was the queue's end: 1, a flop)
  CHECK_STR(e.line(108000 + 1900, false, 0), "Ouch! A 1: the die bonked it");
  e.advance(108000 + 1900 + 2600);
  CHECK(e.line(120000, true, 0) == NULL);  // a roll held
  uint32_t t = 200000;
  queue({4, 1});
  e.start(t);
  CHECK_STR(e.line(t + 1300, false, 0), "Rolled 4");
  e.advance(t + 1900);
  CHECK_STR(e.line(t + 1900, false, 0), "Rolled 4: nothing this time");
  e.advance(t + 3700);
  e.forceEvent(3, true);  // (debug: petev 3 1)
  queue({1, 1, 1, 1});
  e.start(t);
  e.advance(t + 1900);
  CHECK_EQ(e.event(), EV_BUBBLES);
  CHECK(e.shiny());
  CHECK_EQ(e.roll(), 20);
  CHECK_EQ(g_ncalls, 3);  // (its look, the kind and which: asked as ever, then overridden)
  CHECK_STR(e.line(t + 1900, false, 0), "Shiny! Glow bubbles! Tap to pop them");
  e.advance(t + 1900 + 7000);
  e.forceEvent(14, false);  // (14 % 10: 4, the comet)
  queue({1, 7, 1});
  e.start(t);
  e.advance(t + 1900);
  CHECK_EQ(e.roll(), 14);
  CHECK_EQ(e.event(), EV_COMET);
  CHECK(!e.shiny());
  CHECK_STR(e.line(t + 1900, false, 0), "A comet streaks across the sky");
  e.advance(t + 1900 + 6500);
  // a forced number (debug: petroll N)
  e.forceRoll(300);  // (kept as a byte: 44; over 20, any kind, as a 20 but not shiny)
  queue({1, 2, 2, 0});  // (its look; not shiny; tier 2, the first of it)
  e.start(t);
  CHECK_EQ(e.roll(), 44);
  CHECK_EQ(g_ncalls, 1);  // (only its look)
  e.advance(t + 1900);
  CHECK_EQ(e.event(), EV_AURORA);  // (tier 2, the first: not the comet forced before, that was once)
  e.advance(t + 1900 + 8000);
  CHECK(!e.busy());
  // 256 kept as a byte: 0, nothing (not the flop's 1)
  e.forceRoll(256);
  queue({1});
  e.start(t);
  CHECK_EQ(e.roll(), 0);
  e.advance(t + 1900);
  CHECK_EQ(e.phase(), RandomEvents::DUD);
  CHECK_STR(e.line(t + 1900, false, 0), "Rolled 0: nothing this time");
}

TEST(events_journal_reset) {
  fresh();
  RandomEvents e(BOARD);
  e.setFreq(3);
  e.setSeasons(false);
  uint32_t now = 1000;
  rollTo(e, now, 6, {5, 0});
  e.advance(now + 4200);
  queue({3});
  e.useFree(7000, false, 0);
  CHECK(!e.freeReady(8000, false, 0));
  e.resetJournal();
  CHECK_EQ(e.freq(), 3);
  CHECK(!e.seasons());
  CHECK_EQ(e.stats().rolls, 0);
  CHECK_EQ(e.stats().seen[EV_STAR], 0);
  CHECK_EQ(e.stats().free_rolls, 0);
  CHECK(e.freeReady(8000, false, 0));
  CHECK(e.freeReady(8000, true, 5));
  CHECK(memcmp(g_file, "EVT2", 4) == 0);
  CHECK_EQ(g_file[4], 3);
  CHECK_EQ(g_file[5], 0);
  for (int k = 6; k < 48; k++) CHECK_EQ(g_file[k], 0);
  // seasons on: kept on
  e.setSeasons(true);
  e.resetJournal();
  CHECK(e.seasons());
  CHECK_EQ(g_file[5], 1);
}
