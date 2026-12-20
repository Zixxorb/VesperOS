// src/vesper/MessageWaits: the history's messages coming and going: received, our DMs waiting for
// their ack (tried again, then "no reply"), our channel messages' repeats, the phone's frames
// (their bytes) and its sends watched, never sent again by the board.
#include "check.h"
#include "msg_fakes.h"

using namespace vesper;
using msgtest::MemHost;
using msgtest::key6;
using msgtest::textRec;

namespace {
struct WaitsHost : MessageWaitsHost {
  MemHost* fs;
  explicit WaitsHost(MemHost* f) : fs(f) {}
  std::string log;
  bool contact = true, send_ok = true, echo_ready = false;
  uint32_t next_ack = 0x100, est = 0;
  uint8_t echo_n = 0;
  int contacts = 0, sends = 0, follows = 0, cancels = 0;
  uint8_t sent_attempt[16] = {};
  uint32_t nowMs() override { return fs->clock; }
  bool dmContact(int) override { contacts++; log += "contact\n"; fs->log += "contact\n"; return contact; }
  bool dmSend(PendingDM& p, const char*) override {
    sent_attempt[sends++ & 15] = p.attempt;
    log += "send\n";
    fs->clock += 7;
    if (!send_ok) return false;
    MessageWaits::attemptSent(p, next_ack++, est, fs->clock);
    return true;
  }
  const char* contactName(const uint8_t* key6) override { log += "lookup\n"; return key6[0] < 0x80 ? "Ann" : nullptr; }
  const char* channel(uint8_t idx, uint8_t key[6]) override {
    static const char* names[] = {"Public", "#tea", "#hiking", ""};
    if (idx > 3 || !names[idx][0]) return nullptr;
    key6(key, (uint8_t)(0xC0 + idx));
    return names[idx];
  }
  void echoFollow() override { follows++; log += "follow\n"; }
  void echoCancel() override { cancels++; log += "cancel\n"; }
  bool echoResult(uint8_t& heard) override {
    if (!echo_ready) return false;
    echo_ready = false;
    heard = echo_n;
    return true;
  }
};

struct Rig {
  MemHost fs;
  WaitsHost h{&fs};
  MessageStore st{&fs};
  MessageWaits w{&st, &h};
  int conv(uint8_t base, bool chan = false) { uint8_t k[6]; key6(k, base); return st.find(chan, k, chan ? "#tea" : "Ann", true); }
  std::string path(int ci) { char p[24]; MessageStore::path(st.convs()[ci], p, sizeof(p)); return p; }
};

// the phone's frames, as the companion protocol has them
int dmFrame(uint8_t* f, uint8_t attempt, uint32_t ts, const uint8_t* key, const char* text, uint8_t type = 0) {
  f[0] = 2; f[1] = type; f[2] = attempt;
  memcpy(f + 3, &ts, 4);
  memcpy(f + 7, key, 6);
  int n = strlen(text);
  memcpy(f + 13, text, n);
  return 13 + n;
}
int chanFrame(uint8_t* f, uint8_t idx, uint32_t ts, const char* text) {
  f[0] = 3; f[1] = 0; f[2] = idx;
  memcpy(f + 3, &ts, 4);
  int n = strlen(text);
  memcpy(f + 7, text, n);
  return 7 + n;
}
int sentFrame(uint8_t* f, uint32_t ack, uint32_t est) {
  f[0] = 6; f[1] = 1;
  memcpy(f + 2, &ack, 4);
  memcpy(f + 6, &est, 4);
  return 10;
}
}  // namespace

