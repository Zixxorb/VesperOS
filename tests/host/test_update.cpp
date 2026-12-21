// src/vesper/UpdatePackage: a firmware update over Bluetooth: the package's header checked against
// the board (format, board, kind, build, size, key, signature), the image taken in order (missing
// pieces asked for again, a dropped link carrying on), and the end checked against the signed hash.
// The signature: a stand-in here (each byte from the message and the key, so any change to either
// fails); the board's is MeshCore's Ed25519 (tools/vup.py's signatures checked against it by hand).
#include "check.h"
#include "UpdatePackage.h"

#include <string.h>
#include <vector>

using namespace vesper;

static void fakeSign(uint8_t sig[UPD_SIG_LEN], const uint8_t* msg, size_t len, const uint8_t key[UPD_KEY_LEN]) {
  uint32_t x = 2166136261u;
  for (size_t i = 0; i < len; i++) x = (x ^ msg[i]) * 16777619u;
  for (int i = 0; i < UPD_KEY_LEN; i++) x = (x ^ key[i]) * 16777619u;
  for (int i = 0; i < UPD_SIG_LEN; i++) { x = x * 1103515245u + 12345u; sig[i] = (uint8_t)(x >> 16); }
}
static int g_verifies = 0;
static bool fakeVerify(const uint8_t sig[UPD_SIG_LEN], const uint8_t* msg, size_t len, const uint8_t key[UPD_KEY_LEN]) {
  g_verifies++;
  uint8_t want[UPD_SIG_LEN];
  fakeSign(want, msg, len, key);
  return memcmp(want, sig, UPD_SIG_LEN) == 0;
}

static uint8_t KEY[UPD_KEY_LEN], OTHER[UPD_KEY_LEN];
static void keys() {
  for (int i = 0; i < UPD_KEY_LEN; i++) { KEY[i] = (uint8_t)(i * 7 + 1); OTHER[i] = (uint8_t)(i * 7 + 2); }
}

