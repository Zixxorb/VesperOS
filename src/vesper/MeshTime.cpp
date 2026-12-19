// Time from the mesh: see MeshTime.h.
#include "MeshTime.h"

#include <stdlib.h>
#include <string.h>

namespace vesper {

static int cmp(const void* a, const void* b) {
  uint32_t x = *(const uint32_t*)a, y = *(const uint32_t*)b;
  return x < y ? -1 : x > y;
}

uint32_t MeshTimeCollector::add(const uint8_t* pub_key, uint32_t ts, uint32_t now) {
  if (ts < MESH_TIME_MIN) return 0;
  // drop old samples, and this node's earlier one
  int j = 0;
  for (int i = 0; i < _n; i++) {
    if (now - _s[i].at > MESH_TIME_MAX_AGE_MS || memcmp(_s[i].key, pub_key, 4) == 0) continue;
    _s[j++] = _s[i];
  }
  _n = j;
  if (_n == MESH_TIME_SAMPLES) {  // full: replace the oldest
    memmove(_s, _s + 1, sizeof(Sample) * (MESH_TIME_SAMPLES - 1));
    _n--;
  }
  memcpy(_s[_n].key, pub_key, 4);
  _s[_n].ts = ts;
  _s[_n].at = now;
  _n++;
  if (_n < MESH_TIME_NEEDED) return 0;

  // each sample's estimate of "now", sorted
  uint32_t est[MESH_TIME_SAMPLES];
  for (int i = 0; i < _n; i++) est[i] = _s[i].ts + (now - _s[i].at) / 1000;
  qsort(est, _n, sizeof(est[0]), cmp);
  // the largest group within MESH_TIME_SPREAD_S of each other
  int best_lo = 0, best_len = 0;
  for (int lo = 0, hi = 0; lo < _n; lo++) {
    if (hi < lo) hi = lo;
    while (hi + 1 < _n && est[hi + 1] - est[lo] <= MESH_TIME_SPREAD_S) hi++;
    if (hi - lo + 1 > best_len) { best_len = hi - lo + 1; best_lo = lo; }
  }
  if (best_len < MESH_TIME_NEEDED) return 0;
  return est[best_lo + best_len / 2] - MESH_TIME_MARGIN_S;  // the group's middle
}

}  // namespace vesper
