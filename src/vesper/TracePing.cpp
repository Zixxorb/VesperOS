// Pinging a repeater or room server: see TracePing.h.
#include "TracePing.h"

#include <string.h>

namespace vesper {

bool TracePing::isFor(const uint8_t* pub_key) const { return state != IDLE && memcmp(key, pub_key, 6) == 0; }

bool TracePing::routeFrom(const uint8_t* src, uint8_t plen, bool reverse, uint8_t* out, int& hops, uint8_t& hs_out) {
  hops = plen & 63;
  uint8_t chs = (plen >> 6) + 1;  // the stored hash size (1-3 bytes)
  if (hops > PING_MAX_HOPS) return false;
  hs_out = chs >= 2 ? 2 : 1;  // a trace takes 1, 2, 4 or 8 bytes; a prefix of each is enough
  for (int i = 0; i < hops; i++) {
    int from = reverse ? hops - 1 - i : i;
    memcpy(&out[i * hs_out], &src[from * chs], hs_out);
  }
  return true;
}

bool TracePing::mayStart(uint32_t now, const char** why) const {
  if (state == WAITING) { *why = "Still waiting for it"; return false; }
  if (_last && now - _last < PING_GAP_MS) { *why = "Wait a few seconds"; return false; }
  return true;
}

int TracePing::layPath(const uint8_t* r, int hops, uint8_t h, const uint8_t* pub_key) {
  // out along the route, it, then back the same way
  int k = 0;
  for (int i = 0; i < hops; i++) memcpy(&path[(k++) * h], &r[i * h], h);
  memcpy(&path[(k++) * h], pub_key, h);
  for (int i = hops - 1; i >= 0; i--) memcpy(&path[(k++) * h], &r[i * h], h);
  return k;
}

void TracePing::sent(const uint8_t* pub_key, uint8_t h, int k, uint32_t t, uint32_t now) {
  memcpy(key, pub_key, 6);
  hs = h;
  n = k;
  _tag = t;
  state = WAITING;
  rtt_ms = 0;
  _last = _sent = now;
  uint32_t wait = 4000UL + 1500UL * k;  // longer routes take longer, up to 30 s
  _deadline = _sent + (wait > 30000UL ? 30000UL : wait);
}

bool TracePing::onTrace(uint32_t t, uint8_t flags, const uint8_t* snrs, uint8_t path_len, float final_snr, uint32_t now) {
  if (state != WAITING && state != NO_REPLY) return false;  // (late, after "no reply": still shown)
  if (t != _tag) return false;
  int count = path_len >> (flags & 3);
  if (count > PING_MAX_PATH) count = PING_MAX_PATH;
  memcpy(snr, snrs, count);
  n = count;
  snr[count] = (int8_t)(final_snr * 4);
  rtt_ms = now - _sent;
  state = DONE;
  return true;
}

bool TracePing::expire(uint32_t now) {
  if (state != WAITING || (int32_t)(now - _deadline) < 0) return false;
  state = NO_REPLY;
  return true;
}

}  // namespace vesper
