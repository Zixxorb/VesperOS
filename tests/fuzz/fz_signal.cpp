#include "common.h"
#include "SignalTest.h"
using namespace vesper;
static FuzzedDataProvider* g_f;
static SignalTest::Heard heard() { return {g_f->ConsumeFloatingPointInRange<float>(-200, 200), g_f->ConsumeIntegralInRange<int>(-300, 100)}; }
static bool nm(const uint8_t* p, char* name, size_t n) { if (p[0] & 1) return false; snprintf(name, n, "%s", "Repeater name that is quite long indeed!"); return true; }
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
  FuzzedDataProvider f(d, n); g_f = &f;
  SignalTest st;
  uint32_t now = f.ConsumeIntegral<uint32_t>();
  if (f.ConsumeBool()) st.startFinder(now); else st.start(now);
  while (f.remaining_bytes()) {
    int op = f.ConsumeIntegralInRange<int>(0, 3);
    if (op == 0) {
      SignalTest::Step s = st.step(now, f.ConsumeIntegral<uint8_t>());
      if (s == SignalTest::PING_DUE) { uint8_t tag[4] = {1, 2, 3, 4}; st.pinged(f.ConsumeBool() ? tag : nullptr, now); }
      if (s == SignalTest::ROUND_DONE) { st.endRound(f.ConsumeBool() ? nm : nullptr); ORACLE(strlen(st.last_name) < 32 && strlen(st.lock_name) < 32, "names"); }
    } else if (op == 1) {
      uint8_t tag[4] = {1, 2, 3, 4}; if (f.ConsumeBool()) tag[0] = f.ConsumeIntegral<uint8_t>();
      uint8_t pre[8]; memset(pre, 0, 8); pre[0] = f.ConsumeIntegralInRange<uint8_t>(0, 4);
      st.onResponse(tag, pre, f.ConsumeIntegral<int8_t>(), heard);
    } else if (op == 2) st.toggleLock();
    else st.secsToNextPing(now);
    now += f.ConsumeIntegral<uint16_t>();
  }
  return 0;
}
