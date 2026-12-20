// src/vesper/PathHashSizes: nodes' path-hash sizes from what's heard, the bot's nudges, the list's
// order and size, and its saved file (read the first time it's needed). Made-up keys only.
#include "check.h"
#include "PathHashSizes.h"

using namespace vesper;

static uint8_t g_hsz[400];
static int g_hsz_len = -1, g_hsz_saves = 0, g_hsz_reads = 0;  // (len -1: no file)
static int hszRd(void* into, size_t len) {
  g_hsz_reads++;
  if (g_hsz_len < 0) return 0;
  int n = g_hsz_len < (int)len ? g_hsz_len : (int)len;
  memcpy(into, g_hsz, n);
  return n;
}
static void hszWr(const void* from, size_t len) { memcpy(g_hsz, from, len); g_hsz_len = (int)len; g_hsz_saves++; }
static void noHszFile() { memset(g_hsz, 0, sizeof(g_hsz)); g_hsz_len = -1; g_hsz_saves = g_hsz_reads = 0; }
static const uint8_t* key(int i) {  // a made-up key's first bytes
  static uint8_t k[200][4];
  k[i][0] = 0xA0; k[i][1] = (uint8_t)i; k[i][2] = (uint8_t)(i * 7); k[i][3] = 0x5C;
  return k[i];
}

TEST(hash_sizes_heard) {
  noHszFile();
  PathHashSizes h(hszRd, hszWr);
  h.begin();
  CHECK_EQ(g_hsz_reads, 1);
  CHECK_EQ(h.get(key(1)), 0);
  CHECK(!h.note(key(1), 0x00));  // a direct advert, 1-byte bits: not known from this
  CHECK_EQ(h.get(key(1)), 0);
  CHECK(!h.note(key(1), 0x02));  // 1 byte, through 2 repeaters
  CHECK_EQ(h.get(key(1)), 1);
  CHECK(!h.note(key(1), 0x42));
  CHECK_EQ(h.get(key(1)), 2);
  CHECK(!h.note(key(1), 0x00));  // (direct again: kept)
  CHECK_EQ(h.get(key(1)), 2);
  CHECK(!h.note(key(1), 0x83));
  CHECK_EQ(h.get(key(1)), 3);
  CHECK(!h.note(key(1), 0xC1));  // reserved (4 bytes): ignored
  CHECK_EQ(h.get(key(1)), 3);
  CHECK(!h.note(key(2), 0x40));  // 2 bytes, direct: known
  CHECK_EQ(h.get(key(2)), 2);
  CHECK(!h.note(key(3), 0x81));
  CHECK_EQ(h.get(key(3)), 3);
  CHECK_EQ(g_hsz_reads, 1);  // (read once)
  int multi, one, nudges;
  h.counts(multi, one, nudges);
  CHECK_EQ(multi, 3); CHECK_EQ(one, 0); CHECK_EQ(nudges, 0);
  // a node is known by 4 bytes of its key: one differing only in the 4th is another
  const uint8_t near[4] = {0xA0, 1, 7, 0x5D};
  CHECK_EQ(h.get(near), 0);
  CHECK(!h.note(near, 0x01));
  CHECK_EQ(h.get(near), 1);
  CHECK_EQ(h.get(key(1)), 3);
}

