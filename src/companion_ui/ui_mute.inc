// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Muted channels (Settings > Messages > Muted): the list and its rules are Vesper's logic
// (src/vesper/MuteList, with its tests); here, the board's side: the file it's saved in
// (/sf32_mute) and the board's channels it's checked against.

#include "../vesper/MuteList.h"

#define MUTE_FILE "/sf32_mute"
static_assert(MUTE_MAX == MAX_GROUP_CHANNELS, "/sf32_mute holds one entry per channel");

static bool muteRead(void* into, size_t len) {
  File f = InternalFS.open(MUTE_FILE, "r");
  return f && f.read((uint8_t*)into, len) == (int)len;
}
static void muteWrite(const void* from, size_t len) {
  File f = InternalFS.open(MUTE_FILE, "w", true);
  if (f) f.write((const uint8_t*)from, len);
}

class ChannelMutes {
  MuteList _list;
  uint8_t _keys[MAX_GROUP_CHANNELS][4];
  MuteList::Channels channels() {  // the named channels, in order
    int n = 0;
    ChannelDetails cd;
    for (int i = 0; i < MAX_GROUP_CHANNELS; i++)
      if (the_mesh.getChannel(i, cd) && cd.name[0]) memcpy(_keys[n++], cd.channel.secret, 4);
    return {_keys, n};
  }

public:
  void begin() { _list.begin(muteRead, muteWrite); }
  bool muted(const mesh::GroupChannel& ch) const { return _list.muted(ch.secret); }
  int count() { return _list.count(channels()); }
  void toggle(const mesh::GroupChannel& ch) { _list.toggle(ch.secret, channels()); }
};
static ChannelMutes channel_mutes;
