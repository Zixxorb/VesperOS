// src/vesper/StarlitMeeting: the hello's format (on the air), checking one heard, the hello and
// answer gaps, the visit, the rewards once an hour per friend.
#include "check.h"
#include "StarlitMeeting.h"

using namespace vesper;

static const uint8_t SELF[32] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77};
static const uint8_t ANN[6] = {0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6};

// a hello (or answer) as another board sends it
static MeetMsg msgFrom(const uint8_t* key, uint8_t type, const char* name, uint32_t seed = 77) {
  MeetMsg m;
  meetMessage(m, type, key, seed, 3, name, 0x12345678);
  return m;
}

TEST(meet_message_format) {
  CHECK_EQ(sizeof(MeetMsg), 36);
  CHECK_EQ(MEET_MIN_LEN, 32);
  CHECK_EQ(offsetof(MeetMsg, magic), 0);
  CHECK_EQ(offsetof(MeetMsg, type), 4);
  CHECK_EQ(offsetof(MeetMsg, key), 5);
  CHECK_EQ(offsetof(MeetMsg, seed), 11);
  CHECK_EQ(offsetof(MeetMsg, mood), 15);
  CHECK_EQ(offsetof(MeetMsg, name), 16);
  CHECK_EQ(offsetof(MeetMsg, nonce), 32);
  CHECK_EQ(MEET_TYPE_HELLO, 1);
  CHECK_EQ(MEET_TYPE_ANSWER, 2);
  MeetMsg m;
  memset(&m, 0xCC, sizeof(m));  // (whatever was there before: all of it set)
  meetMessage(m, MEET_TYPE_ANSWER, SELF, 0xA1B2C3D4, 5, "Ridge", 0x01020304);
  const uint8_t want[36] = {'S', 'T', 'L', '1', 2, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0xD4, 0xC3, 0xB2, 0xA1, 5,
                            'R', 'i', 'd', 'g', 'e', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x04, 0x03, 0x02, 0x01};
  CHECK(memcmp(&m, want, 36) == 0);
  // a long name: 15 characters and its end
  meetMessage(m, MEET_TYPE_HELLO, SELF, 1, 0, "a-very-long-node-name", 9);
  CHECK_EQ(((uint8_t*)&m)[4], 1);
  CHECK_STR(m.name, "a-very-long-nod");
  CHECK_EQ(((uint8_t*)&m)[31], 0);
}

TEST(meet_check_heard) {
  MeetMsg h = msgFrom(ANN, MEET_TYPE_HELLO, "Ann", 0xDEADBEEF), m;
  memset(&m, 0xCC, sizeof(m));
  CHECK(meetCheck((const uint8_t*)&h, 36, -60, SELF, m));
  CHECK(memcmp(&m, &h, 36) == 0);
  MeetMsg a = msgFrom(ANN, MEET_TYPE_ANSWER, "Ann");
  CHECK(meetCheck((const uint8_t*)&a, 36, -60, SELF, m));
  // an older hello (32 bytes, no nonce): taken as before, its nonce 0
  memset(&m, 0xCC, sizeof(m));
  CHECK(meetCheck((const uint8_t*)&h, 32, -60, SELF, m));
  CHECK_EQ(m.nonce, 0);
  CHECK_EQ(m.seed, 0xDEADBEEF);
  CHECK_STR(m.name, "Ann");
  CHECK(memcmp(&m, &h, 32) == 0);
  CHECK(!meetCheck((const uint8_t*)&h, 31, -60, SELF, m));  // too short
  CHECK(!meetCheck((const uint8_t*)&h, 0, -60, SELF, m));
  CHECK(!meetCheck((const uint8_t*)&h, -1, -60, SELF, m));
  // part of a nonce: what's there kept
  CHECK(meetCheck((const uint8_t*)&h, 34, -60, SELF, m));
  CHECK_EQ(m.nonce, 0x5678);
  // longer (a later version's): the first 36 bytes
  uint8_t big[48];
  memcpy(big, &h, 36);
  memset(big + 36, 0xEE, 12);
  CHECK(meetCheck(big, 48, -60, SELF, m));
  CHECK(memcmp(&m, &h, 36) == 0);
  // not ours
  MeetMsg x = h;
  x.magic[3] = '2';
  CHECK(!meetCheck((const uint8_t*)&x, 36, -60, SELF, m));
  x = h; x.type = 0;
  CHECK(!meetCheck((const uint8_t*)&x, 36, -60, SELF, m));
  x = h; x.type = 3;
  CHECK(!meetCheck((const uint8_t*)&x, 36, -60, SELF, m));
  // our own, heard back (the first 6 bytes of our key)
  MeetMsg own = msgFrom(SELF, MEET_TYPE_HELLO, "Me");
  CHECK(!meetCheck((const uint8_t*)&own, 36, -30, SELF, m));
  own.key[5] ^= 1;
  CHECK(meetCheck((const uint8_t*)&own, 36, -30, SELF, m));
  // near: -75 dBm or stronger
  CHECK(meetCheck((const uint8_t*)&h, 36, -75, SELF, m));
  CHECK(!meetCheck((const uint8_t*)&h, 36, -76, SELF, m));
  // a name with no end: cut at its last byte
  x = h;
  memset(x.name, 'n', 16);
  CHECK(meetCheck((const uint8_t*)&x, 36, -60, SELF, m));
  CHECK_STR(m.name, "nnnnnnnnnnnnnnn");
}

