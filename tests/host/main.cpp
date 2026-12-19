// tests/host: Vesper's logic (src/vesper/) checked on a PC. ./run.sh builds and runs it.
#include "check.h"

int g_checks = 0, g_failed = 0;

#define RUN(name)                \
  do {                           \
    void name();                 \
    printf("%s\n", #name);       \
    name();                      \
  } while (0)

int main() {
  RUN(time_rules_dst_us);
  RUN(time_rules_dst_eu);
  RUN(time_rules_offsets);
  RUN(time_rules_zones);
  RUN(time_rules_hours);
  printf("%d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
