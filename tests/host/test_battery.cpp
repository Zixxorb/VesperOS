// src/vesper/Battery: the charge curves, each board's charge shown (and its charging estimate),
// the battery history and its saved file.
#include "check.h"

#include <initializer_list>
#include "Battery.h"

#include <math.h>

using namespace vesper;

static bool near(float a, float b, float tol) { return fabsf(a - b) <= tol; }
static int g_hist = -1;
static int history() { return g_hist; }
static float sf32Own(uint16_t mv) { return scaledOwnPercentF(mv, 3550); }
static float tdeckOwn(uint16_t mv) { return tdeckOwnPercentF(mv, 3400); }

TEST(battery_curves) {
  CHECK(lipoPercentF(4300) == 100);
  CHECK(lipoPercentF(4180) == 100);
  CHECK(lipoPercentF(3800) == 52);
  CHECK(near(lipoPercentF(3850), 59, 0.001f));  // halfway between 3800 (52) and 3900 (66)
  CHECK(lipoPercentF(3300) == 0);
  CHECK(lipoPercentF(3000) == 0);
  CHECK(lipoPercentF(0) == 0);
  // the SF32's own: 0 % at its power-off (3550 mV), 100 % full
  CHECK(sf32Own(3550) == 0);
  CHECK(sf32Own(3400) == 0);
  CHECK(sf32Own(4200) == 100);
  CHECK(sf32Own(3800) > 40 && sf32Own(3800) < lipoPercentF(3800));
  // the T-Deck's own (measured): 3.60 V ~47 %, 3.50 V ~18 %, 0 at 3.40 V
  CHECK(tdeckOwn(3600) == 47);
  CHECK(tdeckOwn(3500) == 18);
  CHECK(tdeckOwn(3400) == 0);
  CHECK(tdeckOwn(3399) == 0);
  CHECK(near(tdeckOwn(3425), 3, 0.001f));
  CHECK(tdeckOwn(4150) == 100);
  // the charge limits
  CHECK_EQ(NUM_CHG_LIMITS, 3);
  CHECK_EQ(CHG_LIMITS[2], 80);
  CHECK_EQ(CHG_LIMIT_MV[1], 4095);
}

