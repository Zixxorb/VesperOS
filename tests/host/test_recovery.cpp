// src/vesper/Recovery: when a crashing board stops at its recovery screen, and what's in its other slot.
#include "check.h"
#include "Recovery.h"

#include <string.h>
#include <string>
#include <vector>

using namespace vesper;

static CrashDecision start(CrashCount& c, const char* fw, bool crashed) {
  return crashAtStart(c, (const uint8_t*)fw, crashed);
}

static ImageScan scan(const std::string& s, size_t piece) {
  ImageScan i;
  for (size_t at = 0; at < s.size(); at += piece)
    i.feed((const uint8_t*)s.data() + at, s.size() - at < piece ? s.size() - at : piece);
  return i;
}

void recovery() {
  CrashCount c = {};
  // a new firmware's first start: noted, whatever the restart was (the one before it may have crashed)
  CrashDecision d = start(c, "firmwarA", true);
  CHECK(d.save && !d.open && c.crashes == 0);
  // normal starts write nothing
  d = start(c, "firmwarA", false);
  CHECK(!d.save && !d.open);
  // three crashes: the third opens it, and the count is 0 before the screen is drawn
  d = start(c, "firmwarA", true); CHECK(d.save && !d.open && c.crashes == 1);
  d = start(c, "firmwarA", true); CHECK(d.save && !d.open && c.crashes == 2);
  d = start(c, "firmwarA", false); CHECK(!d.save && !d.open && c.crashes == 2);  // (a restart by hand between)
  d = start(c, "firmwarA", true); CHECK(d.save && d.open && c.crashes == 0);
  // the recovery screen itself crashing: a normal start next
  d = start(c, "firmwarA", true); CHECK(!d.open && c.crashes == 1);
  // another firmware starts from nothing
  c.crashes = 2;
  d = start(c, "firmwarB", true); CHECK(d.save && !d.open && c.crashes == 0);
  CHECK(memcmp(c.fw, "firmwarB", 8) == 0);
  // asked for: once
  c.crashes = RECOVERY_ASKED;
  d = start(c, "firmwarB", false); CHECK(d.save && d.open && c.crashes == 0);
  d = start(c, "firmwarB", false); CHECK(!d.save && !d.open);
  c.crashes = RECOVERY_ASKED;  // (asked for, then a firmware put on: not for that one)
  d = start(c, "firmwarA", false); CHECK(d.save && !d.open && c.crashes == 0);
  c.crashes = 77;  // damaged
  d = start(c, "firmwarA", true); CHECK(!d.open && c.crashes == 1);

  // the image: every way of cutting it up finds the same
  std::string pad(700, '\xff');
  std::string lfs = "Storage moved to LittleFS", ver = std::string(VESPER_VERSION_MARK) + "1.6.0-beta.2;";
  std::string img = pad + lfs + '\0' + pad + std::string(VESPER_VERSION_MARK) + '\0' + "x" + ver + '\0' + pad;
  for (size_t piece = 1; piece < 1500; piece += piece < 80 ? 1 : 37) {
    ImageScan i = scan(img, piece);
    CHECK(i.littlefs());
    CHECK(strcmp(i.version(), "1.6.0-beta.2") == 0);
  }
  for (size_t off = 0; off < 600; off++) {  // the texts at every place in a window
    ImageScan i = scan(std::string(off, 'S') + lfs + std::string(off, 'V') + ver, 512);
    CHECK(i.littlefs() && strcmp(i.version(), "1.6.0-beta.2") == 0);
  }
  ImageScan o = scan(pad + lfs + pad, 512);  // a Vesper from before the mark
  CHECK(o.littlefs() && !o.version()[0]);
  ImageScan n = scan(pad + "Storage moved to LittleF" + pad + "SPIFFS", 512);  // not one that keeps the data
  CHECK(!n.littlefs() && !n.version()[0]);
  // no version from a mark with nothing usable after it
  CHECK(!scan(std::string(VESPER_VERSION_MARK) + ";" + pad, 512).version()[0]);
  CHECK(!scan(std::string(VESPER_VERSION_MARK) + "123456789012345678901234567890;" + pad, 512).version()[0]);
  CHECK(!scan(std::string(VESPER_VERSION_MARK) + "1.6.0", 512).version()[0]);
}
