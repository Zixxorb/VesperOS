// src/vesper/SignalTest: the signal tester's and finder's rounds, history, lock, trend, the pings'
// timing (never more often than the interval) and the 30 min auto stop.
#include "check.h"
#include "SignalTest.h"

#include <math.h>

using namespace vesper;

// the radio's reading of the reply, and how often it was read
static SignalTest::Heard g_heard = {0, 0};
static int g_heard_reads = 0;
static SignalTest::Heard heard() { g_heard_reads++; return g_heard; }
// contacts by prefix: "Ridge" has prefix 0x11.., "Tower" 0x22..; others unknown
static int g_name_calls = 0;
static bool name(const uint8_t* prefix, char* out, size_t n) {
  g_name_calls++;
  const char* nm = prefix[0] == 0x11 ? "Ridge" : prefix[0] == 0x22 ? "Tower" : nullptr;
  if (!nm) return false;
  snprintf(out, n, "%s", nm);
  return true;
}
static const uint8_t RIDGE[8] = {0x11, 1, 2, 3, 4, 5, 6, 7};
static const uint8_t TOWER[8] = {0x22, 9, 9, 9, 9, 9, 9, 9};
static const uint8_t STRANGER[8] = {0xAB, 0xCD, 0x01, 0xEF, 5, 5, 5, 5};

// a ping when due, the way the board does it; returns the tag sent
static const uint8_t* sendPing(SignalTest& s, uint32_t now, uint8_t idx, bool ok = true) {
  static uint8_t tag[4];
  tag[0] = (uint8_t)now; tag[1] = (uint8_t)(now >> 8); tag[2] = 0x5A; tag[3] = (uint8_t)(now >> 16);
  CHECK_EQ(s.step(now, idx), SignalTest::PING_DUE);
  s.pinged(ok ? tag : nullptr, now);
  return tag;
}
static void reply(SignalTest& s, const uint8_t* tag, const uint8_t* prefix, float in, float out_db, int rssi) {
  g_heard = {in, rssi};
  s.onResponse(tag, prefix, (int8_t)lroundf(out_db * 4), heard);
}

