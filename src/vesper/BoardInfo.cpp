// Vesper's logic, apart from the screens: what a board says about itself (BoardInfo.h).
#include "BoardInfo.h"

#include <stdio.h>

namespace vesper {

size_t boardInfoText(const BoardInfo& b, char* out, size_t n) {
  int len = snprintf(out, n, "INFO 1\nid=%s\nname=%s\nkind=%s\nbuild=%s\nver=%s\nslot=%lu\nchip=%s", b.id, b.name,
                     b.kind, b.build, b.version, (unsigned long)b.slot, b.chip);
  if (len > 0 && (size_t)len < n) return (size_t)len;
  if (n) out[0] = 0;
  return 0;
}

}  // namespace vesper