TEST(hash_sizes_nudged) {
  noHszFile();
  PathHashSizes h(hszRd, hszWr);
  h.begin();
  CHECK(!h.nudged(key(1)));
  h.setNudged(key(1));  // not heard yet: taken as 1 byte (the bot answers 1-byte senders)
  CHECK(h.nudged(key(1)));
  CHECK_EQ(h.get(key(1)), 1);
  CHECK(!h.note(key(1), 0x05));
  CHECK(h.note(key(1), 0x45));  // moved up from 1 byte: an upgrade
  CHECK_EQ(h.get(key(1)), 2);
  CHECK(h.nudged(key(1)));  // (still marked)
  CHECK(!h.note(key(1), 0x45));  // (once)
  CHECK(!h.note(key(1), 0x85));  // 2 -> 3: not from 1 byte
  CHECK(!h.note(key(1), 0x05));  // back down
  CHECK(h.note(key(1), 0x85));   // 1 -> 3
  CHECK(!h.note(key(1), 0x40 | 0));  // (2 bytes direct: from 3, no)
  // a node on 1 byte that wasn't nudged: no upgrade
  CHECK(!h.note(key(2), 0x01));
  CHECK(!h.note(key(2), 0x41));
  // nudged when already known on 2 bytes, then dropping to 1 and back
  CHECK(!h.note(key(3), 0x41));
  h.setNudged(key(3));
  CHECK_EQ(h.get(key(3)), 2);
  CHECK(!h.note(key(3), 0x01));
  CHECK(h.note(key(3), 0x41));
  // the counts: on 2-3 bytes, on 1 byte, nudged
  h.setNudged(key(4));
  CHECK(!h.note(key(5), 0x03));
  int multi, one, nudges;
  h.counts(multi, one, nudges);
  CHECK_EQ(multi, 3); CHECK_EQ(one, 2); CHECK_EQ(nudges, 3);
  // nudged twice: changed once
  h.save();
  int saves = g_hsz_saves;
  h.setNudged(key(4));
  h.save();
  CHECK_EQ(g_hsz_saves, saves);
}

TEST(hash_sizes_order_and_full) {
  noHszFile();
  PathHashSizes h(hszRd, hszWr);
  h.begin();
  for (int i = 0; i < HSZ_MAX; i++) h.note(key(i), 0x41);
  for (int i = 0; i < HSZ_MAX; i++) CHECK_EQ(h.get(key(i)), 2);
  h.note(key(100), 0x41);  // a 65th: the oldest goes
  CHECK_EQ(h.get(key(0)), 0);
  CHECK_EQ(h.get(key(1)), 2);
  CHECK_EQ(h.get(key(100)), 2);
  h.note(key(1), 0x00);  // heard again (even directly): the newest, so it stays
  h.note(key(101), 0x41);
  CHECK_EQ(h.get(key(1)), 2);
  CHECK_EQ(h.get(key(2)), 0);
  CHECK_EQ(h.get(key(3)), 2);
  // the file: newest first, 64 at most
  h.save();
  CHECK_EQ(g_hsz_len, 1 + 5 * HSZ_MAX);
  CHECK_EQ(g_hsz[0], HSZ_MAX);
  CHECK(memcmp(&g_hsz[1], key(101), 4) == 0);
  CHECK(memcmp(&g_hsz[6], key(1), 4) == 0);
  CHECK(memcmp(&g_hsz[11], key(100), 4) == 0);
  CHECK(memcmp(&g_hsz[16], key(63), 4) == 0);
  CHECK(memcmp(&g_hsz[1 + 5 * 63], key(3), 4) == 0);
  // a move to the front alone isn't saved (it goes with the next change)
  int saves = g_hsz_saves;
  h.note(key(5), 0x00);
  h.note(key(6), 0x41);  // (the same size: no change)
  h.save();
  CHECK_EQ(g_hsz_saves, saves);
  h.note(key(7), 0x81);  // a change: saved, the moves with it
  h.save();
  CHECK_EQ(g_hsz_saves, saves + 1);
  CHECK(memcmp(&g_hsz[1], key(7), 4) == 0);
  CHECK(memcmp(&g_hsz[6], key(6), 4) == 0);
  CHECK(memcmp(&g_hsz[11], key(5), 4) == 0);
  CHECK_EQ(g_hsz[1 + 4], 3);
}

