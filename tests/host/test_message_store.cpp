// src/vesper/MessageStore: the message history's files (their bytes), the index, the cache, the
// trimming, the eviction, the order; and Mentions (plainMentions).
#include <stddef.h>

#include "check.h"
#include "Mentions.h"
#include "msg_fakes.h"

using namespace vesper;
using msgtest::MemHost;
using msgtest::key6;
using msgtest::textRec;

TEST(msg_store_formats) {
  CHECK_EQ(sizeof(ConvRec), 196);
  CHECK_EQ(offsetof(ConvRec, ts), 0);
  CHECK_EQ(offsetof(ConvRec, out), 4);
  CHECK_EQ(offsetof(ConvRec, status), 5);
  CHECK_EQ(offsetof(ConvRec, heard), 6);
  CHECK_EQ(offsetof(ConvRec, attempt), 7);
  CHECK_EQ(offsetof(ConvRec, sender), 8);
  CHECK_EQ(offsetof(ConvRec, text), 32);
  CHECK_EQ(offsetof(ConvRec, _pad), 193);
  CHECK_EQ(sizeof(Conv), 88);
  CHECK_EQ(offsetof(Conv, used), 0);
  CHECK_EQ(offsetof(Conv, chan), 1);
  CHECK_EQ(offsetof(Conv, key), 2);
  CHECK_EQ(offsetof(Conv, title), 8);
  CHECK_EQ(offsetof(Conv, last_ts), 40);
  CHECK_EQ(offsetof(Conv, count), 44);
  CHECK_EQ(offsetof(Conv, unread), 46);
  CHECK_EQ(offsetof(Conv, _pad), 47);
  CHECK_EQ(offsetof(Conv, last), 48);
  CHECK_EQ(sizeof(ConvCache), 3928);
  CHECK_EQ(offsetof(ConvCache, r), 8);
  CHECK_EQ(CONV_MAX, 40);
  CHECK_EQ(CONV_KEEP, 100);
  CHECK_EQ(CONV_TRIM_AT, 120);
  CHECK_EQ(CONV_TEXT, 161);
  CHECK_EQ(CONV_CACHE, 20);
  CHECK_EQ(MSG_RETRIES, 3);
  CHECK_EQ(MS_IN, 0);
  CHECK_EQ(MS_SENDING, 1);
  CHECK_EQ(MS_SENT, 2);
  CHECK_EQ(MS_DELIVERED, 3);
  CHECK_EQ(MS_NO_REPLY, 4);
  CHECK_EQ(MS_FAILED, 5);
  CHECK_STR(MSG_DIR, "/vm");
  CHECK_STR(MSG_INDEX, "/vm/index");
  // a record's bytes, little-endian as on the boards
  ConvRec r = textRec(0x01020304, "hi", 2, "Ann");
  r.status = MS_DELIVERED;
  r.heard = 7;
  r.attempt = 2;
  const uint8_t* b = (const uint8_t*)&r;
  CHECK_EQ(b[0], 4);
  CHECK_EQ(b[3], 1);
  CHECK_EQ(b[4], 2);
  CHECK_EQ(b[5], 3);
  CHECK_EQ(b[6], 7);
  CHECK_EQ(b[7], 2);
  CHECK_EQ(b[8], 'A');
  CHECK_EQ(b[32], 'h');
  // the files' names
  Conv c = {};
  key6(c.key, 0x0a);
  char p[24];
  MessageStore::path(c, p, sizeof(p));
  CHECK_STR(p, "/vm/d0a0b0c0d0e0f");
  c.chan = 1;
  c.key[5] = 0xff;
  MessageStore::path(c, p, sizeof(p));
  CHECK_STR(p, "/vm/c0a0b0c0d0eff");
}

