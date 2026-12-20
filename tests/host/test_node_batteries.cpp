// src/vesper/NodeBatteries: My Nodes' battery requests (never more often than the gap), their
// timeouts, the "Check batteries" queue, the readings kept and what an answer says.
#include "check.h"
#include "NodeBatteries.h"

using namespace vesper;

static const uint8_t ANN[6] = {0xA1, 1, 1, 1, 1, 1};
static const uint8_t BOB[6] = {0xB2, 2, 2, 2, 2, 2};
static const uint8_t RIDGE[6] = {0xC3, 3, 3, 3, 3, 3};
static const uint8_t MESA[6] = {0xD4, 4, 4, 4, 4, 4};
static const uint8_t TOWER[6] = {0xE5, 5, 5, 5, 5, 5};
static const uint8_t FIFTH[6] = {1, 2, 3, 4, 5, 6};
static const uint8_t SIXTH[6] = {9, 9, 9, 9, 9, 9};

TEST(node_batteries_gap) {
  NodeBatteries b;
  CHECK(b.canAsk(1000));
  CHECK(!b.waiting());
  b.asked(ANN, 77, 0, 1000);
  CHECK(b.waiting());
  // at most one request every 5 s
  CHECK(!b.canAsk(1000));
  CHECK(!b.canAsk(5999));
  CHECK(b.canAsk(6000));
  b.asked(BOB, 78, 0, 6000);
  CHECK(!b.canAsk(10999));
  CHECK(b.canAsk(11000));
  // across the millis wrap
  NodeBatteries w;
  w.asked(ANN, 1, 0, 0xFFFFFFFFu - 1000);
  CHECK(!w.canAsk(0xFFFFFFFFu));
  CHECK(!w.canAsk(3998));
  CHECK(w.canAsk(3999));
  // (a request sent at millis() 0 exactly doesn't start the gap: 0 means "never asked")
  NodeBatteries z;
  z.asked(ANN, 1, 0, 0);
  CHECK(z.canAsk(1));
  CHECK_EQ(NODES_ASK_GAP_MS, 5000);
}

TEST(node_batteries_timeouts) {
  NodeBatteries b;
  // the mesh's estimate + 2 s, at least 10 s, at most 20 s
  struct { uint32_t est, wait; } cases[] = {
      {0, 10000}, {7999, 10000}, {8000, 10000}, {8001, 10001}, {12000, 14000}, {17999, 19999}, {18000, 20000},
      {18001, 20000}, {60000, 20000}, {0xFFFFF82Fu, 20000}, {0xFFFFF830u, 10000}, {0xFFFFFFFFu, 10000}};  // (est + 2 s wrapping: 10 s)
  uint32_t now = 100000;
  for (auto& c : cases) {
    b.asked(ANN, 5, c.est, now);
    NodeReading* r = b.reading(ANN, false);
    CHECK(r != nullptr);
    CHECK_EQ(r->deadline - now, c.wait);
    CHECK_EQ(r->state, NodeReading::ASKING);
    CHECK(!b.expire(now + c.wait - 1));
    CHECK_EQ(r->state, NodeReading::ASKING);
    CHECK(b.waiting());
    CHECK(b.expire(now + c.wait));
    CHECK_EQ(r->state, NodeReading::NO_REPLY);
    CHECK(!b.waiting());
    CHECK(!b.expire(now + c.wait + 1));  // (once)
    now += 50000;
  }
  // across the millis wrap
  NodeBatteries w;
  uint32_t t = 0xFFFFFFFFu - 3000;
  w.asked(BOB, 9, 0, t);
  CHECK(!w.expire(t + 1));  // (before the wrap, the deadline after it: not yet)
  CHECK(!w.expire(0xFFFFFFFFu));
  CHECK(!w.expire(t + 9999));
  CHECK(!w.expire(0));
  CHECK(w.expire(t + 10000));
}

