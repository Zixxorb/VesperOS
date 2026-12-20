#include "common.h"
#include "StarlitMeeting.h"
using namespace vesper;
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
  FuzzedDataProvider f(d, n);
  static StarlitMeeting sm;  // stateful across inputs too
  uint8_t self[32]; memset(self, 0x11, 32);
  uint32_t now = f.ConsumeIntegral<uint32_t>();
  while (f.remaining_bytes()) {
    int rssi = f.ConsumeIntegralInRange<int>(-140, 10);
    Buf b(f.ConsumeBytes<uint8_t>(f.ConsumeIntegralInRange<size_t>(0, 64)));
    MeetMsg m;
    if (meetCheck(b.p, (int)b.n, rssi, self, m)) {
      ORACLE(strlen(m.name) < sizeof(m.name), "name ended");
      sm.answerDue(m, true, now);
      if (f.ConsumeBool()) sm.answerSent(now);
      sm.arrived(m, rssi, now);
      if (sm.counts(m.key, now)) { const char* l = sm.line(rssi); ORACLE(strlen(l) < 48, "line"); }
      bool arr; if (sm.visiting(now + f.ConsumeIntegral<uint16_t>(), arr)) ORACLE(strlen(sm.visitName()) < 16, "visit name");
    }
    now += f.ConsumeIntegral<uint16_t>() * 100;
  }
  return 0;
}
