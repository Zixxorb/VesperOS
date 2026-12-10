// The SF32 parts the companion UI uses that the T-Deck doesn't have yet, as silent stand-ins,
// so the UI runs while they're ported one by one (the order in tdeck-port-research.md):
//   SF32Motion: the T-Deck has no motion sensor (never ready: lift to wake etc. stay off)
//   SF32UsbInterface: the USB app link (PC link; off in debug builds)
// and the SF32 main loop's pacing variables (TDeckBoard::loop paces the loop with them).
#include <Arduino.h>
#include "SF32Motion.h"
#include "SF32TouchInput.h"  // (touch_input: the shared SF32TouchInput.cpp, over TDeckTouch.cpp)
#include "SF32UsbInterface.h"
#include "target.h"  // (board)

// ---- motion: none on the T-Deck ----
SF32Motion motion;
void SF32Motion::begin() {}
void SF32Motion::poll() {}
bool SF32Motion::takePickup() { return false; }
void SF32Motion::setActive(bool on) { _active = on; }

// ---- the USB app link (Settings > Connections > PC link) ----
// The MeshCore app protocol over the USB serial port, beside Bluetooth (MultiSerialInterface sends
// every frame to both), as the SF32's SF32UsbInterface.cpp: it only counts as connected once an
// app has sent a frame (until USB power goes); until then nothing is written, so the port is just
// the console. While connected the console is paused (VesperConsole.h), so no log line lands in
// the middle of a frame. Debug builds: off (remote.py and the other tools use the port).
volatile bool tdeck_console_paused = false;
SF32UsbInterface usb_app_interface;
#ifndef TDECK_SHOT
extern TDeckBoard board;
enum { RX_IDLE, RX_HDR, RX_LEN1, RX_DATA };  // to the board '<' len16 data, from it '>' len16 data
void SF32UsbInterface::setConnected(bool c) {
  if (c == _connected) return;
  _connected = c;
  tdeck_console_paused = c;
  if (!c) Serial.println("usb app: disconnected");
}
void SF32UsbInterface::enable() { _enabled = true; _state = RX_IDLE; }
void SF32UsbInterface::disable() { _enabled = false; setConnected(false); }
void SF32UsbInterface::loop() {
  if (_connected && !board.isExternalPowered()) setConnected(false);  // the cable is out
}
size_t SF32UsbInterface::writeFrame(const uint8_t src[], size_t len) {
  if (!_enabled || len > MAX_FRAME_SIZE) return 0;
  if (!_connected) return len;  // nobody listening: dropped (the console stays clean)
  uint8_t hdr[3] = {'>', (uint8_t)(len & 0xFF), (uint8_t)(len >> 8)};
  Serial.write(hdr, 3);
  return Serial.write(src, len);
}
size_t SF32UsbInterface::checkRecvFrame(uint8_t dest[]) {
  if (!_enabled) return 0;
  while (Serial.available()) {
    int c = Serial.read();
    if (c < 0) break;
    switch (_state) {
      case RX_IDLE: if (c == '<') _state = RX_HDR; break;
      case RX_HDR: _frame_len = (uint8_t)c; _state = RX_LEN1; break;
      case RX_LEN1:
        _frame_len |= (uint16_t)c << 8;
        _rx_len = 0;
        // a sane length only (a stray '<' must not swallow what follows)
        _state = (_frame_len > 0 && _frame_len <= MAX_FRAME_SIZE) ? RX_DATA : RX_IDLE;
        break;
      default:
        _rx_buf[_rx_len++] = (uint8_t)c;
        if (_rx_len >= _frame_len) {
          memcpy(dest, _rx_buf, _frame_len);
          _state = RX_IDLE;
          setConnected(true);  // an app is talking to us
          return _frame_len;
        }
    }
  }
  return 0;
}
#else  // debug builds: off
void SF32UsbInterface::enable() {}
void SF32UsbInterface::disable() {}
void SF32UsbInterface::loop() {}
size_t SF32UsbInterface::writeFrame(const uint8_t[], size_t) { return 0; }
size_t SF32UsbInterface::checkRecvFrame(uint8_t[]) { return 0; }
void SF32UsbInterface::setConnected(bool c) { _connected = c; }
#endif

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
