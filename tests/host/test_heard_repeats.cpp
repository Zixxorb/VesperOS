// src/vesper/HeardRepeats: our channel messages' repeats, and when one is sent again (Resend).
#include "check.h"
#include "HeardRepeats.h"

using namespace vesper;

// The board's side: the radio's airtime (per byte, so a message's own length counts) and the
// resend, which logs what it was asked to send and answers as told.
static uint32_t g_air_per_byte = 10;
static int g_air_calls = 0;
static uint32_t airtime(int len) { g_air_calls++; return g_air_per_byte * (uint32_t)len; }

static HeardRepeats::Resend g_answer = HeardRepeats::RESENT;
static int g_asked = 0;  // resends asked for (whatever the answer)
static uint8_t g_asked_bytes[ECHO_MAX_BYTES];
static int g_asked_len = 0;
static HeardRepeats::Resend resend(const uint8_t* bytes, int len) {
  g_asked++;
  memcpy(g_asked_bytes, bytes, len);
  g_asked_len = len;
  return g_answer;
}
static void reset() { g_air_per_byte = 10; g_air_calls = 0; g_answer = HeardRepeats::RESENT; g_asked = 0; g_asked_len = 0; }

// a made-up message: its hash and bytes from an id
struct Msg {
  uint8_t hash[ECHO_HASH_SIZE];
  uint8_t bytes[ECHO_MAX_BYTES];
  int len;
  explicit Msg(uint8_t id, int n = 40) : len(n) {
    for (int i = 0; i < ECHO_HASH_SIZE; i++) hash[i] = (uint8_t)(id * 31 + i);
    for (int i = 0; i < ECHO_MAX_BYTES; i++) bytes[i] = (uint8_t)(id + i * 7);
    bytes[0] = id;
  }
  uint32_t wait() const { return ECHO_WAIT_MS + 3 * g_air_per_byte * len; }  // listening for a repeat
};

TEST(heard_repeats_constants) {
  CHECK_EQ(ECHO_N, 4);
  CHECK_EQ(ECHO_WAIT_MS, 6000);
  CHECK_EQ(ECHO_KEEP_MS, 60000);
  CHECK_EQ(ECHO_TAG_BOT, 1);  // (the T-Deck's messages: 2, ui_messages.inc)
  CHECK_EQ(NUM_RESEND, 4);    // Settings > Resend: Off, 1x, 2x, 3x (its saved value indexes these)
  CHECK_EQ(sizeof(RESEND_TRIES), NUM_RESEND);
  for (int i = 0; i < NUM_RESEND; i++) CHECK_EQ(RESEND_TRIES[i], i);
  CHECK_EQ(ECHO_HASH_SIZE, 8);
  CHECK_EQ(ECHO_MAX_BYTES, 255);
  CHECK_EQ(ECHO_TAGS_MAX, 3);
}

