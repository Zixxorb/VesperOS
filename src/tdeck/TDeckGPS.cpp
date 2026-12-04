// The T-Deck Plus's GPS (u-blox MIA-M10Q): see TDeckGPS.h.
#include "TDeckGPS.h"
#include <SPIFFS.h>  // (LittleFS: tdeck_platform.h)
#include "target.h"

#define GPS_RX_PIN   44     // the ESP32 reads the module's TX here (LilyGo: BOARD_GPS_RX_PIN... seen from the module)
#define GPS_TX_PIN   43
#define GPS_BAUD     38400  // the M10's rate on the T-Deck Plus (seen: NMEA at 38400, nothing at 9600)
#define SETTINGS     "/vesper_gps"
#define MAGIC        0x31504756  // "VGP1"
#define LOOK_MS      3000   // listening for it after the wake bytes
#define FIX_KEEP_MS  (10UL * 60 * 1000)  // a fix this old still goes in adverts (none since: the last one)

#ifdef TDECK_SHOT
  #define GPS_LOG(...) Serial.printf(__VA_ARGS__)
#else
  #define GPS_LOG(...)
#endif

struct GpsFile {
  uint32_t magic;
  uint8_t on, adv, cov, _pad;  // (cov: was padding, 0 in older files: off)
  double app_lat, app_lon;
};

void TDeckGPS::load() {
  GpsFile f = {};
  File file = SPIFFS.open(SETTINGS, "r");
  if (file) {
    if (file.read((uint8_t*)&f, sizeof(f)) == sizeof(f) && f.magic == MAGIC) {
      _on = f.on;
      _adv = f.adv;
      _cov = f.cov;
      _app_lat = f.app_lat;
      _app_lon = f.app_lon;
    }
    file.close();
  }
}

void TDeckGPS::save() {
  GpsFile f = {};
  f.magic = MAGIC;
  f.on = _on;
  f.adv = _adv;
  f.cov = _cov;
  f.app_lat = _app_lat;
  f.app_lon = _app_lon;
  File file = SPIFFS.open(SETTINGS, "w");
  if (file) { file.write((const uint8_t*)&f, sizeof(f)); file.close(); }
}

#ifdef TDECK_SHOT
extern "C" void tdeck_heap_log(const char* stage);
#endif
bool TDeckGPS::begin() {
#ifdef TDECK_SHOT
  tdeck_heap_log("before GPS");
#endif
  load();
  Serial1.setRxBufferSize(2048);  // (a busy moment: the SD card, a slide) must not lose sentences
  Serial1.begin(GPS_BAUD, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);
  wake();  // (asleep since before a restart, it would say nothing)
  _look_until = millis() + LOOK_MS;
  _tries = 1;
#ifdef TDECK_SHOT
  tdeck_heap_log("after GPS");
#endif
  return true;
}

// a UBX message (u-blox's binary protocol: sync B5 62, class, id, length, payload, Fletcher checksum)
void TDeckGPS::ubxSend(uint8_t cls, uint8_t id, const uint8_t* payload, uint16_t n) {
  uint8_t h[6] = {0xB5, 0x62, cls, id, (uint8_t)n, (uint8_t)(n >> 8)};
  uint8_t a = 0, b = 0;
  for (int i = 2; i < 6; i++) { a += h[i]; b += a; }
  for (int i = 0; i < n; i++) { a += payload[i]; b += a; }
  uint8_t ck[2] = {a, b};
  Serial1.write(h, 6);
  if (n) Serial1.write(payload, n);
  Serial1.write(ck, 2);
}

// (Tried 2026-12-04: the M10's power save mode, 1 Hz cyclic tracking (CFG-PM-OPERATEMODE 2),
// ~4-5 mA less by u-blox's figures. Indoors it lost its fix after ~40 s and didn't get it back in 5
// minutes (no satellites heard at all); back to full power it searched again. Not used.)

// any byte on its UART wakes it from the backup sleep (the wake source sleepNow asks for)
void TDeckGPS::wake() {
  static const uint8_t ff[16] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  Serial1.write(ff, sizeof(ff));
  _awake = true;
  _woke_at = millis();
}

