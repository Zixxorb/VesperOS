// src/vesper/Pet: the pet's needs over time, its daily caps, reactions, mood, its look from a key,
// and its saved file. Made-up keys only.
#include "check.h"
#include "Pet.h"

#include <stdlib.h>

using namespace vesper;

static uint8_t g_pet[64];
static int g_pet_len = 0, g_pet_saves = 0;
static uint32_t g_clock = 0;  // the RTC (0: not known)
static uint8_t g_key[PET_KEY_LEN];
static int petRd(void* into, size_t len) {
  int n = g_pet_len < (int)len ? g_pet_len : (int)len;
  memcpy(into, g_pet, n);
  return n;
}
static void petWr(const void* from, size_t len) { memcpy(g_pet, from, len); g_pet_len = (int)len; g_pet_saves++; }
static uint32_t clockNow() { return g_clock; }
static const uint8_t* keyNow() { return g_key; }
static void noPetFile() { memset(g_pet, 0, sizeof(g_pet)); g_pet_len = 0; g_pet_saves = 0; }

// a made-up key: bytes from a counter (n), as tools/consts.py makes them
static void makeKey(uint8_t* k, uint32_t n) {
  uint32_t x = n;
  for (int i = 0; i < PET_KEY_LEN; i++) { x = x * 1103515245u + 12345u; k[i] = (x >> 16) & 255; }
}
static void hex(uint8_t* out, const char* s) {
  for (int i = 0; s[2 * i]; i++) { char b[3] = {s[2 * i], s[2 * i + 1], 0}; out[i] = (uint8_t)strtoul(b, NULL, 16); }
}
// a saved pet with these needs (and a right check)
static void petFile(uint8_t fed, uint8_t curious, uint8_t rested, uint8_t happy, uint32_t rtc, uint32_t day = 0) {
  PetSave s = {};
  s.magic = PET_MAGIC;
  s.size = sizeof(s);
  s.fed = fed; s.curious = curious; s.rested = rested; s.happy = happy;
  s.seed = 0x01020304;
  s.rtc = rtc;
  s.born = 1690000000;
  s.day = day;
  s.sum = Pet::check(s);
  memcpy(g_pet, &s, sizeof(s));
  g_pet_len = sizeof(s);
  g_pet_saves = 0;
}
static Pet newPet() { return Pet(petRd, petWr, clockNow, keyNow); }
#define NEEDS(p, f, c, r, h)                                              \
  do {                                                                    \
    CHECK_EQ((p).stats().fed, f); CHECK_EQ((p).stats().curious, c);       \
    CHECK_EQ((p).stats().rested, r); CHECK_EQ((p).stats().happy, h);      \
  } while (0)

TEST(pet_hatch) {
  noPetFile();
  makeKey(g_key, 1);
  g_clock = 0;
  Pet p = newPet();
  CHECK(!p.started());
  p.save();  // (not started: nothing)
  CHECK_EQ(g_pet_saves, 0);
  CHECK_EQ(p.onScreen(1000, true, 5), 0);  // (not started: nothing, and it doesn't start it)
  CHECK(!p.started());
  CHECK_EQ(p.update(5000, true, 7), 0);  // starts: no file, a new one
  CHECK(p.started());
  NEEDS(p, 70, 60, 80, 70);
  CHECK_EQ(p.seed(), 0x9d1324e7u);  // FNV-1a of the key (tools/consts.py)
  CHECK_EQ(p.stats().born, 0);      // (the time isn't known)
  CHECK_EQ(p.stats().day, 0u);  // (no day known)
  CHECK_EQ(g_pet_saves, 0);  // (saved when asked)
  p.save();
  CHECK_EQ(g_pet_saves, 1);
  uint8_t want[36];
  hex(want, "504554322400463c50460000e724139d000000000000000000000000000000006fa52963");
  CHECK_EQ(g_pet_len, 36);
  CHECK(memcmp(g_pet, want, 36) == 0);
  p.save();  // nothing changed
  CHECK_EQ(g_pet_saves, 1);
  // the time known: when it hatched, and the time it's saved
  noPetFile();
  g_clock = 1700000000;
  Pet q = newPet();
  q.update(5000, true, 0);
  CHECK_EQ(q.stats().born, 1700000000);
  g_clock = 1700003600;
  q.update(5000, true, 1);  // (a bite: changed)
  q.save();
  hex(want, "504554322400493c50460000e724139d10ff536500f153650300000000000000ed62ed84");
  CHECK(memcmp(g_pet, want, 36) == 0);
  // a key with an FNV-1a of 0: its seed is 1, never 0
  hex(g_key, "f30f6593f20fda0d967c2917cdf2450bb471ce53c11f1e7fb2c3112839fd848d");
  CHECK_EQ(Pet::seedOf(g_key), 1);
}

