// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// T-Deck only (VESPER_TDECK): the T-Deck Plus's GPS (src/tdeck/TDeckGPS: the module, the clock,
// adverts): its page (shown only when there is one), its menu (Settings > GPS, or swipe up on the
// page), low power mode (asleep, except during an SOS) and the SOS's location.
#ifdef VESPER_TDECK

#define GPS_SOS_FIX_MS (10UL * 60 * 1000)  // an SOS gives a fix this recent, else the app's location

// ---- the coverage log (Settings > GPS > Coverage log): /vesper/coverage.csv on the SD card ----
// A row for every packet heard while there's a fix ("rx": its signal, route, type, hops, and who
// it was heard from: a flooded packet's last path entry is the repeater that just sent it, named
// from the contacts; with no hops it's the originator), and a position row every minute ("pos")
// so the places where nothing was heard show too. For a map of where each repeater reaches:
// any tool that reads CSV with lat / lon columns (Google My Maps, QGIS, ...).
#define COVER_POS_MS   60000UL
#define COVER_FIX_MS   10000UL  // a fix older than this: not logged
static uint32_t s_cover_rows = 0;  // this start
static unsigned long s_cover_pos_at = 0;

static void coverName(const uint8_t* hash, int size, char* out, int n) {  // a contact whose key starts so
  out[0] = 0;
  int found = 0;
  ContactInfo c;
  ContactsIterator it = the_mesh.startContactsIterator();
  while (it.hasNext(&the_mesh, c)) {
    if (memcmp(c.id.pub_key, hash, size) != 0) continue;
    bool relay = c.type == ADV_TYPE_REPEATER || c.type == ADV_TYPE_ROOM;
    if (found == 0 || relay) snprintf(out, n, "%s", c.name);  // (a repeater first: they relay)
    found++;
  }
  if (found > 1) strncat(out, " (+more)", n - strlen(out) - 1);  // (a short hash several share)
  for (char* p = out; *p; p++) if (*p == ',' || *p == '"' || *p == '\n' || *p == '\r') *p = ' ';
}

static void coverRow(const char* kind, const mesh::Packet* pkt, float rssi, float snr) {
  char when[24], line[220];
  sdTimeText(rtc_clock.getCurrentTime(), when, sizeof(when));
  int k = snprintf(line, sizeof(line), "%s,%.6f,%.6f,%.0f,%.1f,%u,%s,", when, sensors.lat(), sensors.lon(),
                   sensors.altitude(), sensors.hdop(), (unsigned)sensors.satsUsed(), kind);
  if (pkt) {
    static const char* const TYPES[16] = {"req", "response", "dm", "ack", "advert", "channel", "chan_data",
                                          "anon_req", "path", "trace", "multipart", "control", "t12", "t13",
                                          "t14", "raw"};
    int hops = pkt->getPathHashCount(), size = pkt->getPathHashSize();
    char from[20] = "", name[48] = "";
    if (pkt->isRouteFlood() && hops > 0) {  // the last repeater on its way: the one heard
      const uint8_t* h = pkt->path + (hops - 1) * size;
      for (int i = 0; i < size && i < 8; i++) sprintf(from + 2 * i, "%02x", h[i]);
      coverName(h, size, name, sizeof(name));
    } else if (pkt->isRouteFlood() && pkt->getPayloadType() == PAYLOAD_TYPE_ADVERT && pkt->payload_len >= 32) {
      for (int i = 0; i < 4; i++) sprintf(from + 2 * i, "%02x", pkt->payload[i]);  // (heard straight from the node)
      coverName(pkt->payload, 4, name, sizeof(name));
    } else if (pkt->isRouteFlood()) {
      strcpy(from, "sender");  // straight from whoever sent it (who: encrypted, unknown here)
    }
    snprintf(line + k, sizeof(line) - k, "%.0f,%.2f,%s%s,%s,%d,%s,%s\n", rssi, snr,
             pkt->isRouteFlood() ? "flood" : "direct", pkt->hasTransportCodes() ? "+scope" : "",
             TYPES[pkt->getPayloadType() & 15], hops, from, name);
  } else {
    snprintf(line + k, sizeof(line) - k, ",,,,,,\n");
  }
  sdQueue(SD_BUF_COVER, line);
  s_cover_rows++;
}

// the radio's tap (every frame sent or heard): the heard-repeats tracker's, then the log's
static void coverageTap(bool tx, const uint8_t* bytes, int len) {
  echoRawTap(tx, bytes, len);
  if (tx || len <= 0 || len > 255 || !sensors.coverageLog() || !sensors.fixFresh(COVER_FIX_MS)) return;
  mesh::Packet pkt;
  if (!pkt.readFrom(bytes, (uint8_t)len)) return;
  coverRow("rx", &pkt, radio_driver.getLastRSSI(), radio_driver.getLastSNR());
}

// main loop
#ifdef TDECK_SHOT
extern "C" void tdeck_heap_log(const char* stage);
#endif
#ifdef TDECK_WATCH
extern "C" void tdeck_watch_start();
#endif
void UITask::gpsLoop() {
#ifdef TDECK_WATCH
  { static bool w = false; if (!w) { w = true; tdeck_watch_start(); } }
#endif
#ifdef TDECK_SHOT
  static unsigned long next_log = 0;
  if (millis() > next_log && millis() < 120000) { next_log = millis() + 10000; tdeck_heap_log(bluetooth_connected() ? "loop, phone" : "loop"); }
#endif
  sensors.setHeld(lowPower() && _ui_prefs.low_power != 3);  // (an SOS keeps it on: a live position)
#ifdef VESPER_PM
  // the screen off: the GPS's duty cycle (TDeckGPS.cpp), unless the coverage log or an SOS wants it live
  sensors.setDuty(_display && !_display->isOn() && !sensors.coverageLog() && _sos_state == 0 /* SOS_OFF */);
#endif
  if (radio_driver.raw_tap == echoRawTap) radio_driver.raw_tap = coverageTap;  // (the log's, after the tracker's)
  if (sensors.coverageLog() && sensors.fixFresh(COVER_FIX_MS) && millis() - s_cover_pos_at > COVER_POS_MS) {
    s_cover_pos_at = millis();
    coverRow("pos", nullptr, 0, 0);  // (where nothing may be heard)
  }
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
  m.addSwitch("GPS", ACT_GPS_TOGGLE, sensors.enabled());
  m.add("Position sent", ACT_GPS_ADV, sensors.advertPosition() ? "GPS" : "Phone's");
  char v[16];
  if (!sensors.coverageLog()) strcpy(v, "Off");
  else if (!sdcard::mounted()) strcpy(v, "No card");
  else snprintf(v, sizeof(v), "On: %lu", (unsigned long)s_cover_rows);
  m.add("Coverage log", ACT_GPS_COVER, v);  // packets heard where, on the SD card
}

bool UITask::gpsAction(MenuAct act) {
  switch (act) {
    case ACT_GPS_MENU:
      openMenu(MENU_GPS);
      return true;
    case ACT_GPS_TOGGLE:
      sensors.setEnabled(!sensors.enabled());
      board.logEvent(sensors.enabled() ? "GPS on" : "GPS off");
      openMenu(MENU_GPS);
      return true;
    case ACT_GPS_COVER:
      sensors.setCoverageLog(!sensors.coverageLog());
      if (sensors.coverageLog()) showAlert(sdcard::mounted() ? "Logging to /vesper/coverage.csv" : "Needs an SD card", 2000);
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
    default: break;
  }
  return false;
}
#endif  // VESPER_TDECK
