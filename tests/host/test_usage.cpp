// src/vesper/Usage: the battery-use estimate.
#include "check.h"

#include <initializer_list>
#include "Usage.h"

#include <math.h>

using namespace vesper;

static uint32_t g_sent = 0, g_air = 100, g_sent_reads = 0;
static uint32_t sent() { g_sent_reads++; return g_sent; }
static uint32_t air() { return g_air; }
static const UseCurrents MA = {10, 5, 4, 120, 6, 25, 0.2f, 3, 1.5f, 12, 8, 0.5f, 30, 90};
static bool near(float a, float b) { return fabsf(a - b) <= 1e-4f * (fabsf(b) + 1); }

static UseState dark() {
  UseState s = {};
  s.screen_on = false;
  s.brightness = 50;
  return s;
}

TEST(usage_counting) {
  g_sent = 0;
  UsageMeter u;
  CHECK(u.tick(1000, false, sent) == 0);  // the first pass: the start
  CHECK(u.tick(1199, false, sent) == 0);  // (at most 5 a second)
  float h = u.tick(1000 + 3600000, false, sent);
  CHECK(near(h, 1.0f));
  CHECK_EQ(u.countedMs(), 3600000u);
  UseState s = dark();
  s.low_gain = true;
  s.tap_wake = true;
  s.bt_on = true;
  s.bt_linked = false;
  u.count(h, s, MA, sent, air);
  CHECK(near(u.part(USE_SYSTEM), 10));
  CHECK(near(u.part(USE_LISTEN), 4));    // (normal gain)
  CHECK(near(u.part(USE_TOUCH), 6));
  CHECK(near(u.part(USE_AWAKE), 25));    // (no sleep: all the dark time)
  CHECK(near(u.part(USE_BT), 1.5f));     // (advertising)
  CHECK(u.part(USE_SCREEN) == 0);
  CHECK(u.part(USE_GPS) == 0);
  CHECK(u.part(USE_SEND) == 0);
  CHECK(near(u.total(), 46.5f));
  CHECK_EQ(u.averageMa(u.total()), 47);  // (46.5 over an hour, rounded)
  // the screen on at 50 %: 8 + 0.5 x 50, + the UI's 12
  UseState on = dark();
  on.screen_on = true;
  on.brightness = 50;
  on.bt_on = true;
  on.bt_linked = true;
  h = u.tick(1000 + 2 * 3600000, false, sent);
  u.count(h, on, MA, sent, air);
  CHECK(near(u.part(USE_SCREEN), 45));
  CHECK(near(u.part(USE_LISTEN), 9));  // (boosted)
  CHECK(near(u.part(USE_BT), 4.5f));
  CHECK(near(u.part(USE_TOUCH), 6));   // (the screen on: no tap-to-wake count)
  // brightness not set yet: 80 counted
  UseState d = on;
  d.brightness = -1;
  h = u.tick(1000 + 3 * 3600000, false, sent);
  u.count(h, d, MA, sent, air);
  CHECK(near(u.part(USE_SCREEN), 45 + 60));
  d.brightness = 0;  // (0 too)
  h = u.tick(1000 + 4 * 3600000, false, sent);
  u.count(h, d, MA, sent, air);
  CHECK(near(u.part(USE_SCREEN), 45 + 60 + 60));
}

TEST(usage_packets_from_the_start) {
  // packets sent before counting began aren't counted
  g_sent = 7;
  g_air = 360;
  UsageMeter u;
  u.tick(1000, false, sent);
  u.count(u.tick(1000 + 3600000, false, sent), dark(), MA, sent, air);
  CHECK(u.part(USE_SEND) == 0);
  // nor those sent while charging, when nothing had been counted yet (a short time on USB too)
  g_sent = 3;
  UsageMeter c;
  c.tick(1000, true, sent);
  g_sent = 9;
  CHECK(c.tick(2000, false, sent) == 0);
  c.count(c.tick(2000 + 3600000, false, sent), dark(), MA, sent, air);
  CHECK(c.part(USE_SEND) == 0);
  g_sent = 10;
  c.count(c.tick(2000 + 3601000, false, sent), dark(), MA, sent, air);
  CHECK(near(c.part(USE_SEND), 120 * (360 / 3600000.0f)));
}

