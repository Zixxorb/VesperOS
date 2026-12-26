// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Settings > System > About > Storage (used / left) and > Device (the board's specs), both boards.
// The T-Deck's part below (VESPER_TDECK): Storage. What the data partition (LittleFS, 3.4 MB) holds,
// and removing what an earlier firmware left behind (the RAM: Device). No SD card needed for any of it.
//
// Every file open here costs 15-45 ms (measured 2026-11-30), so the sizes are worked out once when
// the page opens (a few stat() calls), not per file of the larger folders.

#ifndef VESPER_TDECK
#include "bf0_hal.h"    // FLASH2_BASE_ADDR (mem_map.h)
#include "drv_flash.h"  // rt_flash_get_total_size: About > Device's Flash
#endif

static void kbText(char* out, size_t n, long bytes) {
  if (bytes < 0) snprintf(out, n, "...");
  else if (bytes < 1024 * 1024) snprintf(out, n, "%ld KB", (bytes + 1023) / 1024);
  else snprintf(out, n, "%ld.%ld MB", bytes / (1024 * 1024), (bytes % (1024 * 1024)) * 10 / (1024 * 1024));
}

static void mbText(char* out, size_t n, uint32_t mb) {
  if (mb >= 1024) snprintf(out, n, "%lu.%lu GB", (unsigned long)(mb / 1024), (unsigned long)(mb % 1024 * 10 / 1024));
  else snprintf(out, n, "%lu MB", (unsigned long)mb);
}
// the SD card's rows (both boards): used and left, or that there's none (tap: its own menu)
static void addSdRows(MenuScreen& m) {
  uint32_t total = 0, free_mb = 0;
  const char* type = NULL;
  char v[16];
  if (!sdcard::mounted() || !sdcard::info(&total, &free_mb, &type)) { m.add("SD card", ACT_SD_MENU, "None"); return; }
  mbText(v, sizeof(v), total - free_mb);
  m.add("SD used", ACT_SD_MENU, v);
  mbText(v, sizeof(v), free_mb);
  m.add("SD left", ACT_SD_MENU, v);
}

#ifdef VESPER_TDECK

#include <sys/stat.h>
#include <dirent.h>
#include <esp_heap_caps.h>
#include <esp_partition.h>

// the data partition's size (fast: the partition table; LittleFS.totalBytes() walks the whole
// file system in this core, like usedBytes())
static long dataPartitionBytes() {
  const esp_partition_t* p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "spiffs");
  return p ? (long)p->size : -1;
}

// Files and folders an earlier firmware left (seen on this T-Deck, 2026-11-30): not used by Vesper
// or MeshCore (checked against both sources). Only these are ever removed.
static const char* const OLD_FILES[] = {
  "/msgs", "/apps", "/synchist", "/battery.log", "/ui_threads_v1.bin",
  "/wadamesh-crash.elf", "/wadamesh-crash.elf.txt", "/prefs",
};

static long fsSize(const char* path) {  // a file's size, a folder's total (one level of folders in it), -1: none
  char full[96];
  snprintf(full, sizeof(full), "/littlefs%s", path);
  struct stat st;
  if (stat(full, &st) != 0) return -1;
  if (!S_ISDIR(st.st_mode)) return st.st_size;
  long total = 0;
  DIR* d = opendir(full);
  if (!d) return 0;
  struct dirent* e;
  while ((e = readdir(d)) != NULL) {
    char sub[96];
    snprintf(sub, sizeof(sub), "%s/%s", path, e->d_name);
    long n = fsSize(sub);
    if (n > 0) total += n;
  }
  closedir(d);
  return total;
}

static bool fsRemoveTree(const char* path) {  // a file, or a folder and everything in it
  char full[96];
  snprintf(full, sizeof(full), "/littlefs%s", path);
  struct stat st;
  if (stat(full, &st) != 0) return true;  // (gone already)
  if (!S_ISDIR(st.st_mode)) return LittleFS.remove(path);
  DIR* d = opendir(full);
  typedef char Name[64];
  Name* names = (Name*)malloc(sizeof(Name) * 32);  // (removed after the listing, not while reading it; heap, not the loop's stack)
  if (d && names) {
    struct dirent* e;
    int n = 0;
    while ((e = readdir(d)) != NULL && n < 32) snprintf(names[n++], sizeof(Name), "%s/%s", path, e->d_name);
    closedir(d);
    d = NULL;
    for (int i = 0; i < n; i++) fsRemoveTree(names[i]);
  }
  if (d) closedir(d);
  free(names);
  return LittleFS.rmdir(path);
}

// The numbers: worked out in a background task (core 0, low priority), never in the UI loop:
// LittleFS keeps no running total, so "used" walks the whole file system (4.2 s measured,
// 2026-11-30), and sizing the old files and the contacts takes ~0.7 s more of file opens.
static volatile long s_used = -1, s_total = -1, s_contacts = -1, s_old_bytes = -1;
static volatile bool s_stats_busy = false, s_stats_new = false;
static unsigned long s_stats_at = 0;

