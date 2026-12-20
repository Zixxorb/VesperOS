#include "common.h"
#include "Mentions.h"
using namespace vesper;
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
  FuzzedDataProvider f(d, n);
  size_t on = f.ConsumeIntegralInRange<size_t>(1, 200);
  Str in(f.ConsumeRemainingBytesAsString().c_str());
  char* out = (char*)malloc(on);
  plainMentions(out, on, in.s);
  ORACLE(strlen(out) < on, "out ended");
  ORACLE(strlen(out) <= strlen(in.s), "never longer");
  free(out);
  return 0;
}
