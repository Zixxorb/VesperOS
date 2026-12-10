// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Battery use (Settings > Battery > Usage), both boards: what has used the battery since it was
// unplugged, as shares of the total. Neither board can measure current, so it's an estimate: the
// time in each state times a typical current for it, from each board's table below (a new port
// fills in its own). Counted in RAM from the main loop; a reboot or a charge starts over.

enum UseKind { USE_SCREEN, USE_SYSTEM, USE_LISTEN, USE_SEND, USE_TOUCH, USE_AWAKE, USE_BT, USE_GPS, USE_WIFI, USE_N };
static_assert(USE_N == 9, "UITask::_use holds one count per UseKind (UITask.h)");
static const char* const USE_NAMES[USE_N] = {"Screen", "System", "Radio listen", "Radio send", "Tap to wake", "Kept awake", "Bluetooth", "GPS", "Wi-Fi"};

// typical currents, mA, per board
struct UseCurrents {
  float system;       // the board itself (rails, the chip asleep): always
  float listen, listen_low;  // the SX1262 receiving: boosted gain / normal
  float send;         // the SX1262 sending at full power, for its airtime
  float touch;        // the touch chip scanning with the screen dark (tap to wake)
  float awake;        // the chip awake with the screen dark (no sleep, sound, a radio held on)
  float awake_share;  // with sleep on: the share of dark time it's still awake
  float bt_link, bt_adv;     // Bluetooth: a phone connected / advertising
  float screen_cpu;   // the screen on: the chip running the UI
  float screen_base, screen_per_pct;  // the panel (backlight) at a brightness: base + per %
  float gps;          // the GPS awake and tracking (0: none)
  float wifi;         // Wi-Fi on (0: none)
};
#ifdef VESPER_TDECK
// The T-Deck's: ESTIMATES, not measured yet (datasheet typicals and one whole-day reading: normal
// firmware, GPS on, ~4.1 % of 2000 mAh an hour, ~80 mA with some screen time, 2026-12-05). To be
// calibrated with a USB power meter and the unplugged run's battery log (docs/TODO.md).
// The normal build never sleeps (it slows to 80 MHz: "awake" all the dark time); tdeck_pm
// light-sleeps ~87 % of it on its own (measured 2026-12-07; no setting), except while the GPS or
// Wi-Fi holds it awake.
static const UseCurrents USE_MA = {
  6.0f, 5.3f, 4.6f, 118.0f, 5.0f,
  25.0f, 0.13f,
  3.0f, 1.5f,
  30.0f, 10.0f, 0.5f,
  12.0f, 90.0f,
};
#else
// The SF32's: where we measured (the night battery tests: docs/DEVELOPMENT.md, ~16-17 mA
// overnight, touch scanning ~6 mA, a connected phone <1 mA) the numbers follow those; the
// screen's are a reasonable guess for an AMOLED this size. No GPS, no Wi-Fi.
static const UseCurrents USE_MA = {
  10.0f, 5.3f, 4.6f, 118.0f, 6.0f,
  2.5f, 0.0f,
  0.8f, 0.4f,
  12.0f, 8.0f, 0.55f,
  0.0f, 0.0f,
};
#endif
static float useScreenMa(int brightness) { return USE_MA.screen_base + USE_MA.screen_per_pct * brightness; }