TEST(phone_frames_format) {
  uint8_t f[200];
  uint8_t key[6] = {1, 2, 3, 4, 5, 6};
  int len = dmFrame(f, 2, 0x11223344, key, "hello");
  CHECK_EQ(len, 18);
  CHECK_EQ(f[3], 0x44);  // (little-endian, as MeshCore copies it)
  PhoneSend s;
  CHECK(parsePhoneSend(f, len, s));
  CHECK(s.dm);
  CHECK_EQ(s.idx, 2);
  CHECK_EQ(s.ts, 0x11223344);
  CHECK(s.key == f + 7);
  CHECK(s.text == f + 13);
  CHECK_EQ(s.n, 5);
  CHECK(parsePhoneSend(f, 14, s));   // the shortest: one byte of text
  CHECK_EQ(s.n, 1);
  CHECK(!parsePhoneSend(f, 13, s));
  f[1] = 1;                          // not plain text (a repeater's commands)
  CHECK(!parsePhoneSend(f, len, s));
  len = chanFrame(f, 7, 99, "hi all");
  CHECK(parsePhoneSend(f, len, s));
  CHECK(!s.dm);
  CHECK_EQ(s.idx, 7);
  CHECK_EQ(s.ts, 99);
  CHECK(s.text == f + 7);
  CHECK_EQ(s.n, 6);
  CHECK(parsePhoneSend(f, 8, s));
  CHECK(!parsePhoneSend(f, 7, s));
  f[1] = 2;
  CHECK(!parsePhoneSend(f, len, s));
  f[0] = 4;
  f[1] = 0;
  CHECK(!parsePhoneSend(f, len, s));
  // the text: MSG_TEXT_MAX at most
  memset(f + 7, 'a', 190);
  CHECK(parsePhoneSend(f - 0, 7 + 190, s) == false);  // (code 4)
  f[0] = 3;
  CHECK(parsePhoneSend(f, 7 + 190, s));
  CHECK_EQ(s.n, 160);
  CHECK_EQ(MSG_TEXT_MAX, 160);
  // MeshCore's replies
  uint32_t ack = 0, est = 0;
  len = sentFrame(f, 0xAABBCCDD, 4321);
  CHECK_EQ(parsePhoneReply(f, len, ack, est), REPLY_SENT);
  CHECK_EQ(ack, 0xAABBCCDD);
  CHECK_EQ(est, 4321);
  CHECK_EQ(parsePhoneReply(f, 9, ack, est), REPLY_OTHER);
  f[0] = 1;
  CHECK_EQ(parsePhoneReply(f, 1, ack, est), REPLY_ERR);
  f[0] = 0;
  CHECK_EQ(parsePhoneReply(f, 10, ack, est), REPLY_OTHER);
  CHECK_EQ(DM_WAITS, 6);
  CHECK_EQ(PHONE_GRACE_MS, 30000);
}

TEST(waits_received_and_shift) {
  Rig g;
  int ci = g.conv(1);
  g.w.received(ci, 555, "Bob", "hello @[Cara]");
  ConvRec r;
  CHECK(g.st.read(ci, 0, r));
  CHECK_EQ(r.ts, 555);
  CHECK_EQ(r.status, MS_IN);
  CHECK_EQ(r.out, 0);
  CHECK_STR(r.sender, "Bob");
  CHECK_STR(r.text, "hello @[Cara]");  // (kept as written; shown plain)
  CHECK_STR(g.st.convs()[ci].last, "Bob: hello @Cara");
  g.w.received(ci, 556, nullptr, "x");
  CHECK(g.st.read(ci, 1, r));
  CHECK_STR(r.sender, "");
  // a DM waiting on record 1, the echo on record 50: a trim moves them (or drops them)
  ConvRec m = MessageWaits::sending(600, "ours");
  CHECK(g.w.sendDirect(ci, m));
  CHECK_EQ(g.w.pending(0).recno, 2);
  for (int i = 3; i < 50; i++) g.w.received(ci, 600 + i, "", "m");
  ConvRec e = MessageWaits::sending(700, "to the channel");
  CHECK_EQ(g.w.channelSent(ci, e, true), 50);
  CHECK_EQ(g.w.echoConv(), ci);
  for (int i = 51; i < 120; i++) g.w.received(ci, 600 + i, "", "m");
  g.w.received(ci, 999, "", "the 121st");  // drop 21
  CHECK(!g.w.pending(0).used);             // (record 2: gone)
  CHECK_EQ(g.w.echoRec(), 29);
  CHECK_EQ(g.w.echoConv(), ci);
  for (int i = 0; i < 29; i++) g.w.received(ci, 1000 + i, "", "m");  // (trimmed at 121 again, drop 21: echo at 8)
  CHECK_EQ(g.st.convs()[ci].count, 108);
  CHECK_EQ(g.w.echoRec(), 8);
  for (int i = 0; i < 21; i++) g.w.received(ci, 2000 + i, "", "m");
  CHECK_EQ(g.w.echoConv(), -1);           // (moved below 0: given up)
}

