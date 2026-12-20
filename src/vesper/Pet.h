#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): the pet (the Starlit, on
// the Games page). Its needs (fed, curious, rested, happy) and how they rise and fall: fed by the
// mesh traffic the radio hears anyway, curious from adverts and new nodes, rested while the screen
// is off, happy from being petted and played with. Daily caps on what the mesh gives, its reactions
// to taps, its mood, the line about what the device is doing, and its look as data (its kind,
// colours and parts, all from a seed made from the node's public key: the drawing stays on the
// board). It never transmits, and nothing runs while the screen is off: time away is caught up in
// one step when it's next looked at. No death, no nagging: low moods just recover. Kept in a file
// (the board's /sf32_pet: these bytes are its format).

#include <stddef.h>
#include <stdint.h>

namespace vesper {

constexpr uint32_t PET_MAGIC = 0x32544550;     // "PET2": the day's caps from the local day
constexpr uint32_t PET_MAGIC_V1 = 0x31544550;  // "PET1": its day was uptime (read: the day not known)
constexpr int PET_KEY_LEN = 32;             // a public key's bytes (MeshCore's PUB_KEY_SIZE): its look comes from them

// The file, byte for byte (not packed: as the compiler lays it out on every board).
struct PetSave {
  uint32_t magic;
  uint16_t size;
  uint8_t fed, curious, rested, happy;  // 0..100
  uint8_t gap[2];    // (the compiler's padding before seed, named: it's in the file and in its check)
  uint32_t seed;     // the look (from the public key the first time; kept if the key changes)
  uint32_t rtc;      // RTC time of the last update (0: unknown) for the time between boots
  uint32_t born;     // RTC time it hatched (0: unknown)
  uint8_t day_fed, day_cur;  // gained today (daily caps)
  uint16_t pad;
  uint32_t day;      // the local day the caps are for (days since 1970, local time; 0: not known)
  uint32_t sum;      // check
};

class Pet {
public:
  typedef int (*ReadFn)(void* into, size_t len);  // the saved file: the bytes read (0: none)
  typedef void (*WriteFn)(const void* from, size_t len);
  typedef uint32_t (*ClockFn)();                  // the RTC's time; 0 while it isn't known
  typedef const uint8_t* (*KeyFn)();              // this node's public key (PET_KEY_LEN bytes)
  // today's local day number; the top bit set (0x80000000 | ...) while the time isn't known
  typedef uint32_t (*DayFn)();

  // The board's side, given up front. Nothing is read here: the pet starts (reads its file) when
  // it's first brought up to date. The key is asked for only when a new one hatches.
  // The day's caps start over at local midnight (day: none, the time never known: every 24 h of
  // running time, counted from when it started, so a reboot never starts them over).
  constexpr Pet(ReadFn read, WriteFn write, ClockFn clock, KeyFn key, DayFn day = nullptr)
      : _read(read), _write(write), _clock(clock), _key(key), _day(day) {}

  // ---- state ----
  bool started() const { return _begun; }
  // (update() does this the first time; packets: the radio's running total heard)
  void start(uint32_t now_ms, uint32_t packets);
  void reset(uint32_t now_ms);  // Settings > Games > Reset pet: fresh needs, the same look; saved
  void save();                  // (only once started, and only if something changed)

  // Bring it up to now: the time since the last update, as screen-on or screen-off time.
  // Delta-based, so calling it more often changes nothing (the page draws it during drags too).
  // Returns the packets heard since the last time (the board counts them in today's finds).
  uint32_t update(uint32_t now_ms, bool screen_on, uint32_t packets);
  // screen on/off: caught up (nothing before it started; saving: the caller, throttled)
  uint32_t onScreen(uint32_t now_ms, bool on, uint32_t packets);
  void onAdvert(bool is_new);  // from the mesh (any time): just counted, in RAM

  // ---- care (taps on its page) ----
  bool pet(uint32_t now_ms);  // stroked: false if it's still reacting to the last one
  // a tap: a little startle (len: how long it shows; 900 ms, longer in debug builds to screenshot)
  bool boop(uint32_t now_ms, uint32_t len = 900);
  void play(uint32_t now_ms);  // a hold on it (or Play in its menu)
  int reaction(uint32_t now_ms) const;  // 1 petted, 2 playing, 3 booped; 0 none
  uint32_t reactionAt() const { return _react_at; }    // (for its animation: when it started,
  uint32_t reactionLen() const { return _react_len; }  // and how long it lasts)
  // another Starlit came near (the caller limits how often): happier and more curious
  void meet() { bump(_s.happy, 10); bump(_s.curious, 10); }
  void greet(uint32_t now_ms) { react(1, 1600, now_ms); }  // the visitor arrives: a happy wiggle
  void treat(int happy, int curious) { bump(_s.happy, happy); bump(_s.curious, curious); }  // a random event

