// Wi-Fi and remote access (src/tdeck/TDeckWifi.h, TDeckNetRemote.h) without a network: the same steps
// and words as the real ones, each taking a moment, with SimDevices.h's networks. Nothing on this PC
// is asked, and a password typed in the simulator is thrown away.
#include "TDeckNetRemote.h"
#include "TDeckWifi.h"
#include "target.h"
#include <string>
#include <vector>

#define SYNCED_TIME 1735689600UL

namespace tdeck_wifi {

enum State : uint8_t { IDLE, SCAN, SYNC_SCAN, CONNECT, NTP, HELD };
static State s_state = IDLE;
static unsigned long s_at = 0, s_last_try = 0;
static std::vector<std::string> s_saved;
static bool s_auto_sync = true, s_auto_zone = true, s_zone = false, s_hold = false, s_fail_logged = false;
static int s_found = 0;
static uint32_t s_last_sync = 0;
static char s_status[40] = "Off";
static void setStatus(const char* s) { snprintf(s_status, sizeof(s_status), "%s", s); }
static void go(State s, const char* status) { s_state = s; s_at = millis(); setStatus(status); }

int count() { return (int)s_saved.size(); }
const char* ssid(int i) { return i >= 0 && i < count() ? s_saved[i].c_str() : ""; }
bool add(const char* ssid, const char* pass) {
  if (!ssid || !ssid[0] || strlen(ssid) > 32 || strlen(pass) > 64) return false;
  for (const std::string& s : s_saved) if (s == ssid) return true;
  if (count() == MAX_NETS) s_saved.erase(s_saved.begin());
  s_saved.push_back(ssid);
  return true;
}
void forget(int i) { if (i >= 0 && i < count()) s_saved.erase(s_saved.begin() + i); }

bool autoSync() { return s_auto_sync; }
void setAutoSync(bool on) { s_auto_sync = on; }
bool autoZone() { return s_auto_zone; }
void setAutoZone(bool on) { s_auto_zone = on; }
bool takeZone(char* name, int n, char* country, int* offset_s) {
  if (!s_zone) return false;
  s_zone = false;
  snprintf(name, n, "%s", sim_dev.zone);
  strcpy(country, strncmp(sim_dev.zone, "America/", 8) == 0 ? "US" : "");
  *offset_s = sim_dev.zone_min * 60;
  return true;
}

void startScan() { if (s_state == IDLE) { s_found = 0; s_state = SCAN; s_at = millis(); } }
bool scanning() { return s_state == SCAN; }
int scanCount() { return s_found; }
const char* scanSsid(int i) { return i >= 0 && i < s_found ? sim_dev.net[i].ssid : ""; }
int scanRssi(int i) { return i >= 0 && i < s_found ? sim_dev.net[i].rssi : -127; }
bool scanOpen(int i) { return i >= 0 && i < s_found && sim_dev.net[i].open; }
void scanDone() { if (s_state == SCAN) s_state = IDLE; }

void hold(bool on) {
  s_hold = on;
  if (on) syncNow();
  else if (s_state == HELD) go(IDLE, "Off");
}
bool connected() { return s_state == HELD || s_state == NTP; }
void ip(char* out, int n) { snprintf(out, n, "%s", connected() ? sim_dev.ip : "0.0.0.0"); }

void syncNow() {
  if (s_state == HELD) { go(NTP, "Getting time"); return; }
  if (s_state != IDLE) return;
  s_last_try = millis() | 1;
  if (s_saved.empty()) { setStatus("None saved"); return; }
  if (!sim_dev.usb && sim_dev.batt < 3600) { setStatus("Battery too low"); return; }
  go(SYNC_SCAN, "Looking...");
}
bool busy() { return s_state != IDLE && s_state != HELD; }
void status(char* out, int n) { snprintf(out, n, "%s", s_status); }
uint32_t lastSync() { return s_last_sync; }

static bool fail(const char* why) {
  go(IDLE, why);
  if (!s_fail_logged) board.logEvent("Wi-Fi: failed", why);  // (once for a run of them: the log keeps 20 lines)
  s_fail_logged = true;
  return true;
}
bool loop() {
  const unsigned long now = millis(), in = now - s_at;
  switch (s_state) {
    case IDLE:
      if (s_hold && !s_saved.empty() && in > 10000 && now - s_last_try > 10000) {  // remote access: connects again
        syncNow();
        return true;
      }
      // the first one 20 s after start-up, then daily
      if (!s_auto_sync || s_saved.empty() || now < 20000 || (s_last_try && now - s_last_try < 86400000UL)) return false;
      syncNow();
      return true;
    case SCAN:
      if (in < 2500) return false;
      s_found = constrain(sim_dev.nets, 0, 8);
      s_state = IDLE;
      return true;
    case SYNC_SCAN:
      if (in < 2500) return false;
      if (!sim_dev.wifi_near) return fail("No saved net");
      go(CONNECT, "Connecting...");
      return true;
    case CONNECT:
      if (in < 1500) return false;
      if (!sim_dev.wifi_pass_ok) return fail("Wrong password");
      go(NTP, "Getting time");
      return true;
    case NTP: {
      if (in < 500) return false;
      const time_t t = time(nullptr);  // (the simulator's clock)
      if ((uint32_t)t < SYNCED_TIME) return fail("Bad time");
      rtc_clock.setCurrentTime((uint32_t)t);
      s_last_sync = (uint32_t)t;
      s_fail_logged = false;
      char st[40];
      strftime(st, sizeof(st), "Clock set %H:%M UTC", gmtime(&t));
      s_zone = s_auto_zone;
      board.logEvent("Clock set from Wi-Fi");
      go(s_hold ? HELD : IDLE, st);
      return true;
    }
    case HELD:
      if (sim_dev.wifi_near) return false;
      go(IDLE, "Connection lost");
      return true;
  }
  return false;
}

}  // namespace tdeck_wifi

namespace tdeck_remote {

static bool s_on = false;
static unsigned long s_last_use = 0;

void setOn(bool on) {
  if (on == s_on) return;
  s_on = on;
  s_last_use = millis();
  tdeck_wifi::hold(on);
  board.logEvent(on ? "Remote access on" : "Remote access off");
}
bool on() { return s_on; }
bool clientConnected() { return s_on && tdeck_wifi::connected() && sim_dev.remote_client; }
const char* key() { return s_on ? sim_dev.remote_key : ""; }
uint32_t minutesLeft() { return s_on ? 60 - min(60ul, (millis() - s_last_use) / 60000) : 0; }
void loop() {
  if (clientConnected()) s_last_use = millis();
  if (s_on && !minutesLeft()) setOn(false);
}
bool safePath(const char*, char*, size_t) { return false; }  // (nobody can ask)

}  // namespace tdeck_remote