TEST(heard_repeats_ours_and_repeats) {
  reset();
  HeardRepeats r(3);
  Msg a(1), b(2);
  CHECK(!r.following());
  r.onSent(b.hash, 2, b.bytes, b.len, 900);  // passing someone else's on: not ours
  r.onSent(b.hash, 1, b.bytes, b.len, 900);
  CHECK(!r.following());
  r.tagNext(ECHO_TAG_BOT);
  r.onSent(a.hash, 0, a.bytes, a.len, 1000);
  CHECK(r.following());
  r.onHeard(a.hash, 1, 1500);  // a repeater passed it on
  r.onHeard(a.hash, 0, 1600);  // heard straight from us (no hop): not a repeat
  r.onHeard(b.hash, 3, 1700);  // someone else's
  r.onHeard(a.hash, 4, 1800);
  CHECK_EQ(r.heardCount(), 2);
  uint8_t echoes = 0, tries = 9;
  r.loop(1000 + a.wait() - 1, 3, airtime, resend);
  CHECK(!r.takeResult(ECHO_TAG_BOT, echoes, tries));  // still listening
  r.loop(1000 + a.wait(), 3, airtime, resend);
  CHECK_EQ(g_asked, 0);  // repeated: never sent again
  CHECK(r.takeResult(ECHO_TAG_BOT, echoes, tries));
  CHECK_EQ(echoes, 2);
  CHECK_EQ(tries, 0);
  CHECK(!r.takeResult(ECHO_TAG_BOT, echoes, tries));  // (once)
  CHECK(r.following());  // (done, still followed: its repeats count)
  // repeats still counted after it's done, for a minute after it went out
  r.onHeard(a.hash, 1, 1000 + ECHO_KEEP_MS - 1);
  CHECK_EQ(r.heardCount(), 3);
  r.onHeard(a.hash, 1, 1000 + ECHO_KEEP_MS);
  CHECK_EQ(r.heardCount(), 3);
  // a hop count of 2 or more counts the same as 1
  Msg c(3);
  r.onSent(c.hash, 0, c.bytes, c.len, 70000);
  r.onHeard(c.hash, 63, 70001);
  CHECK_EQ(r.heardCount(), 4);
  // the whole hash must match: the last byte too
  Msg near(3);
  near.hash[ECHO_HASH_SIZE - 1] ^= 1;
  r.onHeard(near.hash, 1, 70002);
  CHECK_EQ(r.heardCount(), 4);
  // no airtime asked for a done one
  g_air_calls = 0;
  r.loop(70002, 3, airtime, resend);
  CHECK_EQ(g_air_calls, 1);  // (c only)
}

TEST(heard_repeats_resend_timing) {
  reset();
  HeardRepeats r(3);
  Msg a(7, 50);
  r.tagNext(ECHO_TAG_BOT);
  uint32_t t0 = 5000;
  r.onSent(a.hash, 0, a.bytes, a.len, t0);
  r.loop(t0 + a.wait() - 1, 2, airtime, resend);
  CHECK_EQ(g_asked, 0);
  r.loop(t0 + a.wait(), 2, airtime, resend);  // no repeat heard in time: sent again
  CHECK_EQ(g_asked, 1);
  CHECK_EQ(r.resentCount(), 1);
  CHECK_EQ(g_asked_len, a.len);
  CHECK(memcmp(g_asked_bytes, a.bytes, a.len) == 0);  // byte for byte
  // queued, not gone out yet: no second one, however long it waits
  r.loop(t0 + a.wait() + 20000, 2, airtime, resend);
  CHECK_EQ(g_asked, 1);
  // it went out (the radio sends the same bytes): the wait starts again from then
  uint32_t t1 = t0 + a.wait() + 25000;
  r.onSent(a.hash, 0, a.bytes, a.len, t1);
  r.loop(t1 + a.wait() - 1, 2, airtime, resend);
  CHECK_EQ(g_asked, 1);
  r.loop(t1 + a.wait(), 2, airtime, resend);
  CHECK_EQ(g_asked, 2);
  uint32_t t2 = t1 + a.wait() + 10;
  r.onSent(a.hash, 0, a.bytes, a.len, t2);
  // two tries made: Resend 2x is done
  uint8_t echoes = 9, tries = 9;
  r.loop(t2 + a.wait() - 1, 2, airtime, resend);
  CHECK(!r.takeResult(ECHO_TAG_BOT, echoes, tries));
  r.loop(t2 + a.wait(), 2, airtime, resend);
  CHECK_EQ(g_asked, 2);
  CHECK(r.takeResult(ECHO_TAG_BOT, echoes, tries));
  CHECK_EQ(echoes, 0);
  CHECK_EQ(tries, 2);
  r.loop(t2 + 10 * a.wait(), 3, airtime, resend);  // (done: a bigger Resend later changes nothing)
  CHECK_EQ(g_asked, 2);
  CHECK_EQ(r.resentCount(), 2);
}

