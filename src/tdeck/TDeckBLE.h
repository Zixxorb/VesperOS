// What the companion UI needs from Bluetooth beyond MeshCore's ESP32 interface (see
// compat/helpers/rp2040/SerialBLEInterface.h).
#pragma once
#include <Arduino.h>

class TDeckBLE {
public:
  bool forgetBonds();  // drop every paired phone; false: Bluetooth isn't on
  // The pairing window (Settings > Mesh > Bluetooth > Pair phone): a new phone can pair only while
  // it's open, or in the first 5 minutes after start-up while no phone is paired (as the SF32).
  // MeshCore's ESP32 interface sets its PIN once and accepts a pairing any time: outside the window
  // the Bluetooth stack's PIN is a random one instead (loop()), so even the right PIN fails then.
  // Phones already paired reconnect with their stored keys: never a PIN.
  void setPin(uint32_t pin) { _pin = pin; }  // the real PIN (the UI: the_mesh.getBLEPin())
  void openPairing(unsigned long ms) { _pair_until = (millis() + ms) | 1; }
  bool pairingOpen() const { return _pair_until && (long)(_pair_until - millis()) > 0; }
  unsigned long pairingLeftMs() const { return pairingOpen() ? _pair_until - millis() : 0; }
  // Advertising as the SF32's: every 30 ms for 30 s after start-up or a phone leaving (phones
  // find it quickly), then every 500 ms (2 s in low power mode) until one connects. MeshCore's
  // ESP32 interface left the library's 20-40 ms on all the time. (Main loop: loop().)
  void setSlowAdvertising(bool slow) { _slow_adv = slow; _adv_ms = 0; }
  void setSlowLink(bool slow) { _slow_link = slow; }
  void loop();
private:
  unsigned long _pair_until = 0;
  bool _slow_adv = false, _slow_link = false;
  bool _was_connected = true;      // (as if a phone just left: fast first)
  unsigned long _fast_until = 0;   // advertising fast until then
  uint16_t _adv_ms = 0;            // the interval set now (0: not set)
  uint32_t _pin = 0;               // the real PIN (0: not known yet: nothing changed)
  bool _pin_live = true;           // the stack holds the real PIN (MeshCore set it at start-up)
};
extern TDeckBLE tdeck_ble;
bool bluetooth_connected();  // a phone is connected (MeshCore's interface)

// The phone's link, watched: MeshCore's Bluetooth interface is swapped (in its slot) for one that
// passes everything straight through and shows the frames to `tap` (ui_messages.inc: what the phone
// sends goes into the T-Deck's message history). from_phone: a command; otherwise a reply or push.
typedef void (*TDeckPhoneTap)(const uint8_t* frame, size_t len, bool from_phone);
void tdeckWatchPhone(TDeckPhoneTap tap);
