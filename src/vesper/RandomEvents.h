#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): the Starlit's random
// events (both boards' Starlit page). The idea of a visible dice roll for random encounters is
// from SquachWatch (GPL-3.0: the idea only, no code).
//
// A roll is earned for every so many minutes the screen is on (any page; Starlit menu > Events:
// Rare 20, Normal 10, Often 5; one held at a time, not kept over a restart). The next time the
// Starlit page is open, a d20 drops in and lands:
//   1: a flop (the die bonks it)   2-5: nothing   6-12 common   13-16 uncommon   17-18 rare
//   19: legendary   20: a shiny one, any kind; 1 in 64 of the others too
// Events cheer it up and make it curious (more for the rarer); some can be tapped (a shooting
// star caught, bubbles popped). Also a FREE ROLL every 12 hours (by the clock, so a restart keeps
// it): a die sits by its feet, tap it to roll; about one time in 8 it was never a die: THE MIMIC.
// Starlit menu > Journal counts what turned up. Nothing ever sent.
//
// Here: the settings and the journal (saved by the board: /sf32_events; these bytes are its
// format), earning a roll, the free roll's timing, the roll and what it comes up, the phases'
// timing and the rewards. The board draws it all (where things are, so what a tap hits), reads
// and writes the file, gives the random numbers (the mesh's RNG) and does the pet's side.

#include <stddef.h>
#include <stdint.h>

namespace vesper {

constexpr uint32_t EVENTS_MAGIC = 0x32545645;     // "EVT2": + seasons, the free roll, the mimic
constexpr uint32_t EVENTS_MAGIC_V1 = 0x31545645;  // "EVT1" (its first day, 2026-12-03): moved over when read
constexpr uint32_t FREE_ROLL_EVERY = 12UL * 3600;  // s

enum StarlitEvent : uint8_t {
  EV_STAR, EV_PEBBLE, EV_CLOUD, EV_BUBBLES,  // common (6-12)
  EV_COMET, EV_SATELLITE, EV_UFO,            // uncommon (13-16)
  EV_AURORA, EV_SHOWER,                      // rare (17-18)
  EV_WANDERER,                               // legendary (19)
  EV_MIMIC,                                  // the free roll's die, now and then
  EV_COUNT
};
inline constexpr const char* EV_NAME[EV_COUNT] = {
  "Shooting star", "Space pebble", "Rain cloud", "Glow bubbles", "Comet", "Satellite", "Tiny UFO",
  "Aurora", "Meteor shower", "Wandering Starlit", "Mimic"};
inline constexpr const char* EV_LINE[EV_COUNT] = {
  "A shooting star! Tap to catch it", "A space pebble bounces by", "A little rain cloud drifts over",
  "Glow bubbles! Tap to pop them", "A comet streaks across the sky", "A satellite passes overhead",
  "A tiny UFO says hello", "An aurora lights up the sky", "A meteor shower!", "A wandering Starlit stops by",
  "It was never a die! A mimic!"};
inline constexpr uint16_t EV_MS[EV_COUNT] = {4200, 5200, 7000, 7000, 6500, 6500, 7500, 8000, 7000, 9000, 5600};  // how long each lasts
inline constexpr uint8_t EV_TIER[EV_COUNT] = {0, 0, 0, 0, 1, 1, 1, 2, 2, 3, 1};  // (what it does for its needs)

// the saved file, byte for byte (EVT1: its first day's)
struct EventSaveV1 {
  uint32_t magic;
  uint8_t freq;
  uint8_t _pad[3];
  uint16_t seen[10];
  uint16_t shiny, rolls, flops, caught;
};
struct EventSave {
  uint32_t magic;
  uint8_t freq;                 // 0 off, 1 rare, 2 normal, 3 often
  uint8_t seasons;              // 1: seasonal looks on
  uint8_t _pad[2];
  uint32_t last_free;           // when the last free roll was taken (UTC; 0: never: one waiting)
  uint16_t seen[EV_COUNT];
  uint16_t shiny, rolls, flops, caught, free_rolls, _pad2;
};
static_assert(sizeof(EventSaveV1) == 36, "the EVT1 file's size");
static_assert(sizeof(EventSave) == 48, "the saved file's format: 46 bytes and 2 of padding");
static_assert(offsetof(EventSave, last_free) == 8 && offsetof(EventSave, seen) == 12 && offsetof(EventSave, shiny) == 34 &&
              offsetof(EventSave, free_rolls) == 42, "the saved file's format");

class RandomEvents {
public:
  enum Phase : uint8_t { IDLE, DIE, FLOP, DUD, EVENT, MIMIC };