TEST(msg_store_load) {
  MemHost h;
  MessageStore st(&h);
  CHECK(st.convs() == nullptr);
  st.load();
  CHECK(st.convs() != nullptr);
  CHECK_EQ(h.allocs, 1);
  CHECK(h.dirs.count("/vm"));                 // made when missing
  CHECK_EQ(h.opens, 1);                       // the index tried
  CHECK_EQ(st.convs()[0].used, 0);
  st.load();                                  // once only
  CHECK_EQ(h.allocs, 1);
  CHECK_EQ(h.opens, 1);

  // a saved index, read back; one of the wrong size, not
  MemHost h2;
  h2.dirs.insert("/vm");
  std::vector<uint8_t> idx(sizeof(Conv) * CONV_MAX, 0);
  Conv c = {};
  c.used = 1;
  key6(c.key, 1);
  snprintf(c.title, sizeof(c.title), "Bob");
  c.count = 3;
  memcpy(idx.data() + sizeof(Conv) * 5, &c, sizeof(c));
  h2.files["/vm/index"] = idx;
  MessageStore st2(&h2);
  st2.load();
  CHECK_EQ(st2.convs()[5].used, 1);
  CHECK_STR(st2.convs()[5].title, "Bob");
  CHECK_EQ(st2.convs()[5].count, 3);
  CHECK(h2.log.find("mkdir") == std::string::npos);
  MemHost h3;
  h3.dirs.insert("/vm");
  idx.push_back(0);
  h3.files["/vm/index"] = idx;
  MessageStore st3(&h3);
  st3.load();
  CHECK_EQ(st3.convs()[5].used, 0);

  // no memory: nothing, and tried again next time
  MemHost h4;
  h4.fail_alloc = 1;
  MessageStore st4(&h4);
  CHECK_EQ(st4.find(false, c.key, "Bob", true), -1);
  CHECK_EQ(h4.opens, 0);
  st4.load();
  CHECK(st4.convs() != nullptr);
  CHECK_EQ(h4.allocs, 2);
}

TEST(msg_store_find_and_evict) {
  MemHost h;
  MessageStore st(&h);
  uint8_t k[6];
  key6(k, 10);
  CHECK_EQ(st.find(false, k, "Ann", false), -1);
  int a = st.find(false, k, "Ann", true);
  CHECK_EQ(a, 0);
  CHECK(st.dirty());
  CHECK_EQ(st.find(true, k, "Ann", false), -1);  // a channel with the same key: another one
  CHECK_EQ(st.find(true, k, "#tea", true), 1);
  st.save();
  CHECK(!st.dirty());
  CHECK_EQ(st.find(false, k, "", true), 0);       // no title: the old one kept
  CHECK_EQ(st.find(false, k, nullptr, true), 0);
  CHECK(!st.dirty());
  CHECK_EQ(st.find(false, k, "Ann B", true), 0);  // renamed
  CHECK_STR(st.convs()[0].title, "Ann B");
  CHECK(st.dirty());
  CHECK_EQ(st.find(false, k, "A title longer than the thirty-one characters", true), 0);
  CHECK_EQ((int)strlen(st.convs()[0].title), 31);
  // full: the least recent goes (its file removed)
  for (int i = 2; i < CONV_MAX; i++) {
    uint8_t ki[6];
    key6(ki, (uint8_t)(20 + i));
    CHECK_EQ(st.find(false, ki, "x", true), i);
    st.append(i, textRec(1000 + i, "m"));
  }
  st.append(0, textRec(5000, "m"));
  st.append(1, textRec(5001, "m"));
  // slot 2 has the oldest (1002)
  char p2[24];
  MessageStore::path(st.convs()[2], p2, sizeof(p2));
  CHECK(h.files.count(p2));
  uint8_t kn[6];
  key6(kn, 200);
  int opens = h.opens;
  CHECK_EQ(st.find(false, kn, "New", true), 2);
  CHECK_EQ(h.opens, opens);  // (a remove, no open)
  CHECK(!h.files.count(p2));
  CHECK_EQ(st.convs()[2].count, 0);
  CHECK_EQ(st.convs()[2].last_ts, 0);
  CHECK_STR(st.convs()[2].title, "New");
  // the one given up had its newest records in memory: gone with it
  ConvCache* k2 = st.loadCache(2);
  CHECK(k2 && k2->loaded && k2->n == 0);
  st.append(2, textRec(6000, "m"));
  for (int i = 0; i < CONV_MAX; i++) st.convs()[i].last_ts = 9000 + i;
  st.convs()[2].last_ts = 1;  // (slot 2 again, its cache loaded)
  CHECK_EQ(st.loadCache(2)->n, 1);
  key6(kn, 201);
  CHECK_EQ(st.find(false, kn, "Newer", true), 2);
  opens = h.opens;
  ConvCache* k3 = st.loadCache(2);
  CHECK(k3 && k3->loaded);
  CHECK_EQ(k3->n, 0);
  CHECK_EQ(h.opens, opens + 1);  // (its file looked for once after boot: check)
  // ties: the lowest slot
  for (int i = 0; i < CONV_MAX; i++) st.convs()[i].last_ts = 7;
  key6(kn, 210);
  CHECK_EQ(st.find(false, kn, "T", true), 0);
  for (int i = 0; i < CONV_MAX; i++) st.convs()[i].last_ts = 100 + i;
  st.convs()[33].last_ts = 5;
  key6(kn, 220);
  CHECK_EQ(st.find(true, kn, "T2", true), 33);
  CHECK_EQ(st.convs()[33].chan, 1);
}

