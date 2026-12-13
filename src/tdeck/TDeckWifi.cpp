// The T-Deck's Wi-Fi (see TDeckWifi.h).
#include "VesperConsole.h"  // (console text: paused on the T-Deck while a PC app is linked)
#include "TDeckWifi.h"
#include <Arduino.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <SPIFFS.h>
#include <esp_sntp.h>
#include <HTTPClient.h>
#include <time.h>
#include "target.h"

namespace tdeck_wifi {

#define NETS_FILE   "/sf32_wifi"
#define NETS_MAGIC  0x57494631  // "WIF1"
#define SCAN_MS     10000UL
#define CONNECT_MS  15000UL
#define NTP_MS      12000UL
#define FIRST_SYNC_MS  20000UL                 // after start-up, while the clock isn't known
#define DAILY_MS    (24UL * 3600 * 1000)
#define RETRY_MS    (60UL * 60 * 1000)          // an automatic sync that failed: again in an hour
#define MIN_BATT_MV 3600                        // not on a low battery (Wi-Fi's bursts on a weak cell)
#define SCAN_MAX    16
#define SYNCED_TIME 1735689600UL                // (2025-01-01: a real time)

struct Net { char ssid[33]; char pass[65]; };
static struct {
  uint32_t magic;
  uint8_t n, auto_sync, no_zone, _pad;  // (no_zone: 0 = the zone too, the default)
  Net nets[MAX_NETS];
} s_saved = {NETS_MAGIC, 0, 1, 0, 0, {}};
static bool s_loaded = false;

static void load() {
  if (s_loaded) return;
  s_loaded = true;
  File f = SPIFFS.open(NETS_FILE, "r");
  if (!f) return;
  decltype(s_saved) d;
  if (f.read((uint8_t*)&d, sizeof(d)) == (int)sizeof(d) && d.magic == NETS_MAGIC && d.n <= MAX_NETS) s_saved = d;
  f.close();
}
static void save() {
  if (File f = SPIFFS.open(NETS_FILE, "w")) {
    f.write((const uint8_t*)&s_saved, sizeof(s_saved));
    f.close();
  }
}

int count() { load(); return s_saved.n; }
const char* ssid(int i) { load(); return i >= 0 && i < s_saved.n ? s_saved.nets[i].ssid : ""; }

bool add(const char* ssid, const char* pass) {
  load();
  if (!ssid || !ssid[0] || strlen(ssid) > 32 || strlen(pass) > 64) return false;
  int i = 0;
  while (i < s_saved.n && strcmp(s_saved.nets[i].ssid, ssid) != 0) i++;
  if (i == s_saved.n) {
    if (s_saved.n == MAX_NETS) {  // full: the oldest (first) goes
      memmove(&s_saved.nets[0], &s_saved.nets[1], sizeof(Net) * (MAX_NETS - 1));
      i = MAX_NETS - 1;
    } else {
      s_saved.n++;
    }
  }
  memset(&s_saved.nets[i], 0, sizeof(Net));
  strcpy(s_saved.nets[i].ssid, ssid);
  strcpy(s_saved.nets[i].pass, pass);
  save();
  return true;
}

void forget(int i) {
  load();
  if (i < 0 || i >= s_saved.n) return;
  memmove(&s_saved.nets[i], &s_saved.nets[i + 1], sizeof(Net) * (s_saved.n - i - 1));
  s_saved.n--;
  memset(&s_saved.nets[s_saved.n], 0, sizeof(Net));
  save();
}

bool autoZone() { load(); return !s_saved.no_zone; }
void setAutoZone(bool on) { load(); s_saved.no_zone = !on; save(); }

static struct { bool ready; char name[48]; char cc[4]; int offset; } s_zone = {};
bool takeZone(char* name, int n, char* country, int* offset_s) {
  if (!s_zone.ready) return false;
  s_zone.ready = false;
  snprintf(name, n, "%s", s_zone.name);
  snprintf(country, 4, "%s", s_zone.cc);
  *offset_s = s_zone.offset;
  return true;
}
// "key":"text" or "key":number out of a small JSON answer
static bool jsonText(const String& j, const char* key, char* out, int n) {
  String k = String("\"") + key + "\":\"";
  int i = j.indexOf(k);
  if (i < 0) return false;
  i += k.length();
  int e = j.indexOf('"', i);
  if (e < 0 || e - i >= n) return false;
  snprintf(out, n, "%s", j.substring(i, e).c_str());
  return true;
}
static bool jsonInt(const String& j, const char* key, int* out) {
  String k = String("\"") + key + "\":";
  int i = j.indexOf(k);
  if (i < 0) return false;
  *out = j.substring(i + k.length()).toInt();
  return true;
}
// the zone lookup (connected; up to ~5 s, once a day): in a task of its own on core 0 (zoneTask:
// 3.5 KB of stack, ~2.3 KB used, measured),
// not the main loop, which runs the radio (measured 2026-12-01: 3.7 s stopped there)
static volatile uint8_t s_zone_job = 0;  // 0 none, 1 asking, 2 answered, 3 no answer
static void lookUpZone() {
  HTTPClient http;
  http.setConnectTimeout(2500);
  http.setTimeout(2500);
  if (!http.begin("http://ip-api.com/json/?fields=status,countryCode,timezone,offset")) return;
  int code = http.GET();
  String body = code == 200 ? http.getString() : String();
  http.end();
  char st[12] = "";
  if (!jsonText(body, "status", st, sizeof(st)) || strcmp(st, "success") != 0) {
    s_zone_job = 3;  // (logged by the main loop: the log's file isn't this task's to write)
    return;
  }
  if (jsonText(body, "timezone", s_zone.name, sizeof(s_zone.name)) && jsonText(body, "countryCode", s_zone.cc, sizeof(s_zone.cc)) &&
      jsonInt(body, "offset", &s_zone.offset))
    s_zone.ready = true;
  s_zone_job = 2;
}
static void zoneTask(void*) {
  s_zone_job = 1;
  lookUpZone();
  if (s_zone_job == 1) s_zone_job = 3;  // (no request made)
#ifdef TDECK_SHOT
  VCON_PRINTF("ZONETASK done (%d): stack left %u of 3584 bytes; internal free %u\n", s_zone_job,
                (unsigned)uxTaskGetStackHighWaterMark(NULL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
#endif
  vTaskDelete(NULL);
}
static bool zoneStart() {  // false: couldn't (no RAM for the task, or one still asking)
  if (s_zone_job == 1) return false;
  s_zone_job = 1;
  if (xTaskCreatePinnedToCore(zoneTask, "wifizone", 3584, NULL, 1, NULL, 0) != pdPASS) { s_zone_job = 0; return false; }
  return true;
}

bool autoSync() { load(); return s_saved.auto_sync; }
void setAutoSync(bool on) { load(); s_saved.auto_sync = on; save(); }

// ---- the radio, the scan, the sync ----

enum State : uint8_t { IDLE, SCAN, SYNC_SCAN, CONNECT, NTP, ZONE, HELD };
static State s_state = IDLE;
static unsigned long s_at = 0;               // when this step began
static bool s_list_wanted = false;           // "Add network" is showing the scan results
static struct { char ssid[33]; int8_t rssi; bool open; } s_found[SCAN_MAX];
static int s_found_n = 0;
static char s_status[40] = "Off";
static uint32_t s_last_sync = 0;
static unsigned long s_last_try = 0;
static bool s_last_ok = false;
static volatile bool s_ntp_done = false;
static bool s_hold = false;
static unsigned long s_hold_retry = 0, s_hold_gap = 10000;  // remote access: reconnect, backing off to 5 min
static bool s_fail_logged = false;                          // one log line per run of failures

#ifdef VESPER_PM
// tdeck-pm: no light sleep while Wi-Fi is on, and off before it starts (2026-12-07: the daily sync
// started Wi-Fi with light sleep on, on battery, and the heap was found corrupted in Wi-Fi's start:
// a crash, core dump: sys_evt in wifi_calloc). TDeckBoard::setLightSleep reads this.
extern "C" { volatile bool tdeck_wifi_on = false; }
#endif
extern "C" void vesper_trace(const char* tag);  // TDeckBoard.cpp (the freeze recorder)
static void radioOn() {
  vesper_trace("wifi on");
#ifdef VESPER_PM
  tdeck_wifi_on = true;
  board.setLightSleep(false);  // (now, not at the UI's next pass)
#endif
  WiFi.persistent(false);  // (the password stays only in /sf32_wifi: not copied into the chip's NVS)
  if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA);
}
static void radioOff() {
  vesper_trace("wifi off");
  if (esp_sntp_enabled()) esp_sntp_stop();  // (no time requests left running with Wi-Fi off)
  WiFi.scanDelete();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
#ifdef VESPER_PM
  tdeck_wifi_on = false;
#endif
}
static void setStatus(const char* s) { snprintf(s_status, sizeof(s_status), "%s", s); }

static void takeScan(int n) {
  s_found_n = 0;
  for (int i = 0; i < n && s_found_n < SCAN_MAX; i++) {  // (best first, each name once)
    String name = WiFi.SSID(i);
    if (name.length() == 0 || name.length() > 32) continue;
    int j = 0;
    while (j < s_found_n && strcmp(s_found[j].ssid, name.c_str()) != 0) j++;
    int8_t r = (int8_t)WiFi.RSSI(i);
    if (j < s_found_n) { if (r > s_found[j].rssi) s_found[j].rssi = r; continue; }
    strcpy(s_found[s_found_n].ssid, name.c_str());
    s_found[s_found_n].rssi = r;
    s_found[s_found_n].open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    s_found_n++;
  }
  for (int a = 0; a < s_found_n; a++)  // strongest first
    for (int b = a + 1; b < s_found_n; b++)
      if (s_found[b].rssi > s_found[a].rssi) { auto t = s_found[a]; s_found[a] = s_found[b]; s_found[b] = t; }
  WiFi.scanDelete();
}

void startScan() {
  s_list_wanted = true;
  if (s_state == SCAN || s_state == SYNC_SCAN) return;
  if (s_state != IDLE) return;  // (a sync is connecting: the list waits)
  s_found_n = 0;
  radioOn();
  WiFi.scanNetworks(true);
  s_state = SCAN;
  s_at = millis();
}
bool scanning() { return s_state == SCAN; }
int scanCount() { return s_found_n; }
const char* scanSsid(int i) { return i >= 0 && i < s_found_n ? s_found[i].ssid : ""; }
int scanRssi(int i) { return i >= 0 && i < s_found_n ? s_found[i].rssi : -127; }
bool scanOpen(int i) { return i >= 0 && i < s_found_n && s_found[i].open; }
void scanDone() {
  s_list_wanted = false;
  if (s_state == SCAN) { s_state = IDLE; radioOff(); }
}

static void ntpSynced(struct timeval*) { s_ntp_done = true; }  // (lwIP's thread: a flag only)

static bool batteryOk() { return board.isExternalPowered() || board.getBattMilliVolts() >= MIN_BATT_MV; }

void hold(bool on) {
  s_hold = on;
  s_hold_retry = 0;
  s_hold_gap = 10000;
  if (!on && s_state == HELD) { radioOff(); s_state = IDLE; setStatus("Off"); }
}
bool connected() { return WiFi.status() == WL_CONNECTED && (s_state == HELD || s_state == NTP || s_state == ZONE); }
void ip(char* out, int n) { snprintf(out, n, "%s", WiFi.localIP().toString().c_str()); }

void syncNow() {
  load();
  if (s_state == HELD) {  // connected already: just the time (and zone) again
    s_last_try = millis() | 1;
    s_ntp_done = false;
    sntp_set_time_sync_notification_cb(ntpSynced);
    configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
    s_state = NTP;
    s_at = millis();
    setStatus("Getting time");
    return;
  }
  if (s_state != IDLE) return;
  s_last_try = millis() | 1;
  if (s_saved.n == 0) { setStatus("None saved"); return; }
  if (!batteryOk()) { setStatus("Battery too low"); return; }
  radioOn();
  WiFi.scanNetworks(true);
  s_state = SYNC_SCAN;
  s_at = millis();
  setStatus("Looking...");
}

// (HELD, only connected for remote access, isn't busy: the Wi-Fi page held the screen on while
// busy, so with remote access on it never timed out: 2026-12-10 a static page for ~20 min left a
// ghost of it on the LCD for a while; and "Sync now" showed "..." the whole time)
bool busy() { return s_state != IDLE && s_state != HELD; }
void status(char* out, int n) { snprintf(out, n, "%s", s_status); }
uint32_t lastSync() { return s_last_sync; }

static void fail(const char* why) {
  s_last_ok = false;
  setStatus(why);
  if (s_hold && WiFi.status() == WL_CONNECTED) { s_state = HELD; return; }  // (the time failed: stay connected)
  radioOff();
  s_state = IDLE;
  s_hold_retry = millis() | 1;
  if (s_hold_gap < 300000UL) s_hold_gap *= 2;  // (remote access with no network in reach: scan less and less often)
  if (!s_fail_logged) { s_fail_logged = true; board.logEvent("Wi-Fi: failed", why); }  // (not every retry: the log keeps 20)
}

static bool loopStep();
bool loop() {
#ifdef TDECK_SHOT  // which step of the sync holds the main loop up (STALL wifi)
  State before = s_state;
  unsigned long t0 = millis();
  bool r = loopStep();
  unsigned long d = millis() - t0;
  if (d > 50) VCON_PRINTF("WIFISTEP state %d -> %d: %lu ms\n", (int)before, (int)s_state, d);
  return r;
#else
  return loopStep();
#endif
}
static bool loopStep() {
  unsigned long now = millis();
  switch (s_state) {
    case HELD:
      if (!s_hold) { radioOff(); s_state = IDLE; return true; }
      if (WiFi.status() != WL_CONNECTED) { radioOff(); s_state = IDLE; setStatus("Connection lost"); s_hold_retry = now | 1; return true; }
      return false;
    case IDLE: {
      load();
      if (s_hold && (!s_hold_retry || now - s_hold_retry > s_hold_gap)) {  // remote access: (re)connect
        s_hold_retry = now | 1;
        syncNow();
        return true;
      }
      if (!s_saved.auto_sync || s_saved.n == 0) return false;
      // the first ~20 s after start-up, then: daily; a failure while the clock isn't known: hourly
      unsigned long gap = s_last_ok || rtc_clock.timeKnown() ? DAILY_MS : RETRY_MS;
      bool due = now > FIRST_SYNC_MS && (!s_last_try || now - s_last_try > gap);
      if (due && batteryOk()) { syncNow(); return true; }
      return false;
    }
    case SCAN: {
      int n = WiFi.scanComplete();
      if (n == WIFI_SCAN_RUNNING && now - s_at < SCAN_MS) return false;
      takeScan(n > 0 ? n : 0);
      s_state = IDLE;
      if (!s_list_wanted) radioOff();
      return true;
    }
    case SYNC_SCAN: {
      int n = WiFi.scanComplete();
      if (n == WIFI_SCAN_RUNNING && now - s_at < SCAN_MS) return false;
      if (s_list_wanted) takeScan(n > 0 ? n : 0);  // (the Add network list gets it too)
      // the strongest saved network in range
      int best = -1, best_rssi = -128;
      for (int i = 0; i < (n > 0 ? n : 0); i++) {
        String name = WiFi.SSID(i);
        for (int k = 0; k < s_saved.n; k++)
          if (name == s_saved.nets[k].ssid && WiFi.RSSI(i) > best_rssi) { best = k; best_rssi = WiFi.RSSI(i); }
      }
      WiFi.scanDelete();
      if (best < 0) { fail("No saved net"); return true; }
      WiFi.begin(s_saved.nets[best].ssid, s_saved.nets[best].pass);
      s_state = CONNECT;
      s_at = now;
      setStatus("Connecting...");
      return true;
    }
    case CONNECT: {
      wl_status_t st = WiFi.status();
      if (st == WL_CONNECTED) {
        s_ntp_done = false;
        sntp_set_time_sync_notification_cb(ntpSynced);
        configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
        s_state = NTP;
        s_at = now;
        setStatus("Getting time");
        return true;
      }
      if (st == WL_CONNECT_FAILED) { fail("Wrong password"); return true; }
      if (now - s_at > CONNECT_MS) { fail(st == WL_NO_SSID_AVAIL ? "Network gone" : "Can't connect"); return true; }
      return false;
    }
    case NTP: {
      if (!s_ntp_done) {
        if (now - s_at > NTP_MS) { fail("No time server"); return true; }
        return false;
      }
      time_t t = time(nullptr);
      if ((uint32_t)t < SYNCED_TIME) { fail("Bad time"); return true; }
      rtc_clock.setCurrentTime((uint32_t)t);
      s_last_sync = (uint32_t)t;
      s_last_ok = true;
      s_fail_logged = false;
      s_hold_gap = 10000;
      struct tm tmv;
      gmtime_r(&t, &tmv);
      char st[40];
      strftime(st, sizeof(st), "Clock set %H:%M UTC", &tmv);
      setStatus(st);
      board.logEvent("Clock set from Wi-Fi");
      if (!s_saved.no_zone && zoneStart()) { s_state = ZONE; s_at = now; return true; }  // the zone, in the background
      if (s_hold) s_state = HELD;  // remote access: stays connected
      else { radioOff(); s_state = IDLE; }
      return true;
    }
    case ZONE: {  // the zone lookup's task: answered, or given up on (its own timeouts: ~5 s)
      if (s_zone_job == 1 && now - s_at < 12000) return false;
      if (s_zone_job != 2) board.logEvent("Wi-Fi zone: no answer");
      if (s_zone_job != 1) s_zone_job = 0;  // (still asking after 12 s: left to end by itself)
      if (s_hold) s_state = HELD;
      else { radioOff(); s_state = IDLE; }
      return true;
    }
  }
  return false;
}

}  // namespace tdeck_wifi