TEST(pet_saved_format) {
  CHECK_EQ(sizeof(PetSave), 36);
  CHECK_EQ(offsetof(PetSave, magic), 0);
  CHECK_EQ(offsetof(PetSave, size), 4);
  CHECK_EQ(offsetof(PetSave, fed), 6);
  CHECK_EQ(offsetof(PetSave, curious), 7);
  CHECK_EQ(offsetof(PetSave, rested), 8);
  CHECK_EQ(offsetof(PetSave, happy), 9);
  CHECK_EQ(offsetof(PetSave, gap), 10);
  CHECK_EQ(offsetof(PetSave, seed), 12);
  CHECK_EQ(offsetof(PetSave, rtc), 16);
  CHECK_EQ(offsetof(PetSave, born), 20);
  CHECK_EQ(offsetof(PetSave, day_fed), 24);
  CHECK_EQ(offsetof(PetSave, day_cur), 25);
  CHECK_EQ(offsetof(PetSave, pad), 26);
  CHECK_EQ(offsetof(PetSave, day), 28);
  CHECK_EQ(offsetof(PetSave, sum), 32);
  CHECK_EQ(PET_MAGIC, 0x32544550);     // "PET2"
  CHECK_EQ(PET_MAGIC_V1, 0x31544550);  // "PET1"
  // a PET1 file from before (its gap bytes not 0: they're in the check, and kept as they are; its
  // day, uptime then: not known now, saved as PET2)
  uint8_t f[36];
  hex(f, "50455431240032281e2d1234e724139d00f15365805abb64000000008913000071971874");
  PetSave s;
  memcpy(&s, f, 36);
  CHECK_EQ(Pet::check(s), 0x74189771u);
  memcpy(g_pet, f, 36);
  g_pet_len = 36;
  g_pet_saves = 0;
  makeKey(g_key, 2);
  g_clock = 1700000000;  // (the time it was saved: no time away)
  Pet p = newPet();
  p.update(6000, true, 0);
  NEEDS(p, 50, 40, 30, 45);
  CHECK_EQ(p.seed(), 0x9d1324e7u);  // (its own look, not the key's now)
  CHECK_EQ(p.stats().born, 1690000000);
  p.treat(0, 0);  // (changed, by nothing)
  p.save();
  CHECK_EQ(g_pet_saves, 1);
  uint8_t f2[36];
  hex(f2, "50455432240032281e2d1234e724139d00f15365805abb640000000000000000ac97c263");
  CHECK(memcmp(g_pet, f2, 36) == 0);  // the same bytes back, as PET2 (day 0)
}

TEST(pet_bad_files) {
  makeKey(g_key, 2);
  g_clock = 0;
  for (int bad = 0; bad < 7; bad++) {
    petFile(50, 40, 30, 45, 0);
    PetSave* s = (PetSave*)g_pet;
    if (bad == 0) s->magic ^= 1;
    if (bad == 6) { s->magic = 0x33544550; s->sum = Pet::check(*s); }  // ("PET3": its check right)
    if (bad == 1) { s->size = 35; s->sum = Pet::check(*s); }
    if (bad == 2) s->sum ^= 0x100;
    if (bad == 3) g_pet_len = 35;
    if (bad == 4) g_pet[7] ^= 1;  // (a need changed: the check doesn't match)
    if (bad == 5) g_pet[11] ^= 1;  // (the gap is checked too)
    Pet p = newPet();
    p.update(6000, true, 0);
    NEEDS(p, 70, 60, 80, 70);  // a new one
    CHECK_EQ(p.seed(), 0xde3a19afu);
  }
  petFile(50, 40, 30, 45, 0);
  g_pet_len = 40;  // (longer: the start is read)
  Pet p = newPet();
  p.update(6000, true, 0);
  NEEDS(p, 50, 40, 30, 45);
}