TEST(hash_sizes_saved_format) {
  CHECK_EQ(sizeof(PathHashSizes::Entry), 5);
  CHECK_EQ(offsetof(PathHashSizes::Entry, v), 4);
  CHECK_EQ(offsetof(PathHashSizes::Saved, e), 1);
  CHECK_EQ(sizeof(PathHashSizes::Saved), 321);
  noHszFile();
  {
    PathHashSizes h(hszRd, hszWr);
    h.begin();
    h.save();  // (nothing changed: nothing written)
    CHECK_EQ(g_hsz_saves, 0);
    h.note(key(1), 0x42);
    h.setNudged(key(2));
    h.save();
    CHECK_EQ(g_hsz_saves, 1);
    const uint8_t want[11] = {2, 0xA0, 2, 14, 0x5C, 0x81, 0xA0, 1, 7, 0x5C, 0x02};
    CHECK_EQ(g_hsz_len, 11);
    CHECK(memcmp(g_hsz, want, 11) == 0);
    h.save();
    CHECK_EQ(g_hsz_saves, 1);
  }
  {  // read back, the first time it's needed (here, without begin())
    g_hsz_reads = 0;
    PathHashSizes h(hszRd, hszWr);
    CHECK_EQ(g_hsz_reads, 0);
    CHECK_EQ(h.get(key(1)), 2);
    CHECK(h.nudged(key(2)));
    CHECK_EQ(h.get(key(2)), 1);
    CHECK_EQ(g_hsz_reads, 1);
  }
  {  // not read by a reserved size, nor by save()
    noHszFile();
    PathHashSizes h(hszRd, hszWr);
    CHECK(!h.note(key(1), 0xC5));
    h.save();
    CHECK_EQ(g_hsz_reads, 0);
    const uint8_t f[6] = {1, 0xA0, 1, 7, 0x5C, 0x03};
    memcpy(g_hsz, f, 6);
    g_hsz_len = 6;
    CHECK_EQ(h.get(key(1)), 3);  // (read now)
  }
  {  // one node: 6 bytes
    noHszFile();
    PathHashSizes h(hszRd, hszWr);
    h.note(key(1), 0x00);  // (direct: nothing learnt)
    h.setNudged(key(9));
    h.save();
    CHECK_EQ(g_hsz_len, 6);
  }
}

static int loaded(const uint8_t* bytes, int len, int* first_size = NULL) {
  noHszFile();
  memcpy(g_hsz, bytes, len);
  g_hsz_len = len;
  PathHashSizes h(hszRd, hszWr);
  int multi, one, nudges;
  h.counts(multi, one, nudges);
  if (first_size) *first_size = h.get(key(1));
  return multi + one;
}

TEST(hash_sizes_bad_file) {
  uint8_t f[400] = {};
  // three sound entries
  f[0] = 3;
  memcpy(&f[1], key(1), 4); f[5] = 0x02;
  memcpy(&f[6], key(2), 4); f[10] = 0x83;
  memcpy(&f[11], key(3), 4); f[15] = 0x01;
  int sz = 0;
  CHECK_EQ(loaded(f, 16, &sz), 3);
  CHECK_EQ(sz, 2);
  CHECK_EQ(loaded(f, 26), 3);  // (more after them: ignored)
  CHECK_EQ(loaded(f, 15), 0);  // short: none
  CHECK_EQ(loaded(f, 1), 0);
  CHECK_EQ(loaded(f, 0), 0);
  f[0] = 0;
  CHECK_EQ(loaded(f, 16), 0);
  f[0] = 65;  // too many
  memset(&f[16], 0x01, 400 - 16);
  CHECK_EQ(loaded(f, 1 + 5 * 65), 0);
  f[0] = 64;
  CHECK_EQ(loaded(f, 1 + 5 * 64), 64);  // (64 sound ones: all kept)
  // a damaged entry: the sound ones before it are kept
  f[0] = 3;
  f[10] = 0x04;  // (a bit that's never set)
  CHECK_EQ(loaded(f, 16, &sz), 1);
  CHECK_EQ(sz, 2);
  f[10] = 0x80;  // nudged, no size
  CHECK_EQ(loaded(f, 16), 1);
  f[10] = 0x40;
  CHECK_EQ(loaded(f, 16), 1);
  f[10] = 0x43;  // a size, and a stray bit
  CHECK_EQ(loaded(f, 16), 1);
  f[10] = 0x83;
  f[5] = 0x00;  // the first: no size
  CHECK_EQ(loaded(f, 16, &sz), 0);
  CHECK_EQ(sz, 0);
  f[5] = 0x82;
  CHECK_EQ(loaded(f, 16), 3);
  // no file at all
  noHszFile();
  PathHashSizes h(hszRd, hszWr);
  CHECK_EQ(h.get(key(1)), 0);
}
