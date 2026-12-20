// The saved files' loaders (corrupt flash): spam rules, mute list, pet, random events, today's finds,
// battery history, sound prefs. The first byte picks the file; its right magic is put in most times.
#include "common.h"
#include "SpamFilter.h"
#include "MuteList.h"
#include "Pet.h"
#include "RandomEvents.h"
#include "TodayFinds.h"
#include "Battery.h"
#include "Sounds.h"
using namespace vesper;
static std::vector<uint8_t> g;
static bool rdb(void* into, size_t len) { if (g.size() < len) return false; if (len) memcpy(into, g.data(), len); return true; }
static int rdi(void* into, size_t len) { size_t k = g.size() < len ? g.size() : len; if (k) memcpy(into, g.data(), k); return (int)k; }
static void wr(const void*, size_t) {}
static uint32_t clk() { return 1766000000u; }
static uint8_t key32[32] = {1, 2, 3};
static const uint8_t* keyf() { return key32; }
static uint32_t rnd(uint32_t lo, uint32_t hi) { return lo + (hi > lo ? (lo * 7 + 3) % (hi - lo) : 0); }
static void nop() {}
static void trt(int, int) {}
static uint32_t dayf() { return 20000; }
static void setMagic(uint32_t m, FuzzedDataProvider& f) { if (g.size() >= 4 && f.ConsumeBool()) memcpy(g.data(), &m, 4); }
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
  FuzzedDataProvider f(d, n);
  int which = f.ConsumeIntegralInRange<int>(0, 6);
  size_t len = f.ConsumeIntegralInRange<size_t>(0, 1400);
  bool exact = f.ConsumeBool();
  uint32_t now = f.ConsumeIntegral<uint32_t>();
  std::vector<uint8_t> rest;
  switch (which) {
    case 0: { if (exact) len = sizeof(SpamFilter::Data); g = f.ConsumeBytes<uint8_t>(len); if (exact) g.resize(len); setMagic(SPAM_MAGIC, f);
      SpamFilter sf; sf.begin(rdb, wr);
      for (int i = 0; i < sf.blockCount(); i++) ORACLE(strlen(sf.block(i).name) < SPAM_LEN, "block name");
      for (int i = 0; i < sf.wordCount(); i++) ORACLE(strlen(sf.word(i)) < SPAM_LEN, "word");
      uint8_t k[32] = {}; std::string t = cstr(f, 160), nm = cstr(f, 31);
      sf.checkDirect(k, nm.c_str(), t.c_str(), now); char who[32]; const char* body = spamSplitSender(t.c_str(), who, sizeof who); sf.checkChannel(k, "#x", who, body, now);
      sf.addWord("zz"); sf.blockName("yy"); sf.unblock(0); sf.removeWord(0); break; }
    case 1: { if (exact) len = sizeof(MuteList::Data); g = f.ConsumeBytes<uint8_t>(len); if (exact) g.resize(len); setMagic(MUTE_MAGIC, f);
      MuteList ml; ml.begin(rdb, wr);
      uint8_t ks[40][4]; for (int i = 0; i < 40; i++) { memset(ks[i], 0, 4); ks[i][0] = i; }
      MuteList::Channels ch = {ks, f.ConsumeIntegralInRange<int>(0, 40)};
      for (int i = 0; i < 50 && f.remaining_bytes(); i++) { uint8_t k[4] = {f.ConsumeIntegralInRange<uint8_t>(0, 45), 0, 0, 0}; ml.toggle(k, ch); ml.count(ch); }
      break; }
    case 2: { if (exact) len = sizeof(PetSave); g = f.ConsumeBytes<uint8_t>(len); if (exact) g.resize(len);
      bool forged = false; if (g.size() == sizeof(PetSave) && f.ConsumeBool()) { forged = true; PetSave s; memcpy(&s, g.data(), sizeof s); s.magic = PET_MAGIC; s.size = sizeof s; s.sum = Pet::check(s); memcpy(g.data(), &s, sizeof s); }
      Pet pet(rdi, wr, clk, keyf);
      uint32_t ms = f.ConsumeIntegral<uint32_t>();
      pet.update(ms, f.ConsumeBool(), 5);
      for (int i = 0; i < 20 && f.remaining_bytes(); i++) {
        ms += f.ConsumeIntegral<uint32_t>() % 100000000;
        pet.update(ms, f.ConsumeBool(), f.ConsumeIntegral<uint16_t>());
        pet.setContext(f.ConsumeIntegral<uint8_t>());
        int m = pet.mood(ms); ORACLE(m >= 0 && m <= 6, "mood"); Pet::moodName(m); pet.contextLine();
        const PetSave& s = pet.stats(); if (!forged) ORACLE(s.fed <= 100 && s.curious <= 100 && s.rested <= 100 && s.happy <= 100, "needs 0..100");
        Pet::Look l = Pet::lookOf(pet.seed()); ORACLE(l.kind < 4, "kind"); Pet::kindName(l.kind);
        pet.treat(f.ConsumeIntegralInRange<int>(-50, 50), f.ConsumeIntegralInRange<int>(-50, 50)); pet.meet(); pet.save();
      }
      break; }
    case 3: { if (exact) len = f.ConsumeBool() ? sizeof(EventSave) : sizeof(EventSaveV1); g = f.ConsumeBytes<uint8_t>(len); if (exact) g.resize(len); setMagic(f.ConsumeBool() ? EVENTS_MAGIC : EVENTS_MAGIC_V1, f);
      RandomEvents::Board b = {rdi, wr, rnd, nop, nop, trt};
      RandomEvents ev(b); ev.begin();
      uint32_t ms = f.ConsumeIntegral<uint32_t>();
      for (int i = 0; i < 40 && f.remaining_bytes(); i++) {
        int op = f.ConsumeIntegralInRange<int>(0, 6); bool tk = f.ConsumeBool();
        char out[40];
        if (op == 0) ev.tick(f.ConsumeBool(), ms); else if (op == 1) ev.start(ms); else if (op == 2) ev.advance(ms);
        else if (op == 3) ev.useFree(ms, tk, now); else if (op == 4) ev.catchIt(ms); else if (op == 5) { ev.freeText(out, sizeof out, ms, tk, now); ORACLE(strlen(out) < 40, "freeText"); }
        else { const char* l = ev.line(ms, tk, now); if (l) { volatile size_t z = strlen(l); (void)z; } }
        ORACLE(ev.freq() <= 3, "freq");
        ms += f.ConsumeIntegral<uint16_t>() * 10; now += f.ConsumeIntegral<uint16_t>();
      }
      break; }
    case 4: { if (exact) len = f.ConsumeBool() ? sizeof(TodayFinds::F) : TodayFinds::F_V3_SIZE; g = f.ConsumeBytes<uint8_t>(len); if (exact) g.resize(len); setMagic(f.ConsumeBool() ? FINDS_MAGIC : FINDS_MAGIC_V3, f);
      TodayFinds tf; tf.begin(rdi, wr, dayf);
      for (int k = 0; k < 10; k++) { char out[48]; int on = f.ConsumeIntegralInRange<int>(1, 48); if (tf.line(k, out, on)) ORACLE((int)strlen(out) < on, "finds line"); }
      tf.hops(f.ConsumeIntegral<uint8_t>(), "x"); tf.met("y"); tf.save(); break; }
    case 5: { if (exact) len = sizeof(BatteryHistory::Data); g = f.ConsumeBytes<uint8_t>(len); if (exact) g.resize(len); setMagic(f.ConsumeBool() ? BATT_LOG_MAGIC : BATT_LOG_MAGIC_V1, f);
      BatteryHistory bh; bh.begin(rdi, wr, now);
      ORACLE(bh.count() <= BATT_LOG_N, "count");
      for (int i = 0; i < bh.count(); i++) { bh.at(i); bh.mvAt(i); bh.tempAt(i); }
      bh.lastPercent();
      for (int i = 0; i < 5 && f.remaining_bytes(); i++) bh.add(f.ConsumeIntegral<uint8_t>(), f.ConsumeIntegral<uint16_t>(), f.ConsumeIntegralInRange<int>(-300, 300), f.ConsumeBool(), now + i * 900);
      break; }
    case 6: { if (exact) len = 8; g = f.ConsumeBytes<uint8_t>(len); if (exact) g.resize(len); setMagic(SND_MAGIC, f);
      SoundPrefs p; int th = f.ConsumeIntegralInRange<int>(1, 10), ch = f.ConsumeIntegralInRange<int>(1, 10);
      SoundPrefsFile::load(p, rdi, th, ch);
      ORACLE(p.theme < th && p.direct <= ch && p.channel <= ch && p.events <= 1, "sound prefs");
      break; }
  }
  return 0;
}