TEST(pet_time_away) {
  makeKey(g_key, 3);
  const uint32_t T = 1700000000;
  // 5 hours off: 300 minutes of sleep
  petFile(50, 40, 30, 45, T);
  g_clock = T + 5 * 3600;
  Pet p = newPet();
  p.update(6000, true, 0);
  NEEDS(p, 40, 25, 100, 25);
  p.save();
  CHECK_EQ(g_pet_saves, 1);  // (changed)
  // a month: as a week (it hibernated), every need at its floor, fully rested
  petFile(50, 40, 30, 45, T);
  g_clock = T + 30 * 86400;
  Pet q = newPet();
  q.update(6000, true, 0);
  NEEDS(q, 15, 10, 100, 10);
  // a week exactly
  petFile(100, 100, 0, 100, T);
  g_clock = T + 7 * 86400;  // 10080 minutes
  Pet q2 = newPet();
  q2.update(6000, true, 0);
  NEEDS(q2, 15, 10, 100, 10);
  // the cap keeps the time in ms from wrapping: 4294968 s (49.7 days) uncapped would be 704 ms
  petFile(100, 100, 0, 100, T);
  g_clock = T + 4294968;
  Pet q3 = newPet();
  q3.update(6000, true, 0);
  NEEDS(q3, 15, 10, 100, 10);
  // under a floor already: kept there
  petFile(3, 4, 30, 5, T);
  g_clock = T + 7 * 86400;
  Pet r = newPet();
  r.update(6000, true, 0);
  NEEDS(r, 3, 4, 100, 5);
  // the floors exactly: fed 15 + 30 minutes' worth stays above
  petFile(16, 11, 30, 11, T);
  g_clock = T + 30 * 60;  // 30 min: fed -1, curious -1, happy -2
  Pet r2 = newPet();
  r2.update(6000, true, 0);
  NEEDS(r2, 15, 10, 45, 10);
  // no time away: the clock not known, behind, the same, or the file's time not known
  const uint32_t clocks[4] = {0, T - 3600, T, T + 5 * 3600};
  const uint32_t rtcs[4] = {T, T, T, 0};
  for (int i = 0; i < 4; i++) {
    petFile(50, 40, 30, 45, rtcs[i]);
    g_clock = clocks[i];
    Pet a = newPet();
    a.update(6000, true, 0);
    NEEDS(a, 50, 40, 30, 45);
    a.save();
    CHECK_EQ(g_pet_saves, 0);  // (nothing changed: not written)
  }
  // under a minute away: nothing
  petFile(50, 40, 30, 45, T);
  g_clock = T + 59;
  Pet b = newPet();
  b.update(6000, true, 0);
  NEEDS(b, 50, 40, 30, 45);
  b.save();
  CHECK_EQ(g_pet_saves, 0);
}

TEST(pet_ageing) {
  noPetFile();
  makeKey(g_key, 4);
  g_clock = 0;
  Pet p = newPet();
  p.update(0, true, 0);
  p.update(59999, true, 0);  // under a minute: nothing yet
  NEEDS(p, 70, 60, 80, 70);
  p.update(60000 * 30, true, 0);  // 30 minutes on screen
  NEEDS(p, 69, 59, 70, 68);
  p.update(60000 * 30 + 59999, false, 0);  // (the screen goes off)
  p.update(60000 * 90, false, 0);  // an hour off: asleep
  NEEDS(p, 67, 56, 100, 64);
  // the time before an update counts as the screen was then (on here, though it's off now)
  p.update(60000 * 90, true, 0);
  p.update(60000 * 120, false, 0);  // 30 minutes on
  NEEDS(p, 66, 55, 90, 62);
  // whole minutes: the rest carries over
  noPetFile();
  Pet q = newPet();
  q.update(0, false, 0);
  q.update(150000, false, 0);  // 2.5 min: 2 used (+1 rested)
  CHECK_EQ(q.stats().rested, 81);
  q.update(240000, false, 0);  // 1.5 more (2 with the half carried)
  CHECK_EQ(q.stats().rested, 82);
  // a minute exactly is a minute (marked changed, though too little to move a need)
  noPetFile();
  Pet m = newPet();
  m.update(1001, false, 0);
  m.save();
  CHECK_EQ(g_pet_saves, 1);
  m.update(61000, false, 0);
  m.save();
  CHECK_EQ(g_pet_saves, 1);  // (59.999 s)
  m.update(61001, false, 0);
  m.save();
  CHECK_EQ(g_pet_saves, 2);
  NEEDS(m, 70, 60, 80, 70);
  // (watched minute by minute, a need never drops: each minute is too little on its own)
  m.update(61001, true, 0);
  for (int i = 1; i <= 120; i++) m.update(61001 + 60000u * i, true, 0);
  NEEDS(m, 70, 60, 80, 70);
  // screen time: tired down to 5 at least
  noPetFile();
  Pet r = newPet();
  r.update(0, true, 0);
  r.update(60000u * 600, true, 0);  // 10 hours on
  NEEDS(r, 50, 30, 5, 30);
}