TEST(signal_test_round) {
  SignalTest s;
  CHECK(!s.running);
  CHECK_EQ(s.step(1000, 1), SignalTest::NOTHING);  // (not running)
  s.start(1000);
  CHECK(s.running);
  CHECK_EQ(s.secsToNextPing(1000), 0);
  const uint8_t* tag = sendPing(s, 1000, 1);
  // the ping's bytes: discovery request (prefixes only), repeaters, the tag
  uint8_t cmd[SIG_PING_LEN];
  SignalTest::pingBytes(cmd, tag);
  CHECK_EQ(cmd[0], 0x81);
  CHECK_EQ(cmd[1], 0xFF);
  CHECK(memcmp(cmd + 2, tag, 4) == 0);
  CHECK_EQ(s.secsToNextPing(1000), 15);  // (15 s: interval 1)
  CHECK_EQ(s.secsToNextPing(1001), 15);  // (rounded up)
  CHECK_EQ(s.secsToNextPing(2000), 14);
  // replies: another tag is someone else's; the best link is the one with the best weaker side
  uint8_t other[4] = {9, 9, 9, 9};
  g_heard_reads = 0;
  reply(s, other, RIDGE, 9, 9, -50);
  CHECK_EQ(g_heard_reads, 0);  // (not ours: the radio isn't read)
  reply(s, tag, RIDGE, 6.0f, -2.0f, -80);   // link -2
  reply(s, tag, TOWER, 3.0f, 4.25f, -70);   // link 3: better
  reply(s, tag, STRANGER, 10.0f, 1.0f, -60);  // link 1
  CHECK_EQ(g_heard_reads, 3);
  CHECK_EQ(s.step(5999, 1), SignalTest::NOTHING);  // replies counted for 5 s
  CHECK_EQ(s.step(6000, 1), SignalTest::ROUND_DONE);
  CHECK_EQ(s.step(6000, 1), SignalTest::ROUND_DONE);  // (until the board ends it)
  g_name_calls = 0;
  SignalTest::Round r = s.endRound(name);
  CHECK_EQ(g_name_calls, 1);
  CHECK(r.got && !r.finder);
  CHECK(r.link == 3.0f);
  CHECK_EQ(r.rssi, -70);
  CHECK_EQ(r.hz, 500 + 18 * 60);  // pitch follows the link: (3 + 15) x 60 above 500
  CHECK_EQ(r.ms, 90);
  CHECK_EQ(r.beeps, 1);
  CHECK_EQ(s.pings, 1);
  CHECK_EQ(s.replies, 1);
  CHECK(s.last_ok);
  CHECK(s.last_in == 3.0f && s.last_out == 4.25f);
  CHECK_EQ(s.last_heard, 3);
  CHECK_STR(s.last_name, "Tower");
  CHECK_EQ(s.hist_n, 1);
  CHECK_EQ(s.hist[0], 12);  // dB x 4
  // a late reply: the round is over
  reply(s, tag, RIDGE, 20, 20, -40);
  CHECK_EQ(s.step(6001, 1), SignalTest::NOTHING);
  // the next ping 15 s after the last, not before
  CHECK_EQ(s.step(15999, 1), SignalTest::NOTHING);
  tag = sendPing(s, 16000, 1);
  CHECK_EQ(s.step(21000, 1), SignalTest::ROUND_DONE);
  r = s.endRound(name);  // no reply
  CHECK(!r.got);
  CHECK_EQ(r.hz, 260);  // two low beeps
  CHECK_EQ(r.ms, 110);
  CHECK_EQ(r.beeps, 2);
  CHECK_EQ(s.pings, 2);
  CHECK_EQ(s.replies, 1);
  CHECK(!s.last_ok);
  CHECK_EQ(s.last_heard, 0);
  CHECK_STR(s.last_name, "Tower");  // (kept: shown only with a reply)
  CHECK_EQ(s.hist_n, 2);
  CHECK_EQ(s.hist[1], SIG_NONE);
  // an unknown repeater: its prefix in hex
  tag = sendPing(s, 31000, 1);
  reply(s, tag, STRANGER, -3.0f, -1.0f, -100);
  CHECK_EQ(s.step(36000, 1), SignalTest::ROUND_DONE);
  r = s.endRound(name);
  CHECK_STR(s.last_name, "ABCD01EF");
  CHECK_EQ(r.hz, 500 + 12 * 60);
  CHECK_EQ(s.hist[2], -12);
  // no names at all: hex for every one
  tag = sendPing(s, 46000, 1);
  reply(s, tag, RIDGE, 1, 1, -50);
  CHECK_EQ(s.step(51000, 1), SignalTest::ROUND_DONE);
  r = s.endRound(nullptr);
  CHECK(r.got);
  CHECK_STR(s.last_name, "11010203");
}

TEST(signal_test_intervals) {
  // every interval, and the index wrapping as Settings keeps it
  for (int idx = 0; idx < 6; idx++) {
    SignalTest s;
    s.start(500);
    sendPing(s, 500, (uint8_t)idx);
    uint32_t every = SIG_INTERVALS[idx % NUM_SIG_INTERVALS] * 1000u;
    CHECK_EQ(s.step(5500, (uint8_t)idx), SignalTest::ROUND_DONE);
    s.endRound(name);
    CHECK_EQ(s.step(500 + every - 1, (uint8_t)idx), SignalTest::NOTHING);
    CHECK_EQ(s.step(500 + every, (uint8_t)idx), SignalTest::PING_DUE);
  }
  CHECK_EQ(SIG_INTERVALS[0], 10);
  CHECK_EQ(SIG_INTERVALS[3], 60);
  CHECK_EQ(NUM_SIG_INTERVALS, 4);
  // the finder: every 5 s whatever the setting, the round closing just as the next is due
  SignalTest f;
  f.startFinder(0);
  sendPing(f, 0, 3);
  CHECK_EQ(f.step(4999, 3), SignalTest::NOTHING);
  CHECK_EQ(f.step(5000, 3), SignalTest::ROUND_DONE);
  f.endRound(name);
  CHECK_EQ(f.step(5000, 3), SignalTest::PING_DUE);
  // the interval counts from after the send (pinged()'s time), as before
  SignalTest a;
  a.start(100);
  CHECK_EQ(a.step(100, 0), SignalTest::PING_DUE);
  a.pinged(nullptr, 103);  // (the send took 3 ms; it failed)
  CHECK_EQ(a.step(10102, 0), SignalTest::NOTHING);
  CHECK_EQ(a.step(10103, 0), SignalTest::PING_DUE);
  // a board that never calls pinged(): still not again before an interval
  SignalTest b;
  b.start(100);
  CHECK_EQ(b.step(100, 0), SignalTest::PING_DUE);
  CHECK_EQ(b.step(101, 0), SignalTest::NOTHING);
  CHECK_EQ(b.step(10099, 0), SignalTest::NOTHING);
  CHECK_EQ(b.step(10100, 0), SignalTest::PING_DUE);
}

