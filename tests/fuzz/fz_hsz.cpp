#include "common.h"
#include "PathHashSizes.h"
using namespace vesper;
static std::vector<uint8_t> g_file;
static int rd(void* into, size_t len) { size_t k = g_file.size() < len ? g_file.size() : len; if (k) memcpy(into, g_file.data(), k); return (int)k; }
static size_t g_wlen;
static void wr(const void*, size_t len) { g_wlen = len; ORACLE(len <= sizeof(PathHashSizes::Saved), "write len"); }
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
  FuzzedDataProvider f(d, n);
  g_file = f.ConsumeBytes<uint8_t>(f.ConsumeIntegralInRange<size_t>(0, 400));
  PathHashSizes hs(rd, wr);
  if (f.ConsumeBool()) hs.begin();
  while (f.remaining_bytes()) {
    uint8_t k[32]; memset(k, 0, 32); k[0] = f.ConsumeIntegral<uint8_t>(); k[1] = f.ConsumeIntegralInRange<uint8_t>(0, 1);
    int op = f.ConsumeIntegralInRange<int>(0, 4);
    if (op == 0) hs.note(k, f.ConsumeIntegral<uint8_t>());
    else if (op == 1) { uint8_t s = hs.get(k); ORACLE(s <= 3, "size"); }
    else if (op == 2) hs.setNudged(k);
    else if (op == 3) { int a, b, c; hs.counts(a, b, c); ORACLE(a + b <= HSZ_MAX && c <= HSZ_MAX, "counts"); }
    else hs.save();
  }
  return 0;
}
