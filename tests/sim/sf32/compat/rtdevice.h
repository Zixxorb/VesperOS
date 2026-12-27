// PC simulator: common/compat's devices, with two of common/sim_devices.cpp's calls answered by
// sim_hardware.cpp here instead. Seen before that file's own definitions, "weak" makes them give
// way at the link; sim_hardware.cpp says SIM_SF32_HARDWARE first, so its own stay strong.
#pragma once
#include <rtthread.h>
#include_next <rtdevice.h>
#ifndef SIM_SF32_HARDWARE
int rt_pin_read(int pin) __attribute__((weak));  // the three buttons can be pressed
rt_size_t rt_device_read(rt_device_t dev, int pos, void* buffer, rt_size_t size) __attribute__((weak));  // touches turn with the picture
#endif
#define RT_DEVICE_CTRL_WDT_KEEPALIVE 0x24  // (there is no watchdog: rt_device_find("wdt") finds none)