TEST(heard_repeats_resend_off_and_repeated) {
  reset();
  HeardRepeats r(3);
  Msg a(1), b(2);
  r.tagNext(ECHO_TAG_BOT);
  r.onSent(a.hash, 0, a.bytes, a.len, 100);
  r.loop(100 + a.wait(), 0, airtime, resend);  // Resend off
  CHECK_EQ(g_asked, 0);
  uint8_t echoes = 9, tries = 9;
  CHECK(r.takeResult(ECHO_TAG_BOT, echoes, tries));
  CHECK_EQ(echoes, 0);
  CHECK_EQ(tries, 0);
  // a repeat heard after one resend: no more
  r.tagNext(ECHO_TAG_BOT);
  r.onSent(b.hash, 0, b.bytes, b.len, 200);
  r.loop(200 + b.wait(), 3, airtime, resend);
  CHECK_EQ(g_asked, 1);
  r.onSent(b.hash, 0, b.bytes, b.len, 30000);
  r.onHeard(b.hash, 1, 30100);
  r.loop(30000 + b.wait(), 3, airtime, resend);
  CHECK_EQ(g_asked, 1);
  CHECK(r.takeResult(ECHO_TAG_BOT, echoes, tries));
  CHECK_EQ(echoes, 1);
  CHECK_EQ(tries, 1);
}

TEST(heard_repeats_resend_given_up) {
  reset();
  HeardRepeats r(3);
  Msg a(1);
  r.tagNext(ECHO_TAG_BOT);
  r.onSent(a.hash, 0, a.bytes, a.len, 1000);
  uint32_t t = 1000 + a.wait();
  r.loop(t, 3, airtime, resend);
  CHECK_EQ(g_asked, 1);
  uint8_t echoes = 9, tries = 9;
  r.loop(t + 30000, 3, airtime, resend);  // a resend that never went out: 30 s, then given up
  CHECK(!r.takeResult(ECHO_TAG_BOT, echoes, tries));
  r.loop(t + 30001, 3, airtime, resend);
  CHECK(r.takeResult(ECHO_TAG_BOT, echoes, tries));
  CHECK_EQ(tries, 1);
  CHECK_EQ(g_asked, 1);
  // it goes out after all, later: nothing more is sent
  r.onSent(a.hash, 0, a.bytes, a.len, t + 40000);
  r.loop(t + 40000 + 10 * a.wait(), 3, airtime, resend);
  CHECK_EQ(g_asked, 1);
  // (but its repeats count again, from when it went out: the done result is kept as it was)
  r.onHeard(a.hash, 1, t + 40000 + ECHO_KEEP_MS - 1);
  CHECK_EQ(r.heardCount(), 1);
}

TEST(heard_repeats_resend_pool_full) {
  reset();
  HeardRepeats r(3);
  Msg a(1), b(2);
  r.tagNext(ECHO_TAG_BOT);
  r.onSent(a.hash, 0, a.bytes, a.len, 1000);
  r.onSent(b.hash, 0, b.bytes, b.len, 1000);
  g_answer = HeardRepeats::NO_PACKET;
  uint32_t t = 1000 + a.wait();
  r.loop(t, 1, airtime, resend);  // both asked, neither went: nothing counted
  CHECK_EQ(g_asked, 2);
  CHECK_EQ(r.resentCount(), 0);
  r.loop(t + 1, 1, airtime, resend);  // asked again next time round (once each a pass)
  CHECK_EQ(g_asked, 4);
  g_answer = HeardRepeats::RESENT;
  r.loop(t + 2, 1, airtime, resend);
  CHECK_EQ(g_asked, 6);
  CHECK_EQ(r.resentCount(), 2);
  r.loop(t + 3, 1, airtime, resend);  // (now queued)
  CHECK_EQ(g_asked, 6);
  // bytes that don't decode: given up, not counted
  Msg c(3);
  r.tagNext(ECHO_TAG_BOT, 50000);
  r.onSent(c.hash, 0, c.bytes, c.len, 50000);
  g_answer = HeardRepeats::BAD_BYTES;
  r.loop(50000 + c.wait(), 1, airtime, resend);
  CHECK_EQ(g_asked, 7);
  CHECK_EQ(r.resentCount(), 2);
  uint8_t echoes = 9, tries = 9;
  CHECK(r.takeResult(ECHO_TAG_BOT, echoes, tries));
  CHECK_EQ(tries, 0);
  r.loop(50000 + 5 * c.wait(), 1, airtime, resend);
  CHECK_EQ(g_asked, 7);
}