TEST(msg_store_append_and_cache) {
  MemHost h;
  MessageStore st(&h);
  uint8_t k[6];
  key6(k, 1);
  int ci = st.find(false, k, "Ann", true);
  char p[24];
  MessageStore::path(st.convs()[ci], p, sizeof(p));
  int opens = h.opens;
  CHECK_EQ(st.append(ci, textRec(100, "first @[Bob] here", 1)), 0);
  CHECK_EQ(h.opens, opens + 2);  // its file looked for (check: none), then "w" (the first)
  CHECK_EQ(h.records(p), 1);
  CHECK_EQ(st.convs()[ci].count, 1);
  CHECK_EQ(st.convs()[ci].last_ts, 100);
  CHECK_STR(st.convs()[ci].last, "You: first @Bob here");
  st.append(ci, textRec(101, "a channel line that runs on and on past forty", 0, "Cara"));
  CHECK_STR(st.convs()[ci].last, "Cara: a channel line that runs on and o");
  st.append(ci, textRec(102, "theirs"));
  CHECK_STR(st.convs()[ci].last, "theirs");
  st.append(ci, textRec(103, "from the app", 2));
  CHECK_STR(st.convs()[ci].last, "You: from the app");
  for (int i = 4; i < 30; i++) st.append(ci, textRec(100 + i, "m"));
  CHECK_EQ(st.convs()[ci].count, 30);
  // the cache: the newest 20, one open, then none
  opens = h.opens;
  ConvCache* kc = st.loadCache(ci);
  CHECK(kc != nullptr);
  CHECK_EQ(h.opens, opens + 1);
  CHECK(h.log.find("seek 1960\n") != std::string::npos);  // (record 10)
  CHECK_EQ(kc->first, 10);
  CHECK_EQ(kc->n, 20);
  CHECK_EQ(kc->r[0].ts, 110);
  CHECK(st.loadCache(ci) == kc);
  ConvRec r;
  CHECK(st.read(ci, 29, r));
  CHECK_EQ(r.ts, 129);
  CHECK_EQ(h.opens, opens + 1);  // from memory
  CHECK(st.read(ci, 2, r));      // older: the file
  CHECK_EQ(r.ts, 102);
  CHECK_EQ(h.opens, opens + 2);
  CHECK(!st.read(ci, 30, r));    // past the end
  // a status changed: in place, one open ("r+"), the cache too
  r = textRec(129, "m", 1);
  r.status = MS_DELIVERED;
  opens = h.opens;
  st.write(ci, 29, r);
  CHECK_EQ(h.opens, opens + 1);
  CHECK(h.log.rfind("open /vm/d010203040506 r+") != std::string::npos);
  CHECK_EQ(h.rec(p, 29).status, MS_DELIVERED);
  CHECK_EQ(kc->r[19].status, MS_DELIVERED);
  CHECK_EQ(h.records(p), 30);
  // an append: kept in the cache (the oldest out)
  st.append(ci, textRec(130, "m"));
  CHECK(kc->loaded);
  CHECK_EQ(kc->first, 11);
  CHECK_EQ(kc->n, 20);
  CHECK_EQ(kc->r[19].ts, 130);
  // a cache not yet full grows
  key6(k, 2);
  int cj = st.find(false, k, "Bob", true);
  st.append(cj, textRec(1, "m"));
  ConvCache* kj = st.loadCache(cj);
  CHECK_EQ(kj->n, 1);
  st.append(cj, textRec(2, "m"));
  CHECK_EQ(kj->n, 2);
  CHECK_EQ(kj->first, 0);
  // out of step (count moved under it): dropped, read again
  st.convs()[cj].count = 5;
  st.append(cj, textRec(3, "m"));
  CHECK(!kj->loaded);
  // an empty conversation: loaded with nothing, no file opened
  key6(k, 3);
  int ce = st.find(false, k, "Cy", true);
  opens = h.opens;
  ConvCache* ke = st.loadCache(ce);
  CHECK(ke && ke->loaded && ke->n == 0);
  CHECK_EQ(h.opens, opens + 1);  // (check)
  // no file: nothing (first and n set)
  st.convs()[ce].count = 25;
  ke->loaded = false;
  CHECK(st.loadCache(ce) == nullptr);
  CHECK_EQ(ke->first, 5);
  CHECK_EQ(ke->n, 0);
  // an append that can't open: -1, nothing counted
  h.fail_open = 0;
  CHECK_EQ(st.append(ci, textRec(131, "m")), -1);
  CHECK_EQ(st.convs()[ci].count, 31);
  // a write that can't open: the cache changed all the same
  r.status = MS_FAILED;
  h.fail_open = 0;
  st.write(ci, 30, r);
  CHECK_EQ(kc->r[19].status, MS_FAILED);
  CHECK(h.rec(p, 30).status != MS_FAILED);
}

