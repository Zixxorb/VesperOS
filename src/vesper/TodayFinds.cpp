// Today's finds: see TodayFinds.h.
#include "TodayFinds.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "Text.h"

namespace vesper {

void copyName(char* dest, const char* src, size_t buf_sz) {
  char* start = dest;
  while (buf_sz > 1 && *src) {
    *dest++ = *src++;
    buf_sz--;
  }
  *dest = 0;  // truncates if needed
  if (*src) utf8Trim(start);  // (cut: never half a character; 2026-12-20)
}

void TodayFinds::begin(ReadFn read, WriteFn write, DayFn today) {
  _read = read;
  _write = write;
  _today = today;
  load();
}

void TodayFinds::packets(uint32_t n) { if (n) { roll(); _f.packets += n; _dirty = true; } }

void TodayFinds::advert(bool is_new) { roll(); if (_f.adverts < 60000) _f.adverts++; if (is_new && _f.new_nodes < 60000) _f.new_nodes++; _dirty = true; }

void TodayFinds::hops(uint8_t h, const char* name) {
  roll();
  if (h <= _f.far_hops) return;
  _f.far_hops = h;
  copyName(_f.far_name, name ? name : "", sizeof(_f.far_name));
  _dirty = true;
}

void TodayFinds::finder(const char* name, int rssi) {
  roll();
  if (_f.find_rssi && rssi <= _f.find_rssi) return;
  _f.find_rssi = (int8_t)(rssi < -127 ? -127 : rssi);
  copyName(_f.find_name, name, sizeof(_f.find_name));
  _dirty = true;
}

void TodayFinds::link(const char* name, float db) {
  roll();
  int q = (int)lroundf(db * 4);
  if (_f.link_set && q <= _f.link_q4) return;
  _f.link_set = 1;
  _f.link_q4 = (int16_t)q;
  copyName(_f.link_name, name, sizeof(_f.link_name));
  _dirty = true;
}

void TodayFinds::met(const char* name) {
  roll();
  if (_f.met_n < 255) _f.met_n++;
  copyName(_f.met_name, name, sizeof(_f.met_name));
  _dirty = true;
}

void TodayFinds::upgraded(const char* name) {
  roll();
  copyName(_f.up_name, name, sizeof(_f.up_name));
  _dirty = true;
}

bool TodayFinds::line(int k, char* out, int n) {
  roll();
  char tmp[64];
  int i = 0;
  for (int which = 0; which < 8; which++) {
    tmp[0] = 0;
    if (which == 7 && _f.met_n) {
      if (_f.met_n == 1) snprintf(tmp, sizeof(tmp), "met %s's Starlit", _f.met_name);
      else snprintf(tmp, sizeof(tmp), "met %u Starlits, last %s", _f.met_n, _f.met_name);
    }
    if (which == 0 && _f.new_nodes) snprintf(tmp, sizeof(tmp), "today: met %u new node%s", _f.new_nodes, _f.new_nodes == 1 ? "" : "s");
    if (which == 1 && _f.far_hops) {
      // the hops first: a long name is what gets shortened
      if (_f.far_name[0]) snprintf(tmp, sizeof(tmp), "farthest: %u hop%s, %s", _f.far_hops, _f.far_hops == 1 ? "" : "s", _f.far_name);
      else snprintf(tmp, sizeof(tmp), "farthest today: %u hop%s", _f.far_hops, _f.far_hops == 1 ? "" : "s");
    }
    if (which == 2 && _f.adverts) snprintf(tmp, sizeof(tmp), "today: heard %u advert%s", _f.adverts, _f.adverts == 1 ? "" : "s");
    if (which == 3 && _f.packets) snprintf(tmp, sizeof(tmp), "today: %lu packets heard", (unsigned long)_f.packets);
    if (which == 4 && _f.find_rssi) snprintf(tmp, sizeof(tmp), "found: %d dBm, %s", _f.find_rssi, _f.find_name);
    if (which == 6 && _f.up_name[0]) snprintf(tmp, sizeof(tmp), "upgraded to 2-byte: %s", _f.up_name);
    if (which == 5 && _f.link_set) snprintf(tmp, sizeof(tmp), "best link: %+d dB, %s", (int)lroundf(_f.link_q4 / 4.0f), _f.link_name);
    if (tmp[0] && i++ == k) { copyName(out, tmp, n); return true; }
  }
  return false;
}

void TodayFinds::save() {
  if (!_dirty) return;
  if (_write) _write(&_f, sizeof(_f));
  _dirty = false;
}

// a new day (or the first use): start over
void TodayFinds::roll() {
  load();
  uint32_t d = _today ? _today() : 0;
  if (d == _f.day) return;
  // the time isn't known yet (after a reboot, until the phone or the mesh sets it): keep
  // counting into the saved day rather than wiping it
  if ((d & 0x80000000u) && _f.day && !(_f.day & 0x80000000u)) return;
  memset(&_f, 0, sizeof(_f));
  _f.magic = FINDS_MAGIC;
  _f.day = d;
  _dirty = true;
}

void TodayFinds::load() {
  if (_loaded) return;
  _loaded = true;
  _f.magic = FINDS_MAGIC;  // (no file yet: a fresh record; roll() gives it today)
  F g = {};
  int n = _read ? _read(&g, sizeof(g)) : 0;
  if (n == F_V3_SIZE && g.magic == FINDS_MAGIC_V3) { g.magic = FINDS_MAGIC; n = sizeof(g); }  // the older record: no meetings yet
  if (n == (int)sizeof(g) && g.magic == FINDS_MAGIC) {
    g.met_name[sizeof(g.met_name) - 1] = 0;
    g.far_name[sizeof(g.far_name) - 1] = g.find_name[sizeof(g.find_name) - 1] = g.link_name[sizeof(g.link_name) - 1] = g.up_name[sizeof(g.up_name) - 1] = 0;
    _f = g;
  }
}

}  // namespace vesper