// the board's loop, every `every` ms for `ms`: how many pings went out
static int run(SignalTest& s, uint32_t t0, uint32_t ms, uint32_t every, uint8_t idx, bool send_ok, bool finder) {
  if (finder) s.startFinder(t0); else s.start(t0);
  int pings = 0;
  uint32_t last = 0;
  bool any = false;
  for (uint32_t t = 0; t <= ms; t += every) {
    uint32_t now = t0 + t;
    SignalTest::Step st = s.step(now, idx);
    if (st == SignalTest::PING_DUE) {
      uint32_t gap = finder ? SIG_FINDER_MS : SIG_INTERVALS[idx % NUM_SIG_INTERVALS] * 1000u;
      if (any) CHECK(now - last >= gap);  // never sooner than the interval
      any = true;
      last = now;
      pings++;
      uint8_t tag[4] = {1, 2, 3, (uint8_t)pings};
      s.pinged(send_ok ? tag : nullptr, now);
      // a reply now and then
      if (pings % 3 == 0) { g_heard = {2, -90}; s.onResponse(tag, RIDGE, 8, heard); }
    } else if (st == SignalTest::ROUND_DONE) {
      s.endRound(name);
    } else if (st == SignalTest::STOPPED) {
      CHECK(t > SIG_MAX_RUN_MS);
      break;
    }
  }
  return pings;
}

TEST(signal_test_ping_limits) {
  // 31 minutes of loops: at most one ping per interval, none after 30 minutes
  for (int idx = 0; idx < 4; idx++) {
    for (int ok = 0; ok < 2; ok++) {
      SignalTest s;
      int n = run(s, 777, 31 * 60000, 1, (uint8_t)idx, ok, false);
      uint32_t every = SIG_INTERVALS[idx] * 1000u;
      CHECK(n <= (int)(SIG_MAX_RUN_MS / every) + 1);
      CHECK(n >= (int)(SIG_MAX_RUN_MS / every) - 1);
      CHECK(!s.running);
      CHECK_EQ(s.pings, ok ? n - 1 : 0);  // (failed pings: no rounds; the last one cut off by the stop)
    }
  }
  SignalTest f;
  int n = run(f, 0, 31 * 60000, 1, 0, true, true);
  CHECK(n <= (int)(SIG_MAX_RUN_MS / SIG_FINDER_MS) + 1);
  CHECK(n >= 350);
  CHECK(!f.running && !f.finder);
  // a coarse loop (every 7 ms) and a slow one (every 999 ms): no more, either
  SignalTest c;
  n = run(c, 0xFFFFFFFFu - 600000, 31 * 60000, 7, 0, true, false);  // (across the millis wrap)
  CHECK(n <= 181);
  CHECK(n >= 170);
  SignalTest d;
  n = run(d, 5, 31 * 60000, 999, 1, true, false);
  CHECK(n <= 121);
  // no ping while a round is open, even if the interval has passed: the round ends first
  SignalTest e;
  e.start(0);
  const uint8_t* tag = sendPing(e, 0, 0);
  (void)tag;
  CHECK_EQ(e.step(100000, 0), SignalTest::ROUND_DONE);
  e.endRound(name);
  CHECK_EQ(e.step(100000, 0), SignalTest::PING_DUE);
}

