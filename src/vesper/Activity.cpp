// Mesh activity: see Activity.h.
#include "Activity.h"

#include <string.h>

namespace vesper {

void MeshActivity::take(TotalsFn totals) {
  Totals t = totals();
  if (_started) {
    _pkts[ACT_HOURS - 1] += (uint16_t)(t.recv - _last_recv);
    _air_ms[ACT_HOURS - 1] += (t.rx_air_ms - _last_rx_air) + (t.tx_air_ms - _last_tx_air);
  }
  _last_recv = t.recv;
  _last_rx_air = t.rx_air_ms;
  _last_tx_air = t.tx_air_ms;
  _started = true;
}

void MeshActivity::loop(uint32_t now, TotalsFn totals) {
  if (!_started) { _bucket_at = now; _next = now + ACT_SAMPLE_MS; take(totals); return; }
  if ((int32_t)(now - _next) < 0) return;
  _next = now + ACT_SAMPLE_MS;
  take(totals);
  while (now - _bucket_at >= ACT_BUCKET_MS) {  // a new hour
    _bucket_at += ACT_BUCKET_MS;
    memmove(_pkts, _pkts + 1, sizeof(_pkts[0]) * (ACT_HOURS - 1));
    memmove(_air_ms, _air_ms + 1, sizeof(_air_ms[0]) * (ACT_HOURS - 1));
    _pkts[ACT_HOURS - 1] = 0;
    _air_ms[ACT_HOURS - 1] = 0;
    if (_hours < ACT_HOURS) _hours++;
  }
}

uint32_t MeshActivity::lastHourPackets(uint32_t now) const {
  uint32_t into = now - _bucket_at;
  if (_hours < 2) return _pkts[ACT_HOURS - 1];
  // (32-bit, as on the boards: over 1193 packets in the hour before, the product wraps)
  return _pkts[ACT_HOURS - 1] + (uint32_t)_pkts[ACT_HOURS - 2] * (ACT_BUCKET_MS - into) / ACT_BUCKET_MS;
}

uint32_t MeshActivity::dayPackets() const {
  uint32_t n = 0;
  for (int i = 0; i < ACT_HOURS; i++) n += _pkts[i];
  return n;
}

int MeshActivity::busyPercentNow(uint32_t now) const {
  uint32_t into = now - _bucket_at;
  if (into < 5 * 60000UL) {  // the first minutes of an hour: use the last full one
    if (_hours < 2) return into < 60000UL ? -1 : (int)(_air_ms[ACT_HOURS - 1] * 100 / into);
    return (int)(_air_ms[ACT_HOURS - 2] * 100 / ACT_BUCKET_MS);
  }
  return (int)(_air_ms[ACT_HOURS - 1] * 100 / into);
}

}  // namespace vesper