TEST(node_batteries_queue) {
  CHECK_EQ(NodeBatteries::shown(0), 0);
  CHECK_EQ(NodeBatteries::shown(3), 3);
  CHECK_EQ(NodeBatteries::shown(4), 4);
  CHECK_EQ(NodeBatteries::shown(5), 3);  // (more than fit: the last row says how many more)
  CHECK_EQ(NodeBatteries::shown(40), 3);
  NodeBatteries b;
  uint8_t keys[NODES_MAX][6];
  memcpy(keys[0], ANN, 6);
  memcpy(keys[1], BOB, 6);
  memcpy(keys[2], RIDGE, 6);
  memcpy(keys[3], MESA, 6);
  CHECK_EQ(b.queue(keys, 3), 3);
  uint8_t k[6];
  // one at a time, a gap apart, each taken once (sent or not)
  uint32_t now = 50000;
  CHECK(b.next(now, k));
  CHECK(memcmp(k, ANN, 6) == 0);
  b.asked(k, 1, 0, now);
  CHECK(!b.next(now + 4999, k));
  CHECK(b.next(now + 5000, k));
  CHECK(memcmp(k, BOB, 6) == 0);
  // (BOB couldn't be sent: not asked, so no gap; the next one may go now)
  CHECK(b.next(now + 5000, k));
  CHECK(memcmp(k, RIDGE, 6) == 0);
  CHECK(!b.next(now + 5000, k));  // (empty)
  CHECK(!b.next(now + 100000, k));
  // a new "Check batteries" replaces what was left; at most NODES_MAX
  CHECK_EQ(b.queue(keys, 2), 2);
  CHECK_EQ(b.queue(keys, 4), 4);
  int n = 0;
  for (uint32_t t = now + 5000; t < now + 60000; t += 100) {
    if (b.next(t, k)) { n++; b.asked(k, 2, 0, t); }
  }
  CHECK_EQ(n, 4);
  uint8_t more[6][6] = {};
  CHECK_EQ(b.queue(more, 6), NODES_MAX);
  CHECK_EQ(b.queue(keys, 0), 0);
  CHECK(!b.next(now + 500000, k));
}

TEST(node_batteries_request_limit) {
  // a busy UI loop every 3 ms for 10 minutes, the queue refilled and taps besides: never two
  // requests within 5 s
  NodeBatteries b;
  uint8_t keys[NODES_MAX][6];
  memcpy(keys[0], ANN, 6);
  memcpy(keys[1], BOB, 6);
  memcpy(keys[2], RIDGE, 6);
  memcpy(keys[3], MESA, 6);
  uint32_t last = 0, t0 = 0xFFFFFFFFu - 200000;  // (across the millis wrap)
  int sent = 0;
  for (uint32_t t = 1; t < 600000; t += 3) {
    uint32_t now = t0 + t;
    if (t % 20000 == 1) b.queue(keys, 4);
    uint8_t k[6];
    if (b.next(now, k) && b.canAsk(now)) {
      if (sent) CHECK(now - last >= NODES_ASK_GAP_MS);
      b.asked(k, t, 0, now);
      last = now;
      sent++;
    }
    if (t % 7 == 0 && b.canAsk(now)) {  // a tap on a card
      if (sent) CHECK(now - last >= NODES_ASK_GAP_MS);
      b.asked(TOWER, t, 0, now);
      last = now;
      sent++;
    }
    b.expire(now);
  }
  CHECK(sent <= 600000 / 5000 + 1);
  CHECK(sent >= 100);
}

