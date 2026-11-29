// The SF32 parts the companion UI uses that the T-Deck doesn't have yet, as silent stand-ins,
// so the UI runs while they're ported one by one (the order in tdeck-port-research.md):
//   SF32Motion: the T-Deck has no motion sensor (never ready: lift to wake etc. stay off)
//   SF32UsbInterface: the USB app link (later: off)
// and the SF32 main loop's pacing variables (TDeckBoard::loop paces the loop with them).
#include <Arduino.h>
#include "SF32Motion.h"
#include "SF32TouchInput.h"  // (touch_input: the shared SF32TouchInput.cpp, over TDeckTouch.cpp)
#include "SF32UsbInterface.h"

// ---- motion: none on the T-Deck ----
SF32Motion motion;
void SF32Motion::begin() {}
void SF32Motion::poll() {}
bool SF32Motion::takePickup() { return false; }
void SF32Motion::setActive(bool on) { _active = on; }

// ---- the USB app link: off ----
SF32UsbInterface usb_app_interface;
void SF32UsbInterface::enable() {}
void SF32UsbInterface::disable() {}
void SF32UsbInterface::loop() {}
size_t SF32UsbInterface::writeFrame(const uint8_t[], size_t) { return 0; }
size_t SF32UsbInterface::checkRecvFrame(uint8_t[]) { return 0; }
void SF32UsbInterface::setConnected(bool c) { _connected = c; }

// ---- the SF32 main loop's pacing (src/main.cpp there) ----
volatile bool sf32_ui_animating = false;
volatile uint8_t sf32_ui_wait_ms = 1;
volatile uint8_t sf32_loop_sleep_ms = 4;  // (as the SF32's main.cpp)
volatile uint16_t sf32_loop_event_ms = 0;
extern "C" volatile uint32_t sf32_radio_tx = 0, sf32_radio_rx = 0;
extern "C" void sf32_button_wake_arm(void) {}

// The UI's tap "button" reads TOUCH_VIRTUAL_PIN with analogRead(), as on the SF32 (its
// Arduino.cpp hooks it). Arduino-ESP32's analogRead is weak: this one answers that pin.
extern "C" uint16_t __analogRead(uint8_t pin);
extern "C" uint16_t analogRead(uint8_t pin) {
  if (pin == TOUCH_VIRTUAL_PIN) return touch_input.analogRead();
  return __analogRead(pin);
}
