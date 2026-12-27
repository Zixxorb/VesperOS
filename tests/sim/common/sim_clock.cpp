// The simulator's time (sim.h): made up, so runs repeat exactly.
#include "sim.h"
#include <errno.h>
#include <rtthread.h>
#include <sys/time.h>
#include <time.h>

static uint64_t s_us = 1000000;            // since "power on"
static int64_t s_epoch_us = 1781518140LL * 1000000;  // the wall clock at s_us 0 (2026-06-15 10:09 UTC, unless --time)

uint64_t simNowUs() { return s_us; }
void simAdvanceUs(uint64_t us) { s_us += us; }
void simSetClock(uint32_t t) { s_epoch_us = (int64_t)t * 1000000 - (int64_t)s_us; }
uint32_t simClock() { return (uint32_t)((s_epoch_us + (int64_t)s_us) / 1000000); }

#define READ_US 2  // each look at the time moves it this much
rt_tick_t rt_tick_get() { s_us += READ_US; return (rt_tick_t)(s_us / 1000); }
rt_err_t rt_thread_mdelay(int32_t ms) { if (ms > 0) s_us += (uint64_t)ms * 1000; return RT_EOK; }
unsigned long micros() { s_us += READ_US; return (unsigned long)s_us; }
void delayMicroseconds(unsigned int us) { s_us += us; }

// The C library's clock, for the firmware's own calls (build.py links them here: --wrap). Setting
// it sets the made-up one: the PC's clock is never touched.
extern "C" {
time_t __wrap_time(time_t* t) { time_t v = (time_t)simClock(); if (t) *t = v; return v; }
int __wrap_gettimeofday(struct timeval* tv, void*) {
  int64_t w = s_epoch_us + (int64_t)s_us;
  tv->tv_sec = (time_t)(w / 1000000);
  tv->tv_usec = (suseconds_t)(w % 1000000);
  return 0;
}
int __wrap_settimeofday(const struct timeval* tv, const void*) {
  s_epoch_us = (int64_t)tv->tv_sec * 1000000 + tv->tv_usec - (int64_t)s_us;
  return 0;
}
}
