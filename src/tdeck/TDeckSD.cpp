// The microSD card on the T-Deck (see src/platform/SF32SDCard.h): Arduino's SD (FatFs) on the
// shared SPI bus (tdeck_spi: screen, radio, card; CS GPIO39), powered by the peripheral rail
// (GPIO10) with the keyboard and backlight. Everything runs in the main loop, as the screen and
// radio do, so the bus is never used by two at once.
#include "SF32SDCard.h"
#include <Arduino.h>
#include <SD.h>
#include <SPI.h>

extern SPIClass tdeck_spi;  // target.cpp

#define SD_HZ 20000000

namespace sdcard {

static bool s_mounted = false;

bool mount() {
  if (s_mounted) return true;
  digitalWrite(PIN_SD_CS, HIGH);
  if (!SD.begin(PIN_SD_CS, tdeck_spi, SD_HZ, "/sd", 4, false)) {  // (never formats)
    SD.end();
    return false;
  }
  if (SD.cardType() == CARD_NONE) { SD.end(); return false; }
  s_mounted = true;
  return true;
}

bool mounted() { return s_mounted; }

void unmount() {
  if (!s_mounted) return;
  SD.end();
  s_mounted = false;
}

bool info(uint32_t* total_mb, uint32_t* free_mb, const char** type) {
  if (!s_mounted) return false;
  uint64_t total = SD.totalBytes(), used = SD.usedBytes();
  if (total_mb) *total_mb = (uint32_t)(total >> 20);
  if (free_mb) *free_mb = (uint32_t)((total - used) >> 20);
  if (type) {
    switch (SD.cardType()) {
      case CARD_MMC: *type = "MMC"; break;
      case CARD_SD: *type = "SD"; break;
      case CARD_SDHC: *type = "SDHC"; break;
      default: *type = "?"; break;
    }
  }
  return true;
}

static bool put(const char* path, const void* data, size_t n, const char* mode) {
  if (!s_mounted) return false;
  File f = SD.open(path, mode, true);
  if (!f) return false;
  bool ok = n == 0 || f.write((const uint8_t*)data, n) == n;
  f.close();  // (closing flushes it to the card)
  return ok;
}

bool append(const char* path, const void* data, size_t n) { return put(path, data, n, FILE_APPEND); }
bool write(const char* path, const void* data, size_t n) { return put(path, data, n, FILE_WRITE); }

long size(const char* path) {
  if (!s_mounted || !SD.exists(path)) return -1;
  File f = SD.open(path, FILE_READ);
  long n = f ? (long)f.size() : -1;
  f.close();
  return n;
}

bool mkdir(const char* path) { return s_mounted && (SD.exists(path) || SD.mkdir(path)); }
bool remove(const char* path) { return s_mounted && SD.remove(path); }

bool removeDir(const char* path) {
  if (!s_mounted) return false;
  File d = SD.open(path);
  if (d && d.isDirectory()) {
    char f[96];
    for (File e = d.openNextFile(); e; e = d.openNextFile()) {
      snprintf(f, sizeof(f), "%s/%s", path, e.name());
      e.close();
      SD.remove(f);
    }
  }
  d.close();
  return SD.rmdir(path);
}

bool rename(const char* from, const char* to) { return s_mounted && SD.rename(from, to); }

int listDirs(const char* path, char (*names)[16], int max) {
  if (!s_mounted) return 0;
  int n = 0;
  File d = SD.open(path);
  if (d && d.isDirectory()) {
    for (File e = d.openNextFile(); e && n < max; e = d.openNextFile()) {
      if (e.isDirectory() && strlen(e.name()) <= 15) strcpy(names[n++], e.name());
      e.close();
    }
  }
  d.close();
  return n;
}

}  // namespace sdcard
