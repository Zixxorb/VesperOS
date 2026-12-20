// src/vesper/TracePing: pinging a repeater with a trace: its route, its path, when one may start,
// its result.
#include "check.h"
#include "TracePing.h"

using namespace vesper;

static const uint8_t KEY[32] = {0xA7, 0x51, 0x0C, 0x3E, 0x99, 0x12, 0x77};
static const uint8_t OTHER[32] = {0xA7, 0x51, 0x0C, 0x3E, 0x99, 0x13};
static const uint8_t* U(const void* snrs) { return (const uint8_t*)snrs; }  // SNRs come as bytes

TEST(trace_ping_constants) {
  CHECK_EQ(PING_MAX_HOPS, 15);
  CHECK_EQ(PING_MAX_PATH, 31);
  CHECK_EQ(PING_GAP_MS, 3000);
  CHECK_EQ(sizeof(TracePing::path), 62);
  CHECK_EQ(sizeof(TracePing::snr), 32);
}

TEST(trace_ping_route) {
  uint8_t out[PING_MAX_HOPS * 2];
  int hops = -1;
  uint8_t hs = 0;
  const uint8_t one[] = {0xA1, 0xB2, 0xC3};
  CHECK(TracePing::routeFrom(one, 3, false, out, hops, hs));  // a contact's stored path: as it is
  CHECK_EQ(hops, 3);
  CHECK_EQ(hs, 1);
  CHECK(out[0] == 0xA1 && out[1] == 0xB2 && out[2] == 0xC3);
  CHECK(TracePing::routeFrom(one, 3, true, out, hops, hs));  // an advert's: it to us, turned round
  CHECK(out[0] == 0xC3 && out[1] == 0xB2 && out[2] == 0xA1);
  // 2-byte hashes
  const uint8_t two[] = {0x11, 0x22, 0x33, 0x44};
  CHECK(TracePing::routeFrom(two, (1 << 6) | 2, false, out, hops, hs));
  CHECK_EQ(hops, 2);
  CHECK_EQ(hs, 2);
  CHECK(memcmp(out, two, 4) == 0);
  CHECK(TracePing::routeFrom(two, (1 << 6) | 2, true, out, hops, hs));
  CHECK(out[0] == 0x33 && out[1] == 0x44 && out[2] == 0x11 && out[3] == 0x22);
  // 3-byte hashes: the first 2 of each
  const uint8_t three[] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
  CHECK(TracePing::routeFrom(three, (2 << 6) | 2, false, out, hops, hs));
  CHECK_EQ(hs, 2);
  CHECK(out[0] == 0x11 && out[1] == 0x22 && out[2] == 0x44 && out[3] == 0x55);
  CHECK(TracePing::routeFrom(three, (2 << 6) | 2, true, out, hops, hs));
  CHECK(out[0] == 0x44 && out[1] == 0x55 && out[2] == 0x11 && out[3] == 0x22);
  // (the top bits at 3, MeshCore's reserved size: read as 4 bytes a hash)
  const uint8_t four[] = {1, 2, 3, 4, 5, 6, 7, 8};
  CHECK(TracePing::routeFrom(four, (3 << 6) | 2, false, out, hops, hs));
  CHECK_EQ(hs, 2);
  CHECK(out[0] == 1 && out[1] == 2 && out[2] == 5 && out[3] == 6);
  // direct: no hops
  CHECK(TracePing::routeFrom(one, 0, false, out, hops, hs));
  CHECK_EQ(hops, 0);
  // up to 15 repeaters
  uint8_t longp[64];
  for (int i = 0; i < 64; i++) longp[i] = (uint8_t)(0x40 + i);
  CHECK(TracePing::routeFrom(longp, (1 << 6) | 15, true, out, hops, hs));
  CHECK_EQ(hops, 15);
  CHECK(out[0] == 0x40 + 28 && out[1] == 0x40 + 29 && out[28] == 0x40 && out[29] == 0x41);
  hs = 0x77;
  CHECK(!TracePing::routeFrom(longp, 16, false, out, hops, hs));
  CHECK_EQ(hops, 16);  // (the count is set before it's checked; the hash size isn't)
  CHECK_EQ(hs, 0x77);
  CHECK(!TracePing::routeFrom(longp, 0xFF, false, out, hops, hs));
  CHECK(!TracePing::routeFrom(longp, (1 << 6) | 35, false, out, hops, hs));  // (all 6 count bits)
  CHECK_EQ(hops, 35);
}

