#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): the signal tester (the
// Signal page) and the finder (Signal menu > Finder). The tester pings the repeaters in direct
// range (a zero-hop discovery request, like the Discover page) every few seconds and keeps how
// well the best one (or a chosen one) hears us and we hear it, round by round: for walking around
// to find dead spots. The finder is locked onto one repeater, a ping every 5 s, and says warmer or
// colder by its signal strength (RSSI: keeps rising as you get close, where SNR tops out). No
// compass on the board, so no direction, just the trend. Both stop by themselves after 30 min.
//
// Here: when a ping is due, the request's bytes, the rounds, the history, the lock, the finder's
// trend and the beep each round ends with. The board sends the pings, reads the radio, names the
// repeaters, plays the beeps and draws the page. RAM only (starts over at boot).

#include <stddef.h>
#include <stdint.h>

namespace vesper {

constexpr uint32_t SIG_ROUND_MS = 5000UL;              // replies counted for this long after a ping
constexpr uint32_t SIG_MAX_RUN_MS = 30UL * 60 * 1000;  // auto stop (airtime, battery)
constexpr int SIG_HIST = 40;
constexpr int SIG_NONE = -128;                         // no reply that round
constexpr uint8_t SIG_INTERVALS[] = {10, 15, 30, 60};  // seconds
constexpr size_t NUM_SIG_INTERVALS = sizeof(SIG_INTERVALS) / sizeof(SIG_INTERVALS[0]);
constexpr uint32_t SIG_FINDER_MS = 5000UL;             // finder: ping interval (zero hop, nearby only)
constexpr uint8_t SIG_DISCOVER_REQ = 0x80;             // MeshCore's CTL_TYPE_NODE_DISCOVER_REQ (the board checks)
constexpr int SIG_PING_LEN = 6;                        // the ping's bytes

class SignalTest {
public:
  bool running = false;
  uint16_t pings = 0, replies = 0;  // finished pings, and those answered
  // last finished round
  bool last_ok = false;
  float last_in = 0, last_out = 0;  // dB: we hear them / they hear us
  uint8_t last_heard = 0;           // repeaters that answered
  char last_name[32] = "";
  // target: the best repeater each round, or one locked in
  bool locked = false;
  uint8_t lock_prefix[8] = {};
  char lock_name[32] = "";
  int8_t hist[SIG_HIST] = {};  // link quality per ping (min of in/out, dB x4), SIG_NONE if none
  int hist_n = 0;
  // finder
  bool finder = false;
  int last_rssi = 0, best_rssi = -200;  // dBm, the target's reply as we hear it
  int trend = 0;                        // +1 warmer, -1 colder, 0 about the same / unknown
  int8_t rssi_hist[4] = {};             // the last few replies, for the trend
  int rssi_n = 0;

  // What the board does next (step()).
  enum Step : uint8_t {
    NOTHING,
    STOPPED,     // the 30 minutes were up: it stopped itself
    ROUND_DONE,  // the board calls endRound()
    PING_DUE,    // the board pings (or can't), then calls pinged()
  };
  // A round's end, for the board: the beep to play (hz, ms, how many), and what goes to today's
  // finds (got: a reply; finder: the finder's RSSI and lock_name, else the tester's link and last_name).
  struct Round { bool got, finder; int rssi; float link; uint16_t hz, ms; uint8_t beeps; };
  // the radio's reading of the reply just heard (read only for a reply that counts): SNR in dB,
  // RSSI in dBm (the board's int of it)
  struct Heard { float snr; int rssi; };
  typedef Heard (*HeardFn)();
  // a repeater's name from its key prefix (8 bytes) into name (n bytes); false: not a contact
  typedef bool (*NameFn)(const uint8_t* prefix, char* name, size_t n);

  SignalTest() { clear(); }

  void clear();  // the results (not the lock, not a run in progress)
  void start(uint32_t now_ms);
  void stop();
  void startFinder(uint32_t now_ms);  // locked onto the current target (or the first to answer)
  // a bit more than a full round: what to show as "next ping in"
  int secsToNextPing(uint32_t now_ms) const;
  // lock onto the best repeater of the last round, or back to "best"; false: none heard yet
  bool toggleLock();

  // Often (now_ms: the board's millis(); interval_idx: Settings' SIG_INTERVALS index). PING_DUE
  // already puts the next one an interval away, so the board can't ping again sooner whatever it
  // does; pinged() then counts the interval from after the send, as it always was.
  Step step(uint32_t now_ms, uint8_t interval_idx);
  // the ping (SIG_PING_LEN bytes): a zero-hop discovery request for repeaters, prefixes only,
  // with 4 random bytes (the tag) its replies carry
  static void pingBytes(uint8_t* cmd, const uint8_t* tag);
  // after PING_DUE: the ping went out (tag: its 4 bytes; a round opens) or couldn't (NULL: no
  // round, not retried before the next interval); now_ms: millis() after the send
  void pinged(const uint8_t* tag, uint32_t now_ms);
  // after ROUND_DONE: the round counted (name: the replying repeater's name, asked only when one
  // answered; not a contact: its prefix in hex)
  Round endRound(NameFn name);
  // a discovery reply: tag (4 bytes) and prefix (8) from its payload, their SNR of our ping (dB x4)
  void onResponse(const uint8_t* tag, const uint8_t* prefix, int8_t snr4, HeardFn heard);

private:
  uint32_t _started = 0, _next_ping = 0, _sent_at = 0, _wait = 0;
  bool _round_open = false, _got = false;
  bool _finder_locked = false;  // the finder locked on by itself (undone when it stops)
  uint8_t _tag[4] = {};
  uint8_t _heard = 0;
  float _in = 0, _out = 0;
  int _rssi = 0;
  uint8_t _prefix[8] = {}, _last_prefix[8] = {};
};

}  // namespace vesper
