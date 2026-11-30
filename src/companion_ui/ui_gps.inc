// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// T-Deck only (VESPER_TDECK): the T-Deck Plus's GPS (src/tdeck/TDeckGPS: the module, the clock,
// adverts): its page (shown only when there is one), its menu (Settings > GPS, or swipe up on the
// page), low power mode (asleep, except during an SOS) and the SOS's location.
#ifdef VESPER_TDECK

#define GPS_SOS_FIX_MS (10UL * 60 * 1000)  // an SOS gives a fix this recent, else the app's location

// main loop
#ifdef TDECK_SHOT
extern "C" void tdeck_heap_log(const char* stage);
extern "C" void tdeck_watch_start();
#endif
void UITask::gpsLoop() {
#ifdef TDECK_SHOT
  { static bool w = false; if (!w) { w = true; tdeck_watch_start(); } }
  static unsigned long next_log = 0;
  if (millis() > next_log && millis() < 120000) { next_log = millis() + 10000; tdeck_heap_log(bluetooth_connected() ? "loop, phone" : "loop"); }
#endif
  sensors.setHeld(lowPower() && _ui_prefs.low_power != 3);  // (an SOS keeps it on: a live position)
}

// the SOS's location: a recent fix, else the one set in the app (false: neither)
bool UITask::gpsSosLocation(double& lat, double& lon) {
  if (sensors.fixFresh(GPS_SOS_FIX_MS)) { lat = sensors.lat(); lon = sensors.lon(); return true; }
  lat = _node_prefs->node_lat;
  lon = _node_prefs->node_lon;
  return lat != 0 || lon != 0;
}

static void gpsAge(char* out, unsigned long ms) {
  unsigned long s = ms / 1000;
  if (s < 60) sprintf(out, "%lus ago", s);
  else if (s < 3600) sprintf(out, "%lum ago", s / 60);
  else sprintf(out, "%luh ago", s / 3600);
}

// The GPS page
int UITask::renderGpsPage(DisplayDriver& display) {
  themeHeader(display, "GPS", getBattMilliVolts());
  char tmp[48];
  // the state, large
  ColorVal c = UIColor::primary_txt;
  if (!sensors.enabled()) { strcpy(tmp, "Off"); c = UIColor::secondary_txt; }
  else if (!sensors.awake()) { strcpy(tmp, "Asleep"); c = UIColor::secondary_txt; }  // (low power mode)
  else if (sensors.hasFix()) { strcpy(tmp, sensors.fixType() == 3 ? "3D fix" : "Fix"); c = THEME_GOOD; }
  else strcpy(tmp, "Searching");
  display.setTextSize(2);
  display.setColor(c);
  display.setCursor(6, 28);
  display.print(tmp);
  display.setTextSize(1);
  display.setColor(UIColor::secondary_txt);
  if (!sensors.enabled()) {
    display.drawTextRightAlign(UI_RX(122), 33, "swipe up: on");
  } else if (!sensors.awake()) {
    display.drawTextRightAlign(UI_RX(122), 33, "low power mode");
  } else {
    sprintf(tmp, "%d used / %d heard", sensors.satsUsed(), sensors.satsHeard());
    display.drawTextRightAlign(UI_RX(122), 33, tmp);
  }
  // the fix (or the last one)
  themeCard(display, 4, 50, UI_W - 8, 36);
  if (sensors.everFixed()) {
    display.setColor(sensors.hasFix() ? UIColor::primary_txt : UIColor::secondary_txt);
    sprintf(tmp, "%.5f, %.5f", sensors.lat(), sensors.lon());
    display.drawTextCentered(UI_CX, 54, tmp);
    display.setColor(UIColor::secondary_txt);
    float hd = sensors.hdop();
    const char* q = hd <= 1.5f ? "good" : (hd <= 3 ? "fair" : "poor");
    if (sensors.hasFix()) sprintf(tmp, "%d ft  -  %s signal", (int)(sensors.altitude() * 3.28084f), q);
    else { char a[16]; gpsAge(a, sensors.fixAgeMs()); sprintf(tmp, "last fix %s", a); }
    display.drawTextCentered(UI_CX, 68, tmp);
  } else {
    display.setColor(UIColor::secondary_txt);
    display.drawTextCentered(UI_CX, 54, "no fix yet");
    if (sensors.enabled() && sensors.awake()) {  // why: what it receives (a fix needs 4 strong, steady)
      int b = sensors.bestSignal();
      const char* q = b == 0 ? "none" : (b < 20 ? "weak" : (b < 30 ? "fair" : "strong"));
      sprintf(tmp, "strongest signal: %s", q);
      display.drawTextCentered(UI_CX, 68, b ? tmp : "no signal: it needs open sky");
    }
  }
  // the clock and adverts
  if (sensors.clockSetAt()) { char a[16]; gpsAge(a, millis() - sensors.clockSetAt()); sprintf(tmp, "Clock: set from GPS %s", a); }
  else strcpy(tmp, "Clock: from GPS at a fix");
  display.drawTextCentered(UI_CX, 92, tmp);
  if (_node_prefs->advert_loc_policy == ADVERT_LOC_NONE) strcpy(tmp, "Adverts: no location (app)");
  else strcpy(tmp, sensors.advertPosition() ? "Adverts: GPS position" : "Adverts: app's location");
  display.drawTextCentered(UI_CX, 104, tmp);
  return sensors.awake() ? 1000 : 30000;
}

// Settings > GPS (and the page's swipe-up menu)
void UITask::buildGpsMenu(MenuScreen& m) {
  m.begin("GPS");
  m.add("GPS", ACT_GPS_TOGGLE, sensors.enabled() ? "On" : "Off");
  m.add("Adverts", ACT_GPS_ADV, sensors.advertPosition() ? "GPS" : "App's");
}

bool UITask::gpsAction(uint8_t act) {
  switch (act) {
    case ACT_GPS_MENU:
      openMenu(MENU_GPS);
      return true;
    case ACT_GPS_TOGGLE:
      sensors.setEnabled(!sensors.enabled());
      board.logEvent(sensors.enabled() ? "GPS on" : "GPS off");
      openMenu(MENU_GPS);
      return true;
    case ACT_GPS_ADV:
      if (!sensors.advertPosition()) {
        sensors.setAdvertPosition(true);
        showAlert(_node_prefs->advert_loc_policy == ADVERT_LOC_NONE ? "Location sharing is off in the app"
                                                                    : "Adverts: your GPS position", 2000);
      } else {
        sensors.setAdvertPosition(false);  // (the app's location put back: saved)
        the_mesh.savePrefs();
        showAlert("Adverts: the app's location", 1500);
      }
      openMenu(MENU_GPS);
      return true;
  }
  return false;
}
#endif  // VESPER_TDECK
