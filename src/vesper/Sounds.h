// Vesper's logic, apart from any screen: the sound choices (Settings > Sound: the theme, the
// message chimes, event sounds on or off) and their saved file's format, and the changes that
// make an event sound (the phone connecting or going, the charger in or out) once they've held.
// The board keeps the file, its sound engine and what's played.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace vesper {

constexpr uint32_t SND_MAGIC = 0x444E5346;  // "FSND"

struct SoundPrefs {
  uint8_t theme = 0;
  uint8_t direct = 0, channel = 0;  // the message chimes (0: the theme's)
  uint8_t events = 1;               // event sounds on
};

struct SoundPrefsFile {
  typedef int (*ReadFn)(void* into, size_t len);  // bytes read (0: no file)
  typedef void (*WriteFn)(const void* from, size_t len);
  // read: unchanged when there's no file or it's not ours. themes, chimes: the board's sound
  // engine's counts (a choice past them: the theme's)
  static void load(SoundPrefs& p, ReadFn read, int themes, int chimes);
  static void save(const SoundPrefs& p, WriteFn write);
};

// a change that counts once it has held this long (a phone app backgrounded and back, a wobbly
// cable: no sound)
class HeldChange {
  int8_t _v = -1;  // (-1: not read yet)
  bool _timing = false;  // a change seen, held since _at
  uint32_t _at = 0;
  uint32_t _hold;

public:
  explicit HeldChange(uint32_t hold_ms) : _hold(hold_ms) {}
  // each pass: -1 nothing new, else what it changed to (0 / 1)
  int update(bool v, uint32_t now_ms);
};

}  // namespace vesper
