// src/vesper/Alerts: when a new message alerts, when an event sound plays.
#include "check.h"
#include "Alerts.h"

using namespace vesper;

TEST(alerts_messages) {
  const Quiet calm = {false, false}, face_down = {true, false}, dnd = {false, true}, both = {true, true};
  // Alerts: all
  CHECK(messageAlerts(ALERTS_ALL, true, calm));
  CHECK(messageAlerts(ALERTS_ALL, false, calm));
  // direct only
  CHECK(messageAlerts(ALERTS_DIRECT, true, calm));
  CHECK(!messageAlerts(ALERTS_DIRECT, false, calm));
  // off
  CHECK(!messageAlerts(ALERTS_OFF, true, calm));
  CHECK(!messageAlerts(ALERTS_OFF, false, calm));
  // quiet: never, whatever the setting
  for (uint8_t a = ALERTS_ALL; a <= ALERTS_OFF; a++) {
    for (int direct = 0; direct < 2; direct++) {
      CHECK(!messageAlerts(a, direct, face_down));
      CHECK(!messageAlerts(a, direct, dnd));
      CHECK(!messageAlerts(a, direct, both));
    }
  }
  CHECK(!messageAlerts(7, true, calm));  // (a value from nowhere: off, as before)
}

TEST(alerts_event_sounds) {
  const Quiet calm = {false, false}, face_down = {true, false}, dnd = {false, true};
  CHECK(eventSoundPlays(true, 1, false, calm));
  CHECK(eventSoundPlays(true, 3, false, calm));
  CHECK(!eventSoundPlays(false, 2, false, calm));  // Events off
  CHECK(!eventSoundPlays(true, 0, false, calm));   // Sound off
  CHECK(!eventSoundPlays(true, 2, true, calm));    // low power mode
  CHECK(!eventSoundPlays(true, 2, false, face_down));
  CHECK(!eventSoundPlays(true, 2, false, dnd));
}