TEST(waits_dm_send) {
  Rig g;
  int ci = g.conv(1);
  g.fs.clock = 5000;
  g.h.est = 3000;
  ConvRec r = MessageWaits::sending(42, "hello");
  CHECK_EQ(r.out, 1);
  CHECK_EQ(r.status, MS_SENDING);
  CHECK_EQ(r.ts, 42);
  g.fs.log.clear();
  int opens0 = g.fs.opens;
  CHECK(g.w.sendDirect(ci, r));
  CHECK_STR(g.h.log.c_str(), "contact\nsend\n");
  CHECK(g.fs.log.find("contact") < g.fs.log.find("open /vm/d010203040506 w"));  // (looked up first)
  CHECK(g.fs.log.find("open /vm/d010203040506 w") < g.fs.log.find("open /vm/d010203040506 r+"));  // kept, then its status
  CHECK_EQ(g.fs.opens, opens0 + 3);  // (+ check's look for its file)
  const PendingDM& p = g.w.pending(0);
  CHECK(p.used);
  CHECK(!p.phone);
  CHECK_EQ(p.ci, ci);
  CHECK_EQ(p.recno, 0);
  CHECK_EQ(p.ts, 42);
  CHECK_EQ(p.attempt, 0);
  CHECK_EQ(p.acks[0], 0x100);
  CHECK_EQ(p.due, 5000 + 20 + 23 + 7 + 3000 + 2000);  // (the clock after the send: the board's)
  CHECK_EQ(r.status, MS_SENT);
  CHECK_EQ(g.fs.rec(g.path(ci), 0).status, MS_SENT);
  // no estimate: 10 s
  g.h.est = 0;
  ConvRec r2 = MessageWaits::sending(43, "again");
  CHECK(g.w.sendDirect(ci, r2));
  CHECK_EQ(g.w.pending(1).due, 5073 + 23 + 7 + 10000 + 2000);
  // it didn't go: "not sent", nothing waits
  g.h.send_ok = false;
  ConvRec r3 = MessageWaits::sending(44, "x");
  CHECK(!g.w.sendDirect(ci, r3));
  CHECK_EQ(r3.status, MS_FAILED);
  CHECK(!g.w.pending(2).used);
  CHECK_EQ(g.fs.rec(g.path(ci), 2).status, MS_FAILED);
  // no contact: not tried at all
  g.h.send_ok = true;
  g.h.contact = false;
  int sends = g.h.sends;
  ConvRec r4 = MessageWaits::sending(45, "x");
  CHECK(!g.w.sendDirect(ci, r4));
  CHECK_EQ(g.h.sends, sends);
  // the record couldn't be kept: not sent, nothing written
  g.h.contact = true;
  g.fs.fail_open = 0;
  int opens = g.fs.opens;
  ConvRec r5 = MessageWaits::sending(46, "x");
  CHECK(!g.w.sendDirect(ci, r5));
  CHECK_EQ(g.h.sends, sends);
  CHECK_EQ(g.fs.opens, opens + 1);
  // which attempt is flooded: the last
  CHECK(!MessageWaits::flooded(0));
  CHECK(!MessageWaits::flooded(1));
  CHECK(MessageWaits::flooded(2));
  CHECK(!MessageWaits::flooded(3));
  PendingDM q = {};
  q.attempt = 5;
  MessageWaits::attemptSent(q, 77, 0, 0xFFFFF000u);  // (the phone's beyond 3: wrapping)
  CHECK_EQ(q.acks[1], 77);
  CHECK_EQ(q.due, (uint32_t)(0xFFFFF000u + 12000));
}

TEST(waits_slots_full) {
  Rig g;
  int ci = g.conv(1);
  uint32_t ests[6] = {9000, 4000, 7000, 1000, 8000, 6000};
  for (int i = 0; i < 6; i++) {
    g.h.est = ests[i];
    ConvRec r = MessageWaits::sending(100 + i, "m");
    CHECK(g.w.sendDirect(ci, r));
  }
  for (int i = 0; i < 6; i++) CHECK(g.w.pending(i).used);
  // all six waiting: the one due soonest (slot 3) gives up its place
  g.h.est = 500;
  ConvRec r = MessageWaits::sending(200, "m");
  CHECK(g.w.sendDirect(ci, r));
  CHECK_EQ(g.w.pending(3).ts, 200);
  CHECK_EQ(g.w.pending(3).recno, 6);
  // quirk (kept): by the raw value, not wrap-aware
  Rig g2;
  int cj = g2.conv(2);
  g2.fs.clock = 0xFFFFF000u;
  for (int i = 0; i < 6; i++) {
    g2.h.est = i == 4 ? 9000 : 1000;  // slot 4's due passes the wrap: the smallest number
    ConvRec m = MessageWaits::sending(10 + i, "m");
    g2.w.sendDirect(cj, m);
  }
  ConvRec m = MessageWaits::sending(99, "m");
  g2.w.sendDirect(cj, m);
  CHECK_EQ(g2.w.pending(4).ts, 99);
  // a send that doesn't go still clears the slot it took
  Rig g3;
  int ck = g3.conv(3);
  for (int i = 0; i < 6; i++) { ConvRec q = MessageWaits::sending(10 + i, "m"); g3.w.sendDirect(ck, q); }
  g3.h.send_ok = false;
  uint32_t soonest = g3.w.pending(0).due;
  ConvRec q = MessageWaits::sending(50, "m");
  CHECK(!g3.w.sendDirect(ck, q));
  CHECK(!g3.w.pending(0).used);
  CHECK(g3.w.pending(0).due != soonest);
}

