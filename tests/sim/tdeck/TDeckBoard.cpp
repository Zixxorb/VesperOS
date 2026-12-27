// The board (TDeckBoard.h): start-up, the event log, the battery running out, leaving.
#include "target.h"
#include "sim.h"
#include "SF32SDCard.h"
#include <string>
#include <vector>

#define BOOT_FILE "/sf32_boot"
#define LOG_FILE  "/sf32_log"
#define LOG_MAX   20
#define LOG_LINE  160
#define LOG_SEP   '\x1f'

SimDevices sim_dev;
extern "C" void sf32_sd_event(const char* line);   // ui_sdcard.inc: the card's copy of the log
extern "C" void sf32_before_poweroff(int reason);  // ui_power.inc: the UI saves its data

static std::string readAll(const char* path) {
  std::string s;
  File f = InternalFS.open(path, "r");
  uint8_t buf[256];
  if (f) for (size_t n; (n = f.read(buf, sizeof(buf))) > 0;) s.append((char*)buf, n);
  return s;
}
static void writeAll(const char* path, const std::string& s) {
  File f = InternalFS.open(path, "w");
  if (f) f.write((const uint8_t*)s.data(), s.size());
}
static std::vector<std::string> logLines() {
  std::vector<std::string> v;
  const std::string s = readAll(LOG_FILE);
  for (size_t a = 0, b; (b = s.find('\n', a)) != std::string::npos; a = b + 1) if (b > a) v.push_back(s.substr(a, b - a));
  return v;
}

void tdeckBootNote(const char* state) { writeAll(BOOT_FILE, state); }

void TDeckBoard::loop() {
  if (!_boot_done) {  // (the files are there now: MeshCore's setup() is done)
    _boot_done = true;
    if (_rtc) _rtc->afterSetup();
    checkBootLog();
  }
  if (millis() - _batt_check_at >= 10000) checkBattery();
}

void TDeckBoard::checkBootLog() {
  const std::string prev = readAll(BOOT_FILE);
  if (prev.empty()) strcpy(_last_stop, "none yet (first start)");
  else if (prev.compare(0, 4, "off:") == 0) snprintf(_last_stop, sizeof(_last_stop), "power off (%s)", prev.c_str() + 4);
  else if (prev == "reboot") strcpy(_last_stop, "normal reboot");
  else if (prev == "update") strcpy(_last_stop, "update");
  else strcpy(_last_stop, "power lost");  // (still "running": the script ended)
  tdeckBootNote("running");
  char ev[64];
  snprintf(ev, sizeof(ev), "Started. Before: %s", _last_stop);
  logEvent(ev);
}

void TDeckBoard::checkBattery() {  // three low readings in a row, and not in the first 45 s: as the real one
  _batt_check_at = millis();
  const int mv = getBattMilliVolts();
  if (sim_dev.usb || mv >= SF32_BATT_EMPTY_MV || (millis() < 45000 && mv >= 3200)) { _low_batt_count = 0; return; }
  if (++_low_batt_count < 3) return;
  char extra[24];
  snprintf(extra, sizeof(extra), "%d mV", mv);
  logEvent("Power off: battery empty", extra);
  sf32_before_poweroff(1);
  setPowerOffReason("battery empty");
  powerOff();
}

void TDeckBoard::powerOff() {
  char state[40];
  snprintf(state, sizeof(state), "off:%s", _poweroff_reason);
  tdeckBootNote(state);
  display.turnOff();
  snprintf(state, sizeof(state), "power off (%s)", _poweroff_reason);
  simExit(state);
}
void TDeckBoard::reboot() {
  tdeckBootNote("reboot");
  simExit("reboot");
}

uint32_t TDeckBoard::knownTime() const { return _rtc && _rtc->timeKnown() ? _rtc->getCurrentTime() : 0; }
uint32_t TDeckBoard::takeSleepStats(uint32_t* sleeps) {
  if (sleeps) *sleeps = sim_dev.sleeps;
  uint32_t ms = sim_dev.slept_ms;
  sim_dev.sleeps = sim_dev.slept_ms = 0;
  return ms;
}

// A line: time|text, then the snapshot: uptime s, battery mV, -1, -1 (no charger), chip deg C, free
// heap, the lowest, MHz (ui_screens.inc reads them)
void TDeckBoard::logEvent(const char* text, const char* extra) {
  char clean[48], line[LOG_LINE];
  snprintf(clean, sizeof(clean), "%s", text);
  for (char* p = clean; *p; p++) if (*p == '\n' || *p == '\r' || *p == LOG_SEP) *p = ' ';
  snprintf(line, sizeof(line) - 1, "%lu|%s%c%lu,%u,-1,-1,%d,%lu,%lu,%lu%s%s", (unsigned long)knownTime(), clean, LOG_SEP,
           millis() / 1000, (unsigned)getBattMilliVolts(), chipTempC(), (unsigned long)ESP.getFreeHeap(),
           (unsigned long)ESP.getMinFreeHeap(), (unsigned long)cpuMHz(), extra ? "," : "", extra ? extra : "");
  strcat(line, "\n");
  std::vector<std::string> v = logLines();
  std::string all;
  for (size_t i = v.size() >= LOG_MAX ? v.size() - (LOG_MAX - 1) : 0; i < v.size(); i++) all += v[i] + "\n";
  writeAll(LOG_FILE, all + line);
  sf32_sd_event(line);
}
int TDeckBoard::readLog(uint32_t* times, char (*texts)[48], int max, char (*snaps)[LOG_SNAP_LEN]) {
  std::vector<std::string> v = logLines();
  int n = 0;
  for (size_t i = v.size(); i-- > 0 && n < max; n++) {  // newest first
    const std::string& s = v[i];
    const size_t sep = s.find(LOG_SEP), bar = s.find('|');
    times[n] = bar < sep ? (uint32_t)strtoul(s.c_str(), NULL, 10) : 0;
    const size_t from = bar < sep ? bar + 1 : 0;
    snprintf(texts[n], 48, "%s", s.substr(from, sep == std::string::npos ? sep : sep - from).c_str());
    if (snaps) snprintf(snaps[n], LOG_SNAP_LEN, "%s", sep == std::string::npos ? "" : s.c_str() + sep + 1);
  }
  return n;
}

// ---- the ESP32's own (sim_board.h, compat/esp_heap_caps.h) ----
SimEsp ESP;
uint32_t SimEsp::getFreeHeap() { return sim_dev.heap; }
uint32_t SimEsp::getMinFreeHeap() { return sim_dev.heap_min; }
void SimEsp::restart() { simExit("restart"); }
#include <esp_heap_caps.h>
size_t heap_caps_get_free_size(uint32_t caps) { return caps & MALLOC_CAP_SPIRAM ? 5u << 20 : sim_dev.heap; }
size_t heap_caps_get_minimum_free_size(uint32_t caps) { return caps & MALLOC_CAP_SPIRAM ? 4u << 20 : sim_dev.heap_min; }
size_t heap_caps_get_largest_free_block(uint32_t caps) { return heap_caps_get_free_size(caps) / 2; }
