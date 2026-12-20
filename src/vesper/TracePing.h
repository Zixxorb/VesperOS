#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): pinging a repeater or room
// server (node card > Ping) with a MeshCore trace, sent out along the route to it and back the same
// way. Each repeater on the way adds the signal (SNR) it heard the trace at, so the card shows the
// round trip time and every link's SNR, both directions. Nothing is sent until Ping is tapped.
// The board finds the route (the contact's stored path, else the path its latest advert came in
// by), makes the trace's random tag and sends it; this checks a ping may start, lays out the
// trace's path, and keeps its result.

#include <stdint.h>

namespace vesper {

constexpr int PING_MAX_HOPS = 15;  // repeaters between us and it (the trace goes out and back: 2n+1)
constexpr int PING_MAX_PATH = 2 * PING_MAX_HOPS + 1;
constexpr uint32_t PING_GAP_MS = 3000UL;

class TracePing {
public:
  enum { IDLE, WAITING, DONE, NO_REPLY };
  // the ping's state and result (read by the board's card)
  uint8_t state = IDLE;
  uint8_t key[6] = {};
  uint8_t hs = 1;                        // bytes per hop hash in the trace
  uint8_t n = 0;                         // hops in the trace (2 * route + 1)
  uint8_t path[PING_MAX_PATH * 2] = {};  // the hashes, out and back
  int8_t snr[PING_MAX_PATH + 1] = {};    // SNR x4 at each hop; the last: back to us
  uint32_t rtt_ms = 0;

  bool isFor(const uint8_t* pub_key) const;

  // The route to it, nearest hop first (false: too long), from a path as MeshCore stores it
  // (path_len: the hash count, and the hash size - 1 in the top 2 bits). reverse: an advert's path,
  // which runs from it to us. hs_out: bytes per hash used (a prefix of each is enough).
  static bool routeFrom(const uint8_t* src, uint8_t path_len, bool reverse, uint8_t* out, int& hops, uint8_t& hs_out);

  // A ping, in steps (the board finds the route and sends between them):
  // 1. false: still waiting, or too soon after the last (why: in *why)
  bool mayStart(uint32_t now_ms, const char** why) const;
  // 2. the trace's path (into path): out along the route, it, then back the same way. Returns its
  //    hash count (k: the trace carries k * h bytes).
  int layPath(const uint8_t* route, int hops, uint8_t h, const uint8_t* pub_key);
  static uint8_t traceFlags(uint8_t h) { return h == 2 ? 1 : 0; }  // the trace's flags: hash size as 1 << n
  // 3. it went out (tag: the trace's, k: layPath's)
  void sent(const uint8_t* pub_key, uint8_t h, int k, uint32_t tag, uint32_t now_ms);

  // the trace came back: true if it was ours
  bool onTrace(uint32_t t, uint8_t flags, const uint8_t* snrs, uint8_t path_len, float final_snr, uint32_t now_ms);
  bool expire(uint32_t now_ms);  // true when it just ran out
  uint32_t waited(uint32_t now_ms) const { return now_ms - _sent; }

private:
  uint32_t _tag = 0;
  uint32_t _sent = 0, _last = 0, _deadline = 0;
};

}  // namespace vesper