TEST(waits_ack) {
  Rig g;
  int ci = g.conv(1);
  ConvRec r = MessageWaits::sending(10, "m");
  g.w.sendDirect(ci, r);          // ack 0x100
  ConvRec r2 = MessageWaits::sending(11, "m");
  g.w.sendDirect(ci, r2);         // ack 0x101
  int c = -5;
  CHECK(!g.w.ack(0x999, c));
  CHECK_EQ(c, -5);
  CHECK(!g.w.ack(0, c));          // (0: never an ack)
  CHECK(g.w.ack(0x101, c));
  CHECK_EQ(c, ci);
  CHECK(!g.w.pending(1).used);
  CHECK_EQ(g.fs.rec(g.path(ci), 1).status, MS_DELIVERED);
  CHECK(!g.w.ack(0x101, c));      // (once)
  // a late ack for an earlier attempt still counts
  g.fs.clock = g.w.pending(0).due;
  g.w.loop(g.fs.clock);           // attempt 1: ack 0x102
  CHECK_EQ(g.w.pending(0).attempt, 1);
  CHECK(g.w.ack(0x100, c));
  ConvRec back = g.fs.rec(g.path(ci), 0);
  CHECK_EQ(back.status, MS_DELIVERED);
  CHECK_EQ(back.attempt, 1);
  // an ack with no zero in its wait is checked against all four
  PendingDM q = {};
  q.attempt = 3;
  MessageWaits::attemptSent(q, 5, 0, 0);
  CHECK_EQ(q.acks[3], 5);
}

TEST(waits_loop_retry) {
  Rig g;
  int ci = g.conv(1);
  g.fs.clock = 1000;
  g.h.est = 4000;
  ConvRec r = MessageWaits::sending(10, "hello");
  g.w.sendDirect(ci, r);
  uint32_t due = g.w.pending(0).due;
  CHECK_EQ(due, 1000 + 20 + 20 + 3 + 7 + 4000 + 2000);  // (check, append)
  CHECK_EQ(g.w.loop(due - 1), 0);  // not yet
  CHECK_EQ(g.h.sends, 1);
  int opens = g.fs.opens;
  CHECK_EQ(g.w.loop(due), 0);      // due: attempt 1 (the record read from memory? no cache: the file)
  CHECK_EQ(g.h.sends, 2);
  CHECK_EQ(g.h.sent_attempt[1], 1);
  CHECK_EQ(g.w.pending(0).attempt, 1);
  CHECK_EQ(g.fs.rec(g.path(ci), 0).attempt, 1);
  CHECK_EQ(g.fs.opens, opens + 2);  // read, write
  // the next one can't go now: soon again (2 s)
  g.h.send_ok = false;
  uint32_t d2 = g.w.pending(0).due;
  g.w.loop(d2 + 5);
  CHECK_EQ(g.w.pending(0).attempt, 2);
  CHECK_EQ(g.w.pending(0).due, d2 + 5 + 2000);
  g.h.send_ok = true;
  g.w.loop(d2 + 5 + 2000);         // attempt 3 isn't made: "no reply"
  CHECK_EQ(g.h.sends, 3);
  CHECK(!g.w.pending(0).used);
  CHECK_EQ(g.fs.rec(g.path(ci), 0).status, MS_NO_REPLY);
  CHECK_EQ(g.fs.rec(g.path(ci), 0).attempt, 2);
  // the contact gone: "no reply" at once
  ConvRec r2 = MessageWaits::sending(11, "x");
  g.w.sendDirect(ci, r2);
  g.h.contact = false;
  uint64_t ch = g.w.loop(g.w.pending(0).due);
  CHECK_EQ(ch, (uint64_t)1 << ci);
  CHECK_EQ(g.fs.rec(g.path(ci), 1).status, MS_NO_REPLY);
  // its record unreadable: given up quietly
  g.h.contact = true;
  ConvRec r3 = MessageWaits::sending(12, "x");
  g.w.sendDirect(ci, r3);
  g.fs.files.erase(g.path(ci));
  CHECK_EQ(g.w.loop(g.w.pending(0).due + 100000), 0);
  CHECK(!g.w.pending(0).used);
  // millis() wrapping: due just past the wrap
  Rig g2;
  int cj = g2.conv(2);
  g2.fs.clock = 0xFFFFE000u;
  g2.h.est = 9000;
  ConvRec m = MessageWaits::sending(1, "x");
  g2.w.sendDirect(cj, m);
  uint32_t dw = g2.w.pending(0).due;
  CHECK(dw < 0x10000);
  g2.w.loop(0xFFFFFFF0u);
  CHECK_EQ(g2.w.pending(0).attempt, 0);
  g2.w.loop(dw - 1);
  CHECK_EQ(g2.w.pending(0).attempt, 0);
  g2.w.loop(dw);
  CHECK_EQ(g2.w.pending(0).attempt, 1);
}