TEST(heard_repeats_slots) {
  reset();
  HeardRepeats r(3);
  Msg m[6] = {Msg(1), Msg(2), Msg(3), Msg(4), Msg(5), Msg(6)};
  r.tagNext(ECHO_TAG_BOT);
  r.onSent(m[0].hash, 0, m[0].bytes, m[0].len, 400);  // the oldest...
  r.onSent(m[1].hash, 0, m[1].bytes, m[1].len, 100);  // (sent "earlier": the clock's value decides)
  r.onSent(m[2].hash, 0, m[2].bytes, m[2].len, 300);
  r.onSent(m[3].hash, 0, m[3].bytes, m[3].len, 300);
  r.onHeard(m[0].hash, 1, 500);
  // a fifth: the one with the lowest send time goes (m[1]), the rest stay followed
  r.onSent(m[4].hash, 0, m[4].bytes, m[4].len, 600);
  r.onHeard(m[1].hash, 1, 700);
  CHECK_EQ(r.heardCount(), 1);
  r.onHeard(m[0].hash, 1, 700);
  r.onHeard(m[2].hash, 1, 700);
  r.onHeard(m[3].hash, 1, 700);
  r.onHeard(m[4].hash, 1, 700);
  CHECK_EQ(r.heardCount(), 5);
  // a tie: the first of them goes (m[2]); then m[3]
  r.onSent(m[5].hash, 0, m[5].bytes, m[5].len, 800);
  r.onHeard(m[3].hash, 1, 900);
  CHECK_EQ(r.heardCount(), 6);
  r.onHeard(m[2].hash, 1, 900);
  CHECK_EQ(r.heardCount(), 6);
  // a tagged one pushed out before it's done: its result is published then
  uint8_t echoes = 0, tries = 9;
  CHECK(!r.takeResult(ECHO_TAG_BOT, echoes, tries));
  Msg x(9);
  r.onSent(x.hash, 0, x.bytes, x.len, 1000);  // (m[3] goes)
  CHECK(!r.takeResult(ECHO_TAG_BOT, echoes, tries));
  r.onSent(m[1].hash, 0, m[1].bytes, m[1].len, 1100);  // m[0] goes (400): its result
  CHECK(r.takeResult(ECHO_TAG_BOT, echoes, tries));
  CHECK_EQ(echoes, 2);
  CHECK_EQ(tries, 0);
  // a resend going out moves its time on, so it isn't the oldest any more
  Msg y(10), z(11);
  HeardRepeats q(3);
  q.onSent(y.hash, 0, y.bytes, y.len, 10);
  q.onSent(m[0].hash, 0, m[0].bytes, m[0].len, 20);
  q.onSent(m[1].hash, 0, m[1].bytes, m[1].len, 30);
  q.onSent(m[2].hash, 0, m[2].bytes, m[2].len, 40);
  q.onSent(y.hash, 0, y.bytes, y.len, 50);  // (y's resend went out)
  q.onSent(z.hash, 0, z.bytes, z.len, 60);  // m[0] goes, not y
  q.onHeard(y.hash, 1, 70);
  q.onHeard(m[0].hash, 1, 70);
  CHECK_EQ(q.heardCount(), 1);
}

TEST(heard_repeats_slots_millis_wrap) {
  // the oldest is the one with the lowest time value, not wrap-aware: just after millis() wraps,
  // the newest message is the one pushed out (as before the move)
  reset();
  HeardRepeats r(3);
  Msg m[5] = {Msg(1), Msg(2), Msg(3), Msg(4), Msg(5)};
  r.onSent(m[0].hash, 0, m[0].bytes, m[0].len, 0xFFFFF000u);
  r.onSent(m[1].hash, 0, m[1].bytes, m[1].len, 0xFFFFF100u);
  r.onSent(m[2].hash, 0, m[2].bytes, m[2].len, 0xFFFFF200u);
  r.onSent(m[3].hash, 0, m[3].bytes, m[3].len, 0x00000010u);
  r.onSent(m[4].hash, 0, m[4].bytes, m[4].len, 0x00000020u);
  r.onHeard(m[3].hash, 1, 0x30);
  r.onHeard(m[0].hash, 1, 0x30);
  CHECK_EQ(r.heardCount(), 1);
}

