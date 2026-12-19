// src/vesper/MeshTime: the clock from adverts while it isn't known (3 contacts agreeing).
#include "check.h"
#include "MeshTime.h"

using namespace vesper;

static const uint32_t T = 1767225600u;  // 2026-01-01 00:00 UTC

static const uint8_t* key(uint8_t id) {
  static uint8_t k[8][32];
  static int i = 0;
  uint8_t* p = k[i++ % 8];
  memset(p, 0, 32);
  p[0] = id;
  p[4] = 0xEE;  // (past the first 4 bytes: ignored)
  return p;
}

TEST(mesh_time_agreeing) {
  MeshTimeCollector m;
  uint32_t ms = 1000000;
  CHECK_EQ(m.add(key(1), T + 10, ms), 0);
  CHECK_EQ(m.add(key(2), T + 20, ms), 0);
  CHECK_EQ(m.add(key(3), T + 30, ms), T + 20 - 120);  // the middle one, 2 minutes behind
  // a node that doesn't know the time: ignored
  MeshTimeCollector n;
  CHECK_EQ(n.add(key(1), 1000, ms), 0);
  CHECK_EQ(n.add(key(2), T, ms), 0);
  CHECK_EQ(n.add(key(3), MESH_TIME_MIN - 1, ms), 0);
  CHECK_EQ(n.add(key(4), T, ms), 0);
  CHECK_EQ(n.add(key(5), T, ms), T - 120);
  // three that don't know, agreeing with each other: still nothing
  MeshTimeCollector z;
  CHECK_EQ(z.add(key(1), MESH_TIME_MIN - 1, ms), 0);
  CHECK_EQ(z.add(key(2), MESH_TIME_MIN - 1, ms), 0);
  CHECK_EQ(z.add(key(3), MESH_TIME_MIN - 1, ms), 0);
  MeshTimeCollector y;  // (the first day that counts)
  CHECK_EQ(y.add(key(1), MESH_TIME_MIN, ms), 0);
  CHECK_EQ(y.add(key(2), MESH_TIME_MIN, ms), 0);
  CHECK_EQ(y.add(key(3), MESH_TIME_MIN, ms), MESH_TIME_MIN - 120);
}

TEST(mesh_time_one_node_once) {
  MeshTimeCollector m;
  uint32_t ms = 5000;
  CHECK_EQ(m.add(key(1), T, ms), 0);
  CHECK_EQ(m.add(key(1), T, ms), 0);  // the same node again: replaces its own
  CHECK_EQ(m.add(key(2), T, ms), 0);
  uint8_t other[32] = {1, 0, 0, 0, 0x77};  // the same first 4 bytes: the same node
  CHECK_EQ(m.add(other, T, ms), 0);
  CHECK_EQ(m.add(key(3), T, ms), T - 120);
}

TEST(mesh_time_disagreeing) {
  MeshTimeCollector m;
  uint32_t ms = 5000;
  CHECK_EQ(m.add(key(1), T, ms), 0);
  CHECK_EQ(m.add(key(2), T + 400, ms), 0);   // more than 5 minutes apart
  CHECK_EQ(m.add(key(3), T + 800, ms), 0);
  CHECK_EQ(m.add(key(4), T + 100, ms), 0);   // agrees with 1: two
  CHECK_EQ(m.add(key(5), T + 200, ms), T + 100 - 120);  // 1, 4 and 5 within 5 min: three, the middle one
  // the window is 5 minutes, ends included
  MeshTimeCollector w;
  CHECK_EQ(w.add(key(1), T, ms), 0);
  CHECK_EQ(w.add(key(2), T + 300, ms), 0);
  CHECK_EQ(w.add(key(3), T + 301, ms), 0);   // 301 from 1: not with it (2 and 3 are two)
  CHECK_EQ(w.add(key(4), T + 150, ms), T + 150 - 120);  // 1, 4, 2 (or 4, 2, 3): three
  // the biggest group wins
  MeshTimeCollector g;
  CHECK_EQ(g.add(key(1), T + 3600, ms), 0);
  CHECK_EQ(g.add(key(2), T + 3610, ms), 0);
  CHECK_EQ(g.add(key(3), T, ms), 0);
  CHECK_EQ(g.add(key(4), T + 5, ms), 0);
  CHECK_EQ(g.add(key(5), T + 3620, ms), T + 3610 - 120);
}

TEST(mesh_time_ageing) {
  MeshTimeCollector m;
  uint32_t ms = 10000;
  CHECK_EQ(m.add(key(1), T, ms), 0);
  CHECK_EQ(m.add(key(2), T + 60, ms + 60000), 0);
  // a sample's time moves on with the clock: at +120 s, node 1 says T+120, node 2 T+120
  CHECK_EQ(m.add(key(3), T + 120, ms + 120000), T + 120 - 120);
  // older than 30 minutes: forgotten
  MeshTimeCollector o;
  CHECK_EQ(o.add(key(1), T, ms), 0);
  CHECK_EQ(o.add(key(2), T, ms), 0);
  CHECK_EQ(o.add(key(3), T + 1801, ms + 1801000), 0);
  MeshTimeCollector p;
  CHECK_EQ(p.add(key(1), T, ms), 0);
  CHECK_EQ(p.add(key(2), T, ms), 0);
  CHECK_EQ(p.add(key(3), T + 1800, ms + 1800000), T + 1800 - 120);  // (30 min exactly: kept)
}

TEST(mesh_time_full) {
  MeshTimeCollector m;
  uint32_t ms = 10000;
  // 8 that disagree, then 2 that agree with the first: by then it's gone
  for (int i = 0; i < MESH_TIME_SAMPLES; i++) CHECK_EQ(m.add(key(i), T + i * 1000, ms), 0);
  CHECK_EQ(m.add(key(20), T, ms), 0);
  CHECK_EQ(m.add(key(21), T, ms), 0);
  CHECK_EQ(m.add(key(22), T, ms), T - 120);
  // the newest stay
  MeshTimeCollector n;
  for (int i = 0; i < MESH_TIME_SAMPLES - 1; i++) CHECK_EQ(n.add(key(i), T + i * 1000, ms), 0);
  CHECK_EQ(n.add(key(30), T + 6000, ms), 0);   // 6 and 30 agree
  CHECK_EQ(n.add(key(31), T + 6010, ms), T + 6000 - 120);
}

TEST(mesh_time_millis_wrap) {
  MeshTimeCollector m;
  uint32_t ms = 0xFFFFFFFFu - 30000;  // 30 s before millis() wraps
  CHECK_EQ(m.add(key(1), T, ms), 0);
  CHECK_EQ(m.add(key(2), T + 30, ms + 30000), 0);
  CHECK_EQ(m.add(key(3), T + 60, ms + 60000), T + 60 - 120);  // (past the wrap: all three still here, all agree)
}