// UBX-RXM-PMREQ (0x02 0x41), version 0: duration 0 (until woken), flags: backup, wake: UART RX
void TDeckGPS::sleepNow() {
  uint8_t m[8 + 16] = {0xB5, 0x62, 0x02, 0x41, 16, 0};
  uint8_t* p = m + 6;
  memset(p, 0, 16);
  p[8] = 0x02;   // flags: backup
  p[12] = 0x08;  // wakeupSources: uartrx
  uint8_t a = 0, b = 0;
  for (int i = 2; i < 6 + 16; i++) { a += m[i]; b += a; }
  m[22] = a;
  m[23] = b;
  Serial1.write(m, sizeof(m));
  Serial1.flush();
  _awake = false;
  _n = 0;
  GPS_LOG("gps: asleep\n");
}

void TDeckGPS::setEnabled(bool on) {
  if (on == _on) return;
  _on = on;
  save();
}

void TDeckGPS::setAdvertPosition(bool on) {
  if (on == _adv) return;
  if (on) {  // the app's location kept aside (MeshCore's savePrefs() would take the GPS's into its place)
    _app_lat = node_lat;
    _app_lon = node_lon;
  } else {   // and put back (the UI saves MeshCore's settings after this)
    node_lat = _app_lat;
    node_lon = _app_lon;
  }
  _adv = on;
  save();
}

bool TDeckGPS::setSettingValue(const char* name, const char* value) {
  if (!_detected || strcmp(name, "gps") != 0) return false;
  setEnabled(strcmp(value, "0") != 0);
  return true;
}

// days since 1970-01-01 (Howard Hinnant's days_from_civil)
static long daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  long era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (long)doe - 719468;
}

static double nmeaDeg(const char* v, const char* hemi) {  // ddmm.mmmm / dddmm.mmmm
  double x = strtod(v, NULL);
  int deg = (int)(x / 100);
  double d = deg + (x - deg * 100) / 60.0;
  return (*hemi == 'S' || *hemi == 'W') ? -d : d;
}

// one NMEA sentence ("$...*hh", no line end)
void TDeckGPS::handle(char* s) {
  char* star = strrchr(s, '*');
  if (s[0] != '$' || !star || strlen(star) < 3) { _bad++; return; }
  uint8_t sum = 0;
  for (char* c = s + 1; c < star; c++) sum ^= (uint8_t)*c;
  if (sum != (uint8_t)strtol(star + 1, NULL, 16)) { _bad++; return; }
  *star = 0;
  _good++;
  if (!_detected) {
    _detected = true;
    GPS_LOG("gps: found%s\n", _tries > 1 ? " (woken)" : "");
  }
  char* f[24];
  int nf = 0;
  for (char* p = s; nf < 24;) {  // the fields (empty ones too)
    f[nf++] = p;
    char* c = strchr(p, ',');
    if (!c) break;
    *c = 0;
    p = c + 1;
  }
  if (strlen(f[0]) != 6) return;
  const char* type = f[0] + 3;
  if (strcmp(type, "RMC") == 0 && nf >= 10) {
    _view = _view_acc;  // (the satellites in view, and heard: the previous second's GSVs)
    _view_acc = 0;
    _heard = _heard_acc;
    _heard_acc = 0;
    _best = _best_acc;
    _best_acc = 0;
    if (f[2][0] != 'A' || !f[3][0] || !f[5][0]) return;
    _lat = nmeaDeg(f[3], f[4]);
    _lon = nmeaDeg(f[5], f[6]);
    _fix_at = millis();
    if (_fix_at == 0) _fix_at = 1;
    // the clock, from the fix's time (UTC)
    const char* t = f[1];
    const char* d = f[9];
    if (strlen(t) >= 6 && strlen(d) == 6) {
      int hh = (t[0] - '0') * 10 + t[1] - '0', mi = (t[2] - '0') * 10 + t[3] - '0', ss = (t[4] - '0') * 10 + t[5] - '0';
      int dd = (d[0] - '0') * 10 + d[1] - '0', mo = (d[2] - '0') * 10 + d[3] - '0', yy = 2000 + (d[4] - '0') * 10 + d[5] - '0';
      if (mo >= 1 && mo <= 12 && dd >= 1 && dd <= 31 && hh < 24 && mi < 60 && ss < 61) {
        uint32_t epoch = (uint32_t)(daysFromCivil(yy, mo, dd) * 86400L + hh * 3600L + mi * 60L + ss);
        uint32_t now = rtc_clock.getCurrentTime();
        long diff = (long)(epoch - now);
        if (diff >= 2 || diff <= -2 || !rtc_clock.timeKnown()) {
          rtc_clock.setFromGps(epoch);
          _clock_set_at = millis() | 1;
          GPS_LOG("gps: clock set (%ld s out)\n", diff);
        }
      }
    }
  } else if (strcmp(type, "GGA") == 0 && nf >= 10) {
    _gga_q = atoi(f[6]);
    _used = atoi(f[7]);
    if (f[8][0]) _hdop = strtod(f[8], NULL);
    if (f[9][0]) _alt = strtod(f[9], NULL);
  } else if (strcmp(type, "GSA") == 0 && nf >= 3) {
    _fix_type = atoi(f[2]);
  } else if (strcmp(type, "GSV") == 0 && nf >= 4) {
    if (atoi(f[2]) == 1) _view_acc += atoi(f[3]);  // (each system's first GSV has its count)
    // then up to 4 satellites: number, elevation, azimuth, signal (empty: predicted, not received)
    for (int k = 4; k + 3 < nf; k += 4) {
      if (!f[k + 3][0]) continue;
      int snr = atoi(f[k + 3]);
      if (snr <= 0) continue;
      if (_heard_acc < 255) _heard_acc++;
      if (snr > _best_acc) _best_acc = snr > 255 ? 255 : snr;
    }
  }
}