TEST(meet_hello_gap) {
  StarlitMeeting s;
  CHECK(s.helloDue(0));
  CHECK(s.helloDue(5000));
  s.helloSent(5000);  // (kept as 5001: millis() | 1, 0 is never)
  CHECK(!s.helloDue(5001));
  CHECK(!s.helloDue(5000 + 60000));
  CHECK(s.helloDue(5001 + 60000));
  // quirk, kept: a check in the very millisecond it went (an even one) sees it as long ago
  CHECK(s.helloDue(5000));
  // not sent (no packet free): still due
  StarlitMeeting q;
  CHECK(q.helloDue(1000));
  CHECK(q.helloDue(1001));
  // sent at millis() 0: kept as 1 (0: never)
  StarlitMeeting z;
  z.helloSent(0);
  CHECK(!z.helloDue(1));
  CHECK(!z.helloDue(60000));
  CHECK(z.helloDue(60001));
  // across millis() wrapping
  StarlitMeeting w;
  w.helloSent(0xFFFFFF00u);
  CHECK(!w.helloDue(0xFFFFFF01u + 59000));
  CHECK(w.helloDue(0xFFFFFF01u + 60000));
  // never more often than once a minute: the page opened every 100 ms for an hour
  StarlitMeeting r;
  int sent = 0;
  for (uint32_t t = 0xFFF00000u, k = 0; k < 36000; k++, t += 100)
    if (r.helloDue(t)) { r.helloSent(t); sent++; }
  CHECK_EQ(sent, 60);
}

TEST(meet_answer_gap) {
  StarlitMeeting s;
  MeetMsg hello = msgFrom(ANN, MEET_TYPE_HELLO, "Ann"), answer = msgFrom(ANN, MEET_TYPE_ANSWER, "Ann");
  CHECK(s.answerDue(hello, true, 1000));
  CHECK(!s.answerDue(hello, false, 1000));  // low power mode: no answer
  CHECK(!s.answerDue(answer, true, 1000));  // an answer is never answered
  s.answerSent(1000);
  CHECK(s.answerDue(hello, true, 1000));  // (quirk, kept: the very millisecond it went, an even one)
  CHECK(!s.answerDue(hello, true, 1001));
  CHECK(!s.answerDue(hello, true, 1000 + 19999));
  CHECK(s.answerDue(hello, true, 1001 + 20000));
  CHECK(!s.answerDue(hello, true, 1001 + 19999));
  // the hello and the answer have their own gaps
  CHECK(s.helloDue(1500));
  // its wait: 400 ms and up to 1 s more, by the time
  CHECK_EQ(StarlitMeeting::answerDelay(0), 400);
  CHECK_EQ(StarlitMeeting::answerDelay(1023), 1423);
  CHECK_EQ(StarlitMeeting::answerDelay(1024 + 5), 405);
  CHECK_EQ(StarlitMeeting::answerDelay(0xFFFFFFFFu), 1423);
  // never more often than one every 20 s: hellos heard every 50 ms for 10 min, across the wrap
  StarlitMeeting r;
  int sent = 0;
  for (uint32_t t = 0xFFFF0000u, k = 0; k < 12000; k++, t += 50)
    if (r.answerDue(hello, true, t)) { r.answerSent(t); sent++; }
  CHECK_EQ(sent, 30);
}