TEST(pet_feeding) {
  noPetFile();
  makeKey(g_key, 5);
  Pet p = newPet();
  CHECK_EQ(p.update(1000, true, 100), 0);
  CHECK_EQ(p.update(2000, true, 103), 3);  // 3 packets: +9
  CHECK_EQ(p.stats().fed, 79);
  CHECK_EQ(p.stats().day_fed, 9);
  CHECK_EQ(p.update(3000, true, 103), 0);
  CHECK_EQ(p.update(4000, true, 200), 97);  // up to the day's cap (+70)
  CHECK_EQ(p.stats().fed, 100);
  CHECK_EQ(p.stats().day_fed, 70);
  CHECK_EQ(p.update(5000, true, 210), 10);  // (counted, but no more food today)
  CHECK_EQ(p.stats().day_fed, 70);
  // the radio's count jumping: wraps in 32 bits (got * 3 too)
  CHECK_EQ(p.update(5500, true, 209), 0xFFFFFFFFu);
  // a saved day already past the caps (not from this code): nothing more today
  petFile(50, 40, 30, 45, 0);
  ((PetSave*)g_pet)->day_fed = 80;
  ((PetSave*)g_pet)->day_cur = 90;
  ((PetSave*)g_pet)->sum = Pet::check(*(PetSave*)g_pet);
  Pet o = newPet();
  o.update(6000, true, 0);
  o.onAdvert(true);
  o.update(6000, true, 10);
  NEEDS(o, 50, 40, 30, 45);
  CHECK_EQ(o.stats().day_fed, 80);
  // adverts (+2) and new nodes (+15), to the day's cap (+60) (at 1001: today began at 1000 | 1)
  noPetFile();
  Pet q = newPet();
  q.update(1001, true, 0);
  q.onAdvert(true); q.onAdvert(true); q.onAdvert(false); q.onAdvert(false); q.onAdvert(false);
  CHECK_EQ(q.stats().curious, 60);  // (counted; added at the next update)
  q.update(1001, true, 0);
  CHECK_EQ(q.stats().curious, 100);
  CHECK_EQ(q.stats().day_cur, 40);
  q.update(1001, true, 0);  // (counted once)
  CHECK_EQ(q.stats().day_cur, 40);
  q.onAdvert(false);
  q.update(1001, true, 0);
  CHECK_EQ(q.stats().day_cur, 42);
  q.onAdvert(true);
  q.update(1001, true, 0);
  CHECK_EQ(q.stats().day_cur, 59);
  q.onAdvert(false); q.onAdvert(false);  // (+4 wanted, 1 left)
  q.update(1001, true, 0);
  CHECK_EQ(q.stats().day_cur, 60);
  noPetFile();
  Pet r = newPet();
  r.update(1000, true, 0);
  for (int i = 0; i < 256; i++) r.onAdvert(false);  // (the count stops at 250: it doesn't wrap to 0)
  r.update(1000, true, 0);
  CHECK_EQ(r.stats().day_cur, 60);
  // the same even millisecond again: no new day (2026-12-20: it started at now | 1, so it was one)
  {
    noPetFile();
    Pet e = newPet();
    e.update(1000, true, 0);
    e.onAdvert(true);
    e.update(1000, true, 0);
    CHECK_EQ(e.stats().day_cur, 17);
    e.update(1000, true, 0);
    CHECK_EQ(e.stats().day_cur, 17);
  }
  // the time never known (no day): every 24 h of running time, from when it started (1000)
  CHECK_EQ(r.stats().day, 0u);
  r.update(1000 + 86400000, true, 0);
  CHECK_EQ(r.stats().day_cur, 60);
  r.update(1000 + 86400001, true, 0);  // past it: a new day
  CHECK_EQ(r.stats().day_cur, 0);
  r.onAdvert(true);
  r.update(1000 + 86400001, true, 0);
  CHECK_EQ(r.stats().day_cur, 17);
  r.update(1000 + 86400001 + 86400000, true, 0);
  CHECK_EQ(r.stats().day_cur, 17);
  r.update(1000 + 86400001 + 86400001, true, 0);
  CHECK_EQ(r.stats().day_cur, 0);
}

