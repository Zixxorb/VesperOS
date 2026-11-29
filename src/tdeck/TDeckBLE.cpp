#include "TDeckBLE.h"
#include <helpers/esp32/SerialBLEInterface.h>
#include <esp_gap_ble_api.h>
#include <BLEDevice.h>

extern SerialBLEInterface bluetooth_interface;  // MeshCore's (main.cpp)
TDeckBLE tdeck_ble;

bool TDeckBLE::forgetBonds() {
  if (!bluetooth_interface.isEnabled()) return false;
  int n = esp_ble_get_bond_device_num();
  if (n <= 0) return true;
  esp_ble_bond_dev_t* list = (esp_ble_bond_dev_t*)malloc(n * sizeof(esp_ble_bond_dev_t));
  if (!list) return false;
  esp_ble_get_bond_device_list(&n, list);
  for (int i = 0; i < n; i++) esp_ble_remove_bond_device(list[i].bd_addr);
  free(list);
  return true;
}

bool bluetooth_connected() { return bluetooth_interface.isConnected(); }

void TDeckBLE::loop() {
  if (!bluetooth_interface.isEnabled()) { _adv_ms = 0; _was_connected = true; return; }
  bool conn = bluetooth_interface.isConnected();
  if (conn) { _was_connected = true; return; }  // (MeshCore stops advertising while connected)
  unsigned long now = millis();
  if (_was_connected) { _was_connected = false; _fast_until = now + 30000; }
  uint16_t want = (long)(_fast_until - now) > 0 ? 30 : (_slow_adv ? 2000 : 500);
  if (want == _adv_ms) return;
  BLEAdvertising* a = BLEDevice::getAdvertising();
  uint16_t units = (uint16_t)(want * 8 / 5);  // 0.625 ms units
  a->setMinInterval(units);
  a->setMaxInterval(units + units / 4);
  // (restarted at once only once MeshCore has it running: after a disconnect it restarts it
  // itself a moment later, with these)
  if (_adv_ms) { a->stop(); a->start(); }
  _adv_ms = want;
}
