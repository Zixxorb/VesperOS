// Muted channels: see MuteList.h.
#include "MuteList.h"

#include <string.h>

namespace vesper {

void MuteList::begin(ReadFn read, WriteFn write) {
  _write = write;
  memset(&_d, 0, sizeof(_d));
  if (!read || !read(&_d, sizeof(_d)) || _d.magic != MUTE_MAGIC || _d.n > MUTE_MAX) memset(&_d, 0, sizeof(_d));
  _d.magic = MUTE_MAGIC;
}

int MuteList::find(const uint8_t* key4) const {
  for (int i = 0; i < _d.n; i++) if (memcmp(_d.key[i], key4, 4) == 0) return i;
  return -1;
}

int MuteList::count(const Channels& chans) const {
  int n = 0;
  for (int c = 0; c < chans.n; c++) if (muted(chans.key[c])) n++;
  return n;
}

void MuteList::toggle(const uint8_t* key4, const Channels& chans) {
  int i = find(key4);
  if (i >= 0) {
    memmove(_d.key[i], _d.key[i + 1], (_d.n - i - 1) * 4);
    _d.n--;
  } else {
    // keep only channels that still exist, so deleted ones don't fill the list
    uint8_t keep[MUTE_MAX][4];
    int n = 0;
    for (int c = 0; c < chans.n && n < MUTE_MAX; c++)
      if (muted(chans.key[c])) memcpy(keep[n++], chans.key[c], 4);
    memcpy(_d.key, keep, n * 4);
    _d.n = n;
    if (_d.n < MUTE_MAX) memcpy(_d.key[_d.n++], key4, 4);
  }
  if (_write) _write(&_d, sizeof(_d));
}

}  // namespace vesper