TEST(battery_shown_sf32) {
  // on battery: the voltage's charge
  ChargeShownSF32 c;
  g_hist = 70;
  CHECK_EQ(c.shown(100000, 3900, false, 0, 100, sf32Own, history), (int)sf32Own(3900));
  CHECK_EQ(c.shown(100000, 0, false, 0, 100, sf32Own, history), 0);  // (no reading)
  // just started (under 45 s), on battery: the history's newest instead of a sagging voltage
  ChargeShownSF32 s;
  CHECK_EQ(s.shown(10000, 3600, false, 0, 100, sf32Own, history), 70);
  g_hist = -1;
  ChargeShownSF32 s2;
  CHECK_EQ(s2.shown(10000, 3900, false, 0, 100, sf32Own, history), (int)sf32Own(3900));
  // started on USB: the history's % (not the voltage less the charger's lift: lower)
  g_hist = 58;
  ChargeShownSF32 u;
  CHECK_EQ(u.shown(100000, 4100, true, 1, 100, sf32Own, history), 58);
  // ... unless the voltage less the lift says more
  ChargeShownSF32 u2;
  CHECK_EQ(u2.shown(100000, 4210, true, 1, 100, sf32Own, history), (int)sf32Own(4210 - CHG_LIFT_MV));
  // charging: 35 %/h below 80
  ChargeShownSF32 v;
  g_hist = 20;
  CHECK_EQ(v.shown(100000, 3700, true, 1, 100, sf32Own, history), 20);
  CHECK_EQ(v.shown(100000 + 1800000, 3700, true, 1, 100, sf32Own, history), 37);  // +17.5 in half an hour
  // above 80: 15 %/h
  ChargeShownSF32 t;
  g_hist = 82;
  CHECK_EQ(t.shown(100000, 3700, true, 1, 100, sf32Own, history), 82);
  CHECK_EQ(t.shown(100000 + 1200000, 3700, true, 1, 100, sf32Own, history), 87);  // (+5 in 20 min)
  // never past the limit less 1 until the charger says done
  ChargeShownSF32 w;
  g_hist = 85;
  CHECK_EQ(w.shown(100000, 3700, true, 1, 90, sf32Own, history), 85);
  CHECK_EQ(w.shown(100000 + 1200000, 3700, true, 1, 90, sf32Own, history), 89);  // (85 + 5: capped at 89)
  CHECK_EQ(w.shown(100000 + 2400000, 3700, true, 1, 90, sf32Own, history), 89);
  CHECK_EQ(w.shown(100000 + 2400001, 3700, true, 3, 90, sf32Own, history), 90);  // done: the limit
  // unplugged: for 30 min never shown above what it was
  CHECK_EQ(w.shown(100000 + 2500001, 4150, false, 0, 90, sf32Own, history), 90);
  CHECK_EQ(w.shown(100000 + 2600000, 3900, false, 0, 90, sf32Own, history), (int)sf32Own(3900));
  CHECK_EQ(w.shown(100000 + 2700000, 4000, false, 0, 90, sf32Own, history), (int)sf32Own(3900));  // (higher: not yet)
  CHECK_EQ(w.shown(100000 + 2500001 + 1800000, 4000, false, 0, 90, sf32Own, history), (int)sf32Own(4000));  // after 30 min: the voltage
  // the first reading off USB on an even millisecond (or 0): held all the same (2026-12-20: it
  // used to skip the half hour, so the high voltage just after unplugging showed)
  for (uint32_t t0 : {200000u, 200001u, 0u, 0xFFFFFFFFu, 0xFFFFFFFEu}) {
    ChargeShownSF32 q;
    g_hist = 85;
    CHECK_EQ(q.shown(t0 - 100000, 3700, true, 3, 90, sf32Own, history), 90);
    CHECK_EQ(q.shown(t0, 4150, false, 0, 90, sf32Own, history), 90);
    CHECK_EQ(q.shown(t0 + 1799999, 4150, false, 0, 90, sf32Own, history), 90);
    CHECK_EQ(q.shown(t0 + 1800000, 4150, false, 0, 90, sf32Own, history), (int)sf32Own(4150));
    CHECK_EQ(q.shown(t0 + 1800001, 4200, false, 0, 90, sf32Own, history), (int)sf32Own(4200));  // (over: the voltage)
    CHECK_EQ(q.shown(t0 + 1800002, 3900, false, 0, 90, sf32Own, history), (int)sf32Own(3900));
    CHECK_EQ(q.shown(t0 + 100, 4100, false, 0, 90, sf32Own, history), (int)sf32Own(4100));  // (49.7 days on: not held again)
  }
  // on battery from the start: the voltage, up or down (nothing to hold)
  ChargeShownSF32 b;
  g_hist = -1;
  CHECK_EQ(b.shown(100000, 3900, false, 0, 90, sf32Own, history), (int)sf32Own(3900));
  CHECK_EQ(b.shown(200000, 4000, false, 0, 90, sf32Own, history), (int)sf32Own(4000));
}

TEST(battery_shown_tdeck) {
  // on USB with nothing known: unknown (-1) until unplugged once
  ChargeShownTDeck c;
  g_hist = -1;
  CHECK_EQ(c.shown(100000, 4300, true, 100, tdeckOwn, history), -1);
  CHECK_EQ(c.shown(200000, 3700, false, 100, tdeckOwn, history), 61);
  // on USB from a known charge: 35 %/h, to the limit
  ChargeShownTDeck u;
  g_hist = 40;
  CHECK_EQ(u.shown(100000, 4300, true, 100, tdeckOwn, history), 40);
  CHECK_EQ(u.shown(100000 + 3600000, 4300, true, 100, tdeckOwn, history), 74);  // (40 + 35 in 0.05 h float steps: just under 75)
  CHECK_EQ(u.shown(100000 + 7200000, 4300, true, 100, tdeckOwn, history), 92);  // (80 at ~5.1 min past; 15 %/h after)
  CHECK_EQ(u.shown(100000 + 30000000, 4300, true, 100, tdeckOwn, history), 100);
  // unplugged: the voltage at once
  CHECK_EQ(u.shown(100000 + 30000001, 3600, false, 100, tdeckOwn, history), 47);
  // smoothed: a short dip pulls the average part way (3 min average), not all the way
  int dip = u.shown(100000 + 30010000, 3500, false, 100, tdeckOwn, history);
  CHECK(dip < 47 && dip > 18);  // (10 s of 3.5 V: the average 3594.7 mV)
  // and back up by less than 3 %: stays down (a load just ended)
  int after = u.shown(100000 + 30020000, 3600, false, 100, tdeckOwn, history);
  CHECK_EQ(after, dip);
  // up again by less than 3 % of what's shown (46.5 after the dip): it stays; more, and it moves,
  // in a step as soon as the average is 3 % up (not all the way at once)
  CHECK_EQ(dip, 46);
  uint32_t t = 100000 + 30020000;
  for (int i = 0; i < 100; i++) { t += 60000; u.shown(t, 3600, false, 100, tdeckOwn, history); }
  CHECK_EQ(u.shown(t, 3600, false, 100, tdeckOwn, history), 46);  // (3600 mV: 47 %)
  for (int i = 0; i < 100; i++) { t += 60000; u.shown(t, 3620, false, 100, tdeckOwn, history); }
  CHECK_EQ(u.shown(t, 3620, false, 100, tdeckOwn, history), 46);  // (3620 mV: 49 %)
  for (int i = 0; i < 100; i++) { t += 60000; u.shown(t, 3640, false, 100, tdeckOwn, history); }
  CHECK_EQ(u.shown(t, 3640, false, 100, tdeckOwn, history), 49);  // (3640 mV: 51 %; moved at 49.5)
}

