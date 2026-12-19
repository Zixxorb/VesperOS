// src/vesper/TodayFinds: today's finds, their lines, the day rolling over, the saved record.
#include "check.h"
#include "TodayFinds.h"

using namespace vesper;

static uint8_t g_rec[200];
static int g_rec_len = 0, g_saves = 0;
static uint32_t g_today = 20000;
static int recRead(void* into, size_t len) {
  int n = g_rec_len < (int)len ? g_rec_len : (int)len;
  memcpy(into, g_rec, n);
  return n;
}
static void recWrite(const void* from, size_t len) { memcpy(g_rec, from, len); g_rec_len = (int)len; g_saves++; }
static uint32_t today() { return g_today; }
static void noRec() { memset(g_rec, 0, sizeof(g_rec)); g_rec_len = 0; g_saves = 0; }

static void lines(TodayFinds& f, char out[9][64], int* n) {
  *n = 0;
  while (*n < 9 && f.line(*n, out[*n], 64)) (*n)++;
}

TEST(finds_lines) {
  noRec();
  g_today = 20000;
  TodayFinds f;
  f.begin(recRead, recWrite, today);
  char l[9][64];
  int n;
  lines(f, l, &n);
  CHECK_EQ(n, 0);
  f.advert(true);
  f.advert(false);
  f.packets(0);  // (nothing)
  f.packets(41);
  f.hops(3, "Ridge");
  f.finder("Tower", -71);
  f.link("Tower", 6.3f);
  f.upgraded("Mesa");
  f.met("Ann");
  lines(f, l, &n);
  CHECK_EQ(n, 8);
  CHECK_STR(l[0], "today: met 1 new node");
  CHECK_STR(l[1], "farthest: 3 hops, Ridge");
  CHECK_STR(l[2], "today: heard 2 adverts");
  CHECK_STR(l[3], "today: 41 packets heard");
  CHECK_STR(l[4], "found: -71 dBm, Tower");
  CHECK_STR(l[5], "best link: +6 dB, Tower");
  CHECK_STR(l[6], "upgraded to 2-byte: Mesa");
  CHECK_STR(l[7], "met Ann's Starlit");
  f.met("Bob");
  f.hops(1, NULL);  // (not farther)
  f.advert(true);
  CHECK(f.line(0, l[0], 64));
  CHECK_STR(l[0], "today: met 2 new nodes");
  CHECK(f.line(7, l[7], 64));
  CHECK_STR(l[7], "met 2 Starlits, last Bob");
  // farther, no name; one hop
  TodayFinds g;
  noRec();
  g.begin(recRead, recWrite, today);
  g.hops(1, NULL);
  g.advert(false);
  CHECK(g.line(0, l[0], 64));
  CHECK_STR(l[0], "farthest today: 1 hop");
  CHECK(g.line(1, l[1], 64));
  CHECK_STR(l[1], "today: heard 1 advert");
  CHECK(!g.line(2, l[2], 64));
  // a short buffer: cut, ended
  char tiny[8];
  CHECK(g.line(0, tiny, sizeof(tiny)));
  CHECK_STR(tiny, "farthes");
}

TEST(finds_best_only) {
  noRec();
  g_today = 20000;
  TodayFinds f;
  f.begin(recRead, recWrite, today);
  char l[64];
  f.finder("A", -90);
  f.finder("B", -95);  // weaker: not kept
  f.finder("C", -90);  // (as strong: not kept)
  CHECK(f.line(0, l, 64));
  CHECK_STR(l, "found: -90 dBm, A");
  f.finder("D", -200);  // (no: weaker)
  f.finder("E", -60);
  CHECK(f.line(0, l, 64));
  CHECK_STR(l, "found: -60 dBm, E");
  TodayFinds g;
  noRec();
  g.begin(recRead, recWrite, today);
  g.finder("Far", -300);  // the first: kept, at the most -127
  CHECK(g.line(0, l, 64));
  CHECK_STR(l, "found: -127 dBm, Far");
  // links: in quarter dB; the first kept even if bad
  TodayFinds h;
  noRec();
  h.begin(recRead, recWrite, today);
  h.link("A", -12.4f);  // (-49.6 quarters: -50, shown as -12.5: -13)
  CHECK(h.line(0, l, 64));
  CHECK_STR(l, "best link: -13 dB, A");
  h.link("B", -12.45f);  // (rounds to the same quarter: not better)
  CHECK(h.line(0, l, 64));
  CHECK_STR(l, "best link: -13 dB, A");
  h.link("C", -12.1f);
  CHECK(h.line(0, l, 64));
  CHECK_STR(l, "best link: -12 dB, C");
  h.link("D", 3.5f);
  CHECK(h.line(0, l, 64));
  CHECK_STR(l, "best link: +4 dB, D");
  // hops: the farthest; a long name cut to fit
  h.hops(5, "a-very-long-node-name-that-goes-on-and-on");
  h.hops(4, "Nearer");
  h.hops(5, "As far");  // (not farther)
  CHECK(h.line(0, l, 64));
  CHECK_STR(l, "farthest: 5 hops, a-very-long-node-name-t");
}

