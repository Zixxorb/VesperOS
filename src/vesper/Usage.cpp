#include "Usage.h"

#include <string.h>

namespace vesper {

float UsageMeter::tick(uint32_t now, bool usb, CountFn sent) {
  if (usb) {  // charging: nothing counts; unplugged after a real charge, start over
    if (!_usb) { _usb = true; _usb_at = now; }  // (2026-12-20: was now | 1: on an even millisecond a blip cleared the counts)
    _last = now;
    return 0;
  }
  if (_usb) {
    if (now - _usb_at > 60000UL || !_ms) {  // (a blip off and on USB keeps the counts)
      memset(_use, 0, sizeof(_use));
      _ms = 0;
      _tx0 = sent();
    }
    _usb = false;
    _last = now;
  }
  if (!_last) {
    _last = now;
    _tx0 = sent();
    return 0;
  }
  if (now - _last < 200) return 0;  // (often enough: states change slowly)
  float h = (now - _last) / 3600000.0f;  // hours since the last pass
  _last = now;
  _ms += (uint32_t)(h * 3600000.0f);
  return h;
}

void UsageMeter::count(float h, const UseState& s, const UseCurrents& ma, CountFn sent, AirtimeFn airtime) {
  _use[USE_SYSTEM] += ma.system * h;
  _use[USE_LISTEN] += (s.low_gain ? ma.listen_low : ma.listen) * h;
  if (s.gps_awake) _use[USE_GPS] += ma.gps * h;
  if (s.wifi_on) _use[USE_WIFI] += ma.wifi * h;
  if (s.screen_on) {
    float screen = ma.screen_base + ma.screen_per_pct * (s.brightness > 0 ? s.brightness : 80);
    _use[USE_SCREEN] += (screen + ma.screen_cpu) * h;
  } else {
    if (s.tap_wake) _use[USE_TOUCH] += ma.touch * h;
    // the chip awake in the dark: all of it without sleep, while sound plays or the GPS / Wi-Fi
    // hold it awake; with sleep, the share still awake
    bool sleeps = s.can_sleep && !s.sound && !s.gps_awake && !s.wifi_on;
    _use[USE_AWAKE] += ma.awake * (sleeps ? ma.awake_share : 1.0f) * h;
  }
  if (s.bt_on) _use[USE_BT] += (s.bt_linked ? ma.bt_link : ma.bt_adv) * h;
  uint32_t tx = sent();
  if (tx != _tx0) {  // each packet sent: its airtime at full power
    _use[USE_SEND] += (tx - _tx0) * ma.send * (airtime() / 3600000.0f);
    _tx0 = tx;
  }
}

float UsageMeter::total() const {
  float t = 0;
  for (int i = 0; i < USE_N; i++) t += _use[i];
  return t;
}

void UsageMeter::biggestFirst(int order[USE_N]) const {
  for (int i = 0; i < USE_N; i++) order[i] = i;
  for (int i = 1; i < USE_N; i++)  // (an insertion sort: equal parts keep their order)
    for (int j = i; j > 0 && _use[order[j]] > _use[order[j - 1]]; j--) {
      int t = order[j];
      order[j] = order[j - 1];
      order[j - 1] = t;
    }
}

}  // namespace vesper
