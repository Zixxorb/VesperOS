#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): mesh activity (the
// Activity page): packets heard per hour for the last 24 hours, and how busy the channel is (the
// share of the time the radio spent receiving or sending). Counted from the radio's own totals once
// a minute: no extra traffic. RAM only (starts over at boot).

#include <stdint.h>

namespace vesper {

constexpr int ACT_HOURS = 24;
constexpr uint32_t ACT_BUCKET_MS = 60UL * 60 * 1000;
constexpr uint32_t ACT_SAMPLE_MS = 60000UL;

class MeshActivity {
public:
  // the radio's running totals: packets received, time receiving and sending (ms)
  struct Totals { uint32_t recv, rx_air_ms, tx_air_ms; };
  typedef Totals (*TotalsFn)();

  // often (now_ms: the board's millis()); totals: read once a minute
  void loop(uint32_t now_ms, TotalsFn totals);

  int hours() const { return _hours; }
  uint16_t packets(int i) const { return _pkts[i]; }  // i: 0 oldest .. ACT_HOURS - 1 now
  // the last 60 minutes, whatever the hour boundaries: this hour so far plus the right share of
  // the one before
  uint32_t lastHourPackets(uint32_t now_ms) const;
  uint32_t dayPackets() const;
  // percent of this hour (so far) the channel was in use; -1 too early to say
  int busyPercentNow(uint32_t now_ms) const;

private:
  uint16_t _pkts[ACT_HOURS] = {};   // per hour, [ACT_HOURS - 1] = the current one
  uint32_t _air_ms[ACT_HOURS] = {}; // radio time receiving + sending, per hour
  int _hours = 1;                   // hours with data (the current one included)
  uint32_t _bucket_at = 0, _next = 0;
  uint32_t _last_recv = 0, _last_rx_air = 0, _last_tx_air = 0;
  bool _started = false;
  void take(TotalsFn totals);
};

}  // namespace vesper