TEST(heard_repeats_unused_slots) {
  // slots not used yet (all zero) never match, even a hash of zeros
  reset();
  HeardRepeats r(3);
  Msg a(1);
  r.onSent(a.hash, 0, a.bytes, a.len, 100);
  uint8_t zero[ECHO_HASH_SIZE] = {};
  r.onHeard(zero, 1, 200);
  CHECK_EQ(r.heardCount(), 0);
  // the first free slot is used while there is one: nothing pushed out before 4 are followed
  Msg m[4] = {Msg(2), Msg(3), Msg(4), Msg(5)};
  r.onSent(m[0].hash, 0, m[0].bytes, m[0].len, 50);
  r.onSent(m[1].hash, 0, m[1].bytes, m[1].len, 40);
  r.onSent(m[2].hash, 0, m[2].bytes, m[2].len, 30);
  r.onHeard(a.hash, 1, 300);
  r.onHeard(m[0].hash, 1, 300);
  r.onHeard(m[1].hash, 1, 300);
  r.onHeard(m[2].hash, 1, 300);
  CHECK_EQ(r.heardCount(), 4);
}

TEST(heard_repeats_tags) {
  reset();
  uint8_t echoes = 0, tries = 0;
  HeardRepeats sf(2), td(3), big(9);
  // the next new message takes the tag; the one after doesn't
  Msg a(1), b(2), c(3);
  td.tagNext(2);
  td.onSent(a.hash, 0, a.bytes, a.len, 100);
  td.onSent(b.hash, 0, b.bytes, b.len, 100);
  td.loop(100 + a.wait(), 0, airtime, resend);
  CHECK(td.takeResult(2, echoes, tries));
  CHECK(!td.takeResult(2, echoes, tries));
  CHECK(!td.takeResult(0, echoes, tries));  // (untagged: never a result)
  // 2 tags (the SF32): a tag of 2 has no result
  sf.tagNext(2);
  sf.onSent(a.hash, 0, a.bytes, a.len, 100);
  sf.loop(100 + a.wait(), 0, airtime, resend);
  CHECK(!sf.takeResult(2, echoes, tries));
  sf.tagNext(1);
  sf.onSent(b.hash, 0, b.bytes, b.len, 200);
  sf.loop(200 + b.wait(), 0, airtime, resend);
  CHECK(sf.takeResult(1, echoes, tries));
  // more than ECHO_TAGS_MAX asked for: ECHO_TAGS_MAX
  big.tagNext(3);
  big.onSent(a.hash, 0, a.bytes, a.len, 100);
  big.loop(100 + a.wait(), 0, airtime, resend);
  CHECK(!big.takeResult(3, echoes, tries));
  CHECK(!big.takeResult(200, echoes, tries));
  // a fresh tag drops an old result not taken
  HeardRepeats r(3);
  r.tagNext(1);
  r.onSent(a.hash, 0, a.bytes, a.len, 100);
  r.loop(100 + a.wait(), 0, airtime, resend);
  r.tagNext(1);
  CHECK(!r.takeResult(1, echoes, tries));
  // (and another tag's result stays)
  r.onSent(b.hash, 0, b.bytes, b.len, 200);
  r.loop(200 + b.wait(), 0, airtime, resend);
  r.tagNext(2);
  CHECK(r.takeResult(1, echoes, tries));
  r.untag(2);  // (it never went)
  // a resend going out doesn't take the tag: the next new message does
  r.tagNext(1);
  r.onSent(b.hash, 0, b.bytes, b.len, 300);
  r.onSent(c.hash, 0, c.bytes, c.len, 300);
  r.loop(300 + c.wait(), 0, airtime, resend);
  CHECK(r.takeResult(1, echoes, tries));
  // passing someone else's on doesn't take it either
  Msg d(4);
  r.tagNext(1);
  r.onSent(a.hash, 3, a.bytes, a.len, 400);
  r.onSent(d.hash, 0, d.bytes, d.len, 400);
  r.loop(400 + d.wait(), 0, airtime, resend);
  CHECK(r.takeResult(1, echoes, tries));
  // only the next message takes the tag, even when it's done before the one after
  Msg f(6), g(7);
  r.tagNext(1);
  r.onSent(f.hash, 0, f.bytes, f.len, 600);
  r.onSent(g.hash, 0, g.bytes, g.len, 9000);
  r.loop(600 + f.wait(), 0, airtime, resend);
  CHECK(r.takeResult(1, echoes, tries));
  r.loop(9000 + g.wait(), 0, airtime, resend);
  CHECK(!r.takeResult(1, echoes, tries));
  // a done one pushed out later doesn't publish its result again
  r.tagNext(2);
  Msg h(8);
  r.onSent(h.hash, 0, h.bytes, h.len, 20000);
  r.loop(20000 + h.wait(), 0, airtime, resend);
  CHECK(r.takeResult(2, echoes, tries));
  for (int i = 0; i < ECHO_N; i++) { Msg n(20 + i); r.onSent(n.hash, 0, n.bytes, n.len, 30000 + i); }
  CHECK(!r.takeResult(2, echoes, tries));
  // the result is a copy: repeats heard after it was done don't change it
  Msg e(5);
  r.tagNext(1);
  r.onSent(e.hash, 0, e.bytes, e.len, 500);
  r.onHeard(e.hash, 1, 501);
  r.loop(500 + e.wait(), 0, airtime, resend);
  r.onHeard(e.hash, 1, 502 + e.wait());
  CHECK(r.takeResult(1, echoes, tries));
  CHECK_EQ(echoes, 1);
}