  // what the board does for it
  struct Board {
    int (*read)(void* into, size_t len);           // the saved file: the bytes read (0: none)
    void (*write)(const void* from, size_t len);
    uint32_t (*rand)(uint32_t lo, uint32_t hi);     // a random number, lo .. hi - 1 (the mesh's RNG)
    void (*boop)();                                 // the pet: bonked (a flop)
    void (*greet)();                                // a happy wiggle
    void (*treat)(int happy, int curious);          // cheered up
  };
  // (nothing read here: the file is read on first use, the board's file system may not be up yet)
  explicit RandomEvents(const Board& b) : _b(b) {}

  void begin() { load(); }
  uint8_t freq() { load(); return _s.freq; }
  void setFreq(uint8_t f) { load(); _s.freq = f % 4; save(); }
  const EventSave& stats() { load(); return _s; }
  bool seasons() { load(); return _s.seasons; }
  void setSeasons(bool on) { load(); _s.seasons = on; save(); }

  // The clock, as the free roll needs it: now_ms the board's millis(); time_known and now (UTC
  // seconds) its clock. The free roll: waiting? (by the clock; without one, every 12 h of running)
  bool freeReady(uint32_t now_ms, bool time_known, uint32_t now);
  void freeText(char* out, size_t n, uint32_t now_ms, bool time_known, uint32_t now);  // Starlit menu: "ready", or how long until one

  // the main loop: screen time earns a roll (one held at a time)
  void tick(bool screen_on, uint32_t now_ms);

  // The Starlit page, each frame: a held roll starts (the board draws its die)...
  bool pending() const { return _pending; }
  void start(uint32_t now_ms);
  // ...and after drawing, the phase moves on when its time is up (the outcome, the rewards)
  void advance(uint32_t now_ms);

  // the free roll's die tapped: a roll (or, now and then, the mimic)
  void useFree(uint32_t now_ms, bool time_known, uint32_t now);
  // a tap caught the shooting star or popped a bubble (the board says which: pop)
  void catchIt(uint32_t now_ms);
  void pop(int i) { _popped |= 1 << i; }

  // the line under its needs while something's on (NULL: the usual one)
  const char* line(uint32_t now_ms, bool time_known, uint32_t now);
  bool busy() const { return _phase != IDLE; }

  // what the board draws
  Phase phase() const { return _phase; }
  uint32_t t0() const { return _t0; }  // when the phase began (now_ms)
  uint8_t roll() const { return _roll; }
  uint8_t event() const { return _ev; }
  bool shiny() const { return _shiny; }
  bool caught() const { return _caught; }
  uint32_t caughtMs() const { return _caught_ms; }
  uint8_t popped() const { return _popped; }  // the bubbles popped (bit i: bubble i)
  uint32_t seed() const { return _seed; }     // the roll's own random number (its look)

  // debug builds (remote: evreset): the journal cleared (after testing), the settings kept, the
  // free roll waiting again
  void resetJournal();
  void forceMimic() { _force_mimic = true; }  // (debug: the next free roll is the mimic)
  // debug builds (remote: petev K [1]): a roll now that comes up event K (shiny with 1)
  void forceEvent(int k, bool shiny) { _force_ev = k % EV_MIMIC; _force_shiny = shiny; forceRoll(shiny ? 20 : 14); }
  // debug builds (remote: petroll N): a roll now, its number N (0: random)
  void forceRoll(int n) { _pending = true; _force = n; }

private:
  Board _b;
  EventSave _s = {};
  bool _loaded = false, _pending = false, _shiny = false, _caught = false;
  Phase _phase = IDLE;
  uint8_t _roll = 0, _ev = 0, _popped = 0;
  int _force = 0;
  bool _force_mimic = false, _force_shiny = false;
  int _force_ev = -1;
  uint32_t _caught_ms = 0, _t0 = 0, _bank = 0, _last_tick = 0, _free_taken_ms = 0;
  uint32_t _seed = 0;
  char _text[48];

  void load();
  void save();
  void outcome(uint32_t now_ms);
  void finish(bool event);
};

}  // namespace vesper