// the day's caps from the local day (2026-12-20): they start over at local midnight, never at a
// reboot; a day not known yet is taken as today's, the caps kept
static uint32_t g_day = 0x80000000u;
static uint32_t dayNow() { return g_day; }
TEST(pet_local_day) {
  noPetFile();
  makeKey(g_key, 21);
  g_clock = 1700000000;
  g_day = 20000;
  Pet p(petRd, petWr, clockNow, keyNow, dayNow);
  p.update(1000, true, 0);
  CHECK_EQ(p.stats().day, 20000u);
  p.update(1000, true, 30);
  CHECK_EQ(p.stats().day_fed, 70);  // (capped)
  p.update(1000 + 100000000u, true, 30);  // more than 24 h running, the same day: kept
  CHECK_EQ(p.stats().day_fed, 70);
  g_day = 20001;  // midnight
  p.update(1000 + 100000001u, true, 30);
  CHECK_EQ(p.stats().day_fed, 0);
  CHECK_EQ(p.stats().day, 20001u);
  p.update(1000 + 100000001u, true, 40);
  CHECK_EQ(p.stats().day_fed, 30);
  p.save();
  // a reboot (uptime from 0 again), the same day: kept
  Pet q(petRd, petWr, clockNow, keyNow, dayNow);
  q.update(5000, true, 0);
  CHECK_EQ(q.stats().day_fed, 30);
  CHECK_EQ(q.stats().day, 20001u);
  // a reboot with the time not known yet: kept, even past 24 h... of nothing; then known: the same day
  g_day = 0x80000000u;
  Pet r(petRd, petWr, clockNow, keyNow, dayNow);
  r.update(5000, true, 0);
  CHECK_EQ(r.stats().day_fed, 30);
  r.update(6000, true, 0);
  CHECK_EQ(r.stats().day_fed, 30);
  g_day = 20001;
  r.update(7000, true, 0);
  CHECK_EQ(r.stats().day_fed, 30);
  // known after a power cycle that crossed midnight: a new day
  g_day = 20003;
  r.update(8000, true, 0);
  CHECK_EQ(r.stats().day_fed, 0);
  CHECK_EQ(r.stats().day, 20003u);
  // the clock set back a day: that day taken, the caps kept
  r.update(8000, true, 10);
  CHECK_EQ(r.stats().day_fed, 30);
  g_day = 20002;
  r.update(9000, true, 10);
  CHECK_EQ(r.stats().day_fed, 30);
  CHECK_EQ(r.stats().day, 20002u);
  // an older file (PET1, its day uptime) or a hatch while the time isn't known: day 0, taken as today's
  petFile(50, 40, 30, 45, 0, 0);
  ((PetSave*)g_pet)->magic = PET_MAGIC_V1;
  ((PetSave*)g_pet)->day = 123456789;  // (an uptime)
  ((PetSave*)g_pet)->day_fed = 66;
  ((PetSave*)g_pet)->sum = Pet::check(*(PetSave*)g_pet);
  g_day = 20010;
  Pet v(petRd, petWr, clockNow, keyNow, dayNow);
  v.update(1000, true, 0);
  CHECK_EQ(v.stats().day, 20010u);
  CHECK_EQ(v.stats().day_fed, 66);
  CHECK_EQ(v.stats().magic, PET_MAGIC);
  v.save();
  CHECK_EQ(((PetSave*)g_pet)->magic, PET_MAGIC);
  noPetFile();
  g_day = 0x80000000u | 3;
  Pet h(petRd, petWr, clockNow, keyNow, dayNow);
  h.update(1000, true, 0);
  CHECK_EQ(h.stats().day, 0u);
  g_day = 20011;
  h.update(2000, true, 0);
  CHECK_EQ(h.stats().day, 20011u);
  // a new one (reset) with the day known: saved with it at once
  g_day = 20012;
  h.reset(3000);
  CHECK_EQ(((PetSave*)g_pet)->day, 20012u);
}