// tags wait in a line (2026-12-20): a bot reply and our message queued back to back each get their
// own count; one that didn't go is taken out; one that never went out in 30 s is dropped
TEST(heard_repeats_tag_line) {
  reset();
  uint8_t echoes = 0, tries = 0;
  Msg a(1), b(2), c(3), d(4), e(5), f(6);
  {
    HeardRepeats r(3);
    r.tagNext(1, 100);  // the bot's reply queued
    r.tagNext(2, 101);  // then the phone's message, before the reply went out
    r.onSent(a.hash, 0, a.bytes, a.len, 900);  // the reply goes out first
    r.onHeard(a.hash, 1, 950);
    r.onSent(b.hash, 0, b.bytes, b.len, 1000);  // then the message
    r.onHeard(b.hash, 1, 1050);
    r.onHeard(b.hash, 2, 1060);
    r.loop(1000 + b.wait(), 0, airtime, resend);
    CHECK(r.takeResult(1, echoes, tries));
    CHECK_EQ(echoes, 1);
    CHECK(r.takeResult(2, echoes, tries));
    CHECK_EQ(echoes, 2);
    r.onSent(c.hash, 0, c.bytes, c.len, 5000);  // (the line's empty: untagged)
    r.loop(5000 + c.wait(), 0, airtime, resend);
    CHECK(!r.takeResult(1, echoes, tries));
    CHECK(!r.takeResult(2, echoes, tries));
  }
  {  // one that didn't go: out of the line, the next keeps its own
    HeardRepeats r(3);
    r.tagNext(2, 100);
    r.tagNext(1, 100);
    r.untag(2);
    r.untag(7);  // (none: nothing)
    r.onSent(a.hash, 0, a.bytes, a.len, 200);
    r.loop(200 + a.wait(), 0, airtime, resend);
    CHECK(r.takeResult(1, echoes, tries));
    CHECK(!r.takeResult(2, echoes, tries));
    // the newest of two the same taken out
    r.tagNext(1, 300);
    r.tagNext(2, 301);
    r.tagNext(1, 302);
    r.untag(1);
    r.onSent(b.hash, 0, b.bytes, b.len, 400);  // (1's)
    r.onHeard(b.hash, 1, 410);
    r.onSent(c.hash, 0, c.bytes, c.len, 401);  // (2's)
    r.onSent(d.hash, 0, d.bytes, d.len, 402);
    r.loop(402 + d.wait(), 0, airtime, resend);
    CHECK(r.takeResult(1, echoes, tries));
    CHECK_EQ(echoes, 1);
    CHECK(r.takeResult(2, echoes, tries));
    CHECK_EQ(echoes, 0);
  }
  {  // never went out in 30 s: dropped (the next of ours isn't it)
    HeardRepeats r(3);
    r.tagNext(1, 1000);
    r.onSent(a.hash, 0, a.bytes, a.len, 1000 + ECHO_TAG_WAIT_MS + 1);
    r.loop(1000 + ECHO_TAG_WAIT_MS + 1 + a.wait(), 0, airtime, resend);
    CHECK(!r.takeResult(1, echoes, tries));
    r.tagNext(1, 0xFFFFF000u);  // (at 30 s exactly, across millis() wrapping: still its)
    r.onSent(b.hash, 0, b.bytes, b.len, 0xFFFFF000u + ECHO_TAG_WAIT_MS);
    r.loop(0xFFFFF000u + ECHO_TAG_WAIT_MS + b.wait(), 0, airtime, resend);
    CHECK(r.takeResult(1, echoes, tries));
  }
  {  // full: the oldest goes; 0: none wait
    HeardRepeats r(3);
    r.tagNext(2, 10);
    for (int i = 0; i < ECHO_TAG_QUEUE; i++) r.tagNext(1, 10);
    r.onSent(e.hash, 0, e.bytes, e.len, 20);
    r.loop(20 + e.wait(), 0, airtime, resend);
    CHECK(r.takeResult(1, echoes, tries));
    CHECK(!r.takeResult(2, echoes, tries));
    r.tagNext(0);
    r.onSent(f.hash, 0, f.bytes, f.len, 30);
    r.loop(30 + f.wait(), 0, airtime, resend);
    CHECK(!r.takeResult(1, echoes, tries));
  }
}

