// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Battery use (Settings > Battery > Usage), both boards: what has used the battery since it was
// unplugged, as shares of the total. Neither board can measure current, so it's an estimate: the
// time in each state times a typical current for it, from each board's table below (a new port
// fills in its own). The counting is Vesper's logic (src/vesper/Usage, with its tests); here, the
// board's side: its currents, its state each pass, and the list.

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
static uint32_t usePacketsSent() { return radio_driver.getPacketsSent(); }
static uint32_t useAirtime60() { return radio_driver.getEstAirtimeFor(60); }  // (a typical 60-byte packet)

void UITask::usageLoop() {
  float h = _usage.tick(millis(), board.isExternalPowered(), usePacketsSent);
  if (h <= 0) return;
  UseState s;
  s.screen_on = _display && _display->isOn();
  s.brightness = _applied_brightness;
  s.low_gain = lowPower() || !(_node_prefs && _node_prefs->rx_boosted_gain);
  // the radios only the T-Deck has: the GPS (asleep in low power mode, except in an SOS), Wi-Fi
  s.gps_awake = false;
  s.wifi_on = false;
#ifdef VESPER_TDECK
  s.gps_awake = sensors.isGPSDetected() && sensors.enabled() && (!lowPower() || sosState() == SOS_ACTIVE);
  s.wifi_on = tdeck_wifi::connected() || tdeck_wifi::busy() || tdeck_remote::on();
#endif
  s.tap_wake = _ui_prefs.tap_wake;
#ifdef VESPER_TDECK
  #ifdef VESPER_PM
  s.can_sleep = true;   // (tdeck_pm: light sleep whenever the screen's been dark 5 s, on battery)
  #else
  s.can_sleep = false;  // (the normal build never sleeps)
  #endif
#else
  s.can_sleep = _ui_prefs.power_save && board.sleepSupported();  // (the SF32: Settings > Battery > Sleep)
#endif
  s.sound = sound.running();
  s.bt_on = isBluetoothEnabled();
  s.bt_linked = s.bt_on && hasConnection();
  _usage.count(h, s, USE_MA, usePacketsSent, useAirtime60);
}

// the Usage list: how long, the estimated average draw, then each part, biggest first
void UITask::buildUsageMenu(MenuScreen& m) {
  char v[16];
  m.begin("Battery use");
  float total = _usage.total();
  if (board.isExternalPowered() || _usage.countedMs() < 60000UL || total <= 0) {
    m.add(board.isExternalPowered() ? "Charging now" : "Counting...", ACT_INFO);
    m.add("Counts once unplugged", ACT_INFO);
    m.add("Back", ACT_MENU_BACK);
    return;
  }
  unsigned long mins = _usage.countedMs() / 60000UL;
  if (mins >= 60) sprintf(v, "%luh %02lum", mins / 60, mins % 60); else sprintf(v, "%lu min", mins);
  m.add("Since unplug", ACT_INFO, v);
  sprintf(v, "~%d mA", _usage.averageMa(total));
  m.add("Average", ACT_INFO, v);
  int order[USE_N];
  _usage.biggestFirst(order);
  for (int k = 0; k < USE_N; k++) {
    int i = order[k];
    int pct = _usage.sharePercent(i, total);
    if (_usage.part(i) <= 0) continue;
    if (pct < 1) strcpy(v, "<1%"); else sprintf(v, "%d%%", pct);
    m.add(USE_NAMES[i], ACT_INFO, v);
  }
  m.add("Back", ACT_MENU_BACK);
}