static uint8_t g_file[700];
static int g_len = 0, g_writes = 0;
static int fileRead(void* into, size_t len) { int n = g_len < (int)len ? g_len : (int)len; memcpy(into, g_file, n); return n; }
static void fileWrite(const void* from, size_t len) { memcpy(g_file, from, len); g_len = (int)len; g_writes++; }
static void noFile() { memset(g_file, 0, sizeof(g_file)); g_len = 0; g_writes = 0; }

TEST(battery_history_samples) {
  noFile();
  BatteryHistory h;
  h.begin(fileRead, fileWrite, 0);
  CHECK_EQ(h.count(), 0);
  CHECK_EQ(h.lastPercent(), -1);
  CHECK(!h.due(59999));  // the first a minute after boot
  CHECK(h.due(60000));
  h.wait(60000);
  CHECK(!h.due(60000 + 899999));
  CHECK(h.due(60000 + 900000));
  // on battery: saved every 4th (hourly)
  h.add(80, 3900, 31, false, 0);
  h.add(79, 3890, 31, false, 0);
  h.add(78, 3880, 31, false, 0);
  CHECK_EQ(g_writes, 0);
  h.add(77, 3870, 31, false, 0);
  CHECK_EQ(g_writes, 1);
  // on USB: every one
  h.add(77 | BATT_ON_USB, 4100, 33, true, 0);
  CHECK_EQ(g_writes, 2);
  CHECK_EQ(h.count(), 5);
  CHECK_EQ(h.at(0), 80);
  CHECK_EQ(h.at(4), 77 | BATT_ON_USB);
  CHECK_EQ(h.lastPercent(), 77);
  // the voltage kept in 6 mV steps (the middle of its step); outside 2900..4423: unknown
  CHECK_EQ(h.mvAt(0), 3900 - (3900 - 2900) % 6 + 3);
  CHECK_EQ(h.tempAt(0), 31);
  h.add(50, 2899, 200, false, 0);
  h.add(50, 2900 + 6 * 254, -200, false, 0);
  CHECK_EQ(h.mvAt(5), 0);
  CHECK_EQ(h.mvAt(6), 0);
  CHECK_EQ(h.tempAt(5), 127);
  CHECK_EQ(h.tempAt(6), -128);
  h.add(BATT_NO_DATA, 0, 0, false, 0);
  CHECK_EQ(h.lastPercent(), 50);  // (a gap: skipped)
  // 48 h kept, the oldest dropped
  for (int i = 0; i < BATT_LOG_N; i++) h.add(10, 3700, 20, false, 0);
  CHECK_EQ(h.count(), BATT_LOG_N);
  CHECK_EQ(h.at(0), 10);
}

TEST(battery_history_restart) {
  noFile();
  BatteryHistory h;
  uint32_t t = 1767225600u;
  h.begin(fileRead, fileWrite, t);
  h.add(60, 3800, 25, false, t);
  h.add(59, 3790, 25, false, t + 900);
  h.save();
  // back after an hour off, the clock known: a gap slot per sample missed (3: 15, 30, 45 min)
  BatteryHistory g;
  g.begin(fileRead, fileWrite, t + 900 + 3600);
  CHECK_EQ(g.count(), 5);
  CHECK_EQ(g.at(1), 59);
  CHECK_EQ(g.at(2), BATT_NO_DATA);
  CHECK_EQ(g.at(4), BATT_NO_DATA);
  // the clock not known: one gap marks the restart
  BatteryHistory k;
  k.begin(fileRead, fileWrite, 0);
  CHECK_EQ(k.count(), 3);
  CHECK_EQ(k.at(2), BATT_NO_DATA);
  // off for days: at most the whole graph
  BatteryHistory m;
  m.begin(fileRead, fileWrite, t + 30 * 86400);
  CHECK_EQ(m.count(), BATT_LOG_N);
  CHECK_EQ(m.at(BATT_LOG_N - 1), BATT_NO_DATA);
  CHECK_EQ(m.lastPercent(), -1);
  m.save();
  CHECK_EQ(g_file[8], 2);  // (192 gaps: once round, the next slot where it was)
  // nothing kept yet: no gap
  noFile();
  BatteryHistory e;
  e.begin(fileRead, fileWrite, 0);
  CHECK_EQ(e.count(), 0);
  CHECK_EQ(g_writes, 0);  // (starting never writes)
}

