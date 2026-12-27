#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): what a board says about
// itself to a client over Wi-Fi ("info", src/tdeck/TDeckNetRemote.cpp), so the app and the PC's
// tools need no list of boards: they take the name, the update packages that fit and the room for
// one from the board. A new board fills in a BoardInfo and works with the app as it is.
//
// The answer, one frame of text, a line each (a client skips the lines it doesn't know):
//   INFO 1
//   id=tdeck              as update packages name the board (UpdatePackage.h, tools/vup.py)
//   name=T-Deck           as people read it
//   kind=companion        the firmware it runs
//   build=pm              this build of it
//   ver=1.6.0
//   slot=6553600          the biggest image it takes (0: no updates over Wi-Fi)
//   chip=esp32s3

#include <stddef.h>
#include <stdint.h>

namespace vesper {

struct BoardInfo {
  const char* id;
  const char* name;
  const char* kind;
  const char* build;
  const char* version;
  uint32_t slot;
  const char* chip;
};

// The answer's text into out; its length, or 0 if it doesn't fit (out is then empty)
size_t boardInfoText(const BoardInfo& b, char* out, size_t n);

}  // namespace vesper
