#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): the battery. The charge
// from the voltage (the plain Li-ion curve, and each board's own), the charge shown for the board's
// own battery (while charging: an estimate, since the charger lifts the reading), the charge
// limits, and the battery history (one sample every 15 min, the last 48 h, saved by the board in
// /sf32_batt: these bytes are its format). The board reads the voltage, the charger, the chip
// temperature and the clock, and passes them in.

#include <stddef.h>
#include <stdint.h>

namespace vesper {

// ---- the charge from the voltage ----
// Li-ion open-circuit voltage -> charge, roughly (better than linear at the ends): other nodes'
// batteries, and the SF32's own (scaled)
float lipoPercentF(uint16_t mv);
// The SF32's own charge: 0 % at its low-battery power-off (empty_mv), not at the cell's 3.3 V
float scaledOwnPercentF(uint16_t mv, uint16_t empty_mv);
// The T-Deck's own charge: the share of its running time left before the empty-battery
// power-off (empty_mv, 3.40 V). Measured on a T-Deck's own full discharge (2026-11-22: 4.09 V to
// 3.40 V in 13.0 h, screen mostly off, CPU 80/240 MHz by turns): its cell runs lower than the
// textbook curve, so that curve showed 10 % at 3.62 V with ~6 h still left. Here: 3.60 V ~47 %,
// 3.50 V ~18 %.
float tdeckOwnPercentF(uint16_t mv, uint16_t empty_mv);

// ---- the charge shown for the board's own battery (header, Battery page, warnings, log) ----
// While charging the charger lifts the reading ~0.33 V (measured: 3.87 V on battery read 4.21 V
// minutes after plugging in), so the voltage alone would jump from 60 % to 85+ % on plugging in.
constexpr uint16_t CHG_LIFT_MV = 330;
constexpr float CHG_RATE_PCT_H = 35.0f;      // below 80 %
constexpr float CHG_RATE_TOP_PCT_H = 15.0f;  // 80 % and up (the charger tapers)
constexpr uint32_t CHG_SETTLE_MS = 30UL * 60 * 1000;
// Just after a start on battery the reading sags (the start-up's load: Wi-Fi joining, the radio,
// the screen): 2026-12-10 a T-Deck at ~40 % read ~3.42 V, said "Battery 2%: charge soon", and
// plugged in soon after, climbed from 2 %. For this long after a start the battery history's
// newest % is shown instead (the voltage if there's none).
constexpr uint32_t BATT_SETTLE_MS = 45000UL;
// Settings > Battery > Charge to: the limits, their charger voltage, and the % shown when done
static const uint8_t CHG_LIMITS[] = {100, 90, 80};
static const uint16_t CHG_LIMIT_MV[] = {4200, 4095, 3990};  // on the charger's 15 mV steps
constexpr int NUM_CHG_LIMITS = 3;

typedef float (*OwnPercentFn)(uint16_t mv);  // the board's own charge curve
typedef int (*HistoryPercentFn)();          // the battery history's newest %, -1: none

// The SF32: on battery it's the voltage. Charging, it carries on from the last reading before USB
// and climbs at a realistic pace (charger ~200 mA into 480 mAh, slower near full), pulled up only
// by the voltage minus the lift; 100 % (the limit) only when the charger says it's done. Just after
// unplugging the voltage still reads high: for half an hour it's never shown above what it was.
class ChargeShownSF32 {
public:
  // mv: not 0; charge_state (read only on USB): 1, 2 charging, 3 done; full_pct: the charge limit
  int shown(uint32_t now_ms, uint16_t mv, bool usb, uint8_t charge_state, int full_pct, OwnPercentFn own, HistoryPercentFn history);

private:
  float _est = -1;  // -1: none yet
  uint32_t _last = 0, _unplugged_at = 0;
  bool _was_usb = false;
  bool _settling = false;  // just unplugged (since _unplugged_at): never shown higher
};

// The T-Deck. On battery: the voltage, smoothed (a ~3 min average: the screen, sending and the
// speaker pull it down for a moment, and around 3.5-3.6 V each 10 mV is ~4 %), and not going back
// up by less than 3 % (a load just ended). On USB the cell can't be read, so it's an estimate: from
// the last charge known (before USB, or the battery history's newest sample after a restart),
// climbing at the charger's pace (TP4065B, 500 mA: about 35 %/h, 15 %/h from 80 %, so ~3.5 h from
// empty). Unplugged, it's the voltage again at once (no charger lift in this reading).
class ChargeShownTDeck {
public:
  // mv: not 0; -1: not known (on USB with no history: shown "--")
  int shown(uint32_t now_ms, uint16_t mv, bool usb, int full_pct, OwnPercentFn own, HistoryPercentFn history);

private:
  float _est = -1, _avg_mv = 0;  // -1: none yet
  uint32_t _last = 0;
  bool _was_usb = false;
};

// ---- the battery history ----
constexpr uint32_t BATT_LOG_MAGIC_V1 = 0x53464231;  // "SFB1": percent only
constexpr uint32_t BATT_LOG_MAGIC = 0x53464232;     // "SFB2": + millivolts, chip temperature
constexpr uint8_t BATT_MV_NONE = 0;                 // mv[] code: unknown
constexpr int BATT_TEMP_NONE = -128;
constexpr int BATT_LOG_N = 192;                     // 48 h
constexpr uint32_t BATT_LOG_PERIOD_S = 15 * 60;
constexpr uint8_t BATT_NO_DATA = 0xFF;              // a gap (powered off / no sample)
constexpr uint8_t BATT_ON_USB = 0x80;               // bit 7: on USB power; bits 0..6: percent

// With the clock known, the time spent powered off shows as a gap. Each sample: percent + USB, the
// raw battery voltage (finer than the percent, for power tests) and the chip temperature.
class BatteryHistory {
public:
  typedef int (*ReadFn)(void* into, size_t len);  // the saved history: the bytes read (0: none)
  typedef void (*WriteFn)(const void* from, size_t len);

