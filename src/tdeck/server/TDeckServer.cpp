// The T-Deck repeater and room server (tdeck/platformio.ini: tdeck_repeater, tdeck_room_server):
// MeshCore's screen task, and what the shared board code (TDeckBoard.cpp) asks of the companion's
// UI, which these firmwares don't have. Like the SF32's src/platform/server_ui.
#include <Arduino.h>
#include "target.h"
#include "TDeckWifi.h"

UITask ui_task(&board, &display);

// the main loop's pacing (TDeckBoard::loop): the companion UI sets these; here, a steady idle
volatile bool sf32_ui_animating = false;
volatile uint8_t sf32_ui_wait_ms = 4, sf32_loop_sleep_ms = 25;
volatile uint16_t sf32_loop_event_ms = 0;

// the companion's contact list is trimmed at start-up (TDeckContacts.cpp): not these firmwares' (the
// repeater and room server keep their own lists), so the companion's file is left as it is
void tdeckTrimContacts() {}

// no phone link, no PC app link, no Wi-Fi sync here
bool bluetooth_connected() { return false; }
volatile bool tdeck_console_paused = false;  // (the console is always the USB port's: MeshCore's CLI)
namespace tdeck_wifi { uint32_t lastSync() { return 0; } }

// before powering off on an empty battery: the companion's UI saves its data; MeshCore's servers
// save their settings when they change, so there's nothing left to save
extern "C" void sf32_before_poweroff(int) {}