TEST(node_batteries_answers) {
  NodeBatteries b;
  b.asked(ANN, 1234, 0, 1000);
  // someone else's reply, or another tag: not ours
  uint8_t lpp[] = {1, 116, 0x01, 0x9A,  // channel 1, voltage: 410 x 0.01 V
                   2, 116, 0x01, 0x40,  // channel 2: a sensor's, not the node's
                   1, 103, 0x00, 0xE6,  // temperature 23.0 C
                   1, 116, 0x01, 0x00}; // (a second voltage: the first counts)
  CHECK(!b.onResponse(BOB, 1234, lpp, sizeof(lpp), 1700000000));
  CHECK(!b.onResponse(ANN, 1235, lpp, sizeof(lpp), 1700000000));
  CHECK(b.onResponse(ANN, 1234, lpp, sizeof(lpp), 1700000000));
  NodeReading* r = b.reading(ANN, false);
  CHECK_EQ(r->state, NodeReading::ANSWERED);
  CHECK_EQ(r->mv, 4100);
  CHECK_EQ(r->temp10, 230);
  CHECK_EQ(r->at, 1700000000);
  CHECK(!b.waiting());
  // answered: the same reply again isn't ours
  CHECK(!b.onResponse(ANN, 1234, lpp, sizeof(lpp), 1700000005));
  CHECK_EQ(r->at, 1700000000);
  // a late answer, after "no reply": still shown
  b.asked(BOB, 99, 0, 10000);
  CHECK(b.expire(20000));
  uint8_t neg[] = {1, 103, 0xFF, 0x9C};  // -10.0 C, no battery
  CHECK(b.onResponse(BOB, 99, neg, sizeof(neg), 1700000100));
  r = b.reading(BOB, false);
  CHECK_EQ(r->state, NodeReading::ANSWERED);
  CHECK_EQ(r->mv, 0);
  CHECK_EQ(r->temp10, -100);
  // asking again starts the reading over (the answer time stays until the next answer)
  b.asked(ANN, 555, 0, 30000);
  r = b.reading(ANN, false);
  CHECK_EQ(r->state, NodeReading::ASKING);
  CHECK_EQ(r->mv, 0);
  CHECK_EQ(r->temp10, INT16_MIN);
  CHECK_EQ(r->at, 1700000000);
  CHECK(!b.onResponse(ANN, 1234, lpp, sizeof(lpp), 1700000200));  // (the old request's tag)
  // the LPP read: each type's size; an unknown type or a cut-off value stops it
  uint8_t walk[] = {0, 0, 9,           // digital in (1)
                    0, 2, 9, 9,        // analog in (2)
                    0, 136, 1, 2, 3, 4, 5, 6, 7, 8, 9,  // GPS (9)
                    0, 113, 1, 2, 3, 4, 5, 6,           // accelerometer (6)
                    0, 135, 1, 2, 3,   // colour (3)
                    0, 100, 1, 2, 3, 4,  // generic (4)
                    1, 116, 0x01, 0x72, // 3.70 V
                    0, 250, 1, 103, 0, 50,  // unknown type: the rest isn't read
                    };
  CHECK(b.onResponse(ANN, 555, walk, sizeof(walk), 1700000300));
  r = b.reading(ANN, false);
  CHECK_EQ(r->mv, 3700);
  CHECK_EQ(r->temp10, INT16_MIN);
  b.asked(ANN, 556, 0, 40000);
  uint8_t cut[] = {1, 103, 0, 50, 1, 116, 0x01};  // the voltage cut short
  CHECK(b.onResponse(ANN, 556, cut, sizeof(cut), 1700000400));
  CHECK_EQ(r->mv, 0);
  CHECK_EQ(r->temp10, 50);
  b.asked(ANN, 557, 0, 50000);
  uint8_t each[] = {1, 1, 0, 1, 102, 0, 1, 104, 0, 1, 120, 0, 1, 142, 0,
                    1, 3, 0, 0, 1, 101, 0, 0, 1, 115, 0, 0, 1, 117, 0, 0, 1, 121, 0, 0, 1, 125, 0, 0, 1, 128, 0, 0, 1, 132, 0, 0,
                    1, 118, 0, 0, 0, 0, 1, 130, 0, 0, 0, 0, 1, 131, 0, 0, 0, 0, 1, 133, 0, 0, 0, 0, 1, 134, 0, 0, 0, 0, 0, 0,
                    1, 116, 0x02, 0x00};  // 5.12 V, after one of every size
  CHECK(b.onResponse(ANN, 557, each, sizeof(each), 1700000500));
  CHECK_EQ(r->mv, 5120);
  // only the node's own readings (channel 1), whichever comes first
  b.asked(ANN, 560, 0, 80000);
  uint8_t chans[] = {2, 116, 0x01, 0x40, 0, 103, 0x01, 0x00, 1, 116, 0x01, 0x68, 1, 103, 0x00, 0x64};
  CHECK(b.onResponse(ANN, 560, chans, sizeof(chans), 1700000800));
  CHECK_EQ(r->mv, 3600);
  CHECK_EQ(r->temp10, 100);
  // an unknown type stops the read: what follows it isn't skipped to
  b.asked(ANN, 561, 0, 90000);
  uint8_t unk[] = {0, 250, 9, 9, 1, 116, 0x01, 0x72, 1, 103, 0, 50};
  CHECK(b.onResponse(ANN, 561, unk, sizeof(unk), 1700000900));
  CHECK_EQ(r->mv, 0);
  CHECK_EQ(r->temp10, INT16_MIN);
  // an empty answer: answered, nothing known; a voltage that doesn't fit 16 bits (as mV) wraps
  b.asked(ANN, 558, 0, 60000);
  CHECK(b.onResponse(ANN, 558, nullptr, 0, 1700000600));
  CHECK_EQ(r->state, NodeReading::ANSWERED);
  CHECK_EQ(r->mv, 0);
  b.asked(ANN, 559, 0, 70000);
  uint8_t big[] = {1, 116, 0x19, 0x9A};  // 65.54 V: 65540 mV, wrapped to 4
  CHECK(b.onResponse(ANN, 559, big, sizeof(big), 1700000700));
  CHECK_EQ(r->mv, 4);
}