TEST(usage_sleep_and_radios) {
  g_sent = 0;
  UsageMeter u;
  u.tick(0 + 5, false, sent);
  UseState s = dark();
  s.can_sleep = true;
  float h = u.tick(5 + 3600000, false, sent);
  u.count(h, s, MA, sent, air);
  CHECK(near(u.part(USE_AWAKE), 25 * 0.2f));  // asleep most of the dark time
  CHECK(u.part(USE_TOUCH) == 0);  // (tap to wake off)
  CHECK(u.part(USE_BT) == 0);     // (Bluetooth off)
  // a sound, the GPS or Wi-Fi keep it awake
  for (int k = 0; k < 3; k++) {
    UsageMeter v;
    v.tick(5, false, sent);
    UseState t = s;
    if (k == 0) t.sound = true;
    if (k == 1) t.gps_awake = true;
    if (k == 2) t.wifi_on = true;
    v.count(v.tick(5 + 3600000, false, sent), t, MA, sent, air);
    CHECK(near(v.part(USE_AWAKE), 25));
    CHECK(near(v.part(USE_GPS), k == 1 ? 30 : 0));
    CHECK(near(v.part(USE_WIFI), k == 2 ? 90 : 0));
  }
  // packets sent: each its airtime at full power
  g_sent = 10;
  g_air = 360;  // ms
  h = u.tick(5 + 3600000 + 1000, false, sent);
  u.count(h, s, MA, sent, air);
  CHECK(near(u.part(USE_SEND), 10 * 120 * (360 / 3600000.0f)));
  u.count(u.tick(5 + 3600000 + 2000, false, sent), s, MA, sent, air);
  CHECK(near(u.part(USE_SEND), 10 * 120 * (360 / 3600000.0f)));  // (no new ones)
}

TEST(usage_usb) {
  g_sent = 0;
  UsageMeter u;
  u.tick(1000, false, sent);
  u.count(u.tick(1000 + 3600000, false, sent), dark(), MA, sent, air);
  CHECK(u.total() > 0);
  // on USB: nothing counts
  CHECK(u.tick(1000 + 3600000 + 500, true, sent) == 0);
  CHECK(u.tick(1000 + 7200000, true, sent) == 0);
  float before = u.total();
  // a blip (under a minute on USB): the counts kept, counting goes on
  UsageMeter b;
  b.tick(1000, false, sent);
  b.count(b.tick(1000 + 3600000, false, sent), dark(), MA, sent, air);
  b.tick(1000 + 3600000 + 1000, true, sent);
  CHECK(b.tick(1000 + 3600000 + 30000, false, sent) == 0);
  CHECK(near(b.total(), before));
  CHECK_EQ(b.countedMs(), 3600000u);
  // unplugged after a real charge: start over (and the packets sent until now not counted)
  g_sent = 50;
  uint32_t reads = g_sent_reads;
  CHECK(u.tick(1000 + 7200000 + 1000, false, sent) == 0);
  CHECK_EQ(g_sent_reads, reads + 1);
  CHECK(u.total() == 0);
  CHECK_EQ(u.countedMs(), 0u);
  u.count(u.tick(1000 + 7200000 + 1000 + 3600000, false, sent), dark(), MA, sent, air);
  CHECK(u.part(USE_SEND) == 0);
  // a blip seen on and off within one even millisecond: kept too (2026-12-20: the moment was
  // now | 1, so now - it wrapped and it started over)
  for (uint32_t t : {3602000u, 3602001u}) {
    UsageMeter e;
    e.tick(1000, false, sent);
    e.count(e.tick(1000 + 3600000, false, sent), dark(), MA, sent, air);
    e.tick(t, true, sent);
    e.tick(t, false, sent);
    CHECK(near(e.total(), before));
    CHECK_EQ(e.countedMs(), 3600000u);
  }
  // plugged in before anything was counted: starts over even after a blip
  UsageMeter z;
  z.tick(1000, true, sent);
  CHECK(z.tick(2000, false, sent) == 0);
  CHECK_EQ(z.countedMs(), 0u);
}

TEST(usage_list_order) {
  g_sent = 0;
  UsageMeter u;
  u.tick(1000, false, sent);
  UseState s = dark();
  s.tap_wake = true;
  s.bt_on = true;
  u.count(u.tick(1000 + 3600000, false, sent), s, MA, sent, air);
  int order[USE_N];
  u.biggestFirst(order);
  CHECK_EQ(order[0], USE_AWAKE);   // 25
  CHECK_EQ(order[1], USE_SYSTEM);  // 10
  CHECK_EQ(order[2], USE_TOUCH);   // 6
  CHECK_EQ(order[3], USE_LISTEN);  // 5
  CHECK_EQ(order[4], USE_BT);      // 1.5
  CHECK_EQ(order[5], USE_SCREEN);  // the zeros in their own order
  CHECK_EQ(order[6], USE_SEND);
  CHECK_EQ(order[7], USE_GPS);
  CHECK_EQ(order[8], USE_WIFI);
  float t = u.total();
  CHECK_EQ(u.sharePercent(USE_AWAKE, t), 53);  // 25 / 47.5
  CHECK_EQ(u.sharePercent(USE_BT, t), 3);
  CHECK(strcmp(USE_NAMES[USE_TOUCH], "Tap to wake") == 0);
  CHECK(strcmp(USE_NAMES[USE_WIFI], "Wi-Fi") == 0);
}
