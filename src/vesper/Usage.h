// Vesper's logic, apart from any screen: the battery-use estimate (Settings > Battery > Usage).
// Neither board can measure current, so it's the time in each state times a typical current
// for it (each board's table: UseCurrents). Counted in RAM; a reboot or a charge starts over.
// The board says what state it's in and gives its counts; the list is drawn by the screen.
#pragma once

#include <stdint.h>

namespace vesper {

enum UseKind { USE_SCREEN, USE_SYSTEM, USE_LISTEN, USE_SEND, USE_TOUCH, USE_AWAKE, USE_BT, USE_GPS, USE_WIFI, USE_N };
constexpr const char* USE_NAMES[USE_N] = {"Screen", "System", "Radio listen", "Radio send", "Tap to wake", "Kept awake", "Bluetooth", "GPS", "Wi-Fi"};

// typical currents, mA, per board (each board fills in its own)
struct UseCurrents {
  float system;       // the board itself (rails, the chip asleep): always
  float listen, listen_low;  // the radio receiving: boosted gain / normal
  float send;         // the radio sending at full power, for its airtime
  float touch;        // the touch chip scanning with the screen dark (tap to wake)
  float awake;        // the chip awake with the screen dark (no sleep, sound, a radio held on)
  float awake_share;  // with sleep on: the share of dark time it's still awake
  float bt_link, bt_adv;     // Bluetooth: a phone connected / advertising
  float screen_cpu;   // the screen on: the chip running the UI
  float screen_base, screen_per_pct;  // the panel (backlight) at a brightness: base + per %
  float gps;          // the GPS awake and tracking (0: none)
  float wifi;         // Wi-Fi on (0: none)
};

// the board's state for one pass
struct UseState {
  bool screen_on;
  int brightness;   // the screen's brightness now (0: not set yet: 80 counted)
  bool low_gain;    // the radio listening at normal (not boosted) gain
  bool gps_awake, wifi_on;
  bool tap_wake;    // the touch chip scanning in the dark
  bool can_sleep;   // the chip sleeps in the dark (this board, its settings)
  bool sound;       // a sound playing (keeps it awake)
  bool bt_on, bt_linked;
};

class UsageMeter {
public:
  typedef uint32_t (*CountFn)();    // the radio's packets sent so far
  typedef uint32_t (*AirtimeFn)();  // a typical (60-byte) packet's airtime, ms

private:
  float _use[USE_N] = {};
  uint32_t _ms = 0, _tx0 = 0;
  uint32_t _last = 0, _usb_at = 0;
  bool _usb = false;  // on USB since _usb_at

public:
  // each main loop pass: the hours to count now (then call count()), 0: not this pass
  float tick(uint32_t now_ms, bool usb, CountFn sent);
  void count(float h, const UseState& s, const UseCurrents& ma, CountFn sent, AirtimeFn airtime);

  float part(int i) const { return _use[i]; }
  uint32_t countedMs() const { return _ms; }
  float total() const;
  int averageMa(float total) const { return (int)(total / (_ms / 3600000.0f) + 0.5f); }
  int sharePercent(int i, float total) const { return (int)(100.0f * _use[i] / total + 0.5f); }
  void biggestFirst(int order[USE_N]) const;
};

}  // namespace vesper
