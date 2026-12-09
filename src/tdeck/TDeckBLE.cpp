#include "VesperConsole.h"  // (console text: paused on the T-Deck while a PC app is linked)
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

extern volatile uint16_t vesper_ble_gap_ms;  // (below: MeshCore's gap between notifications)
#ifdef TDECK_SHOT
extern volatile bool vesper_full_sync;
#endif
class WatchedLink : public BaseSerialInterface {  // MeshCore's Bluetooth interface, every call passed on
public:
  BaseSerialInterface* in = NULL;
  void enable() override { in->enable(); }
  void disable() override { in->disable(); }
  bool isEnabled() const override { return in->isEnabled(); }
  bool isConnected() const override { return in->isConnected(); }
#ifdef TDECK_SHOT  // debug: what on the phone's link takes long (a stall hunt, 2026-11-30)
  void loop() override { unsigned long t = millis(); in->loop(); t = millis() - t; if (t > 200) VCON_PRINTF("BLESLOW loop %lu ms\n", t); }
#else
  void loop() override { in->loop(); }
#endif
  bool isWriteBusy() const override { return in->isWriteBusy(); }
  size_t writeFrame(const uint8_t src[], size_t len) override {
#ifdef TDECK_SHOT
    unsigned long t = millis();
    size_t r = in->writeFrame(src, len);
    t = millis() - t;
    if (t > 200) VCON_PRINTF("BLESLOW write code %u (%u bytes) %lu ms\n", len ? src[0] : 0, (unsigned)len, t);
#else
    size_t r = in->writeFrame(src, len);
#endif
    if (s_tap && len) s_tap(src, len, false);
#ifdef TDECK_SHOT
    syncFrameOut(len ? src[0] : 0);
#endif
    return r;
  }
#ifdef TDECK_SHOT
  // debug: how long the phone's syncs take (BLESYNC lines): its contacts (CMD_GET_CONTACTS 4 ...
  // RESP_CODE_END_OF_CONTACTS 4, each RESP_CODE_CONTACT 3 counted), its messages (CMD_SYNC_NEXT_MESSAGE
  // 10, one per message, until RESP_CODE_NO_MORE_MESSAGES 10)
  unsigned long c_at = 0, m_at = 0;
  int c_n = 0, m_n = 0;
  bool m_wait = false;
  void syncCmdIn(uint8_t cmd) {
    if (cmd == 4) { c_at = millis(); c_n = 0; }
    if (cmd == 10) { if (!m_at) { m_at = millis(); m_n = 0; } m_wait = true; }
  }
  void syncFrameOut(uint8_t code) {
    if (c_at && code == 3) c_n++;
    if (c_at && code == 4) {
      VCON_PRINTF("BLESYNC contacts: %d in %lu ms (gap %u ms)\n", c_n, millis() - c_at, (unsigned)vesper_ble_gap_ms);
      c_at = 0;
    }
    if (m_at && m_wait && code != 10) { m_n++; m_wait = false; }  // (the reply to a CMD_SYNC_NEXT_MESSAGE: a message)
    if (m_at && m_wait && code == 10) {
      VCON_PRINTF("BLESYNC messages: %d in %lu ms (gap %u ms)\n", m_n, millis() - m_at, (unsigned)vesper_ble_gap_ms);
      m_at = 0;
      m_wait = false;
    }
  }
#endif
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
        VCON_PRINTF("BLESTORAGE answered: %u mV, %lu / %lu KB\n", mv, (unsigned long)used, (unsigned long)total);
#endif
        return 0;  // (taken: MeshCore never sees it)
      }
    }
#ifdef TDECK_SHOT
    if (n > 1 && dest[0] == 4 && vesper_full_sync) n = 1;  // (debug, `fullsync 1`: the app's "since" dropped: every contact sent, to time it)
    if (n) VCON_PRINTF("BLECMD %u (%u bytes) at %lu\n", dest[0], (unsigned)n, millis());
    if (n) syncCmdIn(dest[0]);
#endif
    if (s_tap && n) s_tap(dest, n, true);  // (before MeshCore acts on it)
    return n;
  }
};
static WatchedLink s_watched;

// MeshCore's gap between notifications to the phone (its BLE_WRITE_MIN_INTERVAL, made this variable
// by tools/gen_meshcore.py): one frame per gap, one contact per frame, so it sets how long a phone
// sync takes. MeshCore's 60 ms; 20 here. Measured with the user's phone, full downloads, every
// contact arriving each time: 2026-12-03, sent from the main loop (323 contacts): 60 ms 34.3 s,
// 30 ms 20.8 / 19.0 s, 20 ms 19.8 s (the loop's pace the limit); 2026-12-05, sent by their own task
// (BLE_TX_TASK, 338 contacts): 30 ms 11.6 s, 20 ms 8.3 s, 15 ms 6.7 s. 20: a margin for other phones.
// The debug build's `blegap N` tries others.
volatile uint16_t vesper_ble_gap_ms = 20;
#ifdef TDECK_SHOT
volatile bool vesper_full_sync = false;  // (debug `fullsync 1`: each contacts download a full one)
#endif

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
