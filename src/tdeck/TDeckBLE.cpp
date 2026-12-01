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

#include <helpers/MultiSerialInterface.h>
extern MultiSerialInterface interface_manager;  // MeshCore's (main.cpp): the phone's link among the others
static TDeckPhoneTap s_tap = NULL;
extern "C" bool tdeck_storage_kb(uint32_t* used_kb, uint32_t* total_kb);  // ui_storage.inc: counted in the background
#include "TDeckBoard.h"
extern TDeckBoard board;

class WatchedLink : public BaseSerialInterface {  // MeshCore's Bluetooth interface, every call passed on
public:
  BaseSerialInterface* in = NULL;
  void enable() override { in->enable(); }
  void disable() override { in->disable(); }
  bool isEnabled() const override { return in->isEnabled(); }
  bool isConnected() const override { return in->isConnected(); }
#ifdef TDECK_SHOT  // debug: what on the phone's link takes long (a stall hunt, 2026-11-30)
  void loop() override { unsigned long t = millis(); in->loop(); t = millis() - t; if (t > 200) Serial.printf("BLESLOW loop %lu ms\n", t); }
#else
  void loop() override { in->loop(); }
#endif
  bool isWriteBusy() const override { return in->isWriteBusy(); }
  size_t writeFrame(const uint8_t src[], size_t len) override {
#ifdef TDECK_SHOT
    unsigned long t = millis();
    size_t r = in->writeFrame(src, len);
    t = millis() - t;
    if (t > 200) Serial.printf("BLESLOW write code %u (%u bytes) %lu ms\n", len ? src[0] : 0, (unsigned)len, t);
#else
    size_t r = in->writeFrame(src, len);
#endif
    if (s_tap && len) s_tap(src, len, false);
    return r;
  }
  size_t checkRecvFrame(uint8_t dest[]) override {
    size_t n = in->checkRecvFrame(dest);
    if (n >= 1 && dest[0] == 20) {  // CMD_GET_BATT_AND_STORAGE: answered here, MeshCore's reply
      uint32_t used, total;           // stalled the loop ~13 s (ui_storage.inc: tdeck_storage_kb)
      if (tdeck_storage_kb(&used, &total)) {
        uint8_t reply[11];
        reply[0] = 12;  // RESP_CODE_BATT_AND_STORAGE: battery mV (2), used KB (4), total KB (4)
        uint16_t mv = board.getBattMilliVolts();
        memcpy(reply + 1, &mv, 2);
        memcpy(reply + 3, &used, 4);
        memcpy(reply + 7, &total, 4);
        in->writeFrame(reply, sizeof(reply));
#ifdef TDECK_SHOT
        Serial.printf("BLESTORAGE answered: %u mV, %lu / %lu KB\n", mv, (unsigned long)used, (unsigned long)total);
#endif
        return 0;  // (taken: MeshCore never sees it)
      }
    }
#ifdef TDECK_SHOT
    if (n) Serial.printf("BLECMD %u (%u bytes) at %lu\n", dest[0], (unsigned)n, millis());
#endif
    if (s_tap && n) s_tap(dest, n, true);  // (before MeshCore acts on it)
    return n;
  }
};
static WatchedLink s_watched;

void tdeckWatchPhone(TDeckPhoneTap tap) {
  s_tap = tap;
  if (s_watched.in) return;
  if (!interface_manager.removeInterface(&bluetooth_interface)) return;  // (not there: no Bluetooth in this build)
  s_watched.in = &bluetooth_interface;
  interface_manager.addInterface(InterfaceType::Bluetooth, &s_watched);  // (the slot it left: the same order)
}

void TDeckBLE::loop() {
  if (!bluetooth_interface.isEnabled()) { _adv_ms = 0; _was_connected = true; return; }
  // the pairing window: the real PIN only while it's open (see TDeckBLE.h)
  if (_pin) {
    bool open = pairingOpen() || (millis() < 5UL * 60 * 1000 && esp_ble_get_bond_device_num() == 0);
    if (open != _pin_live) {
      uint32_t key = open ? _pin : 100000 + esp_random() % 900000;  // (closed: a random one nobody's shown)
      esp_ble_gap_set_security_param(ESP_BLE_SM_SET_STATIC_PASSKEY, &key, sizeof(key));
      _pin_live = open;
    }
  }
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
