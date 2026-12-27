#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): when a board that keeps
// crashing should stop at its recovery screen, and what firmware sits in its other program slot.
// The T-Deck's side: src/tdeck/TDeckRecovery.cpp. (Tested: tests/host/test_recovery.cpp)
//
// A new firmware's first minute is the bootloader's: a crash there goes back by itself. This is for
// the crashes after it: three within RECOVERY_CLEAR_MS of starting, one after another, by the
// same firmware.

#include <stddef.h>
#include <stdint.h>

namespace vesper {

#define RECOVERY_CRASHES  3
#define RECOVERY_CLEAR_MS 600000UL  // up this long: the count starts again (a freeze takes a minute to be noticed)
#define RECOVERY_ASKED    0xFF      // `crashes`: open at the next start, crash or not (Remote access: recovery)

// kept across restarts, power cuts too (the T-Deck: NVS)
struct CrashCount {
  uint8_t fw[8];    // the firmware it's about (its ELF's SHA-256, the start of it)
  uint8_t crashes;
};
struct CrashDecision {
  bool save;  // the count changed: write it before anything else
  bool open;  // the recovery screen (the count is already 0 again: a crash in there starts normally)
};
// At every start. crashed: this start is a crash's or a watchdog's doing.
CrashDecision crashAtStart(CrashCount& c, const uint8_t fw[8], bool crashed);

// What a firmware image is, fed in pieces of any size: found by text in it. An image without
// littlefs() may be from before Vesper kept its data on LittleFS, or not Vesper: started, it would
// format the data partition (identity, contacts) as its own.
#define VESPER_VERSION_MARK "VESPER-VERSION:"  // then the version and a ';' (from 1.6.0-beta.2)
class ImageScan {
public:
  void feed(const uint8_t* p, size_t n);
  bool littlefs() const { return _littlefs; }
  const char* version() const { return _version; }  // "" not known
private:
  static const size_t KEEP = 63, PIECE = 512;
  uint8_t _win[KEEP + PIECE];
  size_t _kept = 0;
  bool _littlefs = false;
  char _version[24] = "";
};

}  // namespace vesper