struct Pkg {
  const char* board = "tdeck";
  const char* kind = "companion";
  const char* variant = "pm";
  const char* version = "1.6.0";
  uint32_t size = 20000;
  uint8_t sha[32] = {};
  const uint8_t* sign_key = KEY;  // (null: left unsigned)
  const uint8_t* id_key = KEY;
};
static void put32(uint8_t* p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static std::vector<uint8_t> header(const Pkg& p) {
  std::vector<uint8_t> h(UPD_HEADER_LEN, 0);
  put32(&h[0], UPD_MAGIC);
  h[4] = UPD_HEADER_LEN & 255; h[5] = UPD_HEADER_LEN >> 8;
  h[6] = 1; h[7] = 0;
  strncpy((char*)&h[8], p.board, 16);
  strncpy((char*)&h[24], p.kind, 16);
  strncpy((char*)&h[40], p.variant, 16);
  strncpy((char*)&h[56], p.version, 16);
  put32(&h[72], p.size);
  memcpy(&h[80], p.sha, 32);
  memcpy(&h[112], p.id_key, 8);
  if (p.sign_key) fakeSign(&h[120], h.data(), UPD_SIGNED_LEN, p.sign_key);
  return h;
}
static UpdateTarget target() { return UpdateTarget{"tdeck", "companion", "pm", 0x640000, KEY, fakeVerify}; }

TEST(update_header) {
  keys();
  Pkg p;
  for (int i = 0; i < 32; i++) p.sha[i] = (uint8_t)(200 - i);
  auto h = header(p);
  UpdateHeader out;
  CHECK_EQ(updateCheckHeader(h.data(), h.size(), target(), out), UPD_OK);
  CHECK_STR(out.board, "tdeck");
  CHECK_STR(out.kind, "companion");
  CHECK_STR(out.variant, "pm");
  CHECK_STR(out.version, "1.6.0");
  CHECK_EQ(out.size, 20000u);
  CHECK_EQ(out.sha256[5], 195);
  // a 16-byte name, all used (no 0 after it): read whole, ended here
  Pkg q = p;
  q.version = "1.6.0-abcdefghij";  // (16)
  auto hq = header(q);
  CHECK(updateParseHeader(hq.data(), hq.size(), out));
  CHECK_STR(out.version, "1.6.0-abcdefghij");
  // what it's for
  struct { const char* b; const char* k; const char* v; UpdateResult r; } cases[] = {
    {"sf32", "companion", "pm", UPD_WRONG_BOARD},
    {"tdeck2", "companion", "pm", UPD_WRONG_BOARD},
    {"tdeck", "repeater", "pm", UPD_WRONG_KIND},
    {"tdeck", "companion", "arduino", UPD_WRONG_VARIANT},
    {"tdeck", "companion", "", UPD_WRONG_VARIANT},
  };
  for (auto& c : cases) {
    Pkg x = p;
    x.board = c.b; x.kind = c.k; x.variant = c.v;
    auto hx = header(x);
    CHECK_EQ(updateCheckHeader(hx.data(), hx.size(), target(), out), c.r);
  }
  // its size: none, the slot's, one more
  for (uint32_t s : {0u, 0x640000u, 0x640001u}) {
    Pkg x = p;
    x.size = s;
    auto hx = header(x);
    CHECK_EQ(updateCheckHeader(hx.data(), hx.size(), target(), out), s == 0x640000u ? UPD_OK : UPD_TOO_BIG);
  }
  // the key and the signature
  {
    Pkg x = p;
    x.sign_key = OTHER;  // (said to be for this key, signed with another)
    auto hx = header(x);
    CHECK_EQ(updateCheckHeader(hx.data(), hx.size(), target(), out), UPD_BAD_SIGNATURE);
    x.id_key = OTHER;
    hx = header(x);
    CHECK_EQ(updateCheckHeader(hx.data(), hx.size(), target(), out), UPD_WRONG_KEY);
    x = p;
    x.sign_key = nullptr;
    hx = header(x);
    CHECK_EQ(updateCheckHeader(hx.data(), hx.size(), target(), out), UPD_BAD_SIGNATURE);
  }
  // every signed byte is covered: each one changed (and the signature left) fails; the format's
  // own bytes fail earlier, as not a package
  for (int i = 0; i < UPD_SIGNED_LEN; i++) {
    auto hx = h;
    hx[i] ^= 0x20;
    UpdateResult r = updateCheckHeader(hx.data(), hx.size(), target(), out);
    CHECK(r != UPD_OK);
  }
  for (int i = UPD_SIGNED_LEN; i < UPD_HEADER_LEN; i++) {  // (the signature itself)
    auto hx = h;
    hx[i] ^= 1;
    CHECK_EQ(updateCheckHeader(hx.data(), hx.size(), target(), out), UPD_BAD_SIGNATURE);
  }
  // not a package
  CHECK_EQ(updateCheckHeader(h.data(), UPD_HEADER_LEN - 1, target(), out), UPD_BAD_HEADER);
  CHECK_EQ(updateCheckHeader(nullptr, 500, target(), out), UPD_BAD_HEADER);
  for (int i : {0, 3, 4, 5, 6, 7}) {
    auto hx = h;
    hx[i] ^= 1;
    CHECK_EQ(updateCheckHeader(hx.data(), hx.size(), target(), out), UPD_BAD_HEADER);
  }
  // no key or no check on the board: never taken
  UpdateTarget t = target();
  t.verify = nullptr;
  CHECK_EQ(updateCheckHeader(h.data(), h.size(), t, out), UPD_BAD_SIGNATURE);
  t = target();
  t.key = nullptr;
  CHECK_EQ(updateCheckHeader(h.data(), h.size(), t, out), UPD_WRONG_KEY);
  // the signature is checked last (what it's for first: a quick, clear answer)
  g_verifies = 0;
  Pkg x = p;
  x.board = "sf32";
  auto hx = header(x);
  updateCheckHeader(hx.data(), hx.size(), target(), out);
  CHECK_EQ(g_verifies, 0);
  for (int i = 0; i < UPD_COUNT; i++) CHECK(strlen(updateResultText((UpdateResult)i)) > 1);
}

TEST(update_transfer) {
  keys();
  Pkg p;
  p.size = 20000;
  auto h = header(p);
  UpdateTransfer u;
  size_t skip, write;
  CHECK(!u.active());
  CHECK(!u.take(0, 100, skip, write));  // (nothing going)
  CHECK(!u.nakDue());
  CHECK(!u.ackDue());
  CHECK_EQ(u.finish(p.sha), UPD_NOT_STARTED);
  CHECK_EQ(u.begin(h.data(), h.size(), target()), UPD_OK);
  CHECK(u.active());
  CHECK(!u.resumed());
  CHECK_EQ(u.expected(), 0u);
  CHECK(!u.ackDue());
  // in order
  CHECK(u.take(0, 4000, skip, write));
  CHECK_EQ(skip, 0u); CHECK_EQ(write, 4000u);
  CHECK(!u.ackDue());  // (under 4 KB)
  CHECK(u.take(4000, 96, skip, write));
  CHECK(u.ackDue());   // 4096
  CHECK(!u.ackDue());
  CHECK(u.take(4096, 4000, skip, write));
  CHECK(!u.ackDue());
  CHECK(u.take(8096, 96, skip, write));
  CHECK(u.ackDue());   // 8192
  CHECK(!u.ackDue());
  // one missing: the next isn't taken, and it's asked for once
  CHECK(!u.take(8392, 200, skip, write));
  CHECK_EQ(write, 0u);
  CHECK(u.nakDue());
  CHECK(!u.take(8592, 200, skip, write));
  CHECK(!u.nakDue());  // (already asked)
  CHECK_EQ(u.expected(), 8192u);
  // sent again from where it's wanted, overlapping what came: only the new part
  CHECK(u.take(8000, 400, skip, write));
  CHECK_EQ(skip, 192u); CHECK_EQ(write, 208u);
  CHECK_EQ(u.expected(), 8400u);
  CHECK(u.take(100, 50, skip, write));  // (all had: nothing)
  CHECK_EQ(write, 0u);
  // after progress, a new gap is asked for again (one byte missing is a gap)
  CHECK(!u.take(8401, 10, skip, write));
  CHECK(u.nakDue());
  // a piece sent again that ends just where it's got to, or an empty one: nothing new, and the
  // gap isn't asked for again
  CHECK(u.take(8300, 100, skip, write));
  CHECK_EQ(write, 0u);
  CHECK(u.take(8400, 0, skip, write));
  CHECK_EQ(write, 0u);
  CHECK(!u.take(9000, 10, skip, write));
  CHECK(!u.nakDue());
  // the link drops; the same package again: carries on
  CHECK_EQ(u.begin(h.data(), h.size(), target()), UPD_OK);
  CHECK(u.resumed());
  CHECK_EQ(u.expected(), 8400u);
  CHECK(!u.take(9000, 10, skip, write));
  CHECK(u.nakDue());  // (carried on: a gap asked for afresh)
  // a wrong package meanwhile: refused, the one going kept
  Pkg w = p;
  w.board = "sf32";
  auto hw = header(w);
  CHECK_EQ(u.begin(hw.data(), hw.size(), target()), UPD_WRONG_BOARD);
  CHECK(u.active());
  CHECK_EQ(u.expected(), 8400u);
  // the end early: incomplete, and over
  CHECK_EQ(u.finish(p.sha), UPD_INCOMPLETE);
  CHECK(!u.active());
  CHECK(!u.take(8400, 10, skip, write));
  // again from the start (not resumed: none going)
  CHECK_EQ(u.begin(h.data(), h.size(), target()), UPD_OK);
  CHECK(!u.resumed());
  CHECK_EQ(u.expected(), 0u);
  CHECK(u.take(0, 19990, skip, write));
  CHECK(!u.complete());
  CHECK(u.ackDue());
  // the last piece runs past the end: only the image's bytes
  CHECK(u.take(19990, 100, skip, write));
  CHECK_EQ(write, 10u);
  CHECK(u.complete());
  CHECK(u.ackDue());  // (the end: said at once, under 4 KB since the last)
  CHECK(!u.ackDue());  // (and once)
  CHECK(u.take(20000, 50, skip, write));  // (past it: nothing)
  CHECK_EQ(write, 0u);
  // the hash: wrong, then right
  uint8_t bad[32];
  memcpy(bad, p.sha, 32);
  bad[31] ^= 1;
  CHECK_EQ(u.finish(bad), UPD_BAD_HASH);
  CHECK(!u.active());
  CHECK_EQ(u.finish(p.sha), UPD_NOT_STARTED);
  CHECK_EQ(u.begin(h.data(), h.size(), target()), UPD_OK);
  CHECK(u.take(0, 20000, skip, write));
  CHECK_EQ(u.finish(nullptr), UPD_BAD_HASH);
  CHECK_EQ(u.begin(h.data(), h.size(), target()), UPD_OK);
  CHECK(u.take(0, 20000, skip, write));
  CHECK_EQ(u.finish(p.sha), UPD_OK);
  // another package while one goes: started over with it
  CHECK_EQ(u.begin(h.data(), h.size(), target()), UPD_OK);
  CHECK(u.take(0, 5000, skip, write));
  Pkg n = p;
  n.size = 30000;
  n.sha[0] = 9;
  auto hn = header(n);
  CHECK_EQ(u.begin(hn.data(), hn.size(), target()), UPD_OK);
  CHECK(!u.resumed());
  CHECK_EQ(u.expected(), 0u);
  CHECK_EQ(u.header().size, 30000u);
  // the same size, another image (hash): not the same package
  CHECK(u.take(0, 5000, skip, write));
  Pkg o = n;
  o.sha[0] = 10;
  auto ho = header(o);
  CHECK_EQ(u.begin(ho.data(), ho.size(), target()), UPD_OK);
  CHECK(!u.resumed());
  CHECK_EQ(u.expected(), 0u);
  // the same hash, another size: not the same package
  CHECK(u.take(0, 5000, skip, write));
  Pkg m = o;
  m.size = 30001;
  auto hm = header(m);
  CHECK_EQ(u.begin(hm.data(), hm.size(), target()), UPD_OK);
  CHECK(!u.resumed());
  u.abort();
  CHECK(!u.active());
  // offsets near the top of 32 bits: no wrap
  CHECK_EQ(u.begin(h.data(), h.size(), target()), UPD_OK);
  CHECK(!u.take(0xFFFFFFF0u, 100, skip, write));
  CHECK(u.take(0, 100, skip, write));
  CHECK_EQ(write, 100u);
}
