// The board's own commands for a script (common/sim_main.cpp reads them):
//
//   key NAME          a key: enter, back, home (keyboard); next, prev, up, down, click (trackball)
//   type TEXT         characters into the open text field (an error if none is open)
//   set NAME VALUE    what the hardware says: the names below, SimDevices.h's
//   set netN NAME RSSI OPEN    the Nth network a Wi-Fi scan finds (0..7; _ for a space), and "set nets COUNT"
#include "SimDevices.h"
#include <Arduino.h>
#include <string>

bool simKey(const char* name);  // sim_keys.cpp
bool simType(const char* text);

struct Field {
  enum Type { BOOL, INT, U32, FLOAT, DOUBLE, TEXT } type;
  const char* name;
  void* at;
  size_t size;
};
static Field f(const char* n, bool& v) { return {Field::BOOL, n, &v, 0}; }
static Field f(const char* n, int& v) { return {Field::INT, n, &v, 0}; }
static Field f(const char* n, uint32_t& v) { return {Field::U32, n, &v, 0}; }
static Field f(const char* n, float& v) { return {Field::FLOAT, n, &v, 0}; }
static Field f(const char* n, double& v) { return {Field::DOUBLE, n, &v, 0}; }
template <size_t N> static Field f(const char* n, char (&v)[N]) { return {Field::TEXT, n, v, N}; }
#define F(name) f(#name, sim_dev.name)

static bool copyText(char* out, size_t n, const char* s) {
  if (strlen(s) >= n) return false;
  strcpy(out, s);
  return true;
}

static bool set(const std::string& name, const char* value) {
  static const Field FIELDS[] = {
    F(batt), F(usb), F(usb_mv), F(temp), F(slept_ms), F(sleeps), F(heap), F(heap_min),
    F(gps), F(gps_fix), F(lat), F(lon), F(alt), F(hdop), F(gps_type), F(sats_used), F(sats_view), F(sats_heard), F(sats_best),
    F(sd), F(sd_total), F(sd_free), F(sd_type),
    F(wifi_near), F(wifi_pass_ok), F(ip), F(zone), F(zone_min), F(nets), F(phone), F(remote_client), F(remote_key),
    F(noise), F(lora_nets), F(tx_fail), F(rx_errors), F(update), F(update_pct), F(update_ver)};
  if (name.size() == 4 && name.compare(0, 3, "net") == 0 && name[3] >= '0' && name[3] <= '7') {
    char ssid[34];
    int rssi, open;
    SimWifiNet& n = sim_dev.net[name[3] - '0'];
    if (sscanf(value, "%33s %d %d", ssid, &rssi, &open) != 3 || !copyText(n.ssid, sizeof(n.ssid), ssid)) return false;
    for (char* c = n.ssid; *c; c++) if (*c == '_') *c = ' ';
    n.rssi = rssi;
    n.open = open != 0;
    return true;
  }
  for (const Field& x : FIELDS) {
    if (name != x.name) continue;
    if (x.type == Field::TEXT) return copyText((char*)x.at, x.size, value);
    char* end;
    const double v = strtod(value, &end);
    if (end == value || *end) return false;
    switch (x.type) {
      case Field::BOOL: *(bool*)x.at = v != 0; break;
      case Field::INT: *(int*)x.at = (int)v; break;
      case Field::U32: *(uint32_t*)x.at = (uint32_t)v; break;
      case Field::FLOAT: *(float*)x.at = (float)v; break;
      default: *(double*)x.at = v;
    }
    return true;
  }
  return false;
}

bool simBoardCommand(const char* cmd, char* args) {
  if (!strcmp(cmd, "key")) return simKey(args);
  if (!strcmp(cmd, "type")) return simType(args);
  if (strcmp(cmd, "set") != 0) return false;
  char* value = strchr(args, ' ');
  return value && set(std::string(args, value - args), value + 1);
}