// a conversation given up for a new one (all 40 used): nothing of ours points at its slot any more
// (2026-12-20: a DM's wait there used to retry the NEW conversation's record, to its contact)
TEST(waits_evicted_let_go) {
  Rig g;
  int a = g.conv(1);
  ConvRec r = MessageWaits::sending(10, "to Ann");  // (the least recent: goes first)
  CHECK(g.w.sendDirect(a, r));                      // ack 0x100
  int ch = g.conv(0x50, true);
  ConvRec c = MessageWaits::sending(11, "to #tea");
  g.w.channelSent(ch, c, true);                     // (its repeats followed)
  CHECK_EQ(g.w.echoConv(), ch);
  for (int i = 0; i < CONV_MAX - 2; i++) g.w.received(g.conv((uint8_t)(0x60 + i)), 1000 + i, "", "hi");  // (all 40 used)
  CHECK(g.w.pending(0).used);                       // (no wait call since: not yet let go)
  uint8_t kb[6];
  key6(kb, 2);
  int b = g.st.find(false, kb, "Bob", true);        // full: Ann's goes (ts 10)
  CHECK_EQ(b, a);
  g.w.received(b, 2000, "", "Bob's own words");     // its record 0, where Ann's DM was
  CHECK(!g.w.pending(0).used);
  int sends = g.h.sends;
  CHECK_EQ(g.w.loop(g.fs.clock + 100000), 0);       // nothing retried
  CHECK_EQ(g.h.sends, sends);
  int ci = -5;
  CHECK(!g.w.ack(0x100, ci));                       // a late ack for Ann: none of ours now
  CHECK_EQ(g.fs.rec(g.path(b), 0).status, MS_IN);
  CHECK_EQ(g.fs.records(g.path(b)), 1);
  // the channel's repeats: let go (the board told), when its slot goes
  int cancels = g.h.cancels;
  uint8_t kc[6];
  key6(kc, 3);
  int d = g.st.find(false, kc, "Cat", true);
  CHECK_EQ(d, ch);
  g.h.echo_ready = true;
  g.h.echo_n = 4;
  g.w.loop(g.fs.clock);
  CHECK_EQ(g.w.echoConv(), -1);
  CHECK_EQ(g.h.cancels, cancels);                   // (not cancelled: the next follow starts fresh)
  CHECK(g.h.echo_ready);                            // (not read for it)
  // a phone's DM whose reply hasn't come: its conversation goes, the reply then changes nothing
  Rig p;
  uint8_t f[64];
  uint8_t ka[6];
  key6(ka, 1);
  int fl = dmFrame(f, 0, 5, ka, "from the phone");
  int pa = p.w.phoneFrame(f, fl, true);
  CHECK(pa >= 0);
  CHECK(p.w.phone().waiting);
  for (int i = 0; i < CONV_MAX - 1; i++) { int k = p.conv((uint8_t)(0x60 + i)); p.w.received(k, 1000 + i, "", "hi"); }
  int pb = p.st.find(false, kb, "Bob", true);
  CHECK_EQ(pb, pa);
  p.w.received(pb, 2000, "", "Bob's");
  CHECK(!p.w.phone().waiting);
  fl = sentFrame(f, 0x777, 3000);
  CHECK_EQ(p.w.phoneFrame(f, fl, false), -1);
  CHECK_EQ(p.fs.rec(p.path(pb), 0).status, MS_IN);
  CHECK(!p.w.ack(0x777, ci));
}

