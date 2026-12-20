#include "common.h"
#include "TracePing.h"
using namespace vesper;
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
  FuzzedDataProvider f(d, n);
  TracePing tp;
  uint32_t now = f.ConsumeIntegral<uint32_t>();
  uint8_t pub[32]; memset(pub, 0x42, 32);
  // route from an advert/contact path (MAX_PATH_SIZE 64 bytes on the board)
  std::vector<uint8_t> pv = f.ConsumeBytes<uint8_t>(64); pv.resize(64); Buf src(pv);
  uint8_t plen = f.ConsumeIntegral<uint8_t>();
  uint8_t* r = (uint8_t*)malloc(PING_MAX_HOPS * 2);  // the board's r[PING_MAX_HOPS * 2]
  int hops; uint8_t h;
  if (TracePing::routeFrom(src.p, plen, f.ConsumeBool(), r, hops, h)) {
    const char* why;
    if (tp.mayStart(now, &why)) {
      int k = tp.layPath(r, hops, h, pub);
      ORACLE(k * h <= (int)sizeof(tp.path), "path");
      tp.sent(pub, h, k, 0x1234, now);
    }
  }
  free(r);
  while (f.remaining_bytes()) {
    std::vector<uint8_t> sv = f.ConsumeBytes<uint8_t>(64); sv.resize(64); Buf snrs(sv);  // pkt->path: 64 bytes
    tp.onTrace(f.ConsumeBool() ? 0x1234 : f.ConsumeIntegral<uint32_t>(), f.ConsumeIntegral<uint8_t>(), snrs.p, f.ConsumeIntegral<uint8_t>(), f.ConsumeIntegral<int8_t>() / 4.0f, now);
    ORACLE(tp.n <= PING_MAX_PATH, "n");
    tp.expire(now);
    now += f.ConsumeIntegral<uint16_t>();
  }
  return 0;
}
