// PC simulator: the graphics device calls SF32Display makes, and pins (none are real).
#pragma once
#include "rtthread.h"

#define RTGRAPHIC_CTRL_POWERON         1
#define RTGRAPHIC_CTRL_POWEROFF        2
#define RTGRAPHIC_CTRL_SET_BRIGHTNESS  3
#define RTGRAPHIC_CTRL_SET_BUF_FORMAT  4
#define RTGRAPHIC_PIXEL_FORMAT_RGB565  1
#define RT_DEVICE_CTRL_RTC_GET_TIME    0x20
#define RT_DEVICE_CTRL_RTC_SET_TIME    0x21

struct rt_device_graphic_ops {
  void (*set_window)(rt_uint16_t x1, rt_uint16_t y1, rt_uint16_t x2, rt_uint16_t y2);
  void (*draw_rect_async)(const char* pixels, int x1, int y1, int x2, int y2);
};
struct rt_device_graphic_ops* rt_graphix_ops(rt_device_t dev);

#define PIN_LOW  0
#define PIN_HIGH 1
#define PIN_MODE_OUTPUT         0
#define PIN_MODE_INPUT          1
#define PIN_MODE_INPUT_PULLUP   2
#define PIN_MODE_INPUT_PULLDOWN 3
void rt_pin_mode(int pin, int mode);
int rt_pin_read(int pin);
void rt_pin_write(int pin, int value);
