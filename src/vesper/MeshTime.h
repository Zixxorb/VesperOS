#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): time from the mesh. While
// the clock isn't known (after the battery ran flat, the battery switch, a fresh flash), use the
// times in received adverts. Each advert carries its node's clock (signed, so it can't be changed
// on the way). Only nodes already in the contacts count (the board checks: new identities are free
// to make), and a node's clock can be wrong, so it takes at least 3 different ones agreeing within
// 5 minutes; their middle value, less 2 minutes, sets the clock. Behind rather than ahead because
// MeshCore only lets the phone move the clock forward, so the next phone sync can always correct
// it. Settings > Clock > Mesh time turns it off (the board's check).

#include <stdint.h>

namespace vesper {

constexpr int MESH_TIME_SAMPLES = 8;
constexpr int MESH_TIME_NEEDED = 3;
constexpr uint32_t MESH_TIME_SPREAD_S = 5 * 60;             // agreeing = within this of each other
constexpr uint32_t MESH_TIME_MAX_AGE_MS = 30UL * 60 * 1000;  // forget samples older than this
constexpr uint32_t MESH_TIME_MARGIN_S = 120;                 // set this much behind the agreed time
constexpr uint32_t MESH_TIME_MIN = 1735689600UL;             // 2025-01-01: older = a node that doesn't know

class MeshTimeCollector {
public:
  // an advert from `pub_key` (its first 4 bytes are enough) stamped `ts`, heard at now_ms (the
  // board's millis()); returns a time to set (0: not yet)
  uint32_t add(const uint8_t* pub_key, uint32_t ts, uint32_t now_ms);

private:
  struct Sample { uint8_t key[4]; uint32_t ts; uint32_t at; };
  Sample _s[MESH_TIME_SAMPLES];
  int _n = 0;
};

}  // namespace vesper