  // ---- mood ----
  // (the values are sent to nearby Starlits when they meet: keep them)
  enum Mood { CONTENT, HAPPY, EXCITED, SLEEPY, HUNGRY, BORED, SAD };
  // What the rest of the device is doing, so your Starlit reflects it (set by its page each frame;
  // friends' Starlits ignore it). In priority order for the bottom line.
  enum Ctx { CTX_SOS = 1, CTX_NIGHT = 2, CTX_LOWPOWER = 4, CTX_MAIL = 8, CTX_LOWBATT = 16, CTX_CHARGING = 32 };
  void setContext(uint8_t c) { _ctx = c; }
  uint8_t context() const { return _ctx; }
  // the line under its bars for the device's state (NULL: nothing to say, show its mood)
  const char* contextLine() const;
  int mood(uint32_t now_ms) const;
  static const char* moodName(int m);
  const PetSave& stats() const { return _s; }
  uint32_t seed() const { return _s.seed; }

  // ---- its look, as data (the board draws it) ----
  // Its kind sets the shape and face: Drake (horns, wings, a spade tail), Fluff (a puffball, a
  // comet tail), Glimmer (floats: light-stalks, petal wings), Ember (squat, flame tufts and tail).
  // What's on its head, its tail and its wings are its kind's own about half the time.
  enum Kind { DRAKE, FLUFF, GLIMMER, EMBER };
  enum Top { TOP_HORNS, TOP_CRYSTAL, TOP_STALKS, TOP_FLAME };   // what's on its head
  enum Tail { TAIL_SPADE, TAIL_COMET, TAIL_FLAME, TAIL_NONE };  // (the floating Glimmer: none)
  enum Wing { WING_NONE, WING_BACK, WING_PETAL };
  struct Look {
    uint8_t kind;         // Kind
    uint8_t colour;       // its body's colour, 0-7 (mint, apricot, violet, sky, rose, gold, leaf, orchid)
    uint8_t eyes;         // its irises, 0-3 (amber, violet, teal, warm brown)
    uint8_t head, build;  // its head's and body's size, 0-4 (92% up to 108%, in steps of 4%)
    uint8_t top, tail, wing;  // Top, Tail, Wing
    uint8_t marks;        // 0 none, 1 spots, 2 stripes
  };
  // a seed's look (kind: -1 its own, or 0-3 to have it as another kind)
  static Look lookOf(uint32_t seed, int kind = -1);
  static const char* kindName(int k);
  // the look of a node's Starlit, from its public key (PET_KEY_LEN bytes; ours and friends' alike)
  static uint32_t seedOf(const uint8_t* pub_key);
  static uint32_t check(const PetSave& s);  // the file's check: FNV-1a over everything before sum

private:
  PetSave _s = {};
  bool _begun = false, _dirty = false, _was_on = true;
  uint32_t _last_ms = 0;
  uint32_t _last_pkts = 0;
  uint8_t _adverts = 0, _new_nodes = 0, _ctx = 0;
  int _react = 0;
  uint32_t _react_at = 0, _react_len = 0;
  ReadFn _read = nullptr;
  WriteFn _write = nullptr;
  ClockFn _clock = nullptr;
  KeyFn _key = nullptr;
  DayFn _day = nullptr;
  uint32_t _cap_ms = 0;  // (the time not known: when the caps last started over, uptime)
  uint32_t today() const;
  void newDay(uint32_t now_ms);

  void fresh(uint32_t now_ms);
  void age(uint32_t ms, bool screen_on);
  void gain(uint8_t& v, uint8_t& today, uint32_t want, int cap);
  void bump(uint8_t& v, int by) { v = v + by > 100 ? 100 : v + by; _dirty = true; }
  void react(int kind, uint32_t len, uint32_t now_ms) { _react = kind; _react_at = now_ms; _react_len = len; }
};

static_assert(sizeof(PetSave) == 36, "the saved pet's format");
static_assert(offsetof(PetSave, seed) == 12 && offsetof(PetSave, day_fed) == 24 && offsetof(PetSave, sum) == 32, "the saved pet's format");

}  // namespace vesper