TEST(msg_store_trim) {
  MemHost h;
  MessageStore st(&h);
  uint8_t k[6];
  key6(k, 5);
  int ci = st.find(false, k, "Dev", true);
  char p[24];
  MessageStore::path(st.convs()[ci], p, sizeof(p));
  st.loadCache(ci);
  int allocs = h.allocs;
  int sci, drop;
  for (int i = 0; i < CONV_TRIM_AT; i++) CHECK_EQ(st.append(ci, textRec(1000 + i, "m")), i);
  CHECK_EQ(st.convs()[ci].count, 120);
  CHECK(!st.takeShift(sci, drop));
  CHECK_EQ(h.allocs, allocs);
  int opens = h.opens;
  CHECK_EQ(st.append(ci, textRec(1120, "m")), 99);  // the 121st: back to the newest 100
  CHECK_EQ(h.opens, opens + 3);                     // "a", "r", "w"
  CHECK_EQ(h.allocs, allocs + 1);                   // the trim's buffer: once
  CHECK_STR(h.log.substr(h.log.size() - 6).c_str(), "close\n");
  CHECK_EQ(st.convs()[ci].count, 100);
  CHECK_EQ(h.records(p), 100);
  CHECK_EQ(h.rec(p, 0).ts, 1021);
  CHECK_EQ(h.rec(p, 99).ts, 1120);
  CHECK(st.takeShift(sci, drop));
  CHECK_EQ(sci, ci);
  CHECK_EQ(drop, 21);
  CHECK(!st.takeShift(sci, drop));  // told once
  ConvRec r;
  CHECK(st.read(ci, 99, r));
  CHECK_EQ(r.ts, 1120);
  for (int i = 0; i < 20; i++) st.append(ci, textRec(2000 + i, "m"));
  CHECK_EQ(st.convs()[ci].count, 120);
  CHECK_EQ(st.append(ci, textRec(3000, "m")), 99);
  CHECK_EQ(h.allocs, allocs + 1);  // (kept)
  CHECK(st.takeShift(sci, drop));
  // a trim whose read comes up short: not trimmed (tried again on the next one)
  for (int i = 0; i < 20; i++) st.append(ci, textRec(4000 + i, "m"));
  h.short_read = 0;
  CHECK_EQ(st.append(ci, textRec(5000, "m")), 120);
  CHECK_EQ(st.convs()[ci].count, 121);
  CHECK_EQ(h.records(p), 121);
  CHECK(!st.takeShift(sci, drop));
  CHECK_EQ(st.append(ci, textRec(5001, "m")), 99);
  CHECK_EQ(h.records(p), 100);
  CHECK(st.takeShift(sci, drop));
  CHECK_EQ(drop, 22);
  // its "w" can't open: not trimmed, the count kept with the file (2026-12-20: it used to say 100
  // with 121 in the file, the numbers then off); the next one trims
  for (int i = 0; i < 20; i++) st.append(ci, textRec(6000 + i, "m"));
  h.fail_open = 2;  // ("a", "r", then "w")
  CHECK_EQ(st.append(ci, textRec(7000, "m")), 120);
  CHECK_EQ(st.convs()[ci].count, 121);
  CHECK_EQ(h.records(p), 121);
  CHECK(!st.takeShift(sci, drop));
  ConvRec last;
  CHECK(st.read(ci, 120, last));
  CHECK_EQ(last.ts, 7000u);
  CHECK_EQ(st.append(ci, textRec(7001, "m")), 99);
  CHECK_EQ(st.convs()[ci].count, 100);
  CHECK_EQ(h.records(p), 100);
  CHECK(st.takeShift(sci, drop));
  CHECK_EQ(drop, 22);
  CHECK(st.read(ci, 98, last));
  CHECK_EQ(last.ts, 7000u);
  // its rewrite comes up short (a full disk): the count is what the file holds, the new one's
  // number -1 (it wasn't written back)
  for (int i = 0; i < 20; i++) st.append(ci, textRec(8000 + i, "m"));
  uint32_t ts21 = h.rec(p, 21).ts, ts70 = h.rec(p, 70).ts;
  h.short_write = 1;  // (the append's, then the rewrite's)
  CHECK_EQ(st.append(ci, textRec(9000, "m")), -1);
  CHECK_EQ(st.convs()[ci].count, 50);
  CHECK_EQ(h.records(p), 50);
  CHECK(st.takeShift(sci, drop));
  CHECK_EQ(drop, 21);
  CHECK(st.read(ci, 0, last));
  CHECK_EQ(last.ts, ts21);
  CHECK(st.read(ci, 49, last));
  CHECK_EQ(last.ts, ts70);
  CHECK(!st.read(ci, 50, last));
  // no memory for the buffer: no trim
  MemHost h2;
  MessageStore st2(&h2);
  int cj = st2.find(false, k, "Dev", true);
  st2.loadCache(cj);
  for (int i = 0; i < CONV_TRIM_AT; i++) st2.append(cj, textRec(i, "m"));
  h2.fail_alloc = 1;
  CHECK_EQ(st2.append(cj, textRec(500, "m")), 120);
  CHECK_EQ(st2.convs()[cj].count, 121);
  CHECK(!st2.takeShift(sci, drop));
  allocs = h2.allocs;
  CHECK_EQ(st2.append(cj, textRec(501, "m")), 99);  // (tried again: there now)
  CHECK_EQ(h2.allocs, allocs + 1);
}