  // clock_now: the RTC time, 0 if not known
  void begin(ReadFn read, WriteFn write, uint32_t clock_now);
  bool due(uint32_t now_ms) const { return (int32_t)(now_ms - _next) >= 0; }
  // when due(): the next one in 15 min. Then, if there's a sample (the board decides), add() it.
  void wait(uint32_t now_ms) { _next = now_ms + BATT_LOG_PERIOD_S * 1000UL; }
  // a sample: v = percent | BATT_ON_USB; mv (0: not kept); the chip's temperature; saved hourly,
  // on USB every sample (the charge moves fast: a restart there, a flash say, starts its estimate
  // from the newest saved one)
  void add(uint8_t v, uint16_t mv, int temp, bool usb, uint32_t clock_now);
  void save();

  int count() const { return _d.count; }
  // i = 0: oldest kept sample, count()-1: newest
  uint8_t at(int i) const { return _d.s[(_d.head + BATT_LOG_N - _d.count + i) % BATT_LOG_N]; }
  uint16_t mvAt(int i) const;  // 0: unknown
  int tempAt(int i) const { return _d.temp[(_d.head + BATT_LOG_N - _d.count + i) % BATT_LOG_N]; }
  int lastPercent() const;     // the newest sample's %, -1: none

  // % per hour now, from the newest unplugged stretch (up to 12 h): a straight line fitted through
  // the charge worked out from each sample's voltage (own: the board's curve; finer than whole
  // percents). The first half hour after unplugging is left out (the voltage sags off the charger
  // faster than the battery empties). Needs an hour of samples; 0 = not known yet.
  float drainPerHour(OwnPercentFn own) const;

  struct Data {  // the file, byte for byte
    uint32_t magic;
    uint32_t last_t;   // RTC time of the newest sample (0: unknown)
    uint16_t head;     // next slot
    uint16_t count;
    uint8_t s[BATT_LOG_N];
    uint8_t mv[BATT_LOG_N];   // (mV - 2900) / 6 + 1, 0: unknown
    int8_t temp[BATT_LOG_N];  // chip deg C, -128: unknown
  };

private:
  Data _d = {};
  uint32_t _next = 60000;  // first sample a minute after boot (voltage settled)
  uint8_t _unsaved = 0;
  WriteFn _write = nullptr;
  void push(uint8_t v, uint16_t mv = 0, int temp = BATT_TEMP_NONE);
};

static_assert(sizeof(BatteryHistory::Data) == 12 + 3 * BATT_LOG_N, "the saved history's format");

}  // namespace vesper
