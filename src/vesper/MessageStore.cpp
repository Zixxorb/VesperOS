// The message history's store: see MessageStore.h.
#include "MessageStore.h"

#include <stdio.h>
#include <string.h>

#include "Mentions.h"
#include "Text.h"

namespace vesper {

void MessageStore::path(const Conv& c, char* out, size_t n) {
  snprintf(out, n, "%s/%c%02x%02x%02x%02x%02x%02x", MSG_DIR, c.chan ? 'c' : 'd', c.key[0], c.key[1], c.key[2], c.key[3], c.key[4], c.key[5]);
}

void MessageStore::load() {
  if (_convs) return;
  _convs = (Conv*)_h->alloc(sizeof(Conv) * CONV_MAX);
  if (!_convs) return;
  memset(_convs, 0, sizeof(Conv) * CONV_MAX);
  if (!_h->exists(MSG_DIR)) _h->mkdir(MSG_DIR);
  if (_h->open(MSG_INDEX, "r")) {
    if (_h->size() == sizeof(Conv) * CONV_MAX) _h->read(_convs, sizeof(Conv) * CONV_MAX);
    _h->close();
  }
  for (int i = 0; i < CONV_MAX; i++) {  // (a damaged index: its text never runs past its own place)
    _convs[i].title[sizeof(_convs[i].title) - 1] = 0;
    _convs[i].last[sizeof(_convs[i].last) - 1] = 0;
  }
}

// The file is the truth: the records it holds, read the first time each conversation is used
// after boot. The index's count is saved up to 30 s after a message is written (fewer flash
// writes), so a restart, a crash or a flat battery in between leaves it behind (or ahead, after a
// trim): new records would then be numbered wrong (statuses on older messages, the newest hidden,
// a trim dropping them). (2026-12-20)
void MessageStore::check(int ci) {
  if (!_convs || ci < 0 || ci >= CONV_MAX || ((_checked >> ci) & 1)) return;
  _checked |= (uint64_t)1 << ci;
  Conv& c = _convs[ci];
  char p[24];
  path(c, p, sizeof(p));
  uint32_t n = 0;
  if (_h->open(p, "r")) {
    n = (uint32_t)(_h->size() / sizeof(ConvRec));  // (a half-written record at the end: not counted)
    _h->close();
  } else if (_h->exists(p)) {
    return;  // (there, but couldn't be read: left as it was)
  }
  if (n > 0xFFFF) n = 0xFFFF;
  if (n != c.count) {
    c.count = (uint16_t)n;
    cacheDrop(ci);
    _dirty = true;
  }
}

bool MessageStore::saveDue(uint32_t now_ms, bool dark) const {
  return _dirty && (now_ms - _saved_at > 30000 || dark);
}

void MessageStore::save() {
  if (!_convs) return;
  if (_h->open(MSG_INDEX, "w")) { _h->write(_convs, sizeof(Conv) * CONV_MAX); _h->close(); }
  _dirty = false;
  _saved_at = _h->nowMs();  // (after the write: it takes a while)
}

ConvCache* MessageStore::cacheFor(int ci) {
  if (!_cache) {
    _cache = (ConvCache*)_h->alloc(sizeof(ConvCache) * CONV_MAX);
    if (!_cache) return nullptr;
    for (int i = 0; i < CONV_MAX; i++) _cache[i].loaded = false;
  }
  return ci >= 0 && ci < CONV_MAX ? &_cache[ci] : nullptr;
}

void MessageStore::cacheDrop(int ci) { ConvCache* k = cacheFor(ci); if (k) k->loaded = false; }

int MessageStore::find(bool chan, const uint8_t key[6], const char* title, bool create) {
  load();
  if (!_convs) return -1;
  for (int i = 0; i < CONV_MAX; i++)
    if (_convs[i].used && _convs[i].chan == chan && memcmp(_convs[i].key, key, 6) == 0) {
      if (title && title[0] && strcmp(_convs[i].title, title) != 0) {
        snprintf(_convs[i].title, sizeof(_convs[i].title), "%s", title);
        utf8Trim(_convs[i].title);
        _dirty = true;
      }
      return i;
    }
  if (!create) return -1;
  int slot = -1;
  for (int i = 0; i < CONV_MAX && slot < 0; i++) if (!_convs[i].used) slot = i;
  if (slot < 0) {  // full: the least recent goes (never the one on screen: hold)
    for (int i = 0; i < CONV_MAX; i++)
      if (i != _hold && (slot < 0 || _convs[i].last_ts < _convs[slot].last_ts)) slot = i;
    char p[24];
    path(_convs[slot], p, sizeof(p));
    _h->remove(p);
    _evicted |= (uint64_t)1 << slot;  // (what pointed at it lets go: takeEvicted)
  }
  cacheDrop(slot);
  _checked &= ~((uint64_t)1 << slot);  // (its file: a lost index's history comes back with it)
  Conv& c = _convs[slot];
  memset(&c, 0, sizeof(c));
  c.used = 1;
  c.chan = chan;
  memcpy(c.key, key, 6);
  snprintf(c.title, sizeof(c.title), "%s", title ? title : "");
  utf8Trim(c.title);
  _dirty = true;
  return slot;
}

ConvCache* MessageStore::loadCache(int ci) {
  check(ci);
  ConvCache* k = cacheFor(ci);
  if (!k) return nullptr;
  if (k->loaded) return k;
  const Conv& c = _convs[ci];
  k->first = c.count > CONV_CACHE ? c.count - CONV_CACHE : 0;
  k->n = 0;
  if (c.count > 0) {
    char p[24];
    path(c, p, sizeof(p));
    if (!_h->open(p, "r")) return nullptr;
    _h->seek((size_t)k->first * sizeof(ConvRec));
    k->n = _h->read(k->r, sizeof(ConvRec) * (c.count - k->first)) / sizeof(ConvRec);
    _h->close();
  }
  k->loaded = true;
  return k;
}

bool MessageStore::read(int ci, int recno, ConvRec& r) {
  check(ci);
  ConvCache* k = cacheFor(ci);
  if (k && k->loaded && recno >= k->first && recno < k->first + k->n) { r = k->r[recno - k->first]; return true; }
  char p[24];
  path(_convs[ci], p, sizeof(p));
  if (!_h->open(p, "r")) return false;
  bool ok = _h->seek((size_t)recno * sizeof(ConvRec)) && _h->read(&r, sizeof(r)) == sizeof(r);
  _h->close();
  return ok;
}

void MessageStore::write(int ci, int recno, const ConvRec& r) {
  check(ci);
  ConvCache* k = cacheFor(ci);
  if (k && k->loaded && recno >= k->first && recno < k->first + k->n) k->r[recno - k->first] = r;
  char p[24];
  path(_convs[ci], p, sizeof(p));
  if (!_h->open(p, "r+")) return;
  if (_h->seek((size_t)recno * sizeof(ConvRec))) _h->write(&r, sizeof(r));
  _h->close();
}

void MessageStore::noteLast(Conv& c, const ConvRec& r) {
  c.last_ts = r.ts;
  char t[sizeof(c.last)];
  plainMentions(t, sizeof(t), r.text);  // ("@[name]" as "@name")
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-truncation"  // (cut short on purpose: the list shows the start)
  if (r.sender[0]) snprintf(c.last, sizeof(c.last), "%s: %s", r.sender, t);
  else snprintf(c.last, sizeof(c.last), "%s%s", r.out ? "You: " : "", t);
#pragma GCC diagnostic pop
  utf8Trim(c.last);
  _dirty = true;
}

int MessageStore::append(int ci, const ConvRec& r) {
  check(ci);
  Conv& c = _convs[ci];
  char p[24];
  path(c, p, sizeof(p));
  // at its place, after the records counted (2026-12-20: was "a", the file's end: a half-written
  // record from a power cut threw every later one out of line); only counted once written
  if (c.count ? !_h->open(p, "r+") : !_h->open(p, "w")) return -1;
  bool wrote = _h->seek((uint32_t)c.count * sizeof(ConvRec)) && _h->write(&r, sizeof(r)) == sizeof(r);
  _h->close();
  if (!wrote) return -1;
  int recno = c.count++;
  noteLast(c, r);
  if (ConvCache* k = cacheFor(ci)) {
    if (k->loaded && recno == k->first + k->n) {  // (the next one: kept, the oldest out when full)
      if (k->n == CONV_CACHE) { memmove(k->r, k->r + 1, sizeof(ConvRec) * (CONV_CACHE - 1)); k->first++; k->n--; }
      k->r[k->n++] = r;
    } else if (k->loaded) {
      k->loaded = false;  // (out of step: read again when needed)
    }
  }
  if (c.count > CONV_TRIM_AT) {  // keep the newest CONV_KEEP
    int drop = c.count - CONV_KEEP;
    if (!_keep) _keep = (ConvRec*)_h->alloc(sizeof(ConvRec) * CONV_KEEP);
    if (_keep) {
      bool in = _h->open(p, "r");
      bool ok = in && _h->seek((size_t)drop * sizeof(ConvRec)) && _h->read(_keep, sizeof(ConvRec) * CONV_KEEP) == sizeof(ConvRec) * CONV_KEEP;
      if (in) _h->close();
      // (2026-12-20: only once rewritten; a rewrite that couldn't open left the file as it was,
      // and its count isn't changed: tried again at the next one)
      if (ok && _h->open(p, "w")) {
        int kept = (int)(_h->write(_keep, sizeof(ConvRec) * CONV_KEEP) / sizeof(ConvRec));  // (short: disk full)
        _h->close();
        c.count = kept;
        recno -= drop;
        if (recno >= kept) recno = -1;  // (not written back)
        cacheDrop(ci);  // (the numbers moved)
        _shift_ci = ci;
        _shift_n = drop;
      }
    }
  }
  return recno;
}

bool MessageStore::takeShift(int& ci, int& drop) {
  if (_shift_ci < 0) return false;
  ci = _shift_ci;
  drop = _shift_n;
  _shift_ci = -1;
  return true;
}

int MessageStore::readNewest(int ci, int shown, ConvRec* into) {
  check(ci);
  const Conv& c = _convs[ci];
  int from = c.count > shown ? c.count - shown : 0;
  char p[24];
  path(c, p, sizeof(p));
  if (!_h->open(p, "r")) return -1;
  _h->seek((size_t)from * sizeof(ConvRec));
  int nrec = _h->read(into, sizeof(ConvRec) * (c.count - from)) / (int)sizeof(ConvRec);
  _h->close();
  return nrec;
}

void MessageStore::preload() {
  if (_preload >= CONV_MAX) return;
  load();  // (the list itself: read on first use, perhaps not yet)
  if (_convs && _convs[_preload].used) loadCache(_preload);
  _preload++;
}

int MessageStore::order(int* out, int n) const {
  int k = 0;
  bool taken[CONV_MAX] = {};
  while (k < n && _convs) {
    int best = -1;
    for (int i = 0; i < CONV_MAX; i++)
      if (_convs[i].used && !taken[i] && (best < 0 || _convs[i].last_ts > _convs[best].last_ts)) best = i;
    if (best < 0) break;
    taken[best] = true;
    out[k++] = best;
  }
  return k;
}

int MessageStore::newest(int* out, int n) {
  load();
  return order(out, n);
}

int MessageStore::findTitle(const char* title, bool chan) {
  load();
  if (!_convs) return -1;
  int best = -1;
  for (int i = 0; i < CONV_MAX; i++)
    if (_convs[i].used && _convs[i].chan == chan && strcmp(_convs[i].title, title) == 0 &&
        (best < 0 || _convs[i].last_ts > _convs[best].last_ts)) best = i;
  return best;
}

int32_t MessageStore::bytes() {
  load();
  if (!_convs) return 0;
  int32_t n = sizeof(Conv) * CONV_MAX;
  for (int i = 0; i < CONV_MAX; i++) if (_convs[i].used) n += (int32_t)_convs[i].count * sizeof(ConvRec);
  return n;
}

void MessageStore::countUnread(int ci) {
  if (_convs[ci].unread < 255) _convs[ci].unread++;
}

void MessageStore::markRead(int ci) {
  _convs[ci].unread = 0;
  _dirty = true;
}

void MessageStore::markAllRead() {
  load();
  if (!_convs) return;
  for (int i = 0; i < CONV_MAX; i++) if (_convs[i].used && _convs[i].unread) { _convs[i].unread = 0; _dirty = true; }
}

void MessageStore::dropEmpty(int ci) {
  if (!_convs) return;
  check(ci);
  if (ci >= 0 && _convs[ci].used && _convs[ci].count == 0) { _convs[ci].used = 0; _dirty = true; }
}

}  // namespace vesper
