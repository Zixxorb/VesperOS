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
    if (!_timing) { _timing = true; _at = now; }  // (2026-12-20: was now | 1, which skipped the hold on an even millisecond)
    if (now - _at > _hold) {
      _v = v;
      _timing = false;
      return v ? 1 : 0;
    }
  } else {
    _timing = false;
  }
  return -1;
}

}  // namespace vesper
