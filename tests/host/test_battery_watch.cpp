// src/vesper/BatteryWatch: the low battery alerts and low power mode on by itself.
#include "check.h"
#include "BatteryWatch.h"

using namespace vesper;

TEST(batt_watch_every_10s) {
  BatteryWatch w;
  CHECK(w.due(0));  // the first at once
  CHECK(!w.due(9999));
  CHECK(w.due(10000));
  CHECK(!w.due(19999));
  CHECK(w.due(25000));
  CHECK(!w.due(34999));
  // across the millis wrap (checked all along, as the main loop does)
  BatteryWatch v;
  CHECK(v.due(0x7FFFFF00u));
  CHECK(v.due(0xFFFFF000u));
  CHECK(!v.due(0xFFFFFFFFu));
  CHECK(!v.due(5000));
  CHECK(v.due(0xFFFFF000u + 10000));
  // (a new one checks at once only in the first 24.8 days: always so at boot)
  BatteryWatch late;
  CHECK(!late.due(0x80000000u));
}

TEST(batt_watch_alerts) {
  // the alert at 20 % (index 3), "charge soon" at 10 %
  BatteryWatch w;
  CHECK_EQ(w.check(50, false, 0, 3), 0);
  CHECK_EQ(w.check(21, false, 0, 3), 0);
  CHECK_EQ(w.check(20, false, 0, 3), BATT_WARN_LOW);
  CHECK_EQ(w.level(), 1);
  CHECK_EQ(w.check(19, false, 0, 3), 0);  // once
  CHECK_EQ(w.check(11, false, 0, 3), 0);
  CHECK_EQ(w.check(10, false, 0, 3), BATT_WARN_CRIT);
  CHECK_EQ(w.level(), 2);
  CHECK_EQ(w.check(3, false, 0, 3), 0);
  // straight to 10 % (the low one never came): only "charge soon"
  BatteryWatch d;
  CHECK_EQ(d.check(9, false, 0, 3), BATT_WARN_CRIT);
  CHECK_EQ(d.check(9, false, 0, 3), 0);
  // the first at 10 %: the second at 5 %
  BatteryWatch t;
  CHECK_EQ(t.check(10, false, 0, 1), BATT_WARN_LOW);
  CHECK_EQ(t.check(6, false, 0, 1), 0);
  CHECK_EQ(t.check(5, false, 0, 1), BATT_WARN_CRIT);
  // at 15 % and 30 %: the second at 10 %
  BatteryWatch f;
  CHECK_EQ(f.check(15, false, 0, 2), BATT_WARN_LOW);
  CHECK_EQ(f.check(10, false, 0, 2), BATT_WARN_CRIT);
  BatteryWatch h;
  CHECK_EQ(h.check(30, false, 0, 4), BATT_WARN_LOW);
  CHECK_EQ(h.check(11, false, 0, 4), 0);
  CHECK_EQ(h.check(10, false, 0, 4), BATT_WARN_CRIT);
  // off: none, even at 0 %
  BatteryWatch o;
  CHECK_EQ(o.check(0, false, 0, 0), 0);
  // out of range settings wrap (as the settings do)
  BatteryWatch r;
  CHECK_EQ(r.check(20, false, 0, 3 + NUM_BATT_WARN), BATT_WARN_LOW);
}

TEST(batt_watch_rearm) {
  BatteryWatch w;
  CHECK_EQ(w.check(20, false, 0, 3), BATT_WARN_LOW);
  w.charging();  // on USB: again next discharge
  CHECK_EQ(w.level(), 0);
  CHECK_EQ(w.check(20, false, 0, 3), BATT_WARN_LOW);
  w.rearm();  // the level changed in Settings: again
  CHECK_EQ(w.check(20, false, 0, 3), BATT_WARN_LOW);
  CHECK_EQ(w.check(10, false, 0, 3), BATT_WARN_CRIT);
  w.rearm();
  CHECK_EQ(w.check(10, false, 0, 3), BATT_WARN_CRIT);
}

TEST(batt_watch_low_power) {
  // on by itself at 15 % (index 2), once
  BatteryWatch w;
  CHECK_EQ(w.check(16, false, 2, 0), 0);
  CHECK_EQ(w.check(15, false, 2, 0), BATT_LP_ON);
  CHECK_EQ(w.check(14, true, 2, 0), 0);  // (on already)
  // turned off by hand: not on again this discharge
  w.lowPowerOffByHand();
  CHECK_EQ(w.check(14, false, 2, 0), 0);
  CHECK_EQ(w.check(5, false, 2, 0), 0);
  w.charging();  // the next discharge
  CHECK_EQ(w.check(14, false, 2, 0), BATT_LP_ON);
  // never (index 0)
  BatteryWatch n;
  CHECK_EQ(n.check(1, false, 0, 0), 0);
  // with an alert in the same pass
  BatteryWatch b;
  CHECK_EQ(b.check(20, false, 4, 3), BATT_LP_ON | BATT_WARN_LOW);
  CHECK_EQ(b.check(30, true, 4, 4), 0);  // (low power on now; the low alert given already)
  CHECK_EQ(b.check(30, false, 4, 4), BATT_LP_ON);  // (off, but not by hand: on again)
  CHECK_EQ(LP_AUTO_LEVELS[4], 30);
  CHECK_EQ(BATT_WARN_LEVELS[3], 20);
}

TEST(batt_watch_shown_later) {
  BatteryWatch w;
  CHECK(!w.takeLowAlert(true));
  CHECK(!w.takeLowPowerNote(true));
  CHECK_EQ(w.check(20, false, 3, 3), BATT_LP_ON | BATT_WARN_LOW);
  // the screen off: both wait
  CHECK(!w.takeLowPowerNote(false));
  CHECK(!w.takeLowAlert(false));
  // on: the alert first; the note not while the alert waits
  CHECK(!w.takeLowPowerNote(true));
  CHECK(w.takeLowAlert(true));
  CHECK(!w.takeLowAlert(true));  // once
  CHECK(w.takeLowPowerNote(true));
  CHECK(!w.takeLowPowerNote(true));
  // "charge soon" is shown at once (the board wakes the screen): nothing waits
  BatteryWatch c;
  CHECK_EQ(c.check(5, false, 0, 3), BATT_WARN_CRIT);
  CHECK(!c.takeLowAlert(true));
}