TEST(signal_test_auto_stop) {
  SignalTest s;
  s.start(1000);
  sendPing(s, 1000, 0);
  // exactly 30 minutes: still on; a millisecond more: it stops itself, the open round dropped
  for (uint32_t t = 11000; t < 1000 + SIG_MAX_RUN_MS; t += 10000) {
    if (s.step(t, 0) == SignalTest::ROUND_DONE) s.endRound(name);
    if (s.step(t, 0) == SignalTest::PING_DUE) s.pinged((const uint8_t*)"tag!", t);
  }
  CHECK(s.running);
  CHECK_EQ(s.step(1000 + SIG_MAX_RUN_MS, 0), SignalTest::ROUND_DONE);
  s.endRound(name);
  int pings = s.pings;
  CHECK_EQ(pings, 180);
  uint8_t tag[4] = {7, 7, 7, 7};
  CHECK_EQ(s.step(1000 + SIG_MAX_RUN_MS, 0), SignalTest::PING_DUE);
  s.pinged(tag, 1000 + SIG_MAX_RUN_MS);
  CHECK(s.running);
  CHECK_EQ(s.step(1000 + SIG_MAX_RUN_MS + 1, 0), SignalTest::STOPPED);
  CHECK(!s.running);
  CHECK_EQ(s.pings, pings);  // (the round in flight isn't counted)
  // a reply after the stop: nothing
  g_heard_reads = 0;
  g_heard = {1, -50};
  s.onResponse(tag, RIDGE, 4, heard);
  CHECK_EQ(g_heard_reads, 0);
  CHECK_EQ(s.step(1000 + SIG_MAX_RUN_MS + 5000, 0), SignalTest::NOTHING);
  CHECK_EQ(s.step(1000 + SIG_MAX_RUN_MS + 600000, 0), SignalTest::NOTHING);
  // a restart starts the 30 minutes over
  s.start(5000000);
  CHECK_EQ(s.step(5000000, 0), SignalTest::PING_DUE);
  s.pinged(nullptr, 5000000);
  CHECK_EQ(s.step(5000000 + SIG_MAX_RUN_MS, 2), SignalTest::PING_DUE);
  s.pinged(nullptr, 5000000 + SIG_MAX_RUN_MS);
  CHECK_EQ(s.step(5000000 + SIG_MAX_RUN_MS + 1, 2), SignalTest::STOPPED);
  // stopping by hand drops the round too
  SignalTest h;
  h.start(0);
  const uint8_t* t2 = sendPing(h, 0, 0);
  h.stop();
  CHECK(!h.running);
  g_heard_reads = 0;
  h.onResponse(t2, RIDGE, 4, heard);
  CHECK_EQ(g_heard_reads, 0);
  CHECK_EQ(h.step(6000, 0), SignalTest::NOTHING);
  CHECK_EQ(h.pings, 0);
}

TEST(signal_test_lock) {
  SignalTest s;
  CHECK(!s.toggleLock());  // nothing heard yet
  CHECK(!s.locked);
  s.start(0);
  const uint8_t* tag = sendPing(s, 0, 0);
  reply(s, tag, RIDGE, 5, 5, -60);
  CHECK_EQ(s.step(5000, 0), SignalTest::ROUND_DONE);
  s.endRound(name);
  CHECK(s.toggleLock());
  CHECK(s.locked);
  CHECK_STR(s.lock_name, "Ridge");
  CHECK(memcmp(s.lock_prefix, RIDGE, 8) == 0);
  // locked: the others are counted as heard, but only the target's reply counts
  tag = sendPing(s, 10000, 0);
  g_heard_reads = 0;
  reply(s, tag, TOWER, 9, 9, -40);
  CHECK_EQ(g_heard_reads, 0);  // (not the target: the radio isn't read)
  reply(s, tag, STRANGER, 9, 9, -40);
  CHECK_EQ(s.step(15000, 0), SignalTest::ROUND_DONE);
  SignalTest::Round r = s.endRound(name);
  CHECK(!r.got);
  CHECK(!s.last_ok);
  CHECK_EQ(s.last_heard, 2);
  CHECK(s.toggleLock());  // back to "best"
  CHECK(!s.locked);
}