TEST(trace_ping_path) {
  TracePing p;
  const uint8_t r1[] = {0xA1, 0xB2};
  CHECK_EQ(p.layPath(r1, 2, 1, KEY), 5);  // out, it, back
  const uint8_t want1[] = {0xA1, 0xB2, 0xA7, 0xB2, 0xA1};
  CHECK(memcmp(p.path, want1, 5) == 0);
  const uint8_t r2[] = {0x11, 0x22, 0x33, 0x44};
  CHECK_EQ(p.layPath(r2, 2, 2, KEY), 5);
  const uint8_t want2[] = {0x11, 0x22, 0x33, 0x44, 0xA7, 0x51, 0x33, 0x44, 0x11, 0x22};
  CHECK(memcmp(p.path, want2, 10) == 0);
  CHECK_EQ(p.layPath(r2, 0, 1, KEY), 1);  // direct: just it
  CHECK_EQ(p.path[0], 0xA7);
  // the longest: 31 hashes of 2 bytes, all of path
  uint8_t r15[30];
  for (int i = 0; i < 30; i++) r15[i] = (uint8_t)i;
  CHECK_EQ(p.layPath(r15, 15, 2, KEY), PING_MAX_PATH);
  CHECK_EQ(p.path[30], 0xA7);
  CHECK_EQ(p.path[60], 0);
  CHECK_EQ(p.path[61], 1);
  // laying the path changes nothing else (a send that fails leaves the last result as it was)
  CHECK_EQ(p.state, TracePing::IDLE);
  CHECK_EQ(p.n, 0);
  CHECK_EQ(p.hs, 1);
  CHECK_EQ(TracePing::traceFlags(1), 0);
  CHECK_EQ(TracePing::traceFlags(2), 1);
}

TEST(trace_ping_may_start) {
  TracePing p;
  const char* why = "";
  CHECK(p.mayStart(0, &why));
  CHECK(p.mayStart(12345, &why));
  p.sent(KEY, 1, 3, 0xBEEF, 10000);
  CHECK(!p.mayStart(20000, &why));
  CHECK_STR(why, "Still waiting for it");
  CHECK(p.expire(20000));
  why = "";
  CHECK(!p.mayStart(10000 + PING_GAP_MS - 1, &why));  // too soon after the last
  CHECK_STR(why, "Wait a few seconds");
  why = "";
  CHECK(p.mayStart(10000 + PING_GAP_MS, &why));
  CHECK_STR(why, "");
  // across the millis wrap
  TracePing q;
  q.sent(KEY, 1, 1, 1, 0xFFFFFF00u);
  q.onTrace(1, 0, U("\x04"), 1, 1.0f, 0xFFFFFF10u);
  CHECK(!q.mayStart(0xFFFFFF00u + PING_GAP_MS - 1, &why));
  CHECK(q.mayStart(0xFFFFFF00u + PING_GAP_MS, &why));
  // (sent at millis() 0: no gap kept, as before)
  TracePing z;
  z.sent(KEY, 1, 1, 7, 0);
  z.onTrace(7, 0, U("\x04"), 1, 1.0f, 5);
  CHECK(z.mayStart(1, &why));
}

TEST(trace_ping_sent_and_deadline) {
  TracePing p;
  p.sent(KEY, 2, 5, 0x1234, 1000);
  CHECK_EQ(p.state, TracePing::WAITING);
  CHECK_EQ(p.hs, 2);
  CHECK_EQ(p.n, 5);
  CHECK(memcmp(p.key, KEY, 6) == 0);
  CHECK(p.isFor(KEY));
  CHECK(!p.isFor(OTHER));
  CHECK_EQ(p.waited(1000 + 4321), 4321);
  // 4 s + 1.5 s a hash: 5 hashes, 11.5 s
  CHECK(!p.expire(1000 + 11499));
  CHECK(p.expire(1000 + 11500));
  CHECK_EQ(p.state, TracePing::NO_REPLY);
  CHECK(!p.expire(1000 + 11501));  // (once)
  CHECK(p.isFor(KEY));
  struct { int k; uint32_t wait; } cases[] = {{1, 5500}, {17, 29500}, {18, 30000}, {19, 30000}, {31, 30000}};
  for (auto& c : cases) {
    TracePing q;
    q.sent(KEY, 1, c.k, 9, 50000);
    CHECK(!q.expire(50000 + c.wait - 1));
    CHECK(q.expire(50000 + c.wait));
  }
  // across the millis wrap
  TracePing w;
  w.sent(KEY, 1, 1, 9, 0xFFFFF000u);
  CHECK(!w.expire(0xFFFFFFF0u));  // (before the wrap, the deadline after it)
  CHECK(!w.expire(0xFFFFF000u + 5499));
  CHECK(w.expire(0xFFFFF000u + 5500));
  // a new ping resets the last one's result
  TracePing d;
  d.sent(KEY, 1, 3, 1, 100);
  const int8_t s3[] = {4, 8, 12};
  CHECK(d.onTrace(1, 0, U(s3), 3, 2.0f, 900));
  CHECK_EQ(d.rtt_ms, 800);
  d.sent(OTHER, 2, 7, 2, 5000);
  CHECK_EQ(d.rtt_ms, 0);
  CHECK_EQ(d.state, TracePing::WAITING);
  CHECK(d.isFor(OTHER));
  CHECK(!d.isFor(KEY));
  // not done or waiting: nothing to show for anyone
  TracePing idle;
  uint8_t zero[32] = {};
  CHECK(!idle.isFor(zero));
  CHECK(!idle.expire(0x80000000u));
  CHECK(!idle.expire(1000));
  CHECK_EQ(idle.state, TracePing::IDLE);
}

