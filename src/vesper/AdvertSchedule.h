#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): adverts on a schedule
// (Settings > Auto advert), like repeaters do, so other nodes keep a fresh path to this one. Off
// by default; the intervals are long so the mesh isn't flooded: nearby (zero hop) every 1-12 h,
// the whole mesh (flood) every 12-48 h. The first one is a full interval after boot, or after the
// setting changes. This only says WHEN one is due: the board sends it (UITask::sendAdvert, as the
// app's "send advert" does).

#include <stddef.h>
#include <stdint.h>

namespace vesper {

static const uint8_t ADV_NEARBY_HOURS[] = {0, 1, 3, 6, 12};  // 0 = off
static const uint8_t ADV_MESH_HOURS[] = {0, 12, 24, 48};
#define NUM_ADV_NEARBY (sizeof(vesper::ADV_NEARBY_HOURS) / sizeof(vesper::ADV_NEARBY_HOURS[0]))
#define NUM_ADV_MESH   (sizeof(vesper::ADV_MESH_HOURS) / sizeof(vesper::ADV_MESH_HOURS[0]))

// "Off", "3 h"
void advHoursLabel(char* buf, uint8_t hours);

class AdvertSchedule {
public:
  enum Due : uint8_t { NONE, NEARBY, MESH };
  // Called from the main loop with the time (ms since boot: millis(), wrapping after 49.7 days)
  // and the settings (indexes into the tables above): the advert due now, if any. A mesh advert
  // reaches the nearby nodes too, so the nearby one then waits a full interval.
  Due tick(uint32_t now_ms, uint8_t nearby_idx, uint8_t mesh_idx);

private:
  uint8_t _nearby_h = 0, _mesh_h = 0;  // the intervals armed (hours; 0: off)
  uint32_t _nearby_at = 0, _mesh_at = 0;
};

}  // namespace vesper
