// PC simulator: common/compat's RT-Thread, and what only the SF32's own code uses. One thread: a
// new one runs to its end where it's started (the motion sensor's set-up is the only one).
#pragma once
#include_next <rtthread.h>

typedef int rt_bool_t;
#define RT_TRUE  1
#define RT_FALSE 0

struct rt_messagequeue { int none; };  // (the Bluetooth class has one; nothing is queued here)

struct rt_thread { void (*run)(void*); void* arg; };
typedef struct rt_thread* rt_thread_t;
static inline rt_thread_t rt_thread_create(const char*, void (*run)(void*), void* arg, uint32_t, uint8_t, uint32_t) {
  static struct rt_thread t;
  t.run = run;
  t.arg = arg;
  return &t;
}
static inline rt_err_t rt_thread_startup(rt_thread_t t) { t->run(t->arg); return RT_EOK; }

struct rt_event { uint32_t set; };
#define RT_EVENT_FLAG_OR    0x02
#define RT_EVENT_FLAG_CLEAR 0x04
static inline rt_err_t rt_event_init(struct rt_event* e, const char*, uint8_t) { e->set = 0; return RT_EOK; }
static inline rt_err_t rt_event_send(struct rt_event* e, uint32_t set) { e->set |= set; return RT_EOK; }
static inline rt_err_t rt_event_recv(struct rt_event* e, uint32_t set, uint8_t, int32_t ms, uint32_t* got) {
  if (!(e->set & set)) { rt_thread_mdelay(ms); return RT_ETIMEOUT; }
  if (got) *got = e->set & set;
  e->set &= ~set;
  return RT_EOK;
}

void rt_memory_info(rt_uint32_t* total, rt_uint32_t* used, rt_uint32_t* max_used);  // (SF32Board.cpp here)