TEST(trace_ping_trace_back) {
  TracePing p;
  const int8_t s[40] = {-8, 12, 40, -3, 7, 1, 2, 3};
  CHECK(!p.onTrace(0, 0, U(s), 5, 1.0f, 10));  // nothing sent
  p.sent(KEY, 1, 5, 0xC0FFEE, 1000);
  CHECK(!p.onTrace(0xC0FFEF, 0, U(s), 5, 1.0f, 1100));  // someone else's
  CHECK_EQ(p.state, TracePing::WAITING);
  CHECK(p.onTrace(0xC0FFEE, 0, U(s), 5, -2.5f, 2345));
  CHECK_EQ(p.state, TracePing::DONE);
  CHECK_EQ(p.n, 5);
  CHECK(memcmp(p.snr, s, 5) == 0);
  CHECK_EQ(p.snr[5], -10);  // (the last link: back to us, x4)
  CHECK_EQ(p.rtt_ms, 1345);
  CHECK(!p.onTrace(0xC0FFEE, 0, U(s), 5, 3.0f, 3000));  // (done: once)
  CHECK(!p.expire(1000 + 30000));  // (done: never runs out)
  CHECK_EQ(p.state, TracePing::DONE);
  CHECK_EQ(p.snr[5], -10);
  // 2-byte hashes: the hash bytes / 2
  TracePing q;
  q.sent(KEY, 2, 3, 77, 0);
  CHECK(q.onTrace(77, 1, U(s), 6, 0.25f, 50));
  CHECK_EQ(q.n, 3);
  CHECK_EQ(q.snr[3], 1);
  // the hash size bits only (the rest of the flags ignored)
  TracePing f;
  f.sent(KEY, 1, 3, 77, 0);
  CHECK(f.onTrace(77, 0xFC | 2, U(s), 13, 0.0f, 50));
  CHECK_EQ(f.n, 3);
  // n: what came back, not what was sent (a shorter trace: fewer rows)
  TracePing shorter;
  shorter.sent(KEY, 1, 5, 6, 0);
  CHECK(shorter.onTrace(6, 0, U(s), 3, 1.0f, 50));
  CHECK_EQ(shorter.n, 3);
  CHECK_EQ(shorter.snr[3], 4);
  // late, after "no reply": still taken
  TracePing late;
  late.sent(KEY, 1, 3, 5, 0);
  CHECK(late.expire(10000));
  CHECK(late.onTrace(5, 0, U(s), 3, 1.0f, 12000));
  CHECK_EQ(late.state, TracePing::DONE);
  CHECK_EQ(late.rtt_ms, 12000);
  // more than the path holds: cut to it
  TracePing big;
  big.sent(KEY, 1, 31, 5, 0);
  int8_t many[255];
  for (int i = 0; i < 255; i++) many[i] = (int8_t)i;
  big.snr[PING_MAX_PATH] = 99;
  CHECK(big.onTrace(5, 0, U(many), 200, -1.0f, 1));
  CHECK_EQ(big.n, PING_MAX_PATH);
  CHECK_EQ(big.snr[PING_MAX_PATH - 1], PING_MAX_PATH - 1);
  CHECK_EQ(big.snr[PING_MAX_PATH], -4);
  TracePing edge;
  edge.sent(KEY, 1, 31, 5, 0);
  CHECK(edge.onTrace(5, 0, U(many), PING_MAX_PATH, 0.5f, 1));
  CHECK_EQ(edge.n, PING_MAX_PATH);
  CHECK_EQ(edge.snr[PING_MAX_PATH], 2);
  TracePing edge2;
  edge2.sent(KEY, 1, 31, 5, 0);
  CHECK(edge2.onTrace(5, 0, U(many), PING_MAX_PATH + 1, 0.5f, 1));
  CHECK_EQ(edge2.n, PING_MAX_PATH);
}
