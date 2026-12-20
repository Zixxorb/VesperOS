// The signal tester and the finder: see SignalTest.h.
#include "SignalTest.h"
#include "TodayFinds.h"  // copyName

#include <math.h>
#include <string.h>

namespace vesper {

// (the board's constrain(): the same comparisons, in the same order)
static int clampInt(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float clampFloat(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// MeshCore's Utils::toHex: two capital hex digits a byte, ended
static void toHex(char* dest, const uint8_t* src, size_t len) {
  static const char hex_chars[] = "0123456789ABCDEF";
  while (len > 0) {
    uint8_t b = *src++;
    *dest++ = hex_chars[b >> 4];
    *dest++ = hex_chars[b & 0x0F];
    len--;
  }
  *dest = 0;
}

void SignalTest::clear() {
  rssi_n = 0;
  trend = 0;
  best_rssi = -200;
  pings = replies = 0;
  hist_n = 0;
  last_ok = false;
  last_heard = 0;
  last_name[0] = 0;
}

void SignalTest::start(uint32_t now) {
  running = true;
  _started = now;
  _next_ping = now;
  _round_open = false;
}

void SignalTest::stop() {
  running = false;
  _round_open = false;
  if (finder && _finder_locked) locked = false;  // the finder's own lock: back to "best"
  finder = false;
  _finder_locked = false;
}

void SignalTest::startFinder(uint32_t now) {
  clear();
  finder = true;
  _finder_locked = false;
  start(now);
}

int SignalTest::secsToNextPing(uint32_t now) const {
  int32_t ms = (int32_t)(_next_ping - now);
  return ms > 0 ? (int)((ms + 999) / 1000) : 0;
}

bool SignalTest::toggleLock() {
  if (locked) { locked = false; return true; }
  if (!last_ok) return false;
  memcpy(lock_prefix, _last_prefix, 8);
  copyName(lock_name, last_name, sizeof(lock_name));
  locked = true;
  return true;
}

SignalTest::Step SignalTest::step(uint32_t now, uint8_t interval_idx) {
  if (!running) return NOTHING;
  if (now - _started > SIG_MAX_RUN_MS) { stop(); return STOPPED; }
  if (_round_open && now - _sent_at >= SIG_ROUND_MS) return ROUND_DONE;
  if (!_round_open && (int32_t)(now - _next_ping) >= 0) {
    _wait = finder ? SIG_FINDER_MS : SIG_INTERVALS[interval_idx % NUM_SIG_INTERVALS] * 1000u;
    _next_ping = now + _wait;
    return PING_DUE;
  }
  return NOTHING;
}

void SignalTest::pingBytes(uint8_t* cmd, const uint8_t* tag) {
  cmd[0] = SIG_DISCOVER_REQ | 1;  // prefix only
  cmd[1] = 0xFF;                  // repeaters
  memcpy(&cmd[2], tag, 4);
}

void SignalTest::pinged(const uint8_t* tag, uint32_t now) {
  if (tag) {
    memcpy(_tag, tag, 4);
    _sent_at = now;
    _round_open = true;
    _got = false;
    _heard = 0;
  }
  _next_ping = now + _wait;
}

void SignalTest::onResponse(const uint8_t* tag, const uint8_t* prefix, int8_t snr4, HeardFn heard) {
  if (!_round_open || memcmp(tag, _tag, 4) != 0) return;
  if (locked && memcmp(prefix, lock_prefix, 8) != 0) { _heard++; return; }
  Heard h = heard();
  float in = h.snr, out = snr4 / 4.0f;
  _heard++;
  if (!_got || fminf(in, out) > fminf(_in, _out)) {
    _got = true;
    _in = in;
    _out = out;
    _rssi = h.rssi;
    memcpy(_prefix, prefix, 8);
  }
}

SignalTest::Round SignalTest::endRound(NameFn name) {
  Round r = {};
  _round_open = false;
  pings++;
  last_ok = _got;
  last_heard = _heard;
  int8_t q = SIG_NONE;
  if (_got) {
    replies++;
    last_in = _in;
    last_out = _out;
    memcpy(_last_prefix, _prefix, 8);
    if (!name || !name(_prefix, last_name, sizeof(last_name))) toHex(last_name, _prefix, 4);
    float link = fminf(_in, _out);
    q = (int8_t)clampInt((int)lroundf(link * 4), -127, 127);
    r.got = true;
    r.rssi = _rssi;
    r.link = link;
    r.ms = 90;
    r.beeps = 1;
    if (finder) {
      if (!locked) {  // the first to answer becomes the one to find
        memcpy(lock_prefix, _prefix, 8);
        copyName(lock_name, last_name, sizeof(lock_name));
        locked = true;
        _finder_locked = true;
      }
      // warmer / colder: this reply against the average of the few before (3 dB either way)
      last_rssi = _rssi;
      if (rssi_n >= 2) {
        int sum = 0, n = rssi_n < 4 ? rssi_n : 4;
        for (int k = 0; k < n; k++) sum += rssi_hist[k];
        float avg = (float)sum / n;
        trend = _rssi > avg + 3 ? 1 : (_rssi < avg - 3 ? -1 : 0);
      }
      memmove(rssi_hist + 1, rssi_hist, 3);
      rssi_hist[0] = (int8_t)clampInt(_rssi, -128, 127);
      if (rssi_n < 4) rssi_n++;
      if (_rssi > best_rssi) best_rssi = _rssi;
      r.finder = true;
      // pitch follows the signal strength: -120 dBm low, -40 high
      r.hz = (uint16_t)(400 + (clampInt(_rssi, -120, -40) + 120) * 20);
    } else {
      // pitch follows the link: -15 dB low, +10 dB high
      r.hz = (uint16_t)(500 + (int)((clampFloat(link, -15.0f, 10.0f) + 15.0f) * 60.0f));
    }
  } else {
    r.hz = 260;  // no reply: two low beeps
    r.ms = 110;
    r.beeps = 2;
  }
  if (hist_n < SIG_HIST) hist[hist_n++] = q;
  else { memmove(hist, hist + 1, SIG_HIST - 1); hist[SIG_HIST - 1] = q; }
  return r;
}

}  // namespace vesper
