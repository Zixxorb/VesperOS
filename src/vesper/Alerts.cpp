// When the board makes itself noticed (Alerts.h). Moved from src/companion_ui (UITask.cpp's
// showNewMessage, ui_sounds.inc's eventSound), 2026-12-19, unchanged.

#include "Alerts.h"

namespace vesper {

bool messageAlerts(uint8_t alerts, bool direct, const Quiet& quiet) {
  if (quiet.any()) return false;
  return alerts == ALERTS_ALL || (alerts == ALERTS_DIRECT && direct);
}

bool eventSoundPlays(bool events_on, uint8_t volume, bool low_power, const Quiet& quiet) {
  return events_on && volume && !low_power && !quiet.any();
}

}  // namespace vesper