TEST(waits_phone_dm_watched_never_sent) {
  Rig g;
  uint8_t f[200], key[6];
  key6(key, 1);
  g.fs.clock = 2000;
  int len = dmFrame(f, 0, 777, key, "from the phone");
  int ci = g.w.phoneFrame(f, len, true);
  CHECK(ci >= 0);
  if (ci < 0) return;
  CHECK_EQ(g.h.sends, 0);
  ConvRec r = g.fs.rec(g.path(ci), 0);
  CHECK_EQ(r.out, 2);
  CHECK_EQ(r.status, MS_SENDING);
  CHECK_EQ(r.ts, 777);
  CHECK_STR(r.text, "from the phone");
  const PendingDM& p = g.w.pending(0);
  CHECK(p.used && p.phone);
  CHECK_EQ(p.due, g.fs.clock + 60000);
  CHECK(g.w.phone().waiting);
  // MeshCore's reply: the ack, and a while longer than its estimate (the clock read after the
  // record's read: its open)
  uint32_t c0 = g.fs.clock;
  len = sentFrame(f, 0x4444, 5000);
  CHECK_EQ(g.w.phoneFrame(f, len, false), ci);
  CHECK_EQ(p.acks[0], 0x4444);
  CHECK_EQ(p.due, c0 + 20 + 5000 + 30000);
  CHECK_EQ(g.fs.rec(g.path(ci), 0).status, MS_SENT);
  CHECK(!g.w.phone().waiting);
  // due, the contact known, attempts left: never sent from here, "no reply"
  g.w.loop(p.due);
  CHECK_EQ(g.h.sends, 0);
  CHECK(!g.w.pending(0).used);
  CHECK_EQ(g.fs.rec(g.path(ci), 0).status, MS_NO_REPLY);
  // the app's retry (same time, attempt up) after the wait ended: the same record
  len = dmFrame(f, 1, 777, key, "from the phone");
  int records = g.fs.records(g.path(ci));
  CHECK_EQ(g.w.phoneFrame(f, len, true), ci);
  CHECK_EQ(g.fs.records(g.path(ci)), records);
  CHECK_EQ(g.fs.rec(g.path(ci), 0).status, MS_SENDING);
  CHECK_EQ(g.fs.rec(g.path(ci), 0).attempt, 1);
  // its retry while still watched: only its attempt noted, nothing written
  int opens = g.fs.opens;
  len = dmFrame(f, 2, 777, key, "from the phone");
  CHECK_EQ(g.w.phoneFrame(f, len, true), -1);
  CHECK_EQ(g.fs.opens, opens);
  CHECK_EQ(g.w.pending(0).attempt, 2);
  CHECK(g.w.phone().waiting);
  len = sentFrame(f, 0x5555, 0);
  c0 = g.fs.clock;
  g.w.phoneFrame(f, len, false);
  CHECK_EQ(g.w.pending(0).acks[2], 0x5555);
  CHECK_EQ(g.w.pending(0).due, c0 + 20 + 10000 + 30000);
  int c;
  CHECK_EQ(g.fs.rec(g.path(ci), 0).attempt, 1);
  CHECK(g.w.ack(0x5555, c));
  CHECK_EQ(g.fs.rec(g.path(ci), 0).status, MS_DELIVERED);
  CHECK_EQ(g.fs.rec(g.path(ci), 0).attempt, 2);  // (the attempt that got there)
  CHECK_EQ(g.h.sends, 0);
  // not a contact: not kept
  uint8_t stranger[6] = {0x90, 1, 2, 3, 4, 5};
  len = dmFrame(f, 0, 1, stranger, "x");
  CHECK_EQ(g.w.phoneFrame(f, len, true), -1);
  // an error reply: "not sent" (a delivered one stays delivered)
  len = dmFrame(f, 0, 900, key, "y");
  g.w.phoneFrame(f, len, true);
  f[0] = 1;
  CHECK_EQ(g.w.phoneFrame(f, 2, false), ci);
  CHECK_EQ(g.fs.rec(g.path(ci), 1).status, MS_FAILED);
  CHECK(!g.w.pending(0).used);
  CHECK_EQ(g.h.sends, 0);
}

