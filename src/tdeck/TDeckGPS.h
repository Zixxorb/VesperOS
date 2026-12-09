// The T-Deck Plus's GPS: a u-blox MIA-M10Q (firmware SPG 5.10) on UART, 38400 baud, NMEA out
// (LilyGo: the ESP32 reads pin 44, writes pin 43). The original T-Deck has none: then nothing here
// is shown. It's MeshCore's `sensors` (a SensorManager), as a variant's GPS would be.
//
// - The clock: set from it on a fix (RMC status A), when it's 2 s or more out (backwards too: it's
//   the most trustworthy source there is).
// - Its fix stays here. Adverts carry it only with "Adverts: GPS position" on (off by default):
//   then it's put in sensors.node_lat/lon, which MeshCore's savePrefs() copies into the saved
//   location, so the location set in the app is kept aside first and put back when it's turned off.
// - Off (or in low power mode, unless an SOS is on): the module is put in its backup sleep
//   (UBX-RXM-PMREQ, woken by any byte on its UART). It has no power switch of its own, and the
//   sleep outlives a restart of the ESP32: so looking for it starts with the wake bytes.
// Settings: /vesper_gps (on / off, adverts, the app's location kept aside). The phone app's "gps"
// setting (MeshCore's custom variables) is the same switch.
#pragma once
#include <Arduino.h>
#include <helpers/SensorManager.h>

class TDeckGPS : public SensorManager {
public:
  bool begin() override;
  void loop() override;
  bool isGPSDetected() const override { return _detected; }
  int getNumSettings() const override { return _detected ? 1 : 0; }
  const char* getSettingName(int i) const override { return _detected && i == 0 ? "gps" : NULL; }
  const char* getSettingValue(int i) const override { return _detected && i == 0 ? (_on ? "1" : "0") : NULL; }
  bool setSettingValue(const char* name, const char* value) override;

  // settings
  bool enabled() const { return _on; }
  void setEnabled(bool on);
  bool advertPosition() const { return _adv; }
  void setAdvertPosition(bool on);  // (keeps the app's location aside / puts it back)
  void setHeld(bool held) { _held = held; }
#ifdef VESPER_PM
  void setDuty(bool on);  // the screen off (tdeck-pm): awake for a fix every 5 minutes only
#endif
#ifdef TDECK_SHOT
  void fakeFix(bool on) { _fake = on; }  // debug: a fix at 0,0 kept fresh (testing the coverage log indoors)
#endif
  bool coverageLog() const { return _cov; }  // every packet heard, with the position, on the SD card (ui_gps.inc)
  void setCoverageLog(bool on) { if (on != _cov) { _cov = on; save(); } }  // low power mode: asleep while held (the UI: not during an SOS)

  // what it knows (the fix stays here: see the top)
  bool awake() const { return _awake; }
  bool searching() const { return _detected && _awake && !hasFix(); }
  bool hasFix() const { return _fix_at && millis() - _fix_at < 5000; }
  bool fixFresh(uint32_t max_age_ms) const { return _fix_at && millis() - _fix_at < max_age_ms; }
  unsigned long fixAgeMs() const { return _fix_at ? millis() - _fix_at : 0; }
  bool everFixed() const { return _fix_at != 0; }
  double lat() const { return _lat; }
  double lon() const { return _lon; }
  float altitude() const { return _alt; }
  float hdop() const { return _hdop; }
  uint8_t fixType() const { return _fix_type; }    // 2: 2D, 3: 3D (GSA)
  uint8_t satsUsed() const { return _used; }
  uint8_t satsInView() const { return _view; }    // where the almanac says they are (not all received)
  uint8_t satsHeard() const { return _heard; }    // received: a signal strength given (GSV)
  uint8_t bestSignal() const { return _best; }    // the strongest one's, dB-Hz (0: none)
  unsigned long clockSetAt() const { return _clock_set_at; }  // millis (0: not yet)
  // the clock from the GPS (debug `clock`): the learned delay of the module's sentences (us; n
  // samples, 8+ = in use), the clock's last error against the GPS (us, + = ahead) and corrections
  int32_t sentenceDelayUs() const { return _delay_us; }
  uint32_t sentenceDelaySamples() const { return _delay_n; }
  int32_t clockErrUs() const { return _clock_err_us; }
  uint32_t clockFixes() const { return _clock_fixes; }
  uint32_t bytesIn() const { return _bytes; }      // (debug: is it talking)
  uint32_t sentences() const { return _good; }
  uint32_t badSentences() const { return _bad; }

private:
  void load();
  void save();
  void wake();
  void sleepNow();
  void handle(char* s);
  void gpsTime(uint32_t epoch);
  void loadDelay();
  void saveDelay();
  int64_t _burst_mono = 0, _burst_wall = 0, _last_byte_mono = 0, _last_rmc_mono = 0;
  int32_t _delay_us = 0, _delay_saved_us = 0, _clock_err_us = 0;
  uint32_t _delay_n = 0, _clock_fixes = 0, _err_i = 0;
  int64_t _errs[3] = {0, 0, 0};
  unsigned long _delay_saved_at = 0;
#ifdef VESPER_PM
  bool dutyWindow(unsigned long now);
  bool _duty = false;
  unsigned long _duty_start = 0, _duty_fix = 0, _duty_next = 0;
  uint8_t _duty_fails = 0;  // windows in a row without a fix: the gap grows (5, 10, 20, 30 min)
#endif
  bool _detected = false, _awake = true, _on = true, _adv = false, _held = false, _cov = false, _fake = false;
  double _app_lat = 0, _app_lon = 0;  // the app's location, kept aside while adverts use the GPS
  unsigned long _look_until = 0, _woke_at = 0, _fix_at = 0, _clock_set_at = 0;
  uint8_t _tries = 0;
  double _lat = 0, _lon = 0;
  float _alt = 0, _hdop = 99;
  uint8_t _fix_type = 0, _used = 0, _view = 0, _view_acc = 0, _gga_q = 0;
  uint8_t _heard = 0, _heard_acc = 0, _best = 0, _best_acc = 0;
  char _line[100];
  int _n = 0;
  uint32_t _bytes = 0, _good = 0, _bad = 0;
public:
  void ubxSend(uint8_t cls, uint8_t id, const uint8_t* payload, uint16_t n);  // (debug: gpsubx)
};

void tdeck_clock_line(char* out, int n);  // the debug `clock` answer (TDeckGPS.cpp)
