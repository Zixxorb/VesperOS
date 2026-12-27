// A firmware update from the Vesper app over Bluetooth: the T-Deck's side (TDeckUpdate.h has the
// protocol; src/vesper/UpdatePackage.h the package and its checks, tested on the PC).
//
// What the phone writes comes in on Bluetooth's own task (Bluedroid's), which mustn't wait on flash:
// each write is queued as it is, and a task of this file's takes them in order (the end after the
// last piece), writes the program slot (Arduino's Update, as the Wi-Fi update does) and answers.
// A full queue drops a piece: the gap is noticed and asked for again, so nothing is lost.
// The main loop (UITask, ui_update.inc) keeps the board awake meanwhile, backs up to the microSD
// once it's checked, and restarts into it.
#include "TDeckUpdate.h"
#include "../vesper/UpdatePackage.h"
#include "../vesper/UpdateKey.h"

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLE2902.h>
#include <Update.h>
#include <SHA256.h>
#include <esp_ota_ops.h>
#include <ed_25519.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <string.h>

using namespace vesper;

#define VUP_ITEM_MAX 180        // a write's bytes (the link's MTU is 176: 173 a write)
#define VUP_QUEUE 64            // writes waiting (the app keeps at most 8 KB ahead: ~50 writes)
#define VUP_IDLE_MS 300000UL    // nothing for 5 minutes: the update is dropped
#define VUP_HDR_PART 92         // the header comes in two parts
// the answers beyond UpdatePackage's (UpdateResult)
#define VUP_ERR_WRITE 100       // the program slot couldn't be written
#define VUP_ERR_DEBUG 101       // a debug build: never by Bluetooth

#ifdef VESPER_PM
#define VUP_VARIANT "pm"
#else
#define VUP_VARIANT "arduino"
#endif

struct VupItem {
  uint8_t kind;  // 'C' (CTRL) or 'D' (DATA)
  uint8_t len;
  uint8_t buf[VUP_ITEM_MAX];
};

static QueueHandle_t s_q = nullptr;
static BLECharacteristic* s_ctrl = nullptr;
static UpdateTransfer s_tx;
static uint8_t s_hdr[UPD_HEADER_LEN];
static SHA256 s_hash;
static volatile TDeckUpdateState s_state = TDU_IDLE;
static volatile uint8_t s_pct = 0;
static char s_version[UPD_NAME_LEN + 1];
static unsigned long s_last_ms = 0;
static char s_tail[32];   // the last bytes taken (a debug build's mark across two pieces)
static bool s_debug = false;

TDeckUpdateState tdeckUpdateState() { return s_state; }
uint8_t tdeckUpdatePercent() { return s_pct; }
const char* tdeckUpdateVersion() { return s_version; }
const char* tdeckUpdateVariant() { return VUP_VARIANT; }

static bool verifySig(const uint8_t sig[UPD_SIG_LEN], const uint8_t* msg, size_t len, const uint8_t pub[UPD_KEY_LEN]) {
  return ed25519_verify(sig, msg, len, pub) == 1;
}

vesper::BoardInfo tdeckBoardInfo() {
  const esp_partition_t* p = esp_ota_get_next_update_partition(NULL);
  return vesper::BoardInfo{"tdeck", "T-Deck", "companion", VUP_VARIANT, VESPER_VERSION, p ? (uint32_t)p->size : 0, "esp32s3"};
}

static UpdateTarget target() {
  vesper::BoardInfo b = tdeckBoardInfo();
  return UpdateTarget{b.id, b.kind, b.build, b.slot, UPDATE_PUBLIC_KEY, verifySig};
}

