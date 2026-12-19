// Adverts on a schedule (AdvertSchedule.h). Moved from src/companion_ui/ui_adverts.inc
// (UITask::advertLoop), 2026-12-19, unchanged: the sends stay there.

#include "AdvertSchedule.h"

#include <stdio.h>
#include <string.h>

namespace vesper {

void advHoursLabel(char* buf, uint8_t hours) {
  if (hours == 0) strcpy(buf, "Off");
  else sprintf(buf, "%d h", hours);
}

AdvertSchedule::Due AdvertSchedule::tick(uint32_t now, uint8_t nearby_idx, uint8_t mesh_idx) {
  uint8_t nh = ADV_NEARBY_HOURS[nearby_idx % NUM_ADV_NEARBY];
  uint8_t mh = ADV_MESH_HOURS[mesh_idx % NUM_ADV_MESH];
  // (re)armed when the setting changes: a full interval from now
  if (nh != _nearby_h) { _nearby_h = nh; _nearby_at = now + nh * 3600000UL; }
  if (mh != _mesh_h) { _mesh_h = mh; _mesh_at = now + mh * 3600000UL; }
  if (mh && (int32_t)(now - _mesh_at) >= 0) {
    _mesh_at = now + mh * 3600000UL;
    // a mesh advert reaches the nearby nodes too: the nearby one can wait a full interval
    if (nh) _nearby_at = now + nh * 3600000UL;
    return MESH;
  }
  if (nh && (int32_t)(now - _nearby_at) >= 0) {
    _nearby_at = now + nh * 3600000UL;
    return NEARBY;
  }
  return NONE;
}

}  // namespace vesper