void UITask::usageLoop() {
  unsigned long now = millis();
  bool usb = board.isExternalPowered();
  if (usb) {  // charging: nothing counts; unplugged after a real charge, start over
    if (!_use_usb_at) _use_usb_at = now | 1;
    _use_last = now;
    return;
  }
  if (_use_usb_at) {
    if (now - _use_usb_at > 60000UL || !_use_ms) {  // (a blip off and on USB keeps the counts)
      memset(_use, 0, sizeof(_use));
      _use_ms = 0;
      _use_tx0 = radio_driver.getPacketsSent();
    }
    _use_usb_at = 0;
    _use_last = now;
  }
  if (!_use_last) { _use_last = now; _use_tx0 = radio_driver.getPacketsSent(); return; }
  if (now - _use_last < 200) return;  // (often enough: states change slowly)
  float h = (now - _use_last) / 3600000.0f;  // hours since the last pass
  _use_last = now;
  _use_ms += (uint32_t)(h * 3600000.0f);
  bool on = _display && _display->isOn();
  _use[USE_SYSTEM] += USE_MA.system * h;
  bool low_gain = lowPower() || !(_node_prefs && _node_prefs->rx_boosted_gain);
  _use[USE_LISTEN] += (low_gain ? USE_MA.listen_low : USE_MA.listen) * h;
  // the radios only the T-Deck has: the GPS (asleep in low power mode, except in an SOS), Wi-Fi
  bool gps_awake = false, wifi_on = false;
#ifdef VESPER_TDECK
  gps_awake = sensors.isGPSDetected() && sensors.enabled() && (!lowPower() || sosState() == SOS_ACTIVE);
  wifi_on = tdeck_wifi::connected() || tdeck_wifi::busy() || tdeck_remote::on();
#endif
  if (gps_awake) _use[USE_GPS] += USE_MA.gps * h;
  if (wifi_on) _use[USE_WIFI] += USE_MA.wifi * h;
  if (on) _use[USE_SCREEN] += (useScreenMa(_applied_brightness > 0 ? _applied_brightness : 80) + USE_MA.screen_cpu) * h;
  else {
    if (_ui_prefs.tap_wake) _use[USE_TOUCH] += USE_MA.touch * h;
    // the chip awake in the dark: all of it without sleep (Sleep off, or a board that can't),
    // while sound plays or the GPS / Wi-Fi hold it awake; with sleep, the share still awake
#ifdef VESPER_TDECK
  #ifdef VESPER_PM
    bool can_sleep = true;   // (tdeck_pm: light sleep whenever the screen's been dark 5 s, on battery)
  #else
    bool can_sleep = false;  // (the normal build never sleeps)
  #endif
#else
    bool can_sleep = _ui_prefs.power_save && board.sleepSupported();  // (the SF32: Settings > Battery > Sleep)
#endif
    bool sleeps = can_sleep && !sound.running() && !gps_awake && !wifi_on;
    _use[USE_AWAKE] += USE_MA.awake * (sleeps ? USE_MA.awake_share : 1.0f) * h;
  }
  if (isBluetoothEnabled()) _use[USE_BT] += (hasConnection() ? USE_MA.bt_link : USE_MA.bt_adv) * h;
  uint32_t tx = radio_driver.getPacketsSent();
  if (tx != _use_tx0) {  // each packet sent: its airtime at full power (a typical 60-byte packet)
    _use[USE_SEND] += (tx - _use_tx0) * USE_MA.send * (radio_driver.getEstAirtimeFor(60) / 3600000.0f);
    _use_tx0 = tx;
  }
}

// the Usage list: how long, the estimated average draw, then each part, biggest first
void UITask::buildUsageMenu(MenuScreen& m) {
  char v[16];
  m.begin("Battery use");
  float total = 0;
  for (int i = 0; i < USE_N; i++) total += _use[i];
  if (board.isExternalPowered() || _use_ms < 60000UL || total <= 0) {
    m.add(board.isExternalPowered() ? "Charging now" : "Counting...", ACT_INFO);
    m.add("Shows use since unplug", ACT_INFO);
    m.add("Back", ACT_MENU_BACK);
    return;
  }
  unsigned long mins = _use_ms / 60000UL;
  if (mins >= 60) sprintf(v, "%luh %02lum", mins / 60, mins % 60); else sprintf(v, "%lu min", mins);
  m.add("Since unplug", ACT_INFO, v);
  sprintf(v, "~%d mA", (int)(total / (_use_ms / 3600000.0f) + 0.5f));
  m.add("Average", ACT_INFO, v);
  int order[USE_N];
  for (int i = 0; i < USE_N; i++) order[i] = i;
  for (int i = 1; i < USE_N; i++)  // biggest first
    for (int j = i; j > 0 && _use[order[j]] > _use[order[j - 1]]; j--) { int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t; }
  for (int k = 0; k < USE_N; k++) {
    int i = order[k];
    int pct = (int)(100.0f * _use[i] / total + 0.5f);
    if (_use[i] <= 0) continue;
    if (pct < 1) strcpy(v, "<1%"); else sprintf(v, "%d%%", pct);
    m.add(USE_NAMES[i], ACT_INFO, v);
  }
  m.add("Back", ACT_MENU_BACK);
}
