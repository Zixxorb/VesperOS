// The pet: see Pet.h.
#include "Pet.h"

#include <string.h>

namespace vesper {

void Pet::start(uint32_t now_ms, uint32_t packets) {
  if (_begun) return;
  _begun = true;
  PetSave s;
  int n = _read ? _read(&s, sizeof(s)) : 0;
  if (n == (int)sizeof(s) && (s.magic == PET_MAGIC || s.magic == PET_MAGIC_V1) && s.size == sizeof(s) && s.sum == check(s)) {
    _s = s;
    if (s.magic == PET_MAGIC_V1) { _s.magic = PET_MAGIC; _s.day = 0; _dirty = true; }  // (its day was uptime)
    // the time it was switched off or rebooted: rest and needs, as if the screen was off
    uint32_t now = _clock ? _clock() : 0;
    if (_s.rtc && now > _s.rtc) {
      uint32_t gap = now - _s.rtc;
      if (gap > 7UL * 24 * 3600) gap = 7UL * 24 * 3600;  // longer: it hibernated
      age(gap * 1000, false);
    }
  } else {
    fresh(now_ms);
  }
  _last_ms = now_ms;
  _last_pkts = packets;
  _cap_ms = now_ms;
}

uint32_t Pet::today() const {  // the local day, or 0 while the time isn't known
  uint32_t d = _day ? _day() : 0x80000000u;
  return (d & 0x80000000u) ? 0 : d;
}

// The day's caps start over at local midnight (2026-12-20: every 24 h of uptime, kept in the file,
// so each reboot started them over). A day not known yet (the time wasn't, or an older file) is
// taken as today's, the caps kept; the clock set back: the same. While the time isn't known: every
// 24 h of running time since it started.
void Pet::newDay(uint32_t now_ms) {
  uint32_t t = today();
  if (t) {
    if (_s.day == t) return;
    bool next = _s.day && t > _s.day;
    _s.day = t;
    _cap_ms = now_ms;
    if (next) _s.day_fed = _s.day_cur = 0;
    _dirty = true;
  } else if (now_ms - _cap_ms > 24UL * 3600 * 1000) {
    _cap_ms = now_ms;
    _s.day_fed = _s.day_cur = 0;
    _dirty = true;
  }
}

void Pet::fresh(uint32_t now_ms) {
  memset(&_s, 0, sizeof(_s));
  _s.magic = PET_MAGIC;
  _s.size = sizeof(_s);
  _s.fed = 70; _s.curious = 60; _s.rested = 80; _s.happy = 70;
  _s.seed = seedOf(_key());
  _s.born = _clock ? _clock() : 0;
  _s.day = today();
  _cap_ms = now_ms;
  _dirty = true;
}

void Pet::reset(uint32_t now_ms) {
  uint32_t seed = _s.seed;
  fresh(now_ms);
  _s.seed = seed;
  save();
}

void Pet::save() {
  if (!_begun || !_dirty) return;
  _s.rtc = _clock ? _clock() : 0;
  _s.sum = check(_s);
  if (_write) _write(&_s, sizeof(_s));
  _dirty = false;
}

uint32_t Pet::update(uint32_t now_ms, bool screen_on, uint32_t packets) {
  start(now_ms, packets);
  uint32_t d = now_ms - _last_ms;
  if (d >= 60000) {  // whole minutes (age() works in minutes); the rest carries over: updated
    uint32_t used = d - d % 60000;  // every frame on screen, it used to lose it all
    age(used, _was_on);
    _last_ms += used;
  }
  _was_on = screen_on;
  newDay(now_ms);  // the day's caps
  // fed by the packets the radio heard
  uint32_t got = 0;
  if (packets != _last_pkts) {
    got = packets - _last_pkts;
    _last_pkts = packets;
    gain(_s.fed, _s.day_fed, got * 3, 70);
  }
  // curious about adverts and new nodes (counted by onAdvert)
  if (_adverts || _new_nodes) {
    gain(_s.curious, _s.day_cur, _adverts * 2 + _new_nodes * 15, 60);
    _adverts = _new_nodes = 0;
  }
  return got;
}

uint32_t Pet::onScreen(uint32_t now_ms, bool on, uint32_t packets) {
  if (!_begun) return 0;
  return update(now_ms, on, packets);
}

void Pet::onAdvert(bool is_new) {
  if (_adverts < 250) _adverts++;
  if (is_new && _new_nodes < 50) _new_nodes++;
}

bool Pet::pet(uint32_t now_ms) {
  if (now_ms - _react_at < 1200 && _react) return false;
  bump(_s.happy, 8);
  react(1, 1600, now_ms);
  return true;
}

bool Pet::boop(uint32_t now_ms, uint32_t len) {
  if (_react && now_ms - _react_at < 600) return false;
  bump(_s.happy, 3);
  react(3, len, now_ms);
  return true;
}

void Pet::play(uint32_t now_ms) {
  bump(_s.happy, 18);
  _s.rested = _s.rested > 6 ? _s.rested - 4 : 2;
  _dirty = true;
  react(2, 3200, now_ms);
}

int Pet::reaction(uint32_t now_ms) const { return (_react && now_ms - _react_at < _react_len) ? _react : 0; }

const char* Pet::contextLine() const {
  if (_ctx & CTX_SOS) return "it's worried: SOS is on";
  if (_ctx & CTX_MAIL) return "it has mail: tap it";
  if (_ctx & CTX_NIGHT) return "it's asleep: night hours";
  if (_ctx & CTX_LOWPOWER) return "it's napping: low power";
  if (_ctx & CTX_LOWBATT) return "it's drowsy: battery low";
  if (_ctx & CTX_CHARGING) return "it's charging up";
  return NULL;
}

int Pet::mood(uint32_t now_ms) const {
  if (reaction(now_ms)) return EXCITED;
  if (_s.rested < 25) return SLEEPY;
  if (_s.fed < 25) return HUNGRY;
  if (_s.happy < 20) return SAD;
  if (_s.curious < 25) return BORED;
  if (_s.fed > 60 && _s.happy > 60 && _s.rested > 50 && _s.curious > 50) return HAPPY;
  return CONTENT;
}

const char* Pet::moodName(int m) {
  static const char* const N[] = {"content", "happy", "excited", "sleepy", "hungry", "bored", "a bit sad"};
  return N[m];
}

Pet::Look Pet::lookOf(uint32_t seed, int kind) {
  Look l;
  l.colour = seed & 7;
  int k = kind >= 0 ? kind : (int)((seed >> 3) & 3);
  l.kind = k;
  l.eyes = (seed >> 9) & 3;
  l.head = (seed >> 12) % 5;
  l.build = (seed >> 15) % 5;
  // its parts: ears/horns, tail, wings and markings mix, each its kind's own about half the time
  // (from a second hash of the seed: no new data)
  uint32_t mx = seed * 2246822519u; mx ^= mx >> 15; mx *= 3266489917u; mx ^= mx >> 13;
  auto pick = [&](int own, int n, int sh) { return ((mx >> sh) & 1) ? own : (own + 1 + (int)((mx >> (sh + 1)) % (n - 1))) % n; };
  static const uint8_t OWN_TOP[4] = {TOP_HORNS, TOP_CRYSTAL, TOP_STALKS, TOP_FLAME};
  static const uint8_t OWN_TAIL[4] = {TAIL_SPADE, TAIL_COMET, TAIL_NONE, TAIL_FLAME};
  static const uint8_t OWN_WING[4] = {WING_BACK, WING_NONE, WING_PETAL, WING_NONE};
  l.top = pick(OWN_TOP[k], 4, 0);
  l.tail = k == GLIMMER ? TAIL_NONE : pick(OWN_TAIL[k] == TAIL_FLAME ? 2 : OWN_TAIL[k], 3, 3);
  l.wing = k == GLIMMER ? WING_PETAL : pick(OWN_WING[k], 3, 6);
  l.marks = (mx >> 9) % 3;
  return l;
}

const char* Pet::kindName(int k) {
  static const char* const N[] = {"Drake", "Fluff", "Glimmer", "Ember"};
  return N[k & 3];
}

uint32_t Pet::seedOf(const uint8_t* pub_key) {
  uint32_t h = 2166136261u;  // FNV-1a over the public key
  for (int i = 0; i < PET_KEY_LEN; i++) { h ^= pub_key[i]; h *= 16777619u; }
  return h ? h : 1;
}

uint32_t Pet::check(const PetSave& s) {
  const uint8_t* p = (const uint8_t*)&s;
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < offsetof(PetSave, sum); i++) { h ^= p[i]; h *= 16777619u; }
  return h;
}

// needs over time: on-screen time tires it a little, off-screen time is sleep. Closed form,
// with floors: it never falls below "a bit low", whatever the gap.
void Pet::age(uint32_t ms, bool screen_on) {
  uint32_t min = ms / 60000;
  if (!min) return;
  auto down = [](uint8_t& v, uint32_t amount, int floor) { v = (int32_t)v - (int32_t)amount < floor ? (v < floor ? v : floor) : v - amount; };
  down(_s.fed, min / 30, 15);
  down(_s.curious, min / 20, 10);
  down(_s.happy, min / 15, 10);
  if (screen_on) down(_s.rested, min / 3, 5);
  else _s.rested = _s.rested + min / 2 > 100 ? 100 : _s.rested + min / 2;
  _dirty = true;
}

void Pet::gain(uint8_t& v, uint8_t& today, uint32_t want, int cap) {
  uint32_t room = today < cap ? cap - today : 0;
  if (want > room) want = room;
  if (!want) return;
  today += want;
  v = v + want > 100 ? 100 : v + want;
  _dirty = true;
}

}  // namespace vesper
