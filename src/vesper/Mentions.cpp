// Mentions: see Mentions.h.
#include "Mentions.h"

#include <string.h>

namespace vesper {

void plainMentions(char* out, size_t n, const char* in) {
  size_t o = 0;
  while (*in && o + 1 < n) {
    if (in[0] == '@' && in[1] == '[') {
      const char* e = strchr(in + 2, ']');
      if (e && e - in <= 34) {  // (a name: up to 32)
        out[o++] = '@';
        for (const char* p = in + 2; p < e && o + 1 < n; p++) out[o++] = *p;
        in = e + 1;
        continue;
      }
    }
    out[o++] = *in++;
  }
  out[o] = 0;
}

}  // namespace vesper
