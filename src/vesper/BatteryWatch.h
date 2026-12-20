// Vesper's logic, apart from any screen: the low battery alerts and low power mode coming on by
// itself. The board reads the battery and does what's decided: shows the alert, plays the
// sound, wakes the screen, turns low power mode on.
#pragma once

#include <stdint.h>

namespace vesper {

// Settings > Battery > Low alert: the warning level (0 off); the second, "charge soon" alert
// comes at 10 % (5 % when the first is at 10 %)
constexpr uint8_t BATT_WARN_LEVELS[] = {0, 10, 15, 20, 30};
constexpr int NUM_BATT_WARN = 5;
// Settings > Modes > Low power on at: low power mode on by itself at this % (0: never)
constexpr uint8_t LP_AUTO_LEVELS[] = {0, 10, 15, 20, 30};
constexpr int NUM_LP_AUTO = 5;
constexpr uint32_t BATT_WATCH_EVERY_MS = 10000;

// what check() decided, as bits
enum : uint8_t {
  BATT_LP_ON = 1,      // turn low power mode on (by itself)
  BATT_WARN_CRIT = 2,  // "charge soon": wake the screen, alert, sound, log
  BATT_WARN_LOW = 4,   // "battery low": sound and log now, the alert when the screen is next on
};

class BatteryWatch {
  uint32_t _next = 0;
  uint8_t _level = 0;          // 0 none, 1 low shown or waiting, 2 "charge soon" shown
  bool _lp_note = false;       // low power mode came on by itself: say so when the screen is on
  bool _declined = false;      // low power mode turned off by hand this discharge: not on again
  bool _warn_pending = false;  // the low alert: shown when the screen is next on

public:
  bool due(uint32_t now_ms) {  // every 10 s
    if ((int32_t)(now_ms - _next) < 0) return false;
    _next = now_ms + BATT_WATCH_EVERY_MS;
    return true;
  }
  // on USB (or no reading): re-armed for the next discharge
  void charging() {
    _level = 0;
    _declined = false;
  }
  // on battery (past the first 45 s): what to do at this charge
  uint8_t check(int pct, bool low_power_on, uint8_t lp_auto, uint8_t batt_warn);
  void rearm() { _level = 0; }                // the alert level changed: alerts again
  void lowPowerOffByHand() { _declined = true; }  // (only when it had come on by itself)
  // shown once the screen is on: low power mode's note (not with an alert waiting), the alert
  bool takeLowPowerNote(bool screen_on) {
    if (!_lp_note || !screen_on || _warn_pending) return false;
    _lp_note = false;
    return true;
  }
  bool takeLowAlert(bool screen_on) {
    if (!_warn_pending || !screen_on) return false;
    _warn_pending = false;
    return true;
  }
  int level() const { return _level; }
};

}  // namespace vesper