TEST(finds_caps) {
  noRec();
  g_today = 20000;
  TodayFinds f;
  f.begin(recRead, recWrite, today);
  for (int i = 0; i < 60005; i++) f.advert(true);
  char l[64];
  CHECK(f.line(0, l, 64));
  CHECK_STR(l, "today: met 60000 new nodes");
  CHECK(f.line(1, l, 64));
  CHECK_STR(l, "today: heard 60000 adverts");
  for (int i = 0; i < 300; i++) f.met("X");
  CHECK(f.line(2, l, 64));  // (new nodes, adverts, met)
  CHECK_STR(l, "met 255 Starlits, last X");
}

TEST(finds_days) {
  noRec();
  g_today = 20000;
  TodayFinds f;
  f.begin(recRead, recWrite, today);
  f.packets(5);
  char l[64];
  g_today = 20001;  // midnight: a new day
  CHECK(!f.line(0, l, 64));
  f.packets(3);
  // after a reboot, the time not known yet: counting goes on into the saved day
  f.save();
  TodayFinds g;
  g_today = 0x80000000u | 0;
  g.begin(recRead, recWrite, today);
  g.packets(4);
  CHECK(g.line(0, l, 64));
  CHECK_STR(l, "today: 7 packets heard");
  g_today = 20001;  // the time known again, the same day: still the same
  g.packets(1);
  CHECK(g.line(0, l, 64));
  CHECK_STR(l, "today: 8 packets heard");
  // never known (a saved day of uptime): a new uptime day starts over
  noRec();
  g_today = 0x80000000u | 0;
  TodayFinds h;
  h.begin(recRead, recWrite, today);
  h.packets(2);
  g_today = 0x80000000u | 1;
  CHECK(!h.line(0, l, 64));
}

TEST(finds_saved_record) {
  noRec();
  g_today = 20000;
  TodayFinds f;
  f.begin(recRead, recWrite, today);
  f.save();
  CHECK_EQ(g_saves, 0);  // nothing yet: nothing written
  f.packets(9);
  f.met("Ann");
  f.save();
  CHECK_EQ(g_saves, 1);
  CHECK_EQ(g_rec_len, 140);
  CHECK(memcmp(g_rec, "FND4", 4) == 0);
  uint32_t day, pk;
  memcpy(&day, g_rec + 4, 4);
  memcpy(&pk, g_rec + 8, 4);
  CHECK_EQ(day, 20000);
  CHECK_EQ(pk, 9);
  CHECK_EQ(g_rec[120], 1);  // met_n
  CHECK_STR((const char*)g_rec + 124, "Ann");
  f.save();
  CHECK_EQ(g_saves, 1);  // (unchanged: not again)
  // an older record (FND3, 120 bytes): read, no meetings
  memcpy(g_rec, "FND3", 4);
  g_rec_len = 120;
  g_rec[120] = 7;
  TodayFinds g;
  g.begin(recRead, recWrite, today);
  char l[64];
  CHECK(g.line(0, l, 64));
  CHECK_STR(l, "today: 9 packets heard");
  CHECK(!g.line(1, l, 64));
  // not ours, or cut short: a fresh day
  for (int k = 0; k < 3; k++) {
    memcpy(g_rec, "FND4", 4);
    g_rec_len = 140;
    if (k == 0) g_rec[0] = 'X';
    if (k == 1) g_rec_len = 139;
    if (k == 2) { memcpy(g_rec, "FND3", 4); g_rec_len = 140; }
    TodayFinds h;
    h.begin(recRead, recWrite, today);
    CHECK(!h.line(0, l, 64));
  }
  // names with no end in the file: cut at their last byte
  memcpy(g_rec, "FND4", 4);
  g_rec_len = 140;
  g_rec[16] = 9;  // far_hops (after magic, day, packets, adverts, new_nodes)
  memset(g_rec + 24, 'n', 24);
  TodayFinds k;
  k.begin(recRead, recWrite, today);
  CHECK(k.line(0, l, 64));
  CHECK_STR(l, "farthest: 9 hops, nnnnnnnnnnnnnnnnnnnnnnn");
}
