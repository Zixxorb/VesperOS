// The board's own commands for a script (common/sim_main.cpp reads them):
//
//   key NAME          a button: a (or home), b, c: a click; hold: A held 1.2 s; double, triple: A clicked
//                     that often. Pressed on the board's clock, from now: wait for it (a click counts
//                     280 ms after it's let go, when no second one came).
//   set NAME VALUE    what the hardware says: the names below, SimDevices.h's
#include "SimDevices.h"
#include <Arduino.h>
#include <string>

void simPress(int pin, int times, int ms);  // sim_hardware.cpp

static bool key(const char* name) {
  static const struct { const char* name; int pin, times, ms; } KEYS[] = {
    {"home", PIN_USER_BTN, 1, 80}, {"a", PIN_USER_BTN, 1, 80}, {"b", PIN_USER_BTN_B, 1, 80}, {"c", PIN_USER_BTN_C, 1, 80},
    {"hold", PIN_USER_BTN, 1, 1200}, {"double", PIN_USER_BTN, 2, 80}, {"triple", PIN_USER_BTN, 3, 80}};
  for (const auto& k : KEYS) if (!strcmp(name, k.name)) { simPress(k.pin, k.times, k.ms); return true; }
  return false;
}

struct Field {
  enum Type { BOOL, INT, U32 } type;
  const char* name;
  void* at;
};
static Field f(const char* n, bool& v) { return {Field::BOOL, n, &v}; }
static Field f(const char* n, int& v) { return {Field::INT, n, &v}; }
static Field f(const char* n, uint32_t& v) { return {Field::U32, n, &v}; }
#define F(name) f(#name, sim_dev.name)

static bool set(const std::string& name, const char* value) {
  static const Field FIELDS[] = {
    F(batt), F(usb), F(charge), F(temp), F(heap), F(heap_min), F(held), F(tilt_x), F(tilt_y),
    F(sd), F(sd_total), F(sd_free), F(phone), F(noise), F(lora_nets), F(tx_fail), F(rx_errors)};
  char* end;
  const long v = strtol(value, &end, 10);
  if (end == value || *end) return false;
  for (const Field& x : FIELDS) {
    if (name != x.name) continue;
    if (x.type == Field::BOOL) *(bool*)x.at = v != 0;
    else if (x.type == Field::INT) *(int*)x.at = (int)v;
    else *(uint32_t*)x.at = (uint32_t)v;
    return true;
  }
  return false;
}

bool simBoardCommand(const char* cmd, char* args) {
  if (!strcmp(cmd, "key")) return key(args);
  if (strcmp(cmd, "set") != 0) return false;
  char* value = strchr(args, ' ');
  return value && set(std::string(args, value - args), value + 1);
}
