// The recovery screen (TDeckRecovery.h). When it opens and what counts as a usable firmware is
// src/vesper/Recovery (tested on the PC); the drawing is TDeckRecoveryView.h.
#include "VesperConsole.h"
#include "TDeckRecovery.h"
#include "TDeckRecoveryView.h"
#include "../vesper/Recovery.h"
#include "TDeckKeys.h"
#include "target.h"

#include <Arduino.h>
#include <esp_image_format.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <helpers/ui/UIScreen.h>  // KEY_*
#include <nvs.h>
#include <string.h>

#define LEAVE_MS 120000UL  // no key for this long: start normally

static vesper::CrashCount s_count = {};
static bool s_shown = false;

// this firmware's own mark (a later firmware's recovery screen reads it: ImageScan)
static const char VERSION_MARK[] = VESPER_VERSION_MARK VESPER_VERSION ";";

// NVS, not the data partition: that isn't up yet, and may be what's crashing
static bool load() {
  nvs_handle_t h;
  if (nvs_open("vesper_rec", NVS_READONLY, &h) != ESP_OK) return false;  // (none yet)
  size_t n = sizeof(s_count);
  bool ok = nvs_get_blob(h, "crashes", &s_count, &n) == ESP_OK && n == sizeof(s_count);
  nvs_close(h);
  if (!ok) memset(&s_count, 0, sizeof(s_count));
  return ok;
}
static bool save() {
  nvs_handle_t h;
  if (nvs_open("vesper_rec", NVS_READWRITE, &h) != ESP_OK) return false;
  bool ok = nvs_set_blob(h, "crashes", &s_count, sizeof(s_count)) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  return ok;
}

// The firmware in the other program slot, if it's safe to start: NULL, or why not (for the screen).
static const char* checkOther(const esp_partition_t*& part, char* name, size_t n) {
  const esp_partition_t* run = esp_ota_get_running_partition();
  part = esp_ota_get_next_update_partition(NULL);
  esp_app_desc_t d;
  esp_ota_img_states_t st;
  if (!part || part == run || esp_ota_get_partition_description(part, &d) != ESP_OK) return "No earlier version is kept.";
  if (esp_ota_get_state_partition(part, &st) == ESP_OK && (st == ESP_OTA_IMG_INVALID || st == ESP_OTA_IMG_ABORTED))
    return "The other version kept crashed too.";
  if (memcmp(d.app_elf_sha256, esp_ota_get_app_description()->app_elf_sha256, sizeof(d.app_elf_sha256)) == 0)
    return "The other version kept is this same one.";
  esp_partition_pos_t pos = {part->address, part->size};
  esp_image_metadata_t meta = {};
  meta.start_addr = part->address;
  if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &meta) != ESP_OK || meta.image_len > part->size)
    return "The earlier version kept is damaged.";
  const size_t PIECE = 4096;
  uint8_t* buf = (uint8_t*)malloc(PIECE);
  vesper::ImageScan* scan = new (std::nothrow) vesper::ImageScan();
  bool ok = buf && scan;
  for (uint32_t at = 0; ok && at < meta.image_len; at += PIECE) {
    size_t len = meta.image_len - at < PIECE ? meta.image_len - at : PIECE;
    ok = esp_partition_read(part, at, buf, len) == ESP_OK;
    if (ok) scan->feed(buf, len);
  }
  ok = ok && scan->littlefs();
  if (ok) {
    if (scan->version()[0]) snprintf(name, n, "Vesper %s", scan->version());
    else strlcpy(name, "the version before", n);
  }
  free(buf);
  delete scan;
  return ok ? NULL : "The other firmware kept could erase your node, so it isn't offered.";
}

static bool clicked() {  // the trackball's click, once per press
  static bool was = true;  // (held since start-up: not a press)
  bool down = digitalRead(PIN_USER_BTN) == LOW;
  if (down == was) return false;
  delay(20);  // (the contact settling)
  if ((digitalRead(PIN_USER_BTN) == LOW) != down) return false;
  was = down;
  return down;
}

static void open(bool asked) {
  if (!display.begin()) return;
  display.turnOn();
  tdeckKeysBegin();
  RecoveryView v = {asked, false, 0, NULL, "Checking for an earlier version...", (int)(LEAVE_MS / 1000)};
  recoveryDraw(display, v);
  const esp_partition_t* part = NULL;
  char name[40];
  v.why = checkOther(part, name, sizeof(name));
  if (!v.why) v.other = name;
  VCON_PRINTF("Recovery: %s (this is %s)\n", v.why ? v.why : v.other, VERSION_MARK);

  unsigned long touched = millis();
  int drawn = -1;  // the seconds on the screen
  for (;;) {
    unsigned long idle = millis() - touched;
    if (idle >= LEAVE_MS) break;
    v.secs = (int)((LEAVE_MS - idle + 999) / 1000);
    if (v.secs != drawn) { recoveryDraw(display, v); drawn = v.secs; }
    char k = tdeckTakeKey();
    bool press = clicked() || k == KEY_ENTER;
    if (!k && !press) { delay(10); continue; }
    touched = millis();
    drawn = -1;
    if (k == KEY_UP) v.sel = 0;
    else if (k == KEY_DOWN) v.sel = v.other ? 1 : 0;
    else if (k == KEY_CANCEL) { v.confirm = false; v.sel = 0; }
    if (!press) continue;
    if (!v.confirm) {
      if (v.sel == 0) break;
      v.confirm = true;
      v.sel = 0;  // (No first)
    } else if (v.sel == 0) {
      v.confirm = false;
    } else if (esp_ota_set_boot_partition(part) == ESP_OK) {
      // on trial like any update: if it crashes in its first minute, back to this one
      VCON_PRINTLN("Recovery: going back");
      while (digitalRead(PIN_USER_BTN) == LOW) delay(10);  // (held at a restart it's the USB download mode)
      display.turnOff();
      Serial.flush();
      esp_restart();
    } else {
      v.confirm = false; v.sel = 0; v.other = NULL;
      v.why = "It couldn't be switched to.";
    }
  }
  display.turnOff();  // (start-up goes on, and turns it on as always)
}

void tdeckRecoveryAtStart() {
  esp_reset_reason_t r = esp_reset_reason();  // (not a power dip: that's the battery, not the firmware)
  bool crashed = r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT;
  load();
  bool asked = s_count.crashes == RECOVERY_ASKED;
  vesper::CrashDecision d = vesper::crashAtStart(s_count, esp_ota_get_app_description()->app_elf_sha256, crashed);
  // not saved: not opened either, or a T-Deck that can't write it would stop here at every crash
  if (d.save && !save()) return;
  if (d.open) { s_shown = true; open(asked); }
}

bool tdeckRecoveryShown() { return s_shown; }

void tdeckRecoveryLoop() {
  static bool done = false;
  if (done || millis() < RECOVERY_CLEAR_MS) return;
  done = true;
  if (s_count.crashes && s_count.crashes != RECOVERY_ASKED) { s_count.crashes = 0; save(); }
}

bool tdeckRecoveryAsk() {
  s_count.crashes = RECOVERY_ASKED;
  return save();
}