static void storageStatsTask(void*) {
  long used = (long)LittleFS.usedBytes(), total = dataPartitionBytes();
  long c1 = fsSize("/contacts3"), c2 = fsSize("/contacts3.full");
  long old = 0;
  for (const char* p : OLD_FILES) { long n = fsSize(p); if (n > 0) old += n; }
  s_used = used;
  s_total = total;
  s_contacts = (c1 > 0 ? c1 : 0) + (c2 > 0 ? c2 : 0);
  s_old_bytes = old;
  s_stats_new = true;
  s_stats_busy = false;
  vTaskDelete(NULL);
}

static void storageStatsStart() {
  if (s_stats_busy) return;
  s_stats_busy = true;
  s_stats_at = millis();
  if (xTaskCreatePinnedToCore(storageStatsTask, "fsstats", 4096, NULL, 1, NULL, 0) != pdPASS) s_stats_busy = false;
}


void UITask::buildStorageMenu(MenuScreen& m) {
  char v[24], a[12], b[12];
  m.begin("Storage");
  if (s_used < 0 || (!s_stats_busy && millis() - s_stats_at > 60000)) storageStatsStart();  // (fresh numbers: at most each minute)
  // used and left of the data partition (counted in the background: "..." for a few seconds)
  kbText(a, sizeof(a), s_used);
  kbText(b, sizeof(b), s_used >= 0 && s_total > 0 ? s_total - s_used : -1);
  m.add("Used", ACT_STORAGE_MENU, a);
  m.add("Left", ACT_STORAGE_MENU, b);
  kbText(v, sizeof(v), msgStoreBytes());
  m.add("Messages", ACT_STORAGE_MENU, v);
  kbText(v, sizeof(v), s_contacts);
  m.add("Contacts", ACT_STORAGE_MENU, v);
  if (s_old_bytes > 0) { kbText(v, sizeof(v), s_old_bytes); m.add("Old files", ACT_STORAGE_CLEAN, v); }
  else m.add("Old files", ACT_STORAGE_MENU, s_old_bytes < 0 ? "..." : "None");
  addSdRows(m);  // (RAM: About > Device)
}

// The phone app asks for the battery and storage every minute (CMD_GET_BATT_AND_STORAGE): MeshCore
// answered with LittleFS's usedBytes() and totalBytes(), each a walk over the whole file system:
// the main loop (the radio's included) stopped ~13 s of every minute while the app was connected
// (measured 2026-11-30). TDeckBLE answers that command itself from here: the last count (made in
// the background, at most every 10 minutes when asked), the size from the partition table.
extern "C" bool tdeck_storage_kb(uint32_t* used_kb, uint32_t* total_kb) {
  if (s_used < 0 || millis() - s_stats_at > 10UL * 60 * 1000) storageStatsStart();
  long total = s_total > 0 ? s_total : dataPartitionBytes();
  *total_kb = total > 0 ? (uint32_t)(total / 1024) : 0;
  *used_kb = s_used > 0 ? (uint32_t)(s_used / 1024) : 0;  // (0 until the first count is in: seconds)
  return total > 0;
}

// main loop: the page redrawn when the background numbers come in
void UITask::storageLoop() {
  // the first count soon after start-up (background, ~4 s): the phone app's storage question,
  // usually its first on connecting, gets real numbers, not "0 KB used" (seen 2026-12-03)
  if (s_used < 0 && !s_stats_busy && millis() > 12000) storageStatsStart();
  if (!s_stats_new) return;
  s_stats_new = false;
  if (curr == menu && _menu_kind == MENU_STORAGE) openMenu(MENU_STORAGE);
}

bool UITask::storageAction(MenuAct act) {
  switch (act) {
    case ACT_STORAGE_MENU:
      openMenu(MENU_STORAGE);
      return true;
    case ACT_STORAGE_CLEAN:  // a second tap within 3 s: the earlier firmware's files go
      if (_confirm_act == ACT_STORAGE_CLEAN && millis() - _confirm_at < 3000) {
        _confirm_act = ACT_NONE;
        int ok = 0, n = 0;
        if (s_stats_busy) { showAlert("Still counting: a moment", 1500); return true; }  // (not while it walks the files)
        for (const char* p : OLD_FILES) { if (fsSize(p) >= 0) { n++; if (fsRemoveTree(p)) ok++; } }
        char extra[32];
        snprintf(extra, sizeof(extra), "%d of %d, %ld KB", ok, n, (s_old_bytes + 1023) / 1024);
        board.logEvent("Old files removed", extra);
        s_old_bytes = -1;
        s_used = -1;  // (worked out again)
        showAlert(ok == n ? "Old files removed" : "Some couldn't be removed", 1500);
        openMenu(MENU_STORAGE);
      } else {
        _confirm_act = ACT_STORAGE_CLEAN;
        _confirm_at = millis();
        showAlert("Tap again to remove them", 2500);
      }
      return true;
    default: break;
  }
  return false;
}
#else  // the SF32

