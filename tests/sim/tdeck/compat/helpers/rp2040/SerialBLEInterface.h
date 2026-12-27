// PC simulator: Bluetooth for MeshCore's main.cpp and for the companion UI, one class for both (on
// the T-Deck the UI's is TDeckBLE). No radio: a phone is "connected" when the script says so
// (sim_dev.phone); what it says is the script's too (sim_app.h).
#pragma once
#include <helpers/BaseSerialInterface.h>
#include "TDeckBLE.h"
#include "sim_app.h"

class SerialBLEInterface : public BaseSerialInterface {
public:
  void begin(const char* prefix, char* name, uint32_t pin);
  void enable() override { _enabled = true; }
  void disable() override { _enabled = false; }
  bool isEnabled() const override { return _enabled; }
  bool isConnected() const override;
  bool isWriteBusy() const override { return false; }
  size_t writeFrame(const uint8_t src[], size_t len) override;
  size_t checkRecvFrame(uint8_t dest[]) override { return isConnected() ? simAppTake(dest) : 0; }

  // what the UI calls (TDeckBLE.h)
  bool forgetBonds() { return tdeck_ble.forgetBonds(); }
  void openPairing(unsigned long ms) { tdeck_ble.openPairing(ms); }
  bool pairingOpen() const { return tdeck_ble.pairingOpen(); }
  unsigned long pairingLeftMs() const { return tdeck_ble.pairingLeftMs(); }
  void setSlowAdvertising(bool slow) { tdeck_ble.setSlowAdvertising(slow); }
  void setSlowLink(bool slow) { tdeck_ble.setSlowLink(slow); }

private:
  bool _enabled = false;
};
