// The GPS (TDeckGPS.h).
#include "target.h"
#include "sim.h"

#define SETTINGS "/vesper_gps"

bool TDeckGPS::begin() {
  auto f = _f;
  if (File file = InternalFS.open(SETTINGS, "r")) if (file.read((uint8_t*)&f, sizeof(f)) == sizeof(f) && f.magic == _f.magic) _f = f;
  return true;
}
void TDeckGPS::save() {
  if (File file = InternalFS.open(SETTINGS, "w")) file.write((const uint8_t*)&_f, sizeof(_f));
}

void TDeckGPS::loop() {
  if (!awake() || !sim_dev.gps_fix || (_fix_at && millis() - _fix_at < 1000)) return;  // (one a second)
  _fix_at = millis() | 1;
  _lat = sim_dev.lat;
  _lon = sim_dev.lon;
  _alt = sim_dev.alt;
  if (_f.adv) { node_lat = _lat; node_lon = _lon; node_altitude = _alt; }
  if (!_clock_set_at) {
    _clock_set_at = _fix_at;
    rtc_clock.setFromGps(simClock());  // (the time is the script's: only "known" changes)
  }
}

bool TDeckGPS::setSettingValue(const char* name, const char* value) {
  if (!sim_dev.gps || strcmp(name, "gps") != 0) return false;
  setEnabled(strcmp(value, "0") != 0);
  return true;
}
void TDeckGPS::setAdvertPosition(bool on) {
  if (on == (bool)_f.adv) return;
  if (on) { _f.app_lat = node_lat; _f.app_lon = node_lon; }
  else { node_lat = _f.app_lat; node_lon = _f.app_lon; }
  _f.adv = on;
  save();
}