TEST(signal_test_lock_toggle) {
  SignalTest s;
  s.start(0);
  const uint8_t* tag = sendPing(s, 0, 0);
  reply(s, tag, TOWER, 1, 2, -77);
  CHECK_EQ(s.step(5000, 0), SignalTest::ROUND_DONE);
  s.endRound(name);
  CHECK(s.toggleLock());
  CHECK(s.locked);
  CHECK(s.toggleLock());  // back to "best"
  CHECK(!s.locked);
  CHECK_STR(s.lock_name, "Tower");  // (the name stays, unused)
  // a round with no reply: nothing to lock onto
  tag = sendPing(s, 10000, 0);
  CHECK_EQ(s.step(15000, 0), SignalTest::ROUND_DONE);
  s.endRound(name);
  CHECK(!s.toggleLock());
  CHECK(!s.locked);
  // the target's reply while locked counts, the best of the round otherwise ignored
  tag = sendPing(s, 20000, 0);
  reply(s, tag, TOWER, 4, 4, -70);
  CHECK_EQ(s.step(25000, 0), SignalTest::ROUND_DONE);
  s.endRound(name);
  CHECK(s.toggleLock());
  tag = sendPing(s, 30000, 0);
  reply(s, tag, RIDGE, 9, 9, -40);
  reply(s, tag, TOWER, -6, 1, -95);
  CHECK_EQ(s.step(35000, 0), SignalTest::ROUND_DONE);
  SignalTest::Round r = s.endRound(name);
  CHECK(r.got);
  CHECK(r.link == -6.0f);
  CHECK_STR(s.last_name, "Tower");
  CHECK_EQ(s.last_heard, 2);
}