TEST(msg_store_read_newest) {
  MemHost h;
  MessageStore st(&h);
  uint8_t k[6];
  key6(k, 7);
  int ci = st.find(false, k, "Eli", true);
  for (int i = 0; i < 70; i++) st.append(ci, textRec(i, "m"));
  ConvRec recs[60];
  int opens = h.opens;
  CHECK_EQ(st.readNewest(ci, 60, recs), 60);
  CHECK_EQ(h.opens, opens + 1);
  CHECK_EQ(recs[0].ts, 10);
  CHECK_EQ(recs[59].ts, 69);
  CHECK_EQ(st.readNewest(ci, 20, recs), 20);
  CHECK_EQ(recs[0].ts, 50);
  st.convs()[ci].count = 5;  // (fewer than shown)
  CHECK_EQ(st.readNewest(ci, 20, recs), 5);
  CHECK_EQ(recs[4].ts, 4);
  h.files.clear();
  CHECK_EQ(st.readNewest(ci, 20, recs), -1);
}

TEST(msg_store_order) {
  MemHost h;
  MessageStore st(&h);
  int out[CONV_MAX];
  CHECK_EQ(st.order(out, CONV_MAX), 0);  // not read: nothing (and nothing read)
  CHECK_EQ(h.allocs, 0);
  CHECK_EQ(st.newest(out, CONV_MAX), 0);
  CHECK_EQ(h.allocs, 1);
  uint8_t k[6];
  for (int i = 0; i < 6; i++) { key6(k, (uint8_t)(40 + i)); st.find(i == 3, k, i == 3 ? "Ann" : "x", true); }
  st.convs()[0].last_ts = 50;
  st.convs()[1].last_ts = 90;
  st.convs()[2].last_ts = 50;
  st.convs()[3].last_ts = 70;
  st.convs()[4].last_ts = 10;
  st.convs()[5].last_ts = 90;
  st.convs()[4].used = 0;
  CHECK_EQ(st.order(out, CONV_MAX), 5);
  CHECK_EQ(out[0], 1);  // (ties: the lower slot first)
  CHECK_EQ(out[1], 5);
  CHECK_EQ(out[2], 3);
  CHECK_EQ(out[3], 0);
  CHECK_EQ(out[4], 2);
  CHECK_EQ(st.order(out, 2), 2);
  // by title: the newest of those (chan matters)
  CHECK_EQ(st.findTitle("x", false), 1);
  CHECK_EQ(st.findTitle("Ann", true), 3);
  CHECK_EQ(st.findTitle("Ann", false), -1);
  CHECK_EQ(st.findTitle("nobody", false), -1);
}

