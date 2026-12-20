#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): My Nodes' batteries (the
// Nodes page, and a node's card from Friends). A node's battery is asked only when someone asks
// (a tap, or the Nodes menu's "Check batteries": each row in turn): one telemetry request, nothing
// on a schedule, so the mesh isn't loaded with polling. The node answers only if it shares
// telemetry with us (the node's own telemetry setting in the app; repeaters usually need a login).
//
// Here: the gap between requests, when one counts as "no reply", the queue "Check batteries" works
// through, the readings kept for the last few nodes asked, and what an answer says (Cayenne LPP).
// The board sends the requests (MeshCore's sendRequest()), finds the contacts and their stars,
// passes the replies on, and draws the rows. RAM only (starts over at boot).

#include <stddef.h>
#include <stdint.h>

namespace vesper {

constexpr int NODES_MAX = 4;                    // rows on the page
constexpr uint32_t NODES_ASK_GAP_MS = 5000UL;   // at most one request this often
constexpr uint32_t NODES_REPLY_MS = 10000UL;    // "no reply" after this (or the mesh's estimate + 2 s, up to 20 s);
constexpr uint32_t NODES_REPLY_MAX = 20000UL;   //   a later answer still shows
constexpr uint8_t NODES_TELEM_SELF = 1;         // MeshCore's TELEM_CHANNEL_SELF: the node's own readings (the board checks)

// one node's battery, as last asked
struct NodeReading {
  enum : uint8_t { NOT_ASKED, ASKING, ANSWERED, NO_REPLY };  // state
  uint8_t key[6];     // pub key prefix
  uint8_t state;      // 0 not asked, 1 asking, 2 answered, 3 no reply
  uint16_t mv;        // battery (0 unknown)
  int16_t temp10;     // temperature, 0.1 C (INT16_MIN unknown)
  uint32_t at;        // when it answered (our clock, epoch)
  uint32_t tag;       // the pending request
  uint32_t deadline;  // millis: give up
};

class NodeBatteries {
public:
  // the rows the Nodes page shows of this many starred contacts: all up to NODES_MAX, else one
  // fewer (the last row's place says how many more)
  static int shown(int total);

  // the reading kept for a node (key: its 6-byte prefix); create: a slot for it if there's none
  // (a free one, else a "no reply", else the oldest answer; never one still asking, unless all are)
  NodeReading* reading(const uint8_t* key, bool create);
  // a request may go out now (now_ms: the board's millis()); false: too soon after the last one
  bool canAsk(uint32_t now_ms) const;
  // a request went out (tag and est_ms: sendRequest()'s, its reply's tag and the mesh's estimate)
  void asked(const uint8_t* key, uint32_t tag, uint32_t est_ms, uint32_t now_ms);

  // "Check batteries": these nodes asked in turn, one per NODES_ASK_GAP_MS, as single taps would
  // be (up to NODES_MAX; replaces what was still waiting). Returns how many.
  int queue(const uint8_t (*keys)[6], int n);
  // the next queued node, when its turn comes, into key (6 bytes): taken off the queue (tried
  // once either way: no retrying); false: none, or not yet
  bool next(uint32_t now_ms, uint8_t* key);

  // a reply (the board's onUnhandledResponse()): from (6-byte prefix), its tag and data; now: our
  // clock (epoch). True if it was ours (an answer after "no reply" still counts).
  bool onResponse(const uint8_t* from, uint32_t tag, const uint8_t* data, uint8_t len, uint32_t now);
  // requests that got no answer in time; true if any just did
  bool expire(uint32_t now_ms);
  bool waiting() const;  // a request still out

private:
  NodeReading _r[NODES_MAX] = {};
  uint32_t _last_ask = 0;           // (0: never asked)
  uint8_t _queue[NODES_MAX][6] = {};  // "Check batteries": the rows still to ask
  int _queued = 0;
};

static_assert(sizeof(NodeReading) == 24, "a reading (RAM only): as on the boards before");

}  // namespace vesper