TEST(pet_reactions) {
  noPetFile();
  makeKey(g_key, 6);
  Pet p = newPet();
  p.update(0, true, 0);
  CHECK_EQ(p.reaction(0), 0);
  CHECK(p.pet(500));  // (none yet: not held back)
  CHECK_EQ(p.stats().happy, 78);
  CHECK_EQ(p.reaction(500), 1);
  CHECK_EQ(p.reaction(2099), 1);
  CHECK_EQ(p.reaction(2100), 0);  // 1.6 s
  CHECK_EQ(p.reactionAt(), 500);
  CHECK_EQ(p.reactionLen(), 1600);
  CHECK(!p.pet(1699));  // 1.2 s between
  CHECK(p.pet(1700));
  CHECK_EQ(p.stats().happy, 86);
  CHECK(!p.boop(2299));  // 0.6 s after any reaction
  CHECK(p.boop(2300));
  CHECK_EQ(p.stats().happy, 89);
  CHECK_EQ(p.reaction(3199), 3);
  CHECK_EQ(p.reaction(3200), 0);  // 0.9 s
  CHECK(p.boop(2900, 9000));
  CHECK_EQ(p.reaction(11899), 3);
  CHECK_EQ(p.reaction(11900), 0);
  CHECK_EQ(p.mood(11000), Pet::EXCITED);
  p.play(20000);  // +18 (to 100 at most), a little tired (-4)
  CHECK_EQ(p.stats().happy, 100);
  CHECK_EQ(p.stats().rested, 76);
  CHECK_EQ(p.reaction(23199), 2);
  CHECK_EQ(p.reaction(23200), 0);  // 3.2 s
  p.greet(30000);  // a happy wiggle
  CHECK_EQ(p.reaction(31599), 1);
  CHECK_EQ(p.reaction(31600), 0);
  CHECK(!p.pet(31199));  // (a greeting holds back a stroke too)
  // playing tires it down to 2
  petFile(50, 50, 7, 50, 0);
  Pet q = newPet();
  q.update(6000, true, 0);
  q.play(7000);
  CHECK_EQ(q.stats().rested, 3);
  q.play(8000);
  CHECK_EQ(q.stats().rested, 2);
  q.play(9000);
  CHECK_EQ(q.stats().rested, 2);
  // meeting another Starlit, an event's treat
  petFile(50, 95, 50, 50, 0);
  Pet r = newPet();
  r.update(6000, true, 0);
  r.meet();
  CHECK_EQ(r.stats().happy, 60);
  CHECK_EQ(r.stats().curious, 100);
  r.treat(15, 20);
  CHECK_EQ(r.stats().happy, 75);
  CHECK_EQ(r.stats().curious, 100);
  r.save();
  CHECK_EQ(g_pet_saves, 1);  // (changed)
  // across the millis wrap
  noPetFile();
  Pet w = newPet();
  w.update(0xFFFFFF00u, true, 0);
  CHECK(w.pet(0xFFFFFF00u));
  CHECK_EQ(w.reaction(0x00000500u), 1);  // 1536 ms in
  CHECK(!w.pet(0x00000300u));  // 1024 ms in
  CHECK(w.pet(0x00000400u));   // 1280 ms in
}

TEST(pet_mood) {
  makeKey(g_key, 7);
  g_clock = 0;
  struct { uint8_t fed, cur, rest, happy; int mood; } cases[] = {
    {70, 60, 80, 70, Pet::HAPPY},   {61, 51, 51, 61, Pet::HAPPY},   {60, 51, 51, 61, Pet::CONTENT},
    {61, 50, 51, 61, Pet::CONTENT}, {61, 51, 50, 61, Pet::CONTENT}, {61, 51, 51, 60, Pet::CONTENT},
    {50, 50, 24, 50, Pet::SLEEPY},  {50, 50, 25, 50, Pet::CONTENT}, {24, 50, 50, 50, Pet::HUNGRY},
    {25, 50, 50, 50, Pet::CONTENT}, {50, 50, 50, 19, Pet::SAD},     {50, 50, 50, 20, Pet::CONTENT},
    {50, 24, 50, 50, Pet::BORED},   {50, 25, 50, 50, Pet::CONTENT},
    // in order: sleepy, hungry, sad, bored
    {10, 10, 10, 10, Pet::SLEEPY},  {10, 10, 30, 10, Pet::HUNGRY},  {30, 10, 30, 10, Pet::SAD},
  };
  for (auto& c : cases) {
    petFile(c.fed, c.cur, c.rest, c.happy, 0);
    Pet p = newPet();
    p.update(6000, true, 0);
    CHECK_EQ(p.mood(6000), c.mood);
  }
  petFile(10, 10, 10, 10, 0);
  Pet p = newPet();
  p.update(6000, true, 0);
  p.boop(6000);
  CHECK_EQ(p.mood(6000), Pet::EXCITED);  // (a reaction comes first)
  CHECK_EQ(p.mood(6900), Pet::SLEEPY);
  // the values are sent to nearby Starlits: they stay
  CHECK_EQ(Pet::CONTENT, 0); CHECK_EQ(Pet::HAPPY, 1); CHECK_EQ(Pet::EXCITED, 2); CHECK_EQ(Pet::SLEEPY, 3);
  CHECK_EQ(Pet::HUNGRY, 4); CHECK_EQ(Pet::BORED, 5); CHECK_EQ(Pet::SAD, 6);
  CHECK_STR(Pet::moodName(Pet::CONTENT), "content");
  CHECK_STR(Pet::moodName(Pet::SAD), "a bit sad");
  CHECK_STR(Pet::moodName(Pet::BORED), "bored");
  // the device's state, in order
  CHECK(p.contextLine() == NULL);
  p.setContext(Pet::CTX_CHARGING);
  CHECK_STR(p.contextLine(), "it's charging up");
  p.setContext(Pet::CTX_CHARGING | Pet::CTX_LOWBATT);
  CHECK_STR(p.contextLine(), "it's drowsy: battery low");
  p.setContext(Pet::CTX_CHARGING | Pet::CTX_LOWBATT | Pet::CTX_LOWPOWER);
  CHECK_STR(p.contextLine(), "it's napping: low power");
  p.setContext(Pet::CTX_LOWPOWER | Pet::CTX_NIGHT);
  CHECK_STR(p.contextLine(), "it's asleep: night hours");
  p.setContext(Pet::CTX_NIGHT | Pet::CTX_MAIL);
  CHECK_STR(p.contextLine(), "it has mail: tap it");
  p.setContext(0x3F);
  CHECK_STR(p.contextLine(), "it's worried: SOS is on");
  CHECK_EQ(p.context(), 0x3F);
  CHECK_EQ(Pet::CTX_SOS, 1); CHECK_EQ(Pet::CTX_NIGHT, 2); CHECK_EQ(Pet::CTX_LOWPOWER, 4);
  CHECK_EQ(Pet::CTX_MAIL, 8); CHECK_EQ(Pet::CTX_LOWBATT, 16); CHECK_EQ(Pet::CTX_CHARGING, 32);
}