TEST(signal_test_finder) {
  SignalTest s;
  s.startFinder(0);
  CHECK(s.finder && s.running && !s.locked);
  // the first to answer becomes the one to find
  const uint8_t* tag = sendPing(s, 0, 2);
  reply(s, tag, TOWER, 2, 3, -100);
  CHECK_EQ(s.step(5000, 2), SignalTest::ROUND_DONE);
  SignalTest::Round r = s.endRound(name);
  CHECK(r.got && r.finder);
  CHECK_EQ(r.rssi, -100);
  CHECK_EQ(r.hz, 400 + 20 * 20);  // pitch follows the RSSI: (-100 + 120) x 20 above 400
  CHECK(s.locked);
  CHECK_STR(s.lock_name, "Tower");
  CHECK_EQ(s.last_rssi, -100);
  CHECK_EQ(s.best_rssi, -100);
  CHECK_EQ(s.rssi_n, 1);
  CHECK_EQ(s.trend, 0);  // (too few yet)
  // the others are ignored now
  uint32_t t = 5000;
  auto round = [&](int rssi, const uint8_t* who) {
    CHECK_EQ(s.step(t, 2), SignalTest::PING_DUE);
    uint8_t tg[4] = {1, 1, 1, (uint8_t)t};
    s.pinged(tg, t);
    reply(s, tg, who, 0, 0, rssi);
    t += 5000;
    CHECK_EQ(s.step(t, 2), SignalTest::ROUND_DONE);
    return s.endRound(name);
  };
  r = round(-40, RIDGE);
  CHECK(!r.got);
  CHECK_EQ(s.rssi_n, 1);
  CHECK_EQ(s.last_heard, 1);
  r = round(-98, TOWER);  // 2 before it... only 1: no trend yet
  CHECK_EQ(s.trend, 0);
  CHECK_EQ(s.rssi_n, 2);
  r = round(-95, TOWER);  // average -99: 4 dB up: warmer
  CHECK_EQ(s.trend, 1);
  r = round(-95, TOWER);  // average of 3 (-95 -98 -100 = -97.67): 2.67 up: about the same
  CHECK_EQ(s.trend, 0);
  r = round(-102, TOWER);  // average of 4 (-95 -95 -98 -100 = -97): 5 down: colder
  CHECK_EQ(s.trend, -1);
  CHECK_EQ(s.rssi_n, 4);
  CHECK_EQ(s.rssi_hist[0], -102);
  CHECK_EQ(s.rssi_hist[3], -98);  // (the oldest dropped)
  r = round(-100, TOWER);  // average of -102 -95 -95 -98 = -97.5: 2.5 down: same
  CHECK_EQ(s.trend, 0);
  r = round(-94, TOWER);   // average of -100 -102 -95 -95 = -98: exactly 4 up: warmer
  CHECK_EQ(s.trend, 1);
  r = round(-95, TOWER);   // average of -94 -100 -102 -95 = -97.75: 2.75 up: same
  CHECK_EQ(s.trend, 0);
  CHECK_EQ(s.best_rssi, -94);
  // a no-reply round keeps the trend and the RSSIs
  r = round(-50, STRANGER);
  CHECK(!r.got);
  CHECK_EQ(s.trend, 0);
  CHECK_EQ(s.last_rssi, -95);
  // pitch: clamped to -120 .. -40 dBm; the history to an int8
  r = round(-130, TOWER);
  CHECK_EQ(r.hz, 400);
  CHECK_EQ(s.rssi_hist[0], -128);
  r = round(-20, TOWER);
  CHECK_EQ(r.hz, 2000);
  r = round(200, TOWER);
  CHECK_EQ(s.rssi_hist[0], 127);
  CHECK_EQ(s.best_rssi, 200);
  // the 3 dB either way is strict: exactly 3 is about the same
  SignalTest e;
  e.startFinder(0);
  t = 0;
  auto round2 = [&](int rssi) {
    CHECK_EQ(e.step(t, 0), SignalTest::PING_DUE);
    uint8_t tg[4] = {2, 2, 2, (uint8_t)t};
    e.pinged(tg, t);
    reply(e, tg, RIDGE, 0, 0, rssi);
    t += 5000;
    CHECK_EQ(e.step(t, 0), SignalTest::ROUND_DONE);
    e.endRound(name);
  };
  round2(-100);
  round2(-100);
  round2(-97);   // average -100: 3 up
  CHECK_EQ(e.trend, 0);
  round2(-102);  // average of -97 -100 -100 = -99: 3 down
  CHECK_EQ(e.trend, 0);
  round2(-106);  // average of -102 -97 -100 -100 = -99.75
  CHECK_EQ(e.trend, -1);
  round2(-96);   // average of -106 -102 -97 -100 = -101.25: 5.25 up
  CHECK_EQ(e.trend, 1);
  // a trend needs two replies before this one: one far weaker before isn't enough
  SignalTest g;
  g.startFinder(0);
  t = 0;
  auto round3 = [&](int rssi) {
    CHECK_EQ(g.step(t, 0), SignalTest::PING_DUE);
    uint8_t tg[4] = {3, 3, 3, (uint8_t)t};
    g.pinged(tg, t);
    reply(g, tg, RIDGE, 0, 0, rssi);
    t += 5000;
    CHECK_EQ(g.step(t, 0), SignalTest::ROUND_DONE);
    g.endRound(name);
  };
  round3(-110);
  round3(-80);
  CHECK_EQ(g.trend, 0);
  CHECK_EQ(g.rssi_n, 2);
  round3(-60);  // now: against the average of -80 and -110
  CHECK_EQ(g.trend, 1);
  CHECK_EQ(g.best_rssi, -60);
  // Clear results: the finder's figures start over too (the run and the lock don't)
  g.clear();
  CHECK_EQ(g.best_rssi, -200);
  CHECK_EQ(g.rssi_n, 0);
  CHECK_EQ(g.trend, 0);
  CHECK(g.running && g.finder && g.locked);
  round3(-70);
  round3(-50);
  CHECK_EQ(g.trend, 0);  // (one reply before it, after the clear)
  CHECK_EQ(g.best_rssi, -50);
  // stopping undoes the finder's own lock
  s.stop();
  CHECK(!s.locked && !s.finder && !s.running);
  // a lock set before starting the finder is kept (and its target is the one to find)
  SignalTest u;
  u.start(0);
  tag = sendPing(u, 0, 0);
  reply(u, tag, RIDGE, 1, 1, -80);
  CHECK_EQ(u.step(5000, 0), SignalTest::ROUND_DONE);
  u.endRound(name);
  CHECK(u.toggleLock());
  u.startFinder(6000);
  CHECK(u.locked);
  CHECK_EQ(u.pings, 0);  // (the results cleared)
  tag = sendPing(u, 6000, 0);
  reply(u, tag, TOWER, 1, 1, -60);
  reply(u, tag, RIDGE, 1, 1, -85);
  CHECK_EQ(u.step(11000, 0), SignalTest::ROUND_DONE);
  r = u.endRound(name);
  CHECK_EQ(r.rssi, -85);
  CHECK_STR(u.lock_name, "Ridge");
  u.stop();
  CHECK(u.locked);  // (the user's lock stays)
}

