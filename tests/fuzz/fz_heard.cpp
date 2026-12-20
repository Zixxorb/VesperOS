#include "common.h"
#include "HeardRepeats.h"
using namespace vesper;
static uint32_t air(int len) { return len * 2; }
static int g_res;
static HeardRepeats::Resend rs(const uint8_t* b, int len) { ORACLE(len > 0 && len <= 255, "resend len"); volatile uint8_t x = b[len - 1]; (void)x; return (HeardRepeats::Resend)(g_res++ % 3); }
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
  FuzzedDataProvider f(d, n);
  HeardRepeats hr(f.ConsumeIntegralInRange<int>(-2, 6));
  uint32_t now = f.ConsumeIntegral<uint32_t>();
  while (f.remaining_bytes()) {
    uint8_t hash[8]; memset(hash, 0, 8); hash[0] = f.ConsumeIntegralInRange<uint8_t>(0, 7);
    int op = f.ConsumeIntegralInRange<int>(0, 4);
    if (op == 0) {
      int len = f.ConsumeIntegralInRange<int>(-5, 300);
      std::vector<uint8_t> v = f.ConsumeBytes<uint8_t>(len > 0 ? len : 0); v.resize(len > 0 ? len : 0);
      Buf b(v);
      hr.onSent(hash, f.ConsumeIntegralInRange<uint8_t>(0, 2), b.p, len, now);
    } else if (op == 1) hr.onHeard(hash, f.ConsumeIntegral<uint8_t>(), now);
    else if (op == 2) hr.loop(now, f.ConsumeIntegral<uint8_t>(), air, rs);
    else if (op == 3) hr.tagNext(f.ConsumeIntegral<uint8_t>());
    else { uint8_t e, t; hr.takeResult(f.ConsumeIntegral<uint8_t>(), e, t); }
    now += f.ConsumeIntegral<uint16_t>();
  }
  return 0;
}