TEST(node_batteries_slots) {
  NodeBatteries b;
  CHECK(b.reading(ANN, false) == nullptr);
  // four nodes: four slots
  const uint8_t* who[] = {ANN, BOB, RIDGE, MESA};
  uint8_t lpp[] = {1, 116, 0x01, 0x90};
  for (int i = 0; i < 4; i++) {
    b.asked(who[i], 10 + i, 0, 1000 + i * 5000);
    CHECK(b.onResponse(who[i], 10 + i, lpp, sizeof(lpp), 1700000000 + (i == 2 ? -100 : i * 10)));
  }
  NodeReading* ridge = b.reading(RIDGE, false);
  // a fifth: the oldest answer's slot (RIDGE answered first)
  NodeReading* t = b.reading(TOWER, true);
  CHECK(t == ridge);
  CHECK(b.reading(RIDGE, false) == nullptr);
  CHECK_EQ(t->state, NodeReading::NOT_ASKED);
  CHECK(memcmp(t->key, TOWER, 6) == 0);
  CHECK_EQ(t->temp10, INT16_MIN);
  CHECK_EQ(t->mv, 0);
  // a "no reply" goes before any answer, whatever their times
  b.asked(TOWER, 20, 0, 30000);
  b.asked(MESA, 21, 0, 35000);
  CHECK(b.expire(50000));
  NodeReading* mesa = b.reading(MESA, false);
  NodeReading* tower = b.reading(TOWER, false);
  CHECK_EQ(mesa->state, NodeReading::NO_REPLY);
  CHECK_EQ(tower->state, NodeReading::NO_REPLY);
  NodeReading* r = b.reading(RIDGE, true);
  CHECK(r == tower);  // (both "no reply": TOWER never answered, so its answer time is the oldest)
  CHECK(b.reading(TOWER, false) == nullptr);
  CHECK(b.reading(RIDGE, false) == nullptr);  // (a slot made but not asked isn't found)
  // never one still asking: ANN and BOB asked again; the new one takes the other "no reply"
  b.asked(ANN, 30, 0, 60000);
  b.asked(BOB, 31, 0, 65000);
  b.asked(RIDGE, 32, 0, 70000);
  NodeReading* left = nullptr;
  if (b.reading(TOWER, false)) left = b.reading(TOWER, false);
  if (b.reading(MESA, false)) left = b.reading(MESA, false);
  CHECK(left == mesa);
  CHECK(left != nullptr);
  CHECK_EQ(left->state, NodeReading::NO_REPLY);
  NodeReading* fifth = b.reading(FIFTH, true);
  CHECK(fifth == left);
  // all four asking: the first slot is taken (its request then can't be matched)
  b.asked(FIFTH, 33, 0, 75000);
  CHECK(b.waiting());
  NodeReading* first = b.reading(ANN, false);
  CHECK(first != nullptr);
  NodeReading* six = b.reading(SIXTH, true);
  CHECK(six == first);
  CHECK(b.reading(ANN, false) == nullptr);
  CHECK(!b.onResponse(ANN, 30, lpp, sizeof(lpp), 1700000900));
  CHECK(b.reading(BOB, false) != nullptr && b.reading(RIDGE, false) != nullptr && b.reading(FIFTH, false) != nullptr);
}

TEST(node_batteries_slot_order) {
  // the exact pick: the first free slot; else the first "no reply"; else the oldest answer (the
  // first of equal ones)
  NodeBatteries b;
  uint8_t lpp[] = {1, 116, 0x01, 0x90};
  const uint8_t* who[] = {ANN, BOB, RIDGE, MESA};
  uint32_t at[] = {500, 300, 300, 400};
  for (int i = 0; i < 4; i++) {
    b.asked(who[i], i, 0, 1000 + i * 5000);
    b.onResponse(who[i], i, lpp, sizeof(lpp), at[i]);
  }
  NodeReading* bob = b.reading(BOB, false);
  CHECK(b.reading(TOWER, true) == bob);  // (BOB and RIDGE equally old: the first)
  // two "no reply": the first of them, even if it answered more recently before
  NodeBatteries c;
  for (int i = 0; i < 4; i++) {
    c.asked(who[i], i, 0, 1000 + i * 5000);
    c.onResponse(who[i], i, lpp, sizeof(lpp), at[i]);
  }
  c.asked(ANN, 7, 0, 40000);  // (keeps its answer's time, 500)
  c.asked(MESA, 8, 0, 45000);
  c.expire(90000);
  NodeReading* ann = c.reading(ANN, false);
  NodeReading* mesa = c.reading(MESA, false);
  CHECK_EQ(ann->state, NodeReading::NO_REPLY);
  CHECK_EQ(mesa->state, NodeReading::NO_REPLY);
  CHECK(c.reading(TOWER, true) == mesa);  // (two "no reply": the older answer before it, MESA's 400 to ANN's 500)
  // a slot freed? none: readings stay until taken. The first free slot wins over a "no reply"
  NodeBatteries d;
  d.asked(ANN, 1, 0, 1000);
  d.expire(30000);
  NodeReading* first = d.reading(ANN, false);
  NodeReading* fresh = d.reading(BOB, true);
  CHECK(fresh != first);
  CHECK(d.reading(ANN, false) == first);
}