TEST(msg_store_counts) {
  MemHost h;
  MessageStore st(&h);
  CHECK_EQ(st.bytes(), 3520);
  uint8_t k[6];
  key6(k, 60);
  int a = st.find(false, k, "Fay", true);
  key6(k, 61);
  int b = st.find(true, k, "#swap", true);
  for (int i = 0; i < 3; i++) st.append(a, textRec(i, "m"));
  st.append(b, textRec(9, "m"));
  CHECK_EQ(st.bytes(), 3520 + 4 * 196);
  st.convs()[b].used = 0;  // (one not in use isn't counted, whatever its count says)
  CHECK_EQ(st.bytes(), 3520 + 3 * 196);
  st.convs()[b].used = 1;
  for (int i = 0; i < 300; i++) st.countUnread(a);
  CHECK_EQ(st.convs()[a].unread, 255);
  st.save();
  st.markRead(a);
  CHECK_EQ(st.convs()[a].unread, 0);
  CHECK(st.dirty());
  st.save();
  st.markAllRead();
  CHECK(!st.dirty());  // (nothing unread: nothing changed)
  st.countUnread(b);
  st.markAllRead();
  CHECK(st.dirty());
  CHECK_EQ(st.convs()[b].unread, 0);
  // opened and left empty: not kept
  key6(k, 62);
  int e = st.find(false, k, "Gus", true);
  st.save();
  st.dropEmpty(a);
  CHECK_EQ(st.convs()[a].used, 1);
  st.dropEmpty(b);  // (one message: kept)
  CHECK_EQ(st.convs()[b].used, 1);
  CHECK(!st.dirty());
  st.dropEmpty(-1);
  st.dropEmpty(e);
  CHECK_EQ(st.convs()[e].used, 0);
  CHECK(st.dirty());
  MessageStore none(&h);
  none.dropEmpty(0);  // (no index: nothing)
  CHECK(none.convs() == nullptr);
}

TEST(msg_store_save) {
  MemHost h;
  MessageStore st(&h);
  CHECK(!st.saveDue(100000, true));  // nothing changed
  uint8_t k[6];
  key6(k, 70);
  st.find(false, k, "Hal", true);
  CHECK(st.saveDue(30001, false));   // (saved at 0)
  CHECK(!st.saveDue(30000, false));
  CHECK(st.saveDue(5, true));        // the screen's dark: now
  h.clock = 12345;
  st.save();
  CHECK_EQ(h.files["/vm/index"].size(), 3520);
  CHECK_EQ(st.savedAt(), 12345 + 20 + 3);  // (the clock read after the write)
  CHECK(!st.dirty());
  st.changed();
  CHECK(!st.saveDue(12368 + 30000, false));
  CHECK(st.saveDue(12368 + 30001, false));
  // millis() wrapped since
  h.clock = 0xFFFFFF00u;
  st.save();
  st.changed();
  uint32_t at = st.savedAt();
  CHECK_EQ(at, 0xFFFFFF17u);
  CHECK(!st.saveDue(at + 30000, false));
  CHECK(st.saveDue(at + 30001, false));
  // the index can't be written: not dirty all the same (tried again on the next change)
  h.fail_open = 0;
  st.save();
  CHECK(!st.dirty());
  MessageStore none(&h);
  none.changed();
  none.save();  // (no index: nothing)
  CHECK(none.dirty());
}

// the conversation on screen (hold) is never the one given up, even when it's the least recent
// (2026-12-20: a message typed there could go to the newcomer that took its slot)
TEST(msg_store_hold) {
  MemHost h;
  MessageStore st(&h);
  uint8_t k[6];
  for (int i = 0; i < CONV_MAX; i++) {
    key6(k, (uint8_t)(10 + i));
    int ci = st.find(false, k, "x", true);
    st.convs()[ci].last_ts = 1000 + i;
  }
  key6(k, 10);
  int open = st.find(false, k, "x", false);
  st.convs()[open].last_ts = 5;  // (opened, nothing new in it: the least recent)
  st.hold(open);
  CHECK_EQ(st.held(), open);
  key6(k, 99);
  int n = st.find(false, k, "Eve", true);
  CHECK(n != open);
  CHECK_EQ(st.convs()[n].last_ts, 0u);
  key6(k, 11);
  CHECK_EQ(st.find(false, k, "x", false), -1);  // (the next least recent went: 1001)
  key6(k, 10);
  CHECK_EQ(st.find(false, k, "x", false), open);
  // held at the last slot, all tied: the first other one goes
  for (int i = 0; i < CONV_MAX; i++) st.convs()[i].last_ts = 7;
  st.hold(0);
  key6(k, 120);
  CHECK_EQ(st.find(false, k, "y", true), 1);
  st.hold(-1);
  for (int i = 0; i < CONV_MAX; i++) st.convs()[i].last_ts = 7;
  key6(k, 121);
  CHECK_EQ(st.find(false, k, "z", true), 0);
}