TEST(battery_history_format) {
  noFile();
  BatteryHistory h;
  h.begin(fileRead, fileWrite, 0);
  h.add(42 | BATT_ON_USB, 4000, -5, true, 1767225600u);
  CHECK_EQ(g_len, 588);
  CHECK(memcmp(g_file, "2BFS", 4) == 0);  // 0x53464232
  uint32_t last_t;
  memcpy(&last_t, g_file + 4, 4);
  CHECK_EQ(last_t, 1767225600u);
  CHECK_EQ(g_file[8], 1);    // head
  CHECK_EQ(g_file[10], 1);   // count
  CHECK_EQ(g_file[12], 42 | BATT_ON_USB);
  CHECK_EQ(g_file[12 + 192], (4000 - 2900) / 6 + 1);
  CHECK_EQ((int8_t)g_file[12 + 384], -5);
  // the older file (SFB1: percents only): its percents kept, voltages and temperatures unknown
  noFile();
  memcpy(g_file, "1BFS", 4);
  g_file[8] = 2;
  g_file[10] = 2;
  g_file[12] = 70;
  g_file[13] = 69;
  g_len = 12 + 192;
  BatteryHistory v;
  v.begin(fileRead, fileWrite, 0);
  CHECK_EQ(v.count(), 3);  // (+ the restart's gap)
  CHECK_EQ(v.at(0), 70);
  CHECK_EQ(v.at(1), 69);
  CHECK_EQ(v.mvAt(0), 0);
  CHECK_EQ(v.tempAt(0), BATT_TEMP_NONE);
  // not ours, cut short, or out of range: empty
  for (int k = 0; k < 4; k++) {
    noFile();
    memcpy(g_file, "2BFS", 4);
    g_file[8] = 1;
    g_file[10] = 1;
    g_file[12] = 55;
    g_len = 588;
    if (k == 0) g_file[0] = 'X';
    if (k == 1) g_len = 587;
    if (k == 2) g_file[8] = 192;   // head
    if (k == 3) g_file[10] = 193;  // count
    BatteryHistory b;
    b.begin(fileRead, fileWrite, 0);
    CHECK_EQ(b.count(), 0);
    CHECK_EQ(b.mvAt(0), 0);
  }
}

TEST(battery_drain_rate) {
  noFile();
  BatteryHistory h;
  h.begin(fileRead, fileWrite, 0);
  CHECK(h.drainPerHour(sf32Own) == 0);
  // on USB, then unplugged (the first half hour still high off the charger: left out), then
  // losing 20 mV an hour (5 mV a sample)
  for (int i = 0; i < 4; i++) h.add(90 | BATT_ON_USB, 4100, 30, true, 0);
  h.add(70, 4060, 30, false, 0);
  h.add(70, 4010, 30, false, 0);
  uint16_t mv = 3950;
  for (int i = 0; i < 4; i++) { h.add(70, mv, 30, false, 0); mv -= 5; }
  CHECK(h.drainPerHour(sf32Own) == 0);  // under an hour after the first half hour off USB
  for (int i = 0; i < 4; i++) { h.add(70, mv, 30, false, 0); mv -= 5; }
  float r = h.drainPerHour(lipoPercentF);
  CHECK(r > 2.0f && r < 3.0f);  // (20 mV an hour near 3.9 V: ~2.6 %/h on the plain curve)
  // a gap ends the stretch
  h.add(BATT_NO_DATA, 0, 0, false, 0);
  CHECK(h.drainPerHour(lipoPercentF) == 0);
  // charging (going up): no drain
  noFile();
  BatteryHistory c;
  c.begin(fileRead, fileWrite, 0);
  mv = 3700;
  for (int i = 0; i < 10; i++) { c.add(50, mv, 30, false, 0); mv += 5; }
  CHECK(c.drainPerHour(lipoPercentF) == 0);
}
