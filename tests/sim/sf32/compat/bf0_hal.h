// PC simulator: the bits of the SF32 HAL that the display, files and storage code touch.
#pragma once
#include <stdint.h>

#define HAL_OK 0
#define FLASH2_BASE_ADDR 0x12000000

static inline void mpu_dcache_clean(void*, int) {}       // (one memory, no cache: a forgotten one doesn't show here)
static inline void mpu_dcache_invalidate(void*, int) {}

#define HAL_LCDC_LAYER_DEFAULT 0
struct LCDC_Layer { uint32_t total_width; };
typedef struct { LCDC_Layer Layer[1]; } LCDC_HandleTypeDef;
extern "C" LCDC_HandleTypeDef* get_drv_lcd_handler(void);
static inline void HAL_LCDC_Next_Frame_TE(LCDC_HandleTypeDef*, int) {}
static inline void HAL_LCDC_Exit_LP(LCDC_HandleTypeDef*) {}
#ifdef SIM_SF32_HARDWARE  // (compat/rtdevice.h says why)
void HAL_LCDC_WriteU32Reg(LCDC_HandleTypeDef* h, uint32_t cmd, uint8_t* data, int n);
#else
void HAL_LCDC_WriteU32Reg(LCDC_HandleTypeDef* h, uint32_t cmd, uint8_t* data, int n) __attribute__((weak));  // the panel turns
#endif