TEST(heard_repeats_counts_capped) {
  reset();
  HeardRepeats r(3);
  Msg a(1);
  r.tagNext(1);
  r.onSent(a.hash, 0, a.bytes, a.len, 0);
  for (int i = 0; i < 300; i++) r.onHeard(a.hash, 1, 10 + i);
  CHECK_EQ(r.heardCount(), 300);
  r.loop(a.wait(), 0, airtime, resend);
  uint8_t echoes = 0, tries = 0;
  CHECK(r.takeResult(1, echoes, tries));
  CHECK_EQ(echoes, 255);
}

TEST(heard_repeats_lengths) {
  reset();
  HeardRepeats r(3);
  Msg a(1, ECHO_MAX_BYTES), b(2);
  r.onSent(b.hash, 0, b.bytes, 0, 0);
  r.onSent(b.hash, 0, b.bytes, -1, 0);
  r.onSent(b.hash, 0, b.bytes, ECHO_MAX_BYTES + 1, 0);
  CHECK(!r.following());
  r.onSent(a.hash, 0, a.bytes, ECHO_MAX_BYTES, 0);  // a whole packet's worth
  CHECK(r.following());
  r.loop(a.wait(), 1, airtime, resend);
  CHECK_EQ(g_asked_len, ECHO_MAX_BYTES);
  CHECK(memcmp(g_asked_bytes, a.bytes, ECHO_MAX_BYTES) == 0);
  // the airtime asked for is the message's own length
  Msg c(3, 1);
  HeardRepeats q(3);
  q.onSent(c.hash, 0, c.bytes, 1, 0);
  q.loop(ECHO_WAIT_MS + 3 * g_air_per_byte - 1, 1, airtime, resend);
  CHECK_EQ(g_asked, 1);
  q.loop(ECHO_WAIT_MS + 3 * g_air_per_byte, 1, airtime, resend);
  CHECK_EQ(g_asked, 2);
}