// the file is the truth: a conversation's count is read from its file the first time it's used
// after boot, so a restart before the index was saved numbers new records right (2026-12-20)
TEST(msg_store_file_is_truth) {
  MemHost h;
  uint8_t k[6];
  key6(k, 1);
  char p[24];
  {
    MessageStore st(&h);
    int ci = st.find(false, k, "Ann", true);
    MessageStore::path(st.convs()[ci], p, sizeof(p));
    for (int i = 0; i < 3; i++) st.append(ci, textRec(100 + i, "a"));
    st.save();  // (the index: 3)
    for (int i = 3; i < 5; i++) st.append(ci, textRec(100 + i, "a"));  // (then a restart: not saved)
  }
  CHECK_EQ(h.records(p), 5);
  {
    MessageStore st(&h);
    st.load();
    int ci = st.find(false, k, "Ann", false);
    CHECK_EQ(st.convs()[ci].count, 3);  // (the index, behind)
    CHECK(!st.dirty());
    ConvRec r0;
    CHECK(st.read(ci, 4, r0));  // (first looked at: the file's 5, and the index to be saved)
    CHECK_EQ(st.convs()[ci].count, 5);
    CHECK(st.dirty());
    ConvRec m = textRec(200, "mine", 1);
    m.status = MS_SENDING;
    int recno = st.append(ci, m);
    CHECK_EQ(recno, 5);
    CHECK_EQ(st.convs()[ci].count, 6);
    CHECK(st.dirty());
    ConvRec r;
    CHECK(st.read(ci, 5, r));
    CHECK_EQ(r.ts, 200u);
    r.status = MS_DELIVERED;
    st.write(ci, recno, r);
    CHECK_EQ(h.rec(p, 5).status, MS_DELIVERED);
    CHECK_EQ(h.rec(p, 3).status, MS_IN);  // (not an older one's)
    CHECK_EQ(h.rec(p, 4).ts, 104u);
    ConvCache* kc = st.loadCache(ci);
    CHECK(kc && kc->n == 6 && kc->r[5].ts == 200u);
    st.save();
  }
  // ahead of the file (a trim, then a restart before the index was saved): trims again
  {
    MessageStore st(&h);
    st.load();
    int ci = st.find(false, k, "Ann", false);
    st.convs()[ci].count = 121;
    int opens = h.opens;
    ConvRec r;
    CHECK(!st.read(ci, 6, r));
    CHECK_EQ(st.convs()[ci].count, 6);
    CHECK(h.opens > opens);
    for (int i = 0; i < 130; i++) st.append(ci, textRec(1000 + i, "b"));
    CHECK(h.records(p) <= CONV_TRIM_AT);
    CHECK_EQ(h.records(p), st.convs()[ci].count);
    CHECK_EQ(h.rec(p, h.records(p) - 1).ts, 1129u);
  }
  // a half-written record at the end (a power cut): not counted, written over by the next
  {
    std::vector<uint8_t>& f = h.files[p];
    int whole = (int)(f.size() / sizeof(ConvRec));
    f.resize(f.size() + 98, 0x55);
    MessageStore st(&h);
    st.load();
    int ci = st.find(false, k, "Ann", false);
    st.convs()[ci].count = (uint16_t)(whole + 1);
    CHECK_EQ(st.append(ci, textRec(5000, "c")), whole);
    CHECK_EQ(f.size(), (size_t)(whole + 1) * sizeof(ConvRec));
    CHECK_EQ(h.rec(p, whole).ts, 5000u);
  }
  // a lost index: a conversation made again finds its file's messages
  {
    h.files.erase(MSG_INDEX);
    MessageStore st(&h);
    int ci = st.find(false, k, "Ann", true);
    ConvCache* kc = st.loadCache(ci);
    CHECK(kc != nullptr);
    CHECK(st.convs()[ci].count > 100);
    CHECK_EQ(kc->r[kc->n - 1].ts, 5000u);
    st.save();
  }
  // a write that comes up short (a full disk): not counted
  {
    MessageStore st(&h);
    st.load();
    int ci = st.find(false, k, "Ann", false);
    ConvRec r;
    st.read(ci, 0, r);  // (checked)
    int c0 = st.convs()[ci].count;
    h.short_write = 0;
    CHECK_EQ(st.append(ci, textRec(6000, "d")), -1);
    CHECK_EQ(st.convs()[ci].count, c0);
    CHECK_EQ(st.append(ci, textRec(6001, "e")), c0);  // (written over the half)
    CHECK_EQ(h.rec(p, c0).ts, 6001u);
  }
  // no file and no index entry's count: a new conversation starts its file with "w"
  {
    MessageStore st(&h);
    uint8_t k2[6];
    key6(k2, 50);
    int ci = st.find(true, k2, "#new", true);
    char p2[24];
    MessageStore::path(st.convs()[ci], p2, sizeof(p2));
    h.files[p2] = std::vector<uint8_t>(50, 0x77);  // (junk shorter than a record)
    CHECK_EQ(st.append(ci, textRec(7, "f")), 0);
    CHECK_EQ(h.records(p2), 1);
    CHECK_EQ(h.files[p2].size(), sizeof(ConvRec));
  }
}