#ifdef TDECK_SHOT
extern "C" volatile const char* g_where;
#endif
void TDeckGPS::loop() {
#ifdef TDECK_SHOT
  g_where = "gps";
#endif
#ifdef TDECK_SHOT
  if (_fake) { _lat = 0; _lon = 0; _alt = 0; _hdop = 1.0f; _used = 9; _fix_type = 3; _fix_at = millis() | 1; }
#endif
  while (Serial1.available()) {
    int c = Serial1.read();
    _bytes++;
#ifdef TDECK_SHOT
    {  // (debug) UBX answers printed: GPSUBX class id length payload
      static uint8_t u[64]; static int un = 0, ulen = 0;
      if (un == 0 && c != 0xB5) {}
      else if (un == 1 && c != 0x62) un = 0;
      else {
        if (un < (int)sizeof(u)) u[un] = (uint8_t)c;
        un++;
        if (un == 6) ulen = u[4] | (u[5] << 8);
        if (un >= 6 && un == 8 + ulen) {
          Serial.printf("GPSUBX %02x %02x len %d:", u[2], u[3], ulen);
          for (int i = 0; i < ulen && 6 + i < (int)sizeof(u) - 2; i++) Serial.printf(" %02x", u[6 + i]);
          Serial.println();
          un = 0;
        }
        if (un > 8 + 512) un = 0;
      }
    }
#endif
    if (c == '$') _n = 0;
    if (c == '\r' || c == '\n') {
      if (_n > 0) { _line[_n] = 0; handle(_line); }
      _n = 0;
    } else if (_n < (int)sizeof(_line) - 1) {
      _line[_n++] = (char)c;
    } else {
      _n = 0;  // (too long: not NMEA)
    }
  }
  unsigned long now = millis();
  if (!_detected) {  // still looking: woken again twice, then it's taken as not there (the original T-Deck)
    if (_tries && (long)(now - _look_until) > 0) {
      if (_tries < 3) {
        wake();
        _look_until = now + LOOK_MS;
        _tries++;
      } else {
        _tries = 0;
        GPS_LOG("gps: none\n");
      }
    }
    return;
  }
  bool want = _on && !_held;
  if (want && !_awake) {
    wake();
    GPS_LOG("gps: awake\n");
  } else if (!want && _awake) {
    sleepNow();
  } else if (_awake) {
    // woken but quiet: the wake bytes again each second (seen: the first wake after a sleep
    // doesn't always take), and quiet for long (a module that went to sleep by itself) too
    static uint32_t good_seen = 0;
    static unsigned long heard_at = 0;
    if (_good != good_seen) { good_seen = _good; heard_at = now; }
    unsigned long quiet = now - (heard_at > _woke_at ? heard_at : _woke_at);
    if (quiet > 1000 && now - _woke_at > 1000) { wake(); GPS_LOG("gps: quiet: woken again\n"); }
  }
  // adverts: the fix in place of the app's location (see the top)
  if (_adv) {
    static double wrote_lat = 1000, wrote_lon = 1000;
    if (wrote_lat != 1000 && (node_lat != wrote_lat || node_lon != wrote_lon)) {
      _app_lat = node_lat;  // the app set a location meanwhile: that's its location now
      _app_lon = node_lon;
      save();
    }
    if (_fix_at && now - _fix_at < FIX_KEEP_MS) { node_lat = _lat; node_lon = _lon; }
    wrote_lat = node_lat;
    wrote_lon = node_lon;
  }
}