static void notify(uint8_t op, const uint8_t* b, size_t n) {
  if (!s_ctrl) return;
  uint8_t m[8];
  m[0] = op;
  if (n) memcpy(m + 1, b, n);
  s_ctrl->setValue(m, 1 + n);
  s_ctrl->notify();
}
static void notifyAt(uint8_t op, uint32_t v) {
  uint8_t b[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
  notify(op, b, 4);
}
static void notifyResult(uint8_t op, uint8_t r) { notify(op, &r, 1); }

static void stop() {
  s_tx.abort();
  if (Update.isRunning()) Update.abort();
  s_state = TDU_IDLE;
}

// a debug build's mark in the image (made here, so this firmware doesn't hold it whole)
static void scanMark(const uint8_t* p, size_t n) {
  char mark[32] = "VESPER-DEBUG";
  strcat(mark, "-BUILD-MARK");
  size_t ml = strlen(mark), tl = strlen(s_tail), keep = ml - 1;
  static uint8_t win[sizeof(s_tail) + VUP_ITEM_MAX];
  memcpy(win, s_tail, tl);
  memcpy(win + tl, p, n);
  if (!s_debug && memmem(win, tl + n, mark, ml)) s_debug = true;
  if (tl + n < keep) keep = tl + n;
  memcpy(s_tail, win + tl + n - keep, keep);
  s_tail[keep] = 0;
  for (size_t i = 0; i < keep; i++) if (!s_tail[i]) s_tail[i] = 1;  // (only the mark's letters matter)
}

static void begin() {
  UpdateTarget t = target();
  UpdateResult r = s_tx.begin(s_hdr, sizeof(s_hdr), t);
  if (r == UPD_OK && !s_tx.resumed()) {
    if (Update.isRunning()) Update.abort();
    if (!Update.begin(s_tx.header().size, U_FLASH)) {
      s_tx.abort();
      s_state = TDU_IDLE;
      notifyResult('B', VUP_ERR_WRITE);
      return;
    }
    s_hash.reset();
    s_tail[0] = 0;
    s_debug = false;
    s_pct = 0;
    memcpy(s_version, s_tx.header().version, sizeof(s_version));
    s_state = TDU_RECEIVING;
  }
  uint8_t b[5] = {(uint8_t)r};
  uint32_t at = s_tx.expected();
  for (int i = 0; i < 4; i++) b[1 + i] = (uint8_t)(at >> (8 * i));
  notify('B', b, 5);
}

static void end() {
  uint8_t sha[32];
  if (s_tx.complete()) s_hash.finalize(sha, sizeof(sha));
  int r = s_tx.finish(s_tx.complete() ? sha : nullptr);
  if (r == UPD_OK && s_debug) r = VUP_ERR_DEBUG;
  if (r == UPD_OK && !Update.end(true)) r = VUP_ERR_WRITE;  // (true: the slot set to start next)
  if (r == UPD_OK) {
    s_state = TDU_INSTALLED;
  } else {
    stop();
  }
  notifyResult('E', (uint8_t)r);
}

static void data(const uint8_t* p, size_t n) {
  if (n < 4) return;
  uint32_t off = p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
  size_t skip, write;
  if (!s_tx.take(off, n - 4, skip, write)) {
    if (s_tx.nakDue()) notifyAt('N', s_tx.expected());
    return;
  }
  if (!write) return;
  const uint8_t* w = p + 4 + skip;
  if (Update.write((uint8_t*)w, write) != write) {
    stop();
    notifyResult('X', VUP_ERR_WRITE);
    return;
  }
  s_hash.update(w, write);
  scanMark(w, write);
  s_pct = (uint8_t)((uint64_t)s_tx.expected() * 100 / s_tx.header().size);
  if (s_tx.ackDue()) notifyAt('K', s_tx.expected());
}

static void vupTask(void*) {
  static VupItem it;
  for (;;) {
    if (xQueueReceive(s_q, &it, pdMS_TO_TICKS(1000)) != pdTRUE) {
      if (s_state == TDU_RECEIVING && millis() - s_last_ms > VUP_IDLE_MS) {
        stop();
        notifyResult('X', UPD_NOT_STARTED);
      }
      continue;
    }
    s_last_ms = millis();
    if (s_state == TDU_INSTALLED) continue;  // (restarting: nothing more)
    if (it.kind == 'D') { data(it.buf, it.len); continue; }
    if (!it.len) continue;
    switch (it.buf[0]) {
      case 'H':
        if (it.len >= 2 && it.buf[1] < 2 && it.len - 2 <= VUP_HDR_PART)
          memcpy(s_hdr + it.buf[1] * VUP_HDR_PART, it.buf + 2, it.len - 2);
        break;
      case 'B': begin(); break;
      case 'E': end(); break;
      case 'A': stop(); break;
    }
  }
}

// The queue and the task, made with the first write (~18 KB of internal RAM, which Wi-Fi is
// short of: not taken until an update comes). Writes all come on Bluetooth's one task: no race.
static bool start() {
  if (s_q) return true;
  QueueHandle_t q = xQueueCreate(VUP_QUEUE, sizeof(VupItem));
  if (!q) return false;
  s_q = q;  // (before the task: it reads it at once)
  // (6 KB: the end's image check, esp_ota_end, runs here)
  if (xTaskCreatePinnedToCore(vupTask, "vup", 6144, nullptr, 1, nullptr, 1) != pdPASS) {
    s_q = nullptr;
    vQueueDelete(q);
    return false;
  }
  return true;
}

class VupWrite : public BLECharacteristicCallbacks {
public:
  explicit VupWrite(uint8_t kind) : _kind(kind) {}
  void onWrite(BLECharacteristic* c) override {
    std::string v = c->getValue();
    if (v.size() > VUP_ITEM_MAX || !start()) return;
    VupItem it;
    it.kind = _kind;
    it.len = (uint8_t)v.size();
    memcpy(it.buf, v.data(), v.size());
    xQueueSend(s_q, &it, pdMS_TO_TICKS(10));  // (full: dropped, then asked for again)
  }
private:
  uint8_t _kind;
};

// MeshCore's Bluetooth start-up calls this (the generated SerialBLEInterface.cpp: tools/gen_meshcore.py),
// with the server it made: the update service beside its own.
void vesper_ble_services(BLEServer* server) {
  if (s_ctrl || !server) return;
  BLEService* svc = server->createService(VUP_SERVICE_UUID);
  s_ctrl = svc->createCharacteristic(VUP_CTRL_UUID, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_NOTIFY);
  s_ctrl->setAccessPermissions(ESP_GATT_PERM_READ_ENC_MITM | ESP_GATT_PERM_WRITE_ENC_MITM);
  s_ctrl->addDescriptor(new BLE2902());
  s_ctrl->setCallbacks(new VupWrite('C'));
  BLECharacteristic* d = svc->createCharacteristic(VUP_DATA_UUID, BLECharacteristic::PROPERTY_WRITE_NR);
  d->setAccessPermissions(ESP_GATT_PERM_WRITE_ENC_MITM);
  d->setCallbacks(new VupWrite('D'));
  svc->start();
}

void tdeckUpdateRestarting() { notify('R', nullptr, 0); }
