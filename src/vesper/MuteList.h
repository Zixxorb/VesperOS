#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): muted channels (Settings >
// Messages > Muted). A message on a muted channel makes no sound, doesn't light the screen, shows
// no banner and isn't counted as unread on the board. The phone still gets it. The phone app's own
// mute stays on the phone (the companion protocol doesn't carry it), so the board keeps its own
// list, saved in a file (/sf32_mute: the board reads and writes it; these bytes are its format).
// A channel is known by the start of its secret (4 bytes), so renaming or reordering channels in
// the app keeps it muted; a deleted channel's entry is dropped the next time the list changes.

#include <stddef.h>
#include <stdint.h>

namespace vesper {

constexpr uint32_t MUTE_MAGIC = 0x53464D31;  // "SFM1"
constexpr int MUTE_MAX = 40;                 // channels (MeshCore's MAX_GROUP_CHANNELS on every board: the file's size)

class MuteList {
public:
  typedef bool (*ReadFn)(void* into, size_t len);  // the saved list (false: none, or fewer bytes)
  typedef void (*WriteFn)(const void* from, size_t len);

  // The board's channels, as the list needs them: the start of each one's secret, in the
  // board's channel order, the named ones only.
  struct Channels { const uint8_t (*key)[4]; int n; };

  void begin(ReadFn read, WriteFn write);
  bool muted(const uint8_t* key4) const { return find(key4) >= 0; }
  int count(const Channels& chans) const;  // muted channels that still exist (the menu's count)
  // muted <-> not; muting one also drops the entries of channels that are gone. Saved.
  void toggle(const uint8_t* key4, const Channels& chans);

  struct Data { uint32_t magic; uint8_t n, pad[3]; uint8_t key[MUTE_MAX][4]; };  // the file, byte for byte

private:
  Data _d = {};
  WriteFn _write = nullptr;
  int find(const uint8_t* key4) const;
};

static_assert(sizeof(MuteList::Data) == 168, "the saved list's format: 4 + 4 + 40 x 4");

}  // namespace vesper