TEST(meet_visit) {
  StarlitMeeting s;
  bool arriving = true;
  CHECK(!s.visiting(1000, arriving));
  CHECK(!arriving);
  MeetMsg m = msgFrom(ANN, MEET_TYPE_HELLO, "Ann", 0);
  s.arrived(m, -200, 10000);
  CHECK_EQ(s.visitSeed(), 1);  // (seed 0: 1, a Starlit's look needs one)
  CHECK_STR(s.visitName(), "Ann");
  // the screen off: it waits up to 30 min for the page
  CHECK(s.visiting(10000 + 30 * 60000, arriving));
  CHECK(arriving);
  CHECK(s.visiting(10000 + 30 * 60000 + 20000, arriving));  // shown 20 s
  CHECK(!arriving);
  CHECK_EQ(s.visitAge(10000 + 30 * 60000 + 20000), 20000);
  CHECK(!s.visiting(10000 + 30 * 60000 + 20001, arriving));
  CHECK(!s.visiting(10000 + 30 * 60000 + 1, arriving));  // (over: stays over)
  // waited too long: gone without being shown
  MeetMsg n = msgFrom(ANN, MEET_TYPE_HELLO, "", 42);
  s.arrived(n, -50, 0xFFFFF000u);
  CHECK_STR(s.visitName(), "a Starlit");  // (no name)
  CHECK_EQ(s.visitSeed(), 42);
  CHECK(!s.visiting(0xFFFFF000u + 30 * 60000 + 1, arriving));
  CHECK(!arriving);
  // a new one while one is shown: starts over
  s.arrived(m, -50, 500);
  CHECK(s.visiting(600, arriving));
  CHECK(arriving);
  s.arrived(n, -50, 5000);
  CHECK(s.visiting(30000, arriving));
  CHECK(arriving);
  CHECK_EQ(s.visitAge(30000), 0);
  CHECK(s.visiting(50000, arriving));
  CHECK(!s.visiting(50001, arriving));
}

TEST(meet_rewards) {
  StarlitMeeting s;
  MeetMsg m = msgFrom(ANN, MEET_TYPE_HELLO, "Ann");
  s.arrived(m, -61, 1000);
  CHECK(s.counts(ANN, 1000));
  CHECK_STR(s.line(-61), "Met Ann's Starlit (-61 dBm)");
  CHECK_EQ(s.metCount(), 1);
  CHECK(!s.counts(ANN, 1000 + 60 * 60000 - 1));  // once an hour
  CHECK(s.counts(ANN, 1001 + 60 * 60000));  // (kept as 1001: millis() | 1)
  CHECK_EQ(s.metCount(), 2);
  // eight friends remembered
  uint8_t keys[10][6];
  for (int i = 0; i < 10; i++) { memset(keys[i], 0, 6); keys[i][0] = (uint8_t)(i + 1); }
  StarlitMeeting r;
  for (int i = 0; i < 8; i++) CHECK(r.counts(keys[i], 10000 + i * 2));
  for (int i = 0; i < 8; i++) CHECK(!r.counts(keys[i], 20000));
  // a ninth: takes the place of the one met longest ago (keys[0])
  CHECK(r.counts(keys[8], 30000));
  CHECK(r.counts(keys[0], 30002));  // (forgotten: counts again; it takes keys[1]'s place)
  CHECK(!r.counts(keys[2], 30004));
  CHECK(r.counts(keys[1], 30006));
  CHECK_EQ(r.metCount(), 11);
  // a new friend takes the LAST free place, and of two met in the same millisecond the one in the
  // first place goes first: keys[0] (place 7) and keys[1] (place 6) at once, keys[1] goes
  StarlitMeeting e;
  CHECK(e.counts(keys[0], 100));
  CHECK(e.counts(keys[1], 100));
  for (int i = 2; i < 8; i++) CHECK(e.counts(keys[i], 200 + i * 2));  // places 5 .. 0
  CHECK(e.counts(keys[8], 400));
  CHECK(!e.counts(keys[0], 402));  // still remembered
  CHECK(e.counts(keys[1], 404));   // forgotten
  // quirk, kept: "longest ago" by the time's raw value, so across millis() wrapping a friend met
  // just before the wrap looks newer than one met after it
  StarlitMeeting w;
  for (int i = 0; i < 7; i++) CHECK(w.counts(keys[i], 0xFFFF0001u + i * 2));
  CHECK(w.counts(keys[7], 0x101));  // (after the wrap)
  CHECK(w.counts(keys[8], 0x201));  // takes keys[7]'s place, not the oldest's
  CHECK(w.counts(keys[7], 0x203));
  CHECK(!w.counts(keys[0], 0x205));
  // a name cut to fit the line: 15 characters
  StarlitMeeting l;
  MeetMsg big = msgFrom(ANN, MEET_TYPE_HELLO, "abcdefghijklmnopqrstuvwxyz");
  l.arrived(big, -127, 1);
  CHECK_STR(l.line(-127), "Met abcdefghijklmno's Starlit (-127 dBm)");
}
