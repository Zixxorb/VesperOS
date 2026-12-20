#include "BatteryWatch.h"

namespace vesper {

uint8_t BatteryWatch::check(int pct, bool low_power_on, uint8_t lp_auto, uint8_t batt_warn) {
  uint8_t act = 0;
  // low power mode by itself at the chosen level (once per discharge; not if turned off by hand)
  int lp_at = LP_AUTO_LEVELS[lp_auto % NUM_LP_AUTO];
  if (lp_at && !low_power_on && !_declined && pct <= lp_at) {
    act |= BATT_LP_ON;
    _lp_note = true;
  }
  int warn_pct = BATT_WARN_LEVELS[batt_warn % NUM_BATT_WARN];
  // the second alert (it wakes the screen) at 10 %, or 5 % when the first is at 10 %
  // (0 % is the power-off: 1.5 h after 10 % on the 2026-11-20 run, mostly screen off)
  int crit_pct = warn_pct > 10 ? 10 : 5;
  if (warn_pct == 0) {
    // alerts off (the board still powers itself off when the battery is empty)
  } else if (pct <= crit_pct && _level < 2) {
    _level = 2;
    act |= BATT_WARN_CRIT;
  } else if (pct <= warn_pct && _level < 1) {
    _level = 1;
    _warn_pending = true;
    act |= BATT_WARN_LOW;
  }
  return act;
}

}  // namespace vesper