static void lookIs(uint32_t seed, int kind_of, int kind, int colour, int eyes, int head, int build, int top, int tail, int wing, int marks) {
  Pet::Look l = Pet::lookOf(seed, kind_of);
  CHECK_EQ(l.kind, kind); CHECK_EQ(l.colour, colour); CHECK_EQ(l.eyes, eyes);
  CHECK_EQ(l.head, head); CHECK_EQ(l.build, build);
  CHECK_EQ(l.top, top); CHECK_EQ(l.tail, tail); CHECK_EQ(l.wing, wing); CHECK_EQ(l.marks, marks);
}

TEST(pet_look) {
  // seeds from made-up keys, and their looks (both worked out apart from this code: tools/consts.py)
  uint8_t k[PET_KEY_LEN];
  makeKey(k, 1); CHECK_EQ(Pet::seedOf(k), 0x9d1324e7u);
  makeKey(k, 2); CHECK_EQ(Pet::seedOf(k), 0xde3a19afu);
  makeKey(k, 4); CHECK_EQ(Pet::seedOf(k), 0xcd327995u);
  makeKey(k, 10); CHECK_EQ(Pet::seedOf(k), 0xe578847du);
  //            seed       kind_of kind col eyes head build top tail wing marks
  lookIs(0x9d1324e7u, -1, Pet::DRAKE, 7, 2, 3, 2, 0, 0, 1, 1);
  lookIs(0xde3a19afu, -1, Pet::FLUFF, 7, 0, 1, 0, 1, 2, 0, 2);
  lookIs(0xcd327995u, -1, Pet::GLIMMER, 5, 0, 2, 0, 3, 3, 2, 2);
  lookIs(0xe578847du, -1, Pet::EMBER, 5, 2, 2, 4, 2, 2, 1, 1);
  lookIs(0xdeadbeefu, -1, 1, 7, 3, 1, 1, 1, 2, 2, 1);
  lookIs(0xdeadbeefu, 2, 2, 7, 3, 1, 1, 2, 3, 2, 1);  // as a Glimmer
  lookIs(0x12345678u, -1, 3, 0, 3, 0, 0, 3, 2, 0, 0);
  lookIs(0x12345678u, 2, 2, 0, 3, 0, 0, 2, 3, 2, 0);
  lookIs(0x0000FFFFu, -1, 3, 7, 3, 0, 1, 3, 1, 2, 2);
  lookIs(0xFFFFFFFFu, -1, 3, 7, 3, 0, 1, 3, 0, 2, 0);
  lookIs(0x80000000u, -1, 0, 0, 0, 3, 1, 3, 0, 1, 1);
  lookIs(0x80000000u, 2, 2, 0, 0, 3, 1, 1, 3, 2, 1);
  lookIs(0x00000001u, -1, 0, 1, 0, 0, 0, 0, 2, 1, 0);
  lookIs(0x00000008u, -1, 1, 0, 0, 0, 0, 0, 1, 2, 0);
  CHECK_STR(Pet::kindName(Pet::DRAKE), "Drake");
  CHECK_STR(Pet::kindName(Pet::FLUFF), "Fluff");
  CHECK_STR(Pet::kindName(Pet::GLIMMER), "Glimmer");
  CHECK_STR(Pet::kindName(Pet::EMBER), "Ember");
  CHECK_STR(Pet::kindName(5), "Fluff");  // (only the low 2 bits)
  // every seed: each part in range; a Glimmer floats (no tail) with petal wings; each part its
  // kind's own about half the time, and every choice turns up
  int seen_top[4] = {}, seen_tail[4] = {}, seen_wing[3] = {}, seen_marks[3] = {}, own_top = 0, n = 0;
  static const uint8_t OWN_TOP[4] = {Pet::TOP_HORNS, Pet::TOP_CRYSTAL, Pet::TOP_STALKS, Pet::TOP_FLAME};
  for (uint32_t s = 1; s < 40000; s++) {
    uint32_t seed = s * 2654435761u;
    Pet::Look l = Pet::lookOf(seed);
    if (l.kind != ((seed >> 3) & 3) || l.colour > 7 || l.eyes > 3 || l.head > 4 || l.build > 4 || l.top > 3 || l.marks > 2) { CHECK(false); break; }
    if (l.kind == Pet::GLIMMER && (l.tail != Pet::TAIL_NONE || l.wing != Pet::WING_PETAL)) { CHECK(false); break; }
    if (l.kind != Pet::GLIMMER && l.tail > Pet::TAIL_FLAME) { CHECK(false); break; }
    seen_top[l.top]++; seen_tail[l.tail]++; seen_wing[l.wing]++; seen_marks[l.marks]++;
    own_top += l.top == OWN_TOP[l.kind];
    n++;
  }
  for (int i = 0; i < 4; i++) CHECK(seen_top[i] > 0);
  for (int i = 0; i < 4; i++) CHECK(seen_tail[i] > 0);
  for (int i = 0; i < 3; i++) CHECK(seen_wing[i] > 0);
  for (int i = 0; i < 3; i++) CHECK(seen_marks[i] > n / 4);
  CHECK(own_top > n * 45 / 100 && own_top < n * 55 / 100);
}

