#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): heard repeats, and
// resending (Settings > Resend). Every channel message this board sends (from the phone app, the
// bot or SOS) is remembered by its packet hash. When a repeater passes it on, the board hears the
// same packet again with a longer path: a "repeat", the proof it got out. With Resend on, a message
// with no repeat heard within a few seconds is sent again, byte for byte: repeaters that already
// passed it on recognise it and drop it, so only the ones that missed it carry it.
// The board decodes what its radio sends and hears (MeshCore's packets, their hash) and does the
// resending; this decides what is ours, what counts as a repeat, and when a resend is due.

#include <stdint.h>

namespace vesper {

constexpr int ECHO_N = 4;                 // messages followed at a time (the newest win)
constexpr uint32_t ECHO_WAIT_MS = 6000;   // + 3 x its airtime: how long to listen for a repeat
constexpr uint32_t ECHO_KEEP_MS = 60000;  // repeats still counted (for the result) this long after sending
constexpr uint8_t ECHO_TAG_BOT = 1;

constexpr uint8_t RESEND_TRIES[] = {0, 1, 2, 3};  // Settings > Resend: Off, 1x, 2x, 3x
constexpr int NUM_RESEND = 4;

constexpr int ECHO_HASH_SIZE = 8;    // a packet's hash (MeshCore's MAX_HASH_SIZE)
constexpr int ECHO_MAX_BYTES = 255;  // a packet's most bytes (MeshCore's MAX_TRANS_UNIT)
constexpr int ECHO_TAGS_MAX = 3;     // tags with a result: 0 (none), the bot's, our messages (the T-Deck's, the phone's)
constexpr int ECHO_TAG_QUEUE = 4;    // tagged messages waiting to go out, in order
constexpr uint32_t ECHO_TAG_WAIT_MS = 30000;  // a tag whose message hasn't gone out by then: dropped

class HeardRepeats {
public:
  // tags: results are kept for tags 1 .. tags - 1 (the board's: the T-Deck has one more)
  constexpr explicit HeardRepeats(int tags) : _tags(tags > ECHO_TAGS_MAX ? ECHO_TAGS_MAX : tags) {}

  // what the board's resend did: sent; no packet free in its pool (try again next time round);
  // the saved bytes didn't decode (given up)
  enum Resend { RESENT, NO_PACKET, BAD_BYTES };
  typedef Resend (*ResendFn)(const uint8_t* bytes, int len);  // sends the message again, as first sent
  typedef uint32_t (*AirtimeFn)(int len);                     // the radio's airtime for len bytes (ms)

  // the next channel message sent is this one (the bot's reply); a fresh tag: no old result. Up to
  // ECHO_TAG_QUEUE wait in order, each for the next of ours to go out (2026-12-20: one only, so a
  // bot reply and a message queued close together could swap counts); 0: none waits any more
  void tagNext(uint8_t tag);
  void tagNext(uint8_t tag, uint32_t now_ms) { _now = now_ms; tagNext(tag); }  // (the board's: the time it was queued)
  // that tag's message didn't go after all: its place in the line dropped (the newest of it)
  void untag(uint8_t tag);
  // a tagged message's repeats heard and resends, once it's done (once: false after)
  bool takeResult(uint8_t tag, uint8_t& echoes, uint8_t& tries);
  uint32_t resentCount() const { return _resent; }
  uint32_t heardCount() const { return _heard; }

  // a heard repeat only matters while something of ours is followed (the board skips decoding)
  bool following() const;
  // a flood channel message the radio sent (hops: its path's hash count, 0 when it's ours) or
  // heard; hash: its packet hash (ECHO_HASH_SIZE bytes)
  void onSent(const uint8_t* hash, uint8_t hops, const uint8_t* bytes, int len, uint32_t now_ms);
  void onHeard(const uint8_t* hash, uint8_t hops, uint32_t now_ms);

  // often (now_ms: the board's millis()); resend_max: Settings > Resend's tries (RESEND_TRIES)
  void loop(uint32_t now_ms, uint8_t resend_max, AirtimeFn airtime, ResendFn resend);

private:
  struct E {
    bool used, waiting_tx, done;
    uint8_t hash[ECHO_HASH_SIZE];
    uint8_t len, echoes, tries, tag;
    uint32_t at;  // when it (or its last resend) went out
    uint8_t bytes[ECHO_MAX_BYTES];
  };
  E _e[ECHO_N] = {};
  struct Q { uint8_t tag; uint32_t at; } _q[ECHO_TAG_QUEUE] = {};  // tags waiting, oldest first
  uint8_t _qn = 0;
  uint32_t _now = 0;  // (the last time seen: a tag's age)
  int _tags;
  void drop(int i);
  struct R { bool ready; uint8_t echoes, tries; } _result[ECHO_TAGS_MAX] = {};  // by tag
  uint32_t _resent = 0, _heard = 0;

  E* find(const uint8_t* h);
  void finish(E& e);
};

}  // namespace vesper