TEST(waits_phone_reply_keeps_delivered) {
  // a record already delivered stays so, whatever MeshCore's reply says
  Rig g;
  uint8_t f[200], key[6];
  key6(key, 1);
  for (int reply = 0; reply < 2; reply++) {
    int len = dmFrame(f, 0, 100 + reply, key, "x");
    int ci = g.w.phoneFrame(f, len, true);
    CHECK(ci >= 0);
    if (ci < 0) return;
    int recno = g.w.phone().recno;
    ConvRec r;
    CHECK(g.st.read(ci, recno, r));
    r.status = MS_DELIVERED;
    g.st.write(ci, recno, r);
    if (reply == 0) len = sentFrame(f, 9, 9);
    else { f[0] = 1; len = 2; }
    CHECK_EQ(g.w.phoneFrame(f, len, false), ci);
    CHECK_EQ(g.fs.rec(g.path(ci), recno).status, MS_DELIVERED);
  }
  // and one not: sent / not sent
  for (int reply = 0; reply < 2; reply++) {
    int len = dmFrame(f, 0, 200 + reply, key, "y");
    int ci = g.w.phoneFrame(f, len, true);
    CHECK(ci >= 0);
    if (ci < 0) return;
    int recno = g.w.phone().recno;
    if (reply == 0) len = sentFrame(f, 9, 9);
    else { f[0] = 1; len = 2; }
    g.w.phoneFrame(f, len, false);
    CHECK_EQ(g.fs.rec(g.path(ci), recno).status, reply == 0 ? MS_SENT : MS_FAILED);
  }
}

TEST(waits_phone_dm_its_record) {
  // the app's retry of one no longer watched: its record found among the last 8 (ours from the
  // phone, the same time), else kept as a new one
  uint8_t f[200], key[6];
  key6(key, 1);
  for (int between = 6; between <= 8; between++) {
    Rig g;
    int len = dmFrame(f, 0, 4242, key, "hello");
    int ci = g.w.phoneFrame(f, len, true);
    CHECK(ci >= 0);
    if (ci < 0) return;
    g.w.loop(g.w.pending(0).due);  // ("no reply")
    CHECK(!g.w.pending(0).used);
    for (int i = 0; i < between; i++) g.w.received(ci, i == 0 ? 4242 : 10 + i, "Ann", "theirs");  // (one at the same time, received)
    len = dmFrame(f, 1, 4242, key, "hello");
    CHECK_EQ(g.w.phoneFrame(f, len, true), ci);
    int n = g.fs.records(g.path(ci));
    if (between < 8) {
      CHECK_EQ(n, 1 + between);
      CHECK_EQ(g.fs.rec(g.path(ci), 0).attempt, 1);
      CHECK_EQ(g.fs.rec(g.path(ci), 1).out, 0);  // (the received one at the same time: left alone)
      CHECK_EQ(g.w.pending(0).recno, 0);
    } else {
      CHECK_EQ(n, 2 + between);
      CHECK_EQ(g.fs.rec(g.path(ci), n - 1).attempt, 1);
      CHECK_EQ(g.fs.rec(g.path(ci), 0).status, MS_NO_REPLY);
      CHECK_EQ(g.w.pending(0).recno, n - 1);
    }
  }
  // another message (another time) while one's watched: its own record and wait
  Rig g;
  int len = dmFrame(f, 0, 100, key, "one");
  int ci = g.w.phoneFrame(f, len, true);
  CHECK(ci >= 0);
  if (ci < 0) return;
  len = dmFrame(f, 0, 101, key, "two");
  CHECK_EQ(g.w.phoneFrame(f, len, true), ci);
  CHECK_EQ(g.fs.records(g.path(ci)), 2);
  CHECK(g.w.pending(1).used);
  CHECK_EQ(g.w.pending(1).ts, 101);
  CHECK_EQ(g.w.pending(0).attempt, 0);
}

