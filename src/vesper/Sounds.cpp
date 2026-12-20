#include "Sounds.h"

namespace vesper {

namespace {
struct Rec {
  uint32_t magic;
  uint8_t theme, direct, channel, events;
};
static_assert(sizeof(Rec) == 8, "/sf32_snd: 8 bytes, as saved");
}  // namespace

void SoundPrefsFile::load(SoundPrefs& p, ReadFn read, int themes, int chimes) {
  Rec f = {};
  if (read(&f, sizeof(f)) == (int)sizeof(f) && f.magic == SND_MAGIC) {
    p.theme = f.theme < themes ? f.theme : 0;
    p.direct = f.direct <= chimes ? f.direct : 0;
    p.channel = f.channel <= chimes ? f.channel : 0;
    p.events = f.events ? 1 : 0;
  }
}

void SoundPrefsFile::save(const SoundPrefs& p, WriteFn write) {
  Rec f = {SND_MAGIC, p.theme, p.direct, p.channel, p.events};
  write(&f, sizeof(f));
}

int HeldChange::update(bool v, uint32_t now) {
  if (_v < 0) {
    _v = v;
  } else if (v != (bool)_v) {
    // (kept as it was: the moment is now | 1, so a change first seen on an even millisecond
    // counts at once, without the hold: now - (now + 1) wraps)
    if (!_at) _at = now | 1;
    if (now - _at > _hold) {
      _v = v;
      _at = 0;
      return v ? 1 : 0;
    }
  } else {
    _at = 0;
  }
  return -1;
}

}  // namespace vesper
