#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): when the board makes
// itself noticed. A new message's alert (its chime; with a screen, the screen lights briefly and a
// banner shows) and the event sounds (a phone connecting or going, the charger in or out, an
// advert sent, ...). A board without a screen uses the same rules for its buzzer.

#include <stdint.h>

namespace vesper {

// Settings > Messages > Alerts (SF32UIPrefs::alerts): which new messages alert
enum AlertsSetting : uint8_t { ALERTS_ALL = 0, ALERTS_DIRECT = 1, ALERTS_OFF = 2 };

// What keeps the board quiet right now, whatever else is set
struct Quiet {
  bool face_down;       // lying face down, with Flip to quiet on (a board with a motion sensor)
  bool do_not_disturb;  // the night hours, with Do not disturb on
  bool any() const { return face_down || do_not_disturb; }
};

// A new message alerts: by the Alerts setting (all, direct only, off), unless it's quiet now.
// (A hidden or muted message never gets this far; it still arrives, and is still unread.)
bool messageAlerts(uint8_t alerts, bool direct, const Quiet& quiet);

// An event's sound plays: only with Events on and a Sound volume (0: off), never in low power
// mode, never when it's quiet now.
bool eventSoundPlays(bool events_on, uint8_t volume, bool low_power, const Quiet& quiet);

}  // namespace vesper
