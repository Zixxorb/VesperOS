// PC simulator: the touch messages SF32TouchInput reads (as src/tdeck/compat's), in panel pixels.
#pragma once
#include <stdint.h>

#define TOUCH_EVENT_UP    0
#define TOUCH_EVENT_DOWN  1
#define TOUCH_EVENT_MOVE  2
struct touch_message {
  uint16_t x;
  uint16_t y;
  uint8_t event;
};
extern "C" uint32_t cst922_i2c_write(uint16_t reg, uint8_t* p_data, uint16_t len);
extern "C" void BSP_TP_Reset(uint8_t high1_low0);
