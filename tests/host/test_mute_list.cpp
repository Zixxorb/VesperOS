// src/vesper/MuteList: muted channels, kept by the start of each channel's secret; the saved file.
#include "check.h"
#include "MuteList.h"

using namespace vesper;

static uint8_t g_file[sizeof(MuteList::Data)];
static size_t g_len = 0;
static int g_writes = 0;
static bool fileRead(void* into, size_t len) {
  memcpy(into, g_file, g_len < len ? g_len : len);
  return g_len >= len;
}
static void fileWrite(const void* from, size_t len) {
  CHECK_EQ(len, sizeof(g_file));
  memcpy(g_file, from, len);
  g_len = len;
  g_writes++;
}
static void noFile() { memset(g_file, 0, sizeof(g_file)); g_len = 0; g_writes = 0; }

// the board's channels: n of them, each key {i, 0x5A, 0, 0}
struct Board {
  uint8_t key[MUTE_MAX][4];
  int n = 0;
  void add(uint8_t id) { key[n][0] = id; key[n][1] = 0x5A; key[n][2] = 0; key[n][3] = 0; n++; }
  void drop(int i) { memmove(key[i], key[i + 1], (n - i - 1) * 4); n--; }
  MuteList::Channels chans() const { return {key, n}; }
};

TEST(mute_list_toggle) {
  noFile();
  MuteList m;
  m.begin(fileRead, fileWrite);
  CHECK_EQ(g_writes, 0);
  Board b;
  for (int i = 0; i < 5; i++) b.add(i);
  CHECK_EQ(m.count(b.chans()), 0);
  CHECK(!m.muted(b.key[2]));
  m.toggle(b.key[2], b.chans());
  CHECK(m.muted(b.key[2]));
  CHECK(!m.muted(b.key[1]));
  CHECK_EQ(m.count(b.chans()), 1);
  CHECK_EQ(g_writes, 1);
  CHECK(memcmp(g_file, "1MFS", 4) == 0);  // (no file before: the first save is a whole one)
  // known by the first 4 bytes of the secret: all 4, nothing after
  uint8_t longer[32] = {2, 0x5A, 0, 0, 9, 9, 9};
  CHECK(m.muted(longer));
  uint8_t fourth[4] = {2, 0x5A, 0, 1};
  CHECK(!m.muted(fourth));
  m.toggle(b.key[4], b.chans());
  m.toggle(b.key[0], b.chans());
  CHECK_EQ(m.count(b.chans()), 3);
  // unmute
  m.toggle(b.key[4], b.chans());
  CHECK(!m.muted(b.key[4]));
  CHECK(m.muted(b.key[0]));
  CHECK(m.muted(b.key[2]));
  CHECK_EQ(m.count(b.chans()), 2);
  CHECK_EQ(g_writes, 4);
}

TEST(mute_list_gone_channels) {
  noFile();
  MuteList m;
  m.begin(fileRead, fileWrite);
  Board b;
  for (int i = 0; i < 6; i++) b.add(10 + i);
  m.toggle(b.key[1], b.chans());
  m.toggle(b.key[3], b.chans());
  uint8_t gone[4] = {11, 0x5A, 0, 0};
  b.drop(1);  // channel 11 deleted in the app
  CHECK_EQ(m.count(b.chans()), 1);  // only channels still there count
  CHECK(m.muted(gone));             // (still listed until the list changes)
  m.toggle(b.key[4], b.chans());    // muting another: the gone one dropped
  CHECK(!m.muted(gone));
  CHECK_EQ(g_file[4], 2);
  // the list kept in the board's channel order, the new one last
  m.toggle(b.key[0], b.chans());
  CHECK_EQ(g_file[4], 3);
  CHECK_EQ(g_file[8], 13);
  CHECK_EQ(g_file[12], 15);
  CHECK_EQ(g_file[16], 10);
  // unmuting doesn't tidy
  b.drop(0);
  m.toggle(b.key[1], b.chans());  // (15: unmuted)
  CHECK_EQ(g_file[4], 2);
  CHECK(m.muted(g_file + 12));      // 10's entry still there
}

TEST(mute_list_full) {
  noFile();
  MuteList m;
  m.begin(fileRead, fileWrite);
  Board b;
  for (int i = 0; i < MUTE_MAX; i++) b.add(i);
  for (int i = 0; i < MUTE_MAX; i++) m.toggle(b.key[i], b.chans());
  CHECK_EQ(m.count(b.chans()), MUTE_MAX);
  uint8_t other[4] = {200, 1, 2, 3};
  m.toggle(other, b.chans());  // no room: not added (still saved)
  CHECK(!m.muted(other));
  CHECK_EQ(g_file[4], MUTE_MAX);
  CHECK_EQ(g_writes, MUTE_MAX + 1);
}

TEST(mute_list_saved_format) {
  noFile();
  const uint8_t magic[4] = {'1', 'M', 'F', 'S'};  // 0x53464D31
  memcpy(g_file, magic, 4);
  g_file[4] = 2;
  const uint8_t a[4] = {1, 2, 3, 4}, c[4] = {9, 8, 7, 6};
  memcpy(&g_file[8], a, 4);
  memcpy(&g_file[12], c, 4);
  g_len = sizeof(g_file);
  MuteList m;
  m.begin(fileRead, fileWrite);
  CHECK(m.muted(a));
  CHECK(m.muted(c));
  CHECK_EQ(g_writes, 0);
  m.toggle(a, MuteList::Channels{nullptr, 0});
  CHECK_EQ(g_len, 168);
  CHECK(memcmp(g_file, magic, 4) == 0);
  CHECK_EQ(g_file[4], 1);
  CHECK(memcmp(&g_file[8], c, 4) == 0);
  // anything else: an empty list, nothing written
  for (int k = 0; k < 4; k++) {
    noFile();
    memcpy(g_file, magic, 4);
    g_file[4] = 1;
    memcpy(&g_file[8], a, 4);
    g_len = sizeof(g_file);
    if (k == 0) g_file[0] = 'X';
    if (k == 1) g_file[4] = MUTE_MAX + 1;
    if (k == 2) g_len = sizeof(g_file) - 1;
    MuteList x;
    x.begin(k == 3 ? nullptr : fileRead, fileWrite);
    CHECK(!x.muted(a));
    CHECK_EQ(g_writes, 0);
    x.toggle(c, MuteList::Channels{nullptr, 0});  // the next save: ours
    CHECK(memcmp(g_file, magic, 4) == 0);
  }
  noFile();
  memcpy(g_file, magic, 4);
  g_file[4] = MUTE_MAX;  // the most: fine
  memcpy(&g_file[8], a, 4);
  g_len = sizeof(g_file);
  MuteList y;
  y.begin(fileRead, fileWrite);
  CHECK(y.muted(a));
}
