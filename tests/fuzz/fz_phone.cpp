// MessageWaits: the phone's frames (and the board's replies) in any order, with loop/ack between
#include "common.h"
#include "fz_fakes.h"
using namespace vesper;
using fzt::MemHost;
namespace {
struct WaitsHost : MessageWaitsHost {
  MemHost* fs; FuzzedDataProvider* f = nullptr;
  explicit WaitsHost(MemHost* x) : fs(x) {}
  uint32_t next_ack = 0x100;
  uint32_t nowMs() override { return fs->clock; }
  bool dmContact(int) override { return f->ConsumeBool(); }
  bool dmSend(PendingDM& p, const char* text) override {
    ORACLE(strlen(text) <= 160, "dm text");  // the board's send strlen()s it
    fs->clock += 7;
    if (f->ConsumeBool()) return false;
    MessageWaits::attemptSent(p, next_ack++, f->ConsumeIntegral<uint16_t>(), fs->clock);
    return true;
  }
  const char* contactName(const uint8_t* key6) override { return key6[0] < 0x80 ? "Ann" : nullptr; }
  const char* channel(uint8_t idx, uint8_t key[6]) override {
    static const char* names[] = {"Public", "#tea", "#hiking", ""};
    if (idx > 3 || !names[idx][0]) return nullptr;
    for (int i = 0; i < 6; i++) key[i] = (uint8_t)(0xC0 + idx + i);
    return names[idx];
  }
  void echoFollow() override {}
  void echoCancel() override {}
  bool echoResult(uint8_t& heard) override { if (!f->ConsumeBool()) return false; heard = f->ConsumeIntegral<uint8_t>(); return true; }
};
}
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
  FuzzedDataProvider f(d, n);
  MemHost fs; WaitsHost h(&fs); h.f = &f;
  MessageStore st(&fs); MessageWaits w(&st, &h);
  int ops = 0;
  while (f.remaining_bytes() && ops++ < 200) {
    int op = f.ConsumeIntegralInRange<int>(0, 6);
    if (op <= 2) {  // a frame from the phone
      std::vector<uint8_t> fr;
      int kind = f.ConsumeIntegralInRange<int>(0, 2);
      if (kind == 0) { fr = {2, (uint8_t)(f.ConsumeBool() ? 0 : f.ConsumeIntegral<uint8_t>()), f.ConsumeIntegral<uint8_t>()}; uint32_t ts = f.ConsumeIntegralInRange<uint32_t>(0, 4); fr.insert(fr.end(), (uint8_t*)&ts, (uint8_t*)&ts + 4); uint8_t k = f.ConsumeIntegralInRange<uint8_t>(0x7e, 0x81); for (int i = 0; i < 6; i++) fr.push_back(k + i); }
      else if (kind == 1) { fr = {3, (uint8_t)(f.ConsumeBool() ? 0 : f.ConsumeIntegral<uint8_t>()), f.ConsumeIntegralInRange<uint8_t>(0, 5)}; uint32_t ts = f.ConsumeIntegralInRange<uint32_t>(0, 4); fr.insert(fr.end(), (uint8_t*)&ts, (uint8_t*)&ts + 4); }
      std::vector<uint8_t> tail = f.ConsumeBytes<uint8_t>(f.ConsumeIntegralInRange<size_t>(0, 250));
      fr.insert(fr.end(), tail.begin(), tail.end());
      Buf b(fr);
      int ci = w.phoneFrame(b.p, b.n, true);
      ORACLE(ci < CONV_MAX, "ci");
    } else if (op == 3) {  // MeshCore's reply frame
      std::vector<uint8_t> fr;
      int kind = f.ConsumeIntegralInRange<int>(0, 2);
      if (kind == 0) { fr = {6, 0}; uint32_t a = f.ConsumeIntegralInRange<uint32_t>(0x100, 0x104), e = f.ConsumeIntegral<uint16_t>(); fr.insert(fr.end(), (uint8_t*)&a, (uint8_t*)&a + 4); fr.insert(fr.end(), (uint8_t*)&e, (uint8_t*)&e + 4); }
      else if (kind == 1) fr = {1};
      std::vector<uint8_t> tail = f.ConsumeBytes<uint8_t>(f.ConsumeIntegralInRange<size_t>(0, 20));
      fr.insert(fr.end(), tail.begin(), tail.end());
      if (fr.empty()) fr.push_back(0);
      Buf b(fr);
      w.phoneFrame(b.p, b.n, false);
    } else if (op == 4) { int ci; w.ack(f.ConsumeIntegralInRange<uint32_t>(0xFF, 0x110), ci); }
    else if (op == 5) { fs.clock += f.ConsumeIntegral<uint16_t>() * 4; w.loop(fs.clock); }
    else {  // the T-Deck's own sends / received
      uint8_t k[6]; for (int i = 0; i < 6; i++) k[i] = (uint8_t)(f.ConsumeIntegralInRange<uint8_t>(0, 50) + i);
      bool chan = f.ConsumeBool();
      int ci = st.find(chan, k, "x", true);
      if (ci < 0) continue;
      std::string t = cstr(f, 160);
      int which = f.ConsumeIntegralInRange<int>(0, 2);
      if (which == 0) w.received(ci, fs.clock, "S", t.c_str());
      else if (which == 1) { ConvRec r = MessageWaits::sending(fs.clock, t.c_str()); w.channelSent(ci, r, f.ConsumeBool()); }
      else { ConvRec r = MessageWaits::sending(fs.clock, t.c_str()); w.sendDirect(ci, r); }
    }
    // invariants: every live wait points at a record of its own conversation
    const Conv* cv = st.convs();
    for (int i = 0; i < DM_WAITS; i++) {
      const PendingDM& p = w.pending(i);
      if (!p.used) continue;
      ORACLE(p.ci >= 0 && p.ci < CONV_MAX, "wait ci");
      ORACLE(cv && cv[p.ci].used, "wait on an unused conversation");
      ORACLE(p.recno >= 0 && p.recno < cv[p.ci].count, "wait recno in range");
      ConvRec r; ORACLE(st.read(p.ci, p.recno, r), "wait's record readable");
      ORACLE(r.out != 0, "a wait points at a received message");
    }
  }
  return 0;
}