// a damaged index: every title and preview ends inside its own place (2026-12-20)
TEST(msg_store_damaged_index) {
  MemHost h;
  std::vector<uint8_t> idx(sizeof(Conv) * CONV_MAX, 0x41);
  for (int i = 0; i < CONV_MAX; i++) { idx[i * sizeof(Conv)] = 1; idx[i * sizeof(Conv) + 1] = (uint8_t)(i & 1); }
  h.files[MSG_INDEX] = idx;
  MessageStore st(&h);
  st.load();
  for (int i = 0; i < CONV_MAX; i++) {
    CHECK(strlen(st.convs()[i].title) < sizeof(st.convs()[i].title));
    CHECK(strlen(st.convs()[i].last) < sizeof(st.convs()[i].last));
    char t[64];
    snprintf(t, sizeof(t), "%s", st.convs()[i].title);  // (as the screens do: ASan watches)
  }
}

TEST(msg_store_preload) {
  MemHost h;
  MessageStore st(&h);
  uint8_t k[6];
  for (int i = 0; i < 3; i++) { key6(k, (uint8_t)(80 + i * 6)); st.find(false, k, "x", true); st.append(i, textRec(i, "m")); }
  st.convs()[1].used = 0;
  ConvCache* k0 = st.loadCache(0);
  k0->loaded = false;
  int opens = h.opens;
  st.preload();  // conversation 0
  CHECK(k0->loaded);
  CHECK_EQ(h.opens, opens + 1);
  st.preload();  // 1: not used
  CHECK_EQ(h.opens, opens + 1);
  st.preload();  // 2
  CHECK_EQ(h.opens, opens + 2);
  for (int i = 3; i < 60; i++) st.preload();
  CHECK_EQ(h.opens, opens + 2);
}

TEST(mentions_plain) {
  char out[64];
  plainMentions(out, sizeof(out), "@[Ann] hi @[Bob Two]!");
  CHECK_STR(out, "@Ann hi @Bob Two!");
  plainMentions(out, sizeof(out), "no mention @ here [x]");
  CHECK_STR(out, "no mention @ here [x]");
  plainMentions(out, sizeof(out), "@[open");
  CHECK_STR(out, "@[open");
  // a name: up to 32
  char in[80];
  snprintf(in, sizeof(in), "@[%s]", "abcdefghijklmnopqrstuvwxyz012345");
  plainMentions(out, sizeof(out), in);
  CHECK_STR(out, "@abcdefghijklmnopqrstuvwxyz012345");
  snprintf(in, sizeof(in), "@[%s]", "abcdefghijklmnopqrstuvwxyz0123456");
  plainMentions(out, sizeof(out), in);
  CHECK_STR(out, in);
  char small[6];
  plainMentions(small, sizeof(small), "@[Cara] x");
  CHECK_STR(small, "@Cara");
  plainMentions(small, sizeof(small), "hello world");
  CHECK_STR(small, "hello");
  plainMentions(small, 1, "abc");
  CHECK_STR(small, "");
}