// the SF32's file system on the flash (statfs: quick)
void UITask::buildStorageMenu(MenuScreen& m) {
  char v[24];
  m.begin("Storage");
  long total = (long)InternalFS.totalBytes(), used = (long)InternalFS.usedBytes();
  kbText(v, sizeof(v), total > 0 ? used : -1);
  m.add("Used", ACT_STORAGE_MENU, v);
  kbText(v, sizeof(v), total > 0 ? total - used : -1);
  m.add("Left", ACT_STORAGE_MENU, v);
  kbText(v, sizeof(v), msgStoreBytes());
  m.add("Messages", ACT_STORAGE_MENU, v);  // (the history: ui_messages.inc)
  addSdRows(m);
}
bool UITask::storageAction(MenuAct act) {
  if (act == ACT_STORAGE_MENU) { openMenu(MENU_STORAGE); return true; }
  return false;
}
#endif  // VESPER_TDECK

// ---- About > Device: what the board is, and a few live numbers (tap a row: fresh ones) ----
void UITask::buildDeviceMenu(MenuScreen& m) {
  char v[24];
  m.begin("Device");
  m.add("Vesper", ACT_DEVICE_MENU, "v" VESPER_VERSION);
  m.add("MeshCore", ACT_DEVICE_MENU, FIRMWARE_VERSION);
#ifdef VESPER_TDECK
  m.add("Board", ACT_DEVICE_MENU, sensors.isGPSDetected() ? "T-Deck Plus" : "T-Deck");
  m.add("Chip", ACT_DEVICE_MENU, "ESP32-S3");
  m.add("CPU", ACT_DEVICE_MENU, "2x 240 MHz");  // (it slows to 80 MHz on a still page)
  snprintf(v, sizeof(v), "%u MB", (unsigned)(ESP.getFlashChipSize() >> 20));
  m.add("Flash", ACT_DEVICE_MENU, v);
  snprintf(v, sizeof(v), "%u MB", (unsigned)((ESP.getPsramSize() + (512u << 10)) >> 20));
  m.add("PSRAM", ACT_DEVICE_MENU, v);
  m.add("Screen", ACT_DEVICE_MENU, "320x240\nLCD");
#else
  m.add("Board", ACT_DEVICE_MENU, "T-Display\nSF32");
  m.add("Chip", ACT_DEVICE_MENU, "SF32LB52");
  m.add("CPU", ACT_DEVICE_MENU, "240 MHz");  // (96 MHz while it idles)
  // the flash chip's size as its driver found it (the build's 32 MB if it can't say); the PSRAM
  // inside the chip's package, as the build sets it up (BSP_QSPI1_MEM_SIZE)
  {
    int fl = 0;
#ifdef FLASH2_BASE_ADDR
    fl = rt_flash_get_total_size(FLASH2_BASE_ADDR);
#endif
#ifdef BSP_QSPI2_MEM_SIZE
    if (fl <= 0) fl = BSP_QSPI2_MEM_SIZE << 20;
#endif
    if (fl > 0) { snprintf(v, sizeof(v), "%d MB", (fl + (512 << 10)) >> 20); m.add("Flash", ACT_DEVICE_MENU, v); }
  }
#ifdef BSP_QSPI1_MEM_SIZE
  snprintf(v, sizeof(v), "%d MB", (int)BSP_QSPI1_MEM_SIZE);
  m.add("PSRAM", ACT_DEVICE_MENU, v);
#endif
  m.add("Screen", ACT_DEVICE_MENU, "480x480\nAMOLED");
#endif
  m.add("Radio", ACT_DEVICE_MENU, "SX1262");
#ifdef VESPER_TDECK
  if (sensors.isGPSDetected()) m.add("GPS", ACT_DEVICE_MENU, "u-blox M10");
#endif
  // the live ones: free RAM, time since start
#ifdef VESPER_TDECK
  snprintf(v, sizeof(v), "%u KB free", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
#else
  {
    rt_uint32_t total = 0, used = 0, max_used = 0;
#ifdef RT_USING_HEAP
    rt_memory_info(&total, &used, &max_used);
#endif
    snprintf(v, sizeof(v), "%lu KB free", (unsigned long)((total - used) / 1024));
  }
#endif
  m.add("RAM", ACT_DEVICE_MENU, v);
  unsigned long up = millis() / 60000UL;  // minutes
  if (up >= 24 * 60) snprintf(v, sizeof(v), "%lud %luh", up / (24 * 60), (up / 60) % 24);
  else snprintf(v, sizeof(v), "%luh %lum", up / 60, up % 60);
  m.add("Up time", ACT_DEVICE_MENU, v);
}
