#include "common.h"
#include "MeshTime.h"
#include <algorithm>
using namespace vesper;
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
  FuzzedDataProvider f(d, n);
  MeshTimeCollector mc;
  struct S { uint8_t k; uint32_t ts, at; }; std::vector<S> ref;
  uint32_t now = f.ConsumeIntegral<uint32_t>();
  while (f.remaining_bytes()) {
    uint8_t key[32]; memset(key, 0, 32); key[0] = f.ConsumeIntegralInRange<uint8_t>(0, 15);
    uint32_t ts = f.ConsumeBool() ? f.ConsumeIntegral<uint32_t>() : 1766000000u + f.ConsumeIntegralInRange<uint32_t>(0, 2000);
    uint32_t t = mc.add(key, ts, now);
    if (ts >= MESH_TIME_MIN) {
      std::vector<S> r2; for (auto& s : ref) if (!(now - s.at > MESH_TIME_MAX_AGE_MS || s.k == key[0])) r2.push_back(s);
      if (r2.size() == 8) r2.erase(r2.begin());
      r2.push_back({key[0], ts, now}); ref = r2;
    }
    if (t) {
      // a real group of >= 3 distinct nodes' estimates (64-bit) within the spread, whose middle - 120 is t
      std::vector<uint64_t> est; for (auto& s : ref) est.push_back((uint64_t)s.ts + (now - s.at) / 1000);
      std::sort(est.begin(), est.end());
      bool okk = false;
      for (size_t lo = 0; lo < est.size(); lo++) { size_t hi = lo; while (hi + 1 < est.size() && est[hi + 1] - est[lo] <= MESH_TIME_SPREAD_S) hi++;
        if (hi - lo + 1 >= 3) for (size_t i = lo; i <= hi; i++) if (est[i] - 120 == (uint64_t)t) okk = true; }
      if (!okk) { fprintf(stderr, "t=%u\n", t); for (auto e : est) fprintf(stderr, " est %llu\n", (unsigned long long)e); }
      ORACLE(okk, "mesh time not from an agreeing group (wrap?)");
      ORACLE(t >= MESH_TIME_MIN - MESH_TIME_MARGIN_S, "mesh time before 2025");
    }
    now += f.ConsumeIntegral<uint32_t>() % 4000000;
  }
  return 0;
}