TEST(heard_repeats_millis_wrap) {
  reset();
  HeardRepeats r(3);
  Msg a(1);
  uint32_t t0 = 0xFFFFFFFFu - 1000;
  r.tagNext(1);
  r.onSent(a.hash, 0, a.bytes, a.len, t0);
  r.onHeard(a.hash, 0, t0 + 5);  // (no hop)
  r.loop(t0 + a.wait() - 1, 1, airtime, resend);  // (past the wrap)
  CHECK_EQ(g_asked, 0);
  r.loop(t0 + a.wait(), 1, airtime, resend);
  CHECK_EQ(g_asked, 1);
  uint8_t echoes = 0, tries = 0;
  r.loop(t0 + a.wait() + 30000, 1, airtime, resend);
  CHECK(!r.takeResult(1, echoes, tries));
  r.loop(t0 + a.wait() + 30001, 1, airtime, resend);
  CHECK(r.takeResult(1, echoes, tries));
  // repeats: kept a minute across the wrap
  Msg b(2);
  r.onSent(b.hash, 0, b.bytes, b.len, t0);
  r.onHeard(b.hash, 1, t0 + ECHO_KEEP_MS - 1);
  CHECK_EQ(r.heardCount(), 1);
  r.onHeard(b.hash, 1, t0 + ECHO_KEEP_MS);
  CHECK_EQ(r.heardCount(), 1);
}

// Never sent more often than allowed, whatever happens: a random run, every resend checked
// against the rules (none while one is queued or after a repeat, none before the wait, at most
// Resend's tries per message).
struct Follow { bool known, waiting, repeated; uint32_t out_at; int tries; };
static Follow g_f[256];
static uint32_t g_now;
static uint8_t g_max;
static int g_bad = 0, g_sends = 0;
static HeardRepeats::Resend checkedResend(const uint8_t* bytes, int len) {
  Follow& f = g_f[bytes[0]];
  if (!f.known || f.waiting || f.repeated || f.tries >= g_max) g_bad++;
  if (g_now - f.out_at < ECHO_WAIT_MS + 3 * g_air_per_byte * (uint32_t)len) g_bad++;
  g_sends++;
  if (g_now % 7 == 0) return HeardRepeats::NO_PACKET;  // (sometimes no packet free)
  f.waiting = true;
  f.tries++;
  return HeardRepeats::RESENT;
}

TEST(heard_repeats_never_more_sends) {
  reset();
  uint32_t rng = 12345;
  auto rnd = [&](uint32_t n) { rng = rng * 1664525u + 1013904223u; return (rng >> 8) % n; };
  for (int run = 0; run < 400; run++) {
    HeardRepeats r(3);
    memset(g_f, 0, sizeof(g_f));
    g_max = (uint8_t)rnd(5);
    g_now = rnd(2) ? 0xFFFFFFFFu - rnd(200000) : rnd(1000000);
    uint8_t next_id = 1;
    for (int s = 0; s < 600; s++) {
      g_now += rnd(40) == 0 ? rnd(40000) : rnd(800);
      int a = rnd(10);
      if (a == 0 && next_id <= ECHO_N) {  // a new message of ours (no more than followed at once)
        Msg m(next_id, 10 + rnd(100));
        g_f[next_id] = {true, false, false, g_now, 0};
        r.onSent(m.hash, 0, m.bytes, m.len, g_now);
        next_id++;
      } else if (a == 1 && next_id > 1) {  // a queued resend goes out
        uint8_t id = 1 + rnd(next_id - 1);
        if (g_f[id].waiting) {
          Msg m(id);
          g_f[id].waiting = false;
          g_f[id].out_at = g_now;
          r.onSent(m.hash, 0, m.bytes, m.len, g_now);
        }
      } else if (a == 2 && next_id > 1) {  // a repeat heard
        uint8_t id = 1 + rnd(next_id - 1);
        Msg m(id);
        uint8_t hops = (uint8_t)rnd(3);
        uint32_t before = r.heardCount();
        r.onHeard(m.hash, hops, g_now);
        if (r.heardCount() != before) g_f[id].repeated = true;
      } else {
        r.loop(g_now, g_max, airtime, checkedResend);
      }
    }
  }
  CHECK_EQ(g_bad, 0);
  CHECK(g_sends > 100);  // (the run did send)
}
