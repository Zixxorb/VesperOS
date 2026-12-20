#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): Starlits meeting. When two
// Vesper boards are near each other, their Starlits greet.
//
// Opening the Starlit page sends one small "hello" (at most once a minute): a MeshCore raw custom
// packet sent zero-hop, so only boards that hear it directly get it (repeaters never pass these
// on; other firmware ignores them). A board that hears a hello with a strong signal (about the
// same room) answers once (at most one answer every 20 s), so both see each other. An answer is
// never answered.
//
// A meeting: the other Starlit comes to visit on the Starlit page, both get happier and more
// curious (once an hour per friend), and it goes into today's finds and the log. With the screen
// off, the visit waits (up to 30 min) for the next time the page is opened.
//
// Here: the message's format (these bytes go over the air between boards), when a hello or an
// answer may go, checking one heard, the visit and the rewards' timing. The board fills in who it
// is, sends (zero-hop), and does the pet's side.

#include <stddef.h>
#include <stdint.h>

namespace vesper {

constexpr uint8_t MEET_TYPE_HELLO = 1;
constexpr uint8_t MEET_TYPE_ANSWER = 2;
constexpr int MEET_NEAR_RSSI = -75;                    // dBm: a signal this strong is "near" (same room, a few metres)
constexpr uint32_t MEET_HELLO_GAP_MS = 60000UL;        // at most one hello a minute (opening the page)
constexpr uint32_t MEET_ANSWER_GAP_MS = 20000UL;       // and one answer every 20 s
constexpr uint32_t MEET_SHOW_MS = 20000UL;             // the visit on the page
constexpr uint32_t MEET_WAIT_MS = 30UL * 60 * 1000;    // a visit not seen yet (screen off) waits this long
constexpr uint32_t MEET_REWARD_MS = 60UL * 60 * 1000;  // happiness from the same friend once an hour

// The hello (or answer), byte for byte: "STL1", the type, the sender's key prefix (6), its
// Starlit's seed (4, the same FNV-1a of its key that Friends uses), its mood, its name (16), a nonce.
struct __attribute__((packed)) MeetMsg {
  char magic[4];
  uint8_t type;
  uint8_t key[6];
  uint32_t seed;
  uint8_t mood;
  char name[16];
  uint32_t nonce;  // different every time: MeshCore drops a packet it has seen (the same bytes) for hours
};
constexpr int MEET_MIN_LEN = 32;  // (older hellos had no nonce)

static_assert(sizeof(MeetMsg) == 36, "the hello's format, on the air");
static_assert(offsetof(MeetMsg, nonce) == MEET_MIN_LEN, "an older hello ends where the nonce starts");

// A hello or an answer to send: who we are (key: our public key, its first 6 bytes go), our
// Starlit's seed and mood, our node's name (cut to 15 characters), a nonce (the board's random).
void meetMessage(MeetMsg& m, uint8_t type, const uint8_t* key, uint32_t seed, uint8_t mood, const char* name, uint32_t nonce);

// A raw packet heard (len bytes, at rssi dBm): a nearby Starlit's hello or answer? Into m (its name
// ended; an older one's missing nonce 0). False: not one of ours, our own heard back (self_key:
// our public key), or too far to count as meeting.
bool meetCheck(const uint8_t* data, int len, int rssi, const uint8_t* self_key, MeetMsg& m);

class StarlitMeeting {
public:
  // the Starlit page was opened: may a hello go now? (at most once a minute; the board sends it,
  // then says helloSent if it went)
  bool helloDue(uint32_t now_ms) const;
  void helloSent(uint32_t now_ms);

  // a meeting heard (meetCheck'd): answer it? (a hello only; answer_allowed: not in low power
  // mode; at most one every 20 s). The board sends it after answerDelay (a short random wait,
  // not on top of theirs), then says answerSent if it went.
  bool answerDue(const MeetMsg& m, bool answer_allowed, uint32_t now_ms) const;
  static uint32_t answerDelay(uint32_t now_ms) { return 400 + (now_ms & 1023); }
  void answerSent(uint32_t now_ms);

  // then its Starlit comes to visit (shown the next time the page is open)
  void arrived(const MeetMsg& m, int rssi, uint32_t now_ms);
  // and does this meeting count (the same friend once an hour)? If so, the board makes its
  // Starlit happier, adds it to today's finds and logs line()
  bool counts(const uint8_t* key, uint32_t now_ms);
  const char* line(int rssi);  // "Met Ann's Starlit (-60 dBm)"
  uint32_t metCount() const { return _met; }

  // the visit to show on the page now (false: none): starts when first drawn (arriving: true
  // that once, the board's Starlit wiggles)
  bool visiting(uint32_t now_ms, bool& arriving);
  uint32_t visitAge(uint32_t now_ms) const { return now_ms - _v.shown_at; }
  uint32_t visitSeed() const { return _v.seed; }
  const char* visitName() const { return _v.name; }

private:
  struct Visit { bool on; bool shown; uint32_t at, shown_at; uint32_t seed; int8_t rssi; char name[16]; };
  struct Seen { uint8_t key[6]; uint32_t at; };
  Visit _v = {};
  Seen _seen[8] = {};
  uint32_t _last_hello = 0, _last_answer = 0;
  uint32_t _met = 0;
  char _line[48] = {};
};

}  // namespace vesper
