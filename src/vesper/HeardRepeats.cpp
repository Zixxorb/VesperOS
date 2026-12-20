// Heard repeats and resending: see HeardRepeats.h.
#include "HeardRepeats.h"

#include <string.h>

namespace vesper {

HeardRepeats::E* HeardRepeats::find(const uint8_t* h) {
  for (int i = 0; i < ECHO_N; i++) if (_e[i].used && memcmp(_e[i].hash, h, ECHO_HASH_SIZE) == 0) return &_e[i];
  return nullptr;
}

void HeardRepeats::finish(E& e) {
  e.done = true;
  if (e.tag && e.tag < _tags) { _result[e.tag] = {true, e.echoes, e.tries}; }
}

void HeardRepeats::tagNext(uint8_t tag) {
  if (tag < _tags) _result[tag].ready = false;
  if (tag == 0) { _qn = 0; return; }
  if (_qn == ECHO_TAG_QUEUE) drop(0);  // (full: the oldest goes)
  _q[_qn++] = {tag, _now};
}

void HeardRepeats::untag(uint8_t tag) {
  for (int i = _qn - 1; i >= 0; i--)
    if (_q[i].tag == tag) { drop(i); return; }
}

void HeardRepeats::drop(int i) {
  for (int k = i; k + 1 < _qn; k++) _q[k] = _q[k + 1];
  _qn--;
}

bool HeardRepeats::takeResult(uint8_t tag, uint8_t& echoes, uint8_t& tries) {
  if (tag >= _tags || !_result[tag].ready) return false;
  _result[tag].ready = false;
  echoes = _result[tag].echoes;
  tries = _result[tag].tries;
  return true;
}

bool HeardRepeats::following() const {
  bool any = false;
  for (int i = 0; i < ECHO_N; i++) any |= _e[i].used;  // (done ones too: their repeats still count)
  return any;
}

void HeardRepeats::onSent(const uint8_t* hash, uint8_t hops, const uint8_t* bytes, int len, uint32_t now) {
  if (len <= 0 || len > ECHO_MAX_BYTES) return;
  if (hops != 0) return;  // passing someone else's on (not ours)
  E* e = find(hash);
  if (e) { e->waiting_tx = false; e->at = now; return; }  // our resend went out
  E* slot = &_e[0];
  for (int i = 0; i < ECHO_N; i++) {
    if (!_e[i].used) { slot = &_e[i]; break; }
    if (_e[i].at < slot->at) slot = &_e[i];  // else the oldest (by the clock's value: see the tests)
  }
  if (slot->used && !slot->done) finish(*slot);
  memset(slot, 0, sizeof(*slot));
  slot->used = true;
  memcpy(slot->hash, hash, ECHO_HASH_SIZE);
  slot->len = len;
  memcpy(slot->bytes, bytes, len);
  slot->at = now;
  _now = now;
  while (_qn && (int32_t)(now - _q[0].at) > (int32_t)ECHO_TAG_WAIT_MS) drop(0);  // (never went: not this one's)
  slot->tag = 0;
  if (_qn) { slot->tag = _q[0].tag; drop(0); }
}

void HeardRepeats::onHeard(const uint8_t* hash, uint8_t hops, uint32_t now) {
  _now = now;
  E* e = find(hash);
  if (e && hops >= 1 && now - e->at < ECHO_KEEP_MS) {  // (done ones too: the result's count)
    if (e->echoes < 255) e->echoes++;
    _heard++;
  }
}

void HeardRepeats::loop(uint32_t now, uint8_t resend_max, AirtimeFn airtime, ResendFn resend) {
  _now = now;
  for (int i = 0; i < ECHO_N; i++) {
    E& e = _e[i];
    if (!e.used || e.done) continue;
    if (e.waiting_tx) {  // queued resend: give up if it never went out
      if (now - e.at > 30000) finish(e);
      continue;
    }
    if (now - e.at < ECHO_WAIT_MS + 3 * airtime(e.len)) continue;
    if (e.echoes == 0 && e.tries < resend_max) {
      Resend r = resend(e.bytes, e.len);
      if (r == NO_PACKET) continue;  // the pool's full: next time round
      if (r == BAD_BYTES) { finish(e); continue; }
      e.tries++;
      e.waiting_tx = true;
      e.at = now;
      _resent++;
    } else {
      finish(e);
    }
  }
}

}  // namespace vesper
