// PC simulator: the T-Deck Plus's GPS, the same interface as src/tdeck/TDeckGPS.h: SimDevices.h says
// whether there's one, whether it knows where it is, and where. Its settings are kept (/vesper_gps).
#pragma once
#include <Arduino.h>
#include <helpers/SensorManager.h>
#include "SimDevices.h"

class TDeckGPS : public SensorManager {
public:
  bool begin() override;
  void loop() override;
  bool isGPSDetected() const override { return sim_dev.gps; }
  int getNumSettings() const override { return sim_dev.gps ? 1 : 0; }
  const char* getSettingName(int i) const override { return sim_dev.gps && i == 0 ? "gps" : NULL; }
  const char* getSettingValue(int i) const override { return sim_dev.gps && i == 0 ? (_f.on ? "1" : "0") : NULL; }
  bool setSettingValue(const char* name, const char* value) override;

  bool enabled() const { return _f.on; }
  void setEnabled(bool on) { if (on != (bool)_f.on) { _f.on = on; save(); } }
  bool advertPosition() const { return _f.adv; }
  void setAdvertPosition(bool on);  // (keeps the app's location aside / puts it back)
  void setHeld(bool held) { _held = held; }
  void setDuty(bool) {}  // (the fixes 5 minutes apart with the screen off: not simulated)
  bool coverageLog() const { return _f.cov; }
  void setCoverageLog(bool on) { if (on != (bool)_f.cov) { _f.cov = on; save(); } }

  bool awake() const { return sim_dev.gps && _f.on && !_held; }
  bool searching() const { return awake() && !hasFix(); }
  bool hasFix() const { return _fix_at && millis() - _fix_at < 5000; }
  bool fixFresh(uint32_t max_age_ms) const { return _fix_at && millis() - _fix_at < max_age_ms; }
  unsigned long fixAgeMs() const { return _fix_at ? millis() - _fix_at : 0; }
  bool everFixed() const { return _fix_at != 0; }
  double lat() const { return _lat; }
  double lon() const { return _lon; }
  float altitude() const { return _alt; }
  float hdop() const { return hasFix() ? sim_dev.hdop : 99; }
  uint8_t fixType() const { return hasFix() ? sim_dev.gps_type : 1; }
  uint8_t satsUsed() const { return hasFix() ? sim_dev.sats_used : 0; }
  uint8_t satsInView() const { return awake() ? sim_dev.sats_view : 0; }
  uint8_t satsHeard() const { return awake() ? sim_dev.sats_heard : 0; }
  uint8_t bestSignal() const { return awake() ? sim_dev.sats_best : 0; }
  unsigned long clockSetAt() const { return _clock_set_at; }

private:
  void save();
  struct { uint32_t magic; uint8_t on, adv, cov, pad; double app_lat, app_lon; } _f = {0x53504753, 1, 0, 0, 0, 0, 0};
  bool _held = false;
  unsigned long _fix_at = 0, _clock_set_at = 0;
  double _lat = 0, _lon = 0;
  float _alt = 0;
};
