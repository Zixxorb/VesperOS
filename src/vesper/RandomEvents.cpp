// The Starlit's random events: see RandomEvents.h.
#include "RandomEvents.h"

#include <stdio.h>
#include <string.h>

namespace vesper {

bool RandomEvents::freeReady(uint32_t now_ms, bool time_known, uint32_t now) {
  load();
  if (time_known) return !_s.last_free || now - _s.last_free >= FREE_ROLL_EVERY || now < _s.last_free;
  return !_free_taken_ms || now_ms - _free_taken_ms >= FREE_ROLL_EVERY * 1000UL;
}

void RandomEvents::freeText(char* out, size_t n, uint32_t now_ms, bool time_known, uint32_t now) {
  if (freeReady(now_ms, time_known, now)) { snprintf(out, n, "ready"); return; }
  uint32_t left = time_known ? FREE_ROLL_EVERY - (now - _s.last_free) : FREE_ROLL_EVERY - (now_ms - _free_taken_ms) / 1000;
  if (left >= 3600) snprintf(out, n, "in %lu h", (unsigned long)((left + 1800) / 3600));
  else snprintf(out, n, "in %lu min", (unsigned long)((left + 59) / 60));
}

void RandomEvents::tick(bool screen_on, uint32_t now_ms) {
  load();
  uint32_t dt = _last_tick ? now_ms - _last_tick : 0;
  _last_tick = now_ms;
  if (!screen_on || !_s.freq || _pending || _phase != IDLE) return;
  _bank += dt;
  static const uint32_t EVERY[4] = {0, 20UL * 60000, 10UL * 60000, 5UL * 60000};
  if (_bank >= EVERY[_s.freq]) { _bank = 0; _pending = true; }
}

void RandomEvents::start(uint32_t now_ms) {
  _pending = false;
  _roll = _force ? _force : (uint8_t)_b.rand(1, 21);
  _force = 0;
  _seed = _b.rand(1, 0x7FFFFFFF);
  _phase = DIE;
  _t0 = now_ms;
  _caught = false;
  _popped = 0;
  _s.rolls++;
}

// the die lands at 1.9 s; a flop and a dud fade out, an event plays for its own time
void RandomEvents::advance(uint32_t now_ms) {
  uint32_t t = now_ms - _t0;
  switch (_phase) {
    case DIE: if (t >= 1900) outcome(now_ms); break;
    case FLOP: if (t >= 2600) finish(false); break;
    case DUD: if (t >= 1800) finish(false); break;
    case MIMIC: if (t >= EV_MS[EV_MIMIC]) finish(true); break;
    case EVENT: if (t >= EV_MS[_ev]) finish(true); break;
    default: break;
  }
}

void RandomEvents::outcome(uint32_t now_ms) {
  _t0 = now_ms;
  if (_roll == 1) { _phase = FLOP; _b.boop(); _s.flops++; return; }
  if (_roll <= 5) { _phase = DUD; return; }
  _shiny = _roll == 20 || _b.rand(0, 64) == 0;
  int tier = _roll <= 12 ? 0 : _roll <= 16 ? 1 : _roll <= 18 ? 2 : _roll == 19 ? 3 : (int)_b.rand(0, 4);
  static const uint8_t FIRST[4] = {EV_STAR, EV_COMET, EV_AURORA, EV_WANDERER}, COUNT[4] = {4, 3, 2, 1};
  _ev = FIRST[tier] + _b.rand(0, COUNT[tier]);
  if (_force_ev >= 0) { _ev = _force_ev; _shiny = _force_shiny; _force_ev = -1; }  // (debug: petev)
  _phase = EVENT;
  _b.greet();
}

void RandomEvents::finish(bool event) {
  if (event) {
    static const int HAPPY[4] = {4, 6, 10, 15}, CURIOUS[4] = {6, 10, 14, 20};
    int tr = EV_TIER[_ev];
    _b.treat(HAPPY[tr] + (_shiny ? 10 : 0), CURIOUS[tr]);
    if (_s.seen[_ev] < 0xFFFF) _s.seen[_ev]++;
    if (_shiny && _s.shiny < 0xFFFF) _s.shiny++;
  }
  save();  // (the counts: one write an event)
  _phase = IDLE;
  _shiny = false;
}

void RandomEvents::useFree(uint32_t now_ms, bool time_known, uint32_t now) {
  _s.last_free = time_known ? now : 1;
  _free_taken_ms = now_ms | 1;
  if (_s.free_rolls < 0xFFFF) _s.free_rolls++;
  if (_force_mimic || _b.rand(0, 8) == 0) {
    _force_mimic = false;
    _phase = MIMIC;
    _ev = EV_MIMIC;
    _shiny = false;
    _t0 = now_ms;
    save();
    return;
  }
  save();
  _pending = true;  // (the roll itself: as any other, from here)
}

void RandomEvents::catchIt(uint32_t now_ms) {
  _caught = true;
  _caught_ms = now_ms;
  if (_s.caught < 0xFFFF) _s.caught++;
  _b.treat(6, 2);
  _b.greet();
}

const char* RandomEvents::line(uint32_t now_ms, bool time_known, uint32_t now) {
  uint32_t t = now_ms - _t0;
  switch (_phase) {
    case DIE: if (t < 1300) return "Rolling..."; snprintf(_text, sizeof(_text), "Rolled %d", _roll); return _text;
    case FLOP: return "Ouch! A 1: the die bonked it";
    case DUD: snprintf(_text, sizeof(_text), "Rolled %d: nothing this time", _roll); return _text;
    case MIMIC: return EV_LINE[EV_MIMIC];
    case EVENT:
      if (_caught) return _ev == EV_BUBBLES ? "Pop!" : "Caught it!";
      if (_shiny) { snprintf(_text, sizeof(_text), "Shiny! %s", EV_LINE[_ev]); return _text; }
      return EV_LINE[_ev];
    default:
      if (_pending || !freeReady(now_ms, time_known, now) || ((now_ms / 4000) % 3)) return NULL;
      return "A free roll: tap the die";  // (now and then, while it waits)
  }
}

void RandomEvents::resetJournal() {
  load();
  uint8_t f = _s.freq, se = _s.seasons;
  memset(&_s, 0, sizeof(_s));
  _s.freq = f;
  _s.seasons = se;
  _free_taken_ms = 0;
  save();
}

// read once, on first use; an EVT1 file is carried over; anything else (or none): the defaults
void RandomEvents::load() {
  if (_loaded) return;
  _loaded = true;
  EventSave s = {};
  int n = _b.read ? _b.read(&s, sizeof(s)) : 0;
  if (n == (int)sizeof(s) && s.magic == EVENTS_MAGIC) _s = s;
  else if (n == (int)sizeof(EventSaveV1) && s.magic == EVENTS_MAGIC_V1) {  // the first day's: carried over
    EventSaveV1 v;
    memcpy(&v, &s, sizeof(v));
    memset(&_s, 0, sizeof(_s));
    _s.magic = EVENTS_MAGIC;
    _s.freq = v.freq;
    _s.seasons = 1;
    memcpy(_s.seen, v.seen, sizeof(v.seen));
    _s.shiny = v.shiny; _s.rolls = v.rolls; _s.flops = v.flops; _s.caught = v.caught;
  }
  if (_s.magic != EVENTS_MAGIC) { memset(&_s, 0, sizeof(_s)); _s.magic = EVENTS_MAGIC; _s.freq = 2; _s.seasons = 1; }  // (Normal, seasons on)
  if (_s.freq > 3) _s.freq = 2;  // (only a damaged file: EVERY has 4; Normal)
}

void RandomEvents::save() {
  _s.magic = EVENTS_MAGIC;
  if (_b.write) _b.write(&_s, sizeof(_s));
}

}  // namespace vesper
