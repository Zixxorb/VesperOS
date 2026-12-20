#include "common.h"
#include "NodeBatteries.h"
using namespace vesper;
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
  FuzzedDataProvider f(d, n);
  NodeBatteries nb;
  uint32_t now = 1000;
  while (f.remaining_bytes()) {
    uint8_t key[6]; memset(key, 0, 6); key[0] = f.ConsumeIntegralInRange<uint8_t>(0, 7);
    int op = f.ConsumeIntegralInRange<int>(0, 4);
    if (op == 0) nb.asked(key, f.ConsumeIntegralInRange<uint32_t>(0, 3), f.ConsumeIntegral<uint16_t>(), now);
    else if (op == 1) {
      uint32_t tag = f.ConsumeIntegralInRange<uint32_t>(0, 3);
      Buf b(f.ConsumeBytes<uint8_t>(f.ConsumeIntegralInRange<size_t>(0, 255)));
      nb.onResponse(key, tag, b.p, (uint8_t)b.n, now);
    } else if (op == 2) nb.expire(now);
    else if (op == 3) { uint8_t ks[6][6]; memset(ks, 0, sizeof ks); int k = f.ConsumeIntegralInRange<int>(0, 6); for (int i = 0; i < k; i++) ks[i][0] = i; nb.queue(ks, k); }
    else { uint8_t o[6]; nb.next(now, o); nb.reading(key, f.ConsumeBool()); }
    now += f.ConsumeIntegral<uint16_t>();
  }
  return 0;
}
