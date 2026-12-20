#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): text cut to fit.

#include <string.h>

namespace vesper {

// A string cut to fit its buffer may end partway through a UTF-8 character (an accented letter
// or an emoji in a name): that part goes, so it never shows a box at the end or goes out on the
// air half a character. Whole characters, plain text and an empty string: left as they are.
inline void utf8Trim(char* s) {
  size_t i = strlen(s);
  int k = 0;  // continuation bytes at the end
  while (i > 0 && k < 3 && ((unsigned char)s[i - 1] & 0xC0) == 0x80) { i--; k++; }
  if (i == 0) return;
  unsigned char lead = (unsigned char)s[i - 1];
  int need = lead >= 0xF0 ? 3 : lead >= 0xE0 ? 2 : lead >= 0xC0 ? 1 : 0;  // the continuation bytes it needs
  if (lead >= 0xC0 && k < need) s[i - 1] = 0;
}

}  // namespace vesper
