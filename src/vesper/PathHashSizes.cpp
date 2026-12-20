// Path-hash sizes: see PathHashSizes.h.
#include "PathHashSizes.h"

#include <string.h>

namespace vesper {

bool PathHashSizes::note(const uint8_t* pub_key, uint8_t path_len) {
  uint8_t sz = (path_len >> 6) + 1, hops = path_len & 63;
  if (sz > 3) return false;                // reserved (MeshCore drops these anyway)
  load();
  int at = find(pub_key);
  if (at > 0) at = toFront(at);            // heard again, even directly: the newest (strangers don't push friends out)
  if (sz == 1 && hops == 0) return false;  // a direct advert: its size isn't known from this
  if (at >= 0 && (_d.e[at].v & SIZE) == sz) return false;
  bool upgraded = at >= 0 && (_d.e[at].v & SIZE) == 1 && (_d.e[at].v & NUDGED) && sz >= 2;
  if (at < 0) at = add(pub_key);
  _d.e[at].v = (_d.e[at].v & NUDGED) | sz;
  _dirty = true;
  return upgraded;
}

uint8_t PathHashSizes::get(const uint8_t* pub_key) {
  load();
  int at = find(pub_key);
  return at >= 0 ? (_d.e[at].v & SIZE) : 0;
}

void PathHashSizes::setNudged(const uint8_t* pub_key) {
  load();
  int at = find(pub_key);
  if (at < 0) { at = add(pub_key); _d.e[at].v = 1; }
  if (_d.e[at].v & NUDGED) return;
  _d.e[at].v |= NUDGED;
  _dirty = true;
}

bool PathHashSizes::nudged(const uint8_t* pub_key) {
  load();
  int at = find(pub_key);
  return at >= 0 && (_d.e[at].v & NUDGED);
}

void PathHashSizes::counts(int& multi, int& one, int& nudges) {
  load();
  multi = one = nudges = 0;
  for (int i = 0; i < _d.n; i++) {
    if ((_d.e[i].v & SIZE) >= 2) multi++; else if ((_d.e[i].v & SIZE) == 1) one++;
    if (_d.e[i].v & NUDGED) nudges++;
  }
}

void PathHashSizes::save() {
  if (!_dirty) return;
  if (_write) _write(&_d, 1 + _d.n * sizeof(Entry));
  _dirty = false;
}

int PathHashSizes::find(const uint8_t* k) const {
  for (int i = 0; i < _d.n; i++) if (memcmp(_d.e[i].key, k, 4) == 0) return i;
  return -1;
}

int PathHashSizes::toFront(int at) {  // (order only: saved with the next change)
  Entry e = _d.e[at];
  for (int i = at; i > 0; i--) _d.e[i] = _d.e[i - 1];
  _d.e[0] = e;
  return 0;
}

int PathHashSizes::add(const uint8_t* k) {  // a new one: at the front, the oldest dropped
  if (_d.n < HSZ_MAX) _d.n++;
  for (int i = _d.n - 1; i > 0; i--) _d.e[i] = _d.e[i - 1];
  memcpy(_d.e[0].key, k, 4);
  _d.e[0].v = 0;
  return 0;
}

void PathHashSizes::load() {
  if (_loaded) return;
  _loaded = true;
  // (read straight into the list, which is still empty: a count too big, or fewer entries than
  // it says, and the list stays empty; what was read past the count is never looked at)
  int got = _read ? _read(&_d, sizeof(_d)) : 0;
  if (got < 1) { _d.n = 0; return; }
  if (_d.n > HSZ_MAX || got - 1 < (int)(_d.n * sizeof(Entry))) _d.n = 0;
  for (int i = 0; i < _d.n; i++) {  // (damaged: keep what's sound)
    uint8_t sz = _d.e[i].v & SIZE;
    if (sz < 1 || (_d.e[i].v & ~(SIZE | NUDGED))) { _d.n = i; break; }
  }
}

}  // namespace vesper