TEST(waits_phone_reply) {
  Rig g;
  uint8_t f[200], key[6];
  key6(key, 1);
  f[0] = 6;
  CHECK_EQ(g.w.phoneFrame(f, 10, false), -1);  // nothing sent: nothing waits for a reply
  CHECK_EQ(g.fs.opens, 0);
  int len = dmFrame(f, 0, 5, key, "x");
  int ci = g.w.phoneFrame(f, len, true);
  CHECK(ci >= 0);
  if (ci < 0) return;
  // the next frame's the reply, whatever it is: the record read first (one open), then the frame
  int opens = g.fs.opens;
  f[0] = 9;
  CHECK_EQ(g.w.phoneFrame(f, 3, false), -1);
  CHECK_EQ(g.fs.opens, opens + 1);
  CHECK(!g.w.phone().waiting);
  len = sentFrame(f, 1, 1);
  CHECK_EQ(g.w.phoneFrame(f, len, false), -1);  // (too late)
  CHECK_EQ(g.fs.rec(g.path(ci), 0).status, MS_SENDING);
  // a frame from the phone that's neither ends the wait too
  len = dmFrame(f, 0, 6, key, "z");
  g.w.phoneFrame(f, len, true);
  f[0] = 22;
  g.w.phoneFrame(f, 5, true);
  CHECK(!g.w.phone().waiting);
}

TEST(waits_phone_channel) {
  Rig g;
  uint8_t f[200];
  int len = chanFrame(f, 1, 50, "hi all");
  int ci = g.w.phoneFrame(f, len, true);
  CHECK(ci >= 0);
  if (ci < 0) return;
  CHECK_EQ(g.st.convs()[ci].chan, 1);
  CHECK_STR(g.st.convs()[ci].title, "#tea");
  CHECK_EQ(g.h.follows, 1);
  CHECK_EQ(g.w.echoConv(), ci);
  CHECK_EQ(g.w.echoRec(), 0);
  ConvRec r = g.fs.rec(g.path(ci), 0);
  CHECK_EQ(r.out, 2);
  CHECK_EQ(r.status, MS_SENT);
  CHECK(g.w.phone().chan);
  f[0] = 1;  // MeshCore: it didn't go
  CHECK_EQ(g.w.phoneFrame(f, 2, false), ci);
  CHECK_EQ(g.h.cancels, 1);
  CHECK_EQ(g.w.echoConv(), -1);
  CHECK_EQ(g.fs.rec(g.path(ci), 0).status, MS_FAILED);
  // the sent reply means nothing for a channel message
  len = chanFrame(f, 1, 51, "again");
  g.w.phoneFrame(f, len, true);
  len = sentFrame(f, 7, 7);
  CHECK_EQ(g.w.phoneFrame(f, len, false), -1);
  CHECK_EQ(g.w.echoConv(), ci);
  // an unnamed channel, one that isn't there: not kept
  len = chanFrame(f, 3, 52, "x");
  CHECK_EQ(g.w.phoneFrame(f, len, true), -1);
  len = chanFrame(f, 9, 52, "x");
  CHECK_EQ(g.w.phoneFrame(f, len, true), -1);
  CHECK_EQ(g.h.follows, 2);
  // the record couldn't be kept: the repeats not followed
  g.fs.fail_open = 1;  // (check's look, then the "w")
  len = chanFrame(f, 2, 53, "x");
  CHECK_EQ(g.w.phoneFrame(f, len, true), -1);
  CHECK_EQ(g.h.follows, 2);
}

TEST(waits_channel_and_echo) {
  Rig g;
  int ci = g.conv(1, true);
  ConvRec r = MessageWaits::sending(10, "to all");
  CHECK_EQ(g.w.channelSent(ci, r, false), 0);
  CHECK_EQ(r.status, MS_FAILED);
  CHECK_EQ(g.w.echoConv(), -1);
  ConvRec r2 = MessageWaits::sending(11, "to all");
  CHECK_EQ(g.w.channelSent(ci, r2, true), 1);
  CHECK_EQ(g.fs.rec(g.path(ci), 1).status, MS_SENT);
  CHECK_EQ(g.w.echoConv(), ci);
  CHECK_EQ(g.w.loop(0), 0);  // no result yet
  g.h.echo_ready = true;
  g.h.echo_n = 3;
  CHECK_EQ(g.w.loop(0), (uint64_t)1 << ci);
  CHECK_EQ(g.fs.rec(g.path(ci), 1).heard, 3);
  CHECK_EQ(g.w.echoConv(), -1);
  // its result with the record gone: the marker cleared all the same
  ConvRec r3 = MessageWaits::sending(12, "x");
  g.w.channelSent(ci, r3, true);
  g.fs.files.erase(g.path(ci));
  g.h.echo_ready = true;
  CHECK_EQ(g.w.loop(0), (uint64_t)1 << ci);
  CHECK_EQ(g.w.echoConv(), -1);
}
