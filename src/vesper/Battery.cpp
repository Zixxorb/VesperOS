// The battery: see Battery.h.
#include "Battery.h"

#include <string.h>

namespace vesper {

static float curvePercentF(const uint16_t (*curve)[2], unsigned n, uint16_t mv) {
  if (mv >= curve[0][0]) return 100;
  for (unsigned i = 1; i < n; i++) {
    if (mv >= curve[i][0]) {
      return curve[i][1] + (float)(mv - curve[i][0]) * (curve[i - 1][1] - curve[i][1]) / (curve[i - 1][0] - curve[i][0]);
    }
  }
  return 0;
}

float lipoPercentF(uint16_t mv) {
  static const uint16_t curve[][2] = {{4180, 100}, {4100, 90}, {4000, 79}, {3900, 66}, {3800, 52},
                                      {3750, 42}, {3700, 31}, {3650, 21}, {3600, 13}, {3500, 6}, {3300, 0}};
  return curvePercentF(curve, sizeof(curve) / sizeof(curve[0]), mv);
}

float scaledOwnPercentF(uint16_t mv, uint16_t empty_mv) {
  float empty = lipoPercentF(empty_mv);
  float p = (lipoPercentF(mv) - empty) * 100.0f / (100.0f - empty);
  return p < 0 ? 0 : p;
}

float tdeckOwnPercentF(uint16_t mv, uint16_t empty_mv) {
  const uint16_t curve[][2] = {{4150, 100}, {4050, 97}, {3950, 89}, {3850, 79}, {3800, 71},
                               {3700, 61}, {3650, 52}, {3600, 47}, {3550, 38}, {3500, 18},
                               {3450, 6}, {empty_mv, 0}};
  return curvePercentF(curve, sizeof(curve) / sizeof(curve[0]), mv);
}

int ChargeShownSF32::shown(uint32_t now, uint16_t mv, bool usb, uint8_t st, int full_pct, OwnPercentFn own, HistoryPercentFn history) {
  if (mv == 0) return 0;
  float dt_h = _last ? (now - _last) / 3600000.0f : 0;
  _last = now;
  if (usb) {
    float floor = own(mv > CHG_LIFT_MV ? mv - CHG_LIFT_MV : 0);
    if (_est < 0) {  // started on USB (a restart or a flash while plugged in): from the last % saved,
                     // not the voltage less the charger's lift alone (seen: 22 % for a ~58 % cell)
      int h = history();
      _est = h > floor ? h : floor;
    }
    if (st == 3) _est = floor > full_pct ? floor : full_pct;  // charge done (to the limit, or above it if lowered since)
    else if (st == 1 || st == 2) {
      // after a full charge the charger tops up now and then: stay at the top through it
      float cap = _est >= full_pct ? full_pct : full_pct - 1;
      while (dt_h > 0) {       // (in steps: the pace changes at 80 %)
        float step = dt_h > 0.05f ? 0.05f : dt_h;
        _est += step * (_est < 80 ? CHG_RATE_PCT_H : CHG_RATE_TOP_PCT_H);
        dt_h -= step;
      }
      if (floor > _est) _est = floor;
      if (_est > cap) _est = cap;
    }
  } else {
    if (_est < 0 && now < BATT_SETTLE_MS) {  // just started: not the sagging voltage yet
      int h = history();
      if (h >= 0) { _was_usb = usb; return h; }
    }
    if (_was_usb) { _unplugged_at = now; _settling = true; }  // (2026-12-20: was now | 1, which skipped the hold on an even millisecond)
    float volt = own(mv);
    if (_est >= 0 && _settling && now - _unplugged_at < CHG_SETTLE_MS) { if (volt < _est) _est = volt; }
    else { _est = volt; _settling = false; }
  }
  _was_usb = usb;
  return (int)_est;
}

int ChargeShownTDeck::shown(uint32_t now, uint16_t mv, bool usb, int full_pct, OwnPercentFn own, HistoryPercentFn history) {
  if (mv == 0) return 0;
  float dt_h = _last ? (now - _last) / 3600000.0f : 0;
  _last = now;
  if (usb) {
    if (_est < 0) {
      int h = history();
      // nothing known (a new node, a factory reset, on USB): unknown (-1, shown "--") until it's
      // unplugged once, not a climb from a made-up 0 %
      if (h < 0) { _was_usb = true; return -1; }
      _est = h;
    }
    while (dt_h > 0) {
      float step = dt_h > 0.05f ? 0.05f : dt_h;
      _est += step * (_est < 80 ? CHG_RATE_PCT_H : CHG_RATE_TOP_PCT_H);
      dt_h -= step;
    }
    if (_est > full_pct) _est = full_pct;
    _avg_mv = 0;
  } else {
    if (_est < 0 && now < BATT_SETTLE_MS) {  // just started: not the sagging voltage yet
      int h = history();
      if (h >= 0) { _was_usb = usb; return h; }
    }
    float dt_s = dt_h * 3600.0f;
    if (_was_usb || _avg_mv <= 0) _avg_mv = mv;
    else _avg_mv += (mv - _avg_mv) * (dt_s / (180.0f + dt_s));
    float volt = own((uint16_t)(_avg_mv + 0.5f));
    if (_was_usb || _est < 0 || volt < _est || volt >= _est + 3) _est = volt;
  }
  _was_usb = usb;
  return (int)_est;
}

void BatteryHistory::push(uint8_t v, uint16_t mv, int temp) {
  _d.mv[_d.head] = mv >= 2900 && mv < 2900 + 6 * 254 ? (uint8_t)((mv - 2900) / 6 + 1) : BATT_MV_NONE;
  _d.temp[_d.head] = (int8_t)(temp < -127 ? -128 : (temp > 127 ? 127 : temp));
  _d.s[_d.head] = v;
  _d.head = (_d.head + 1) % BATT_LOG_N;
  if (_d.count < BATT_LOG_N) _d.count++;
}

void BatteryHistory::begin(ReadFn read, WriteFn write, uint32_t now) {
  _write = write;
  memset(&_d, 0, sizeof(_d));
  int n = read ? read(&_d, sizeof(_d)) : 0;
  bool v1 = n >= (int)(12 + BATT_LOG_N) && _d.magic == BATT_LOG_MAGIC_V1;  // the older layout:
  bool ok = (n == (int)sizeof(_d) && _d.magic == BATT_LOG_MAGIC) || v1;    // keep its percents
  if (!ok || _d.head >= BATT_LOG_N || _d.count > BATT_LOG_N) {
    memset(&_d, 0, sizeof(_d));
  }
  if (v1 || !ok) {
    memset(_d.mv, BATT_MV_NONE, sizeof(_d.mv));
    memset(_d.temp, (uint8_t)BATT_TEMP_NONE, sizeof(_d.temp));
  }
  _d.magic = BATT_LOG_MAGIC;
  // time spent off: one gap slot per missed sample (at most the whole graph)
  if (now && _d.last_t && now > _d.last_t) {
    uint32_t missed = (now - _d.last_t) / BATT_LOG_PERIOD_S;
    for (uint32_t i = 1; i < missed && i <= (uint32_t)BATT_LOG_N; i++) push(BATT_NO_DATA);
  } else if (_d.count) {
    push(BATT_NO_DATA);  // unknown how long: one gap marks the reboot
  }
}

void BatteryHistory::add(uint8_t v, uint16_t mv, int temp, bool usb, uint32_t clock_now) {
  push(v, mv, temp);
  _d.last_t = clock_now;
  if (++_unsaved >= (usb ? 1 : 4)) save();
}

void BatteryHistory::save() {
  _unsaved = 0;
  if (_write) _write(&_d, sizeof(_d));
}

uint16_t BatteryHistory::mvAt(int i) const {
  uint8_t c = _d.mv[(_d.head + BATT_LOG_N - _d.count + i) % BATT_LOG_N];
  return c == BATT_MV_NONE ? 0 : 2900 + (c - 1) * 6 + 3;
}

int BatteryHistory::lastPercent() const {
  for (int i = count() - 1; i >= 0; i--) {
    uint8_t v = at(i);
    if (v != BATT_NO_DATA) return v & ~BATT_ON_USB;
  }
  return -1;
}

float BatteryHistory::drainPerHour(OwnPercentFn own) const {
  const int max_n = 12 * 3600 / BATT_LOG_PERIOD_S + 1, skip = 1800 / BATT_LOG_PERIOD_S;
  int end = _d.count;  // samples [start, end) on battery, no gap
  int start = end;
  while (start > 0 && end - start < max_n + skip) {
    uint8_t v = at(start - 1);
    if (v == BATT_NO_DATA || (v & BATT_ON_USB) || mvAt(start - 1) == 0) break;
    start--;
  }
  bool from_usb = start > 0 && at(start - 1) != BATT_NO_DATA && (at(start - 1) & BATT_ON_USB);
  if (from_usb) start += skip;  // just off the charger
  int n = end - start;
  if (n > max_n) { start = end - max_n; n = max_n; }
  if (n < 5) return 0;  // an hour
  // least squares: charge (%) against time (h)
  float sx = 0, sy = 0, sxx = 0, sxy = 0;
  for (int k = 0; k < n; k++) {
    float x = k * BATT_LOG_PERIOD_S / 3600.0f, y = own(mvAt(start + k));
    sx += x; sy += y; sxx += x * x; sxy += x * y;
  }
  float den = n * sxx - sx * sx;
  if (den <= 0) return 0;
  float rate = -(n * sxy - sx * sy) / den;
  return rate > 0.1f ? rate : 0;
}

}  // namespace vesper
