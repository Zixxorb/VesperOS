// PC simulator: the RT-Thread calls the shared code makes, on the simulator's made-up time.
// Ticks are milliseconds. One thread: a "semaphore" is a counter, and waiting on one moves time.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>

typedef int rt_err_t;
typedef uint32_t rt_tick_t;
typedef uint16_t rt_uint16_t;
typedef uint8_t rt_uint8_t;
typedef uint32_t rt_uint32_t;
typedef int32_t rt_int32_t;
typedef uint32_t rt_size_t;
typedef int32_t rt_base_t;
#define RT_EOK        0
#define RT_ERROR      1
#define RT_ETIMEOUT   2
#define RT_NULL       0
#define RT_WAITING_FOREVER  -1
#define RT_TICK_PER_SECOND  1000
#define RT_DEVICE_OFLAG_RDWR 0x003
#define RT_DEVICE_FLAG_RDONLY 0x001
#define RT_DEVICE_FLAG_STREAM 0x040
#define RT_DEVICE_FLAG_INT_RX 0x100
#define RT_DEVICE_FLAG_DMA_RX 0x200
#define RT_IPC_FLAG_FIFO     0x00
#define RT_IPC_CMD_RESET     0x01

// the panel
#ifdef VESPER_TDECK
#define LCD_HOR_RES_MAX 320
#define LCD_VER_RES_MAX 240
#else
#define LCD_HOR_RES_MAX 480
#define LCD_VER_RES_MAX 480
#endif

rt_tick_t rt_tick_get();
rt_err_t rt_thread_mdelay(int32_t ms);
static inline rt_err_t rt_thread_delay(rt_tick_t t) { return rt_thread_mdelay((int32_t)t); }
static inline rt_tick_t rt_tick_from_millisecond(int32_t ms) { return (rt_tick_t)ms; }
#ifdef __cplusplus
extern "C"  // (qrcodegen.c asserts through it)
#endif
int rt_kprintf(const char* fmt, ...);
#define RT_ASSERT(x) do { if (!(x)) { rt_kprintf("assert: %s (%s:%d)\n", #x, __FILE__, __LINE__); abort(); } } while (0)
static inline void* rt_malloc(size_t n) { return malloc(n); }
static inline void rt_free(void* p) { free(p); }

struct rt_semaphore { int v; };
static inline rt_err_t rt_sem_init(struct rt_semaphore* s, const char*, uint32_t v, uint8_t) { s->v = (int)v; return RT_EOK; }
static inline rt_err_t rt_sem_release(struct rt_semaphore* s) { s->v++; return RT_EOK; }
static inline rt_err_t rt_sem_trytake(struct rt_semaphore* s) { return s->v > 0 ? (s->v--, RT_EOK) : RT_ETIMEOUT; }
static inline rt_err_t rt_sem_take(struct rt_semaphore* s, int32_t ms) {
  if (rt_sem_trytake(s) == RT_EOK) return RT_EOK;
  rt_thread_mdelay(ms < 0 ? 1000 : ms);  // (nobody else could give it: the wait just passes)
  return RT_ETIMEOUT;
}
static inline rt_err_t rt_sem_control(struct rt_semaphore* s, int cmd, void*) { if (cmd == RT_IPC_CMD_RESET) s->v = 0; return RT_EOK; }

// devices: "lcd", "touch", "rtc" (sim_devices.cpp)
struct rt_device {
  uint16_t flag, open_flag;
  rt_err_t (*control)(struct rt_device* dev, int cmd, void* arg);
  rt_size_t (*read)(struct rt_device* dev, void* buffer, rt_size_t size);
  rt_err_t (*rx_indicate)(struct rt_device* dev, rt_size_t size);
};
typedef struct rt_device* rt_device_t;
rt_device_t rt_device_find(const char* name);
rt_err_t rt_device_open(rt_device_t dev, uint16_t flags);
rt_err_t rt_device_control(rt_device_t dev, int cmd, void* arg);
rt_err_t rt_device_set_tx_complete(rt_device_t dev, rt_err_t (*done)(rt_device_t dev, void* buffer));
rt_err_t rt_device_set_rx_indicate(rt_device_t dev, rt_err_t (*ind)(rt_device_t dev, rt_size_t size));
rt_size_t rt_device_read(rt_device_t dev, int pos, void* buffer, rt_size_t size);
rt_size_t rt_device_write(rt_device_t dev, int pos, const void* buffer, rt_size_t size);
rt_device_t rt_console_get_device();