TEST(signal_test_history) {
  SignalTest s;
  s.start(0);
  // 45 rounds: the last 40 kept, oldest first; links clamped to +-127 (dB x4) and rounded
  for (int k = 0; k < 45; k++) {
    uint32_t t = (uint32_t)k * 10000;
    const uint8_t* tag = sendPing(s, t, 0);
    if (k % 5 != 4) reply(s, tag, RIDGE, (float)k - 20.0f + 0.125f, 31.75f, -70);
    CHECK_EQ(s.step(t + 5000, 0), SignalTest::ROUND_DONE);
    s.endRound(name);
  }
  CHECK_EQ(s.hist_n, SIG_HIST);
  CHECK_EQ(s.pings, 45);
  CHECK_EQ(s.replies, 36);
  // k = 5 is first now: (5 - 20 + 0.125) x 4 = -59.5: rounded away from zero
  CHECK_EQ(s.hist[0], -60);
  CHECK_EQ(s.hist[4], SIG_NONE);  // k = 9
  CHECK_EQ(s.hist[39], SIG_NONE);  // k = 44
  CHECK_EQ(s.hist[38], (int)lroundf((43 - 20 + 0.125f) * 4));  // 92.5 -> 93
  // clear: the results go, the run and the lock don't
  s.clear();
  CHECK(s.running);
  CHECK_EQ(s.hist_n, 0);
  CHECK_EQ(s.pings, 0);
  CHECK_EQ(s.replies, 0);
  CHECK(!s.last_ok);
  CHECK_STR(s.last_name, "");
  CHECK_EQ(s.best_rssi, -200);
  // clamping: +-127, a link of -40 dB is -127 (not SIG_NONE)
  SignalTest c;
  c.start(0);
  const uint8_t* tag = sendPing(c, 0, 0);
  reply(c, tag, RIDGE, -40, -32, -70);
  CHECK_EQ(c.step(5000, 0), SignalTest::ROUND_DONE);
  SignalTest::Round r = c.endRound(name);
  CHECK_EQ(c.hist[0], -127);
  CHECK_EQ(r.hz, 500);  // (pitch: -15 dB and below the lowest)
  tag = sendPing(c, 10000, 0);
  reply(c, tag, RIDGE, 40, 31.75f, -70);  // (their side tops out at 31.75 dB: 127 is as high as it gets)
  CHECK_EQ(c.step(15000, 0), SignalTest::ROUND_DONE);
  r = c.endRound(name);
  CHECK_EQ(c.hist[1], 127);
  CHECK_EQ(r.hz, 500 + 25 * 60);  // (+10 dB and above the highest)
}

TEST(signal_test_millis_wrap) {
  SignalTest s;
  uint32_t t0 = 0xFFFFFFFFu - 12000;
  s.start(t0);
  sendPing(s, t0, 1);
  CHECK_EQ(s.secsToNextPing(t0), 15);
  CHECK_EQ(s.secsToNextPing(t0 + 14001), 1);
  CHECK_EQ(s.secsToNextPing(t0 + 15000), 0);
  CHECK_EQ(s.secsToNextPing(t0 + 20000), 0);  // (overdue)
  CHECK_EQ(s.step(t0 + 4999, 1), SignalTest::NOTHING);
  CHECK_EQ(s.step(t0 + 5000, 1), SignalTest::ROUND_DONE);
  s.endRound(name);
  CHECK_EQ(s.step(t0 + 14999, 1), SignalTest::NOTHING);  // (past the wrap)
  CHECK_EQ(s.step(t0 + 15000, 1), SignalTest::PING_DUE);
  s.pinged(nullptr, t0 + 15000);
  CHECK(s.running);
  CHECK_EQ(s.step(t0 + SIG_MAX_RUN_MS, 1), SignalTest::PING_DUE);
  s.pinged(nullptr, t0 + SIG_MAX_RUN_MS);
  CHECK_EQ(s.step(t0 + SIG_MAX_RUN_MS + 1, 1), SignalTest::STOPPED);
}
