#include "Recovery.h"

#include <string.h>

namespace vesper {

CrashDecision crashAtStart(CrashCount& c, const uint8_t fw[8], bool crashed) {
  if (memcmp(c.fw, fw, sizeof(c.fw)) != 0) {  // another firmware: the crash wasn't this one's
    memcpy(c.fw, fw, sizeof(c.fw));
    c.crashes = 0;
    return {true, false};
  }
  if (c.crashes == RECOVERY_ASKED) { c.crashes = 0; return {true, true}; }
  if (!crashed) return {false, false};
  if (c.crashes >= RECOVERY_CRASHES) c.crashes = 0;  // (never saved so: damaged)
  if (++c.crashes < RECOVERY_CRASHES) return {true, false};
  c.crashes = 0;
  return {true, true};
}

// (the event log's text for the move to LittleFS, in every Vesper since: TDeckBoard.cpp)
static const char LITTLEFS_TEXT[] = "Storage moved to LittleFS";

static const uint8_t* find(const uint8_t* p, size_t n, const char* text, size_t len) {
  while (n >= len) {
    const uint8_t* at = (const uint8_t*)memchr(p, text[0], n - len + 1);
    if (!at) return nullptr;
    if (memcmp(at, text, len) == 0) return at;
    n -= at + 1 - p;
    p = at + 1;
  }
  return nullptr;
}

void ImageScan::feed(const uint8_t* p, size_t n) {
  while (n) {
    size_t take = n < PIECE ? n : PIECE;
    memcpy(_win + _kept, p, take);
    p += take;
    n -= take;
    size_t have = _kept + take;
    if (!_littlefs && find(_win, have, LITTLEFS_TEXT, sizeof(LITTLEFS_TEXT) - 1)) _littlefs = true;
    const size_t ml = sizeof(VESPER_VERSION_MARK) - 1;
    const uint8_t* at = _win;
    while (!_version[0] && (at = find(at, _win + have - at, VESPER_VERSION_MARK, ml)) != nullptr) {
      at += ml;
      size_t room = _win + have - at, len = 0;  // (cut off by the piece's end: whole in the next window)
      while (len < room && len < sizeof(_version) && at[len] > ' ' && at[len] < 127 && at[len] != ';') len++;
      if (len && len < room && len < sizeof(_version) && at[len] == ';' && at[0] >= '0' && at[0] <= '9') {
        memcpy(_version, at, len);
        _version[len] = 0;
      }
    }
    size_t keep = have < KEEP ? have : KEEP;
    memmove(_win, _win + have - keep, keep);
    _kept = keep;
  }
}

}  // namespace vesper