TEST(pet_reset) {
  noPetFile();
  makeKey(g_key, 8);
  g_clock = 1700000000;
  Pet p = newPet();
  p.update(1000, true, 0);
  p.play(1000);
  p.update(1000 + 60000 * 60, true, 50);
  uint32_t seed = p.seed();
  makeKey(g_key, 9);  // (a new key: the look is kept)
  g_clock = 1700001000;
  p.reset(5000000);
  NEEDS(p, 70, 60, 80, 70);
  CHECK_EQ(p.seed(), seed);
  CHECK_EQ(p.stats().born, 1700001000);
  CHECK_EQ(p.stats().day, 0u);  // (no day known)
  CHECK_EQ(p.stats().day_fed, 0);
  CHECK_EQ(g_pet_saves, 1);  // saved at once
  CHECK_EQ(((PetSave*)g_pet)->fed, 70);
  CHECK_EQ(((PetSave*)g_pet)->rtc, 1700001000);
  // before it started (the page not yet seen since boot): not saved, and the file wins when it
  // starts (as it always did)
  petFile(50, 40, 30, 45, 0);
  Pet q = newPet();
  q.reset(100);
  CHECK_EQ(g_pet_saves, 0);
  CHECK_EQ(q.seed(), 0);  // (the seed it had: none yet)
  CHECK_EQ(q.stats().fed, 70);
  q.update(6000, true, 0);
  NEEDS(q, 50, 40, 30, 45);
}

TEST(pet_millis_wrap) {
  noPetFile();
  makeKey(g_key, 11);
  g_clock = 0;
  const uint32_t T0 = 0xFFFFFFFFu - 30000;
  Pet p = newPet();
  p.update(T0, false, 0);
  CHECK_EQ(p.stats().day, 0u);
  p.update(T0 + 600000, false, 0);  // 10 minutes off, across the wrap: +5 rested
  CHECK_EQ(p.stats().rested, 85);
  p.update(T0 + 600000 + 59999, false, 0);
  CHECK_EQ(p.stats().rested, 85);
  p.update(T0 + 720000, false, 0);  // (2 more)
  CHECK_EQ(p.stats().rested, 86);
  // the day's caps across the wrap
  p.update(T0 + 720000, false, 10);
  CHECK_EQ(p.stats().day_fed, 30);
  p.update(T0 + 86400000u, false, 10);
  CHECK_EQ(p.stats().day_fed, 30);
  p.update(T0 + 86400001u, false, 10);
  CHECK_EQ(p.stats().day_fed, 0);
  // a reboot with the time not known: the caps kept (2026-12-20: they started over at each one)
  petFile(50, 40, 30, 45, 0, 0);
  ((PetSave*)g_pet)->day_fed = 70;
  ((PetSave*)g_pet)->sum = Pet::check(*(PetSave*)g_pet);
  Pet q = newPet();
  q.update(20000, true, 0);
  CHECK_EQ(q.stats().day_fed, 70);
  q.update(20000 + 86400000u, true, 0);
  CHECK_EQ(q.stats().day_fed, 70);
  q.update(20000 + 86400001u, true, 0);  // (24 h running since it started)
  CHECK_EQ(q.stats().day_fed, 0);
}
