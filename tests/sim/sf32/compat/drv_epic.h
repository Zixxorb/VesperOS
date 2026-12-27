// PC simulator: the graphics engine (EPIC), as much of drv_epic.h and bf0_hal_epic.h as
// SF32Display.cpp uses, with the SDK's names and values. The drawing: sim_graphics.cpp.
#pragma once
#include <stdint.h>

#define EPIC_COLOR_RGB565    0
#define EPIC_COLOR_ARGB8565  1  // 3 bytes: the colour (low byte first), then its alpha
#define EPIC_COLOR_A8        5
#define ALPHA_BLEND_RGBCOLOR 0
#define ALPHA_BLEND_MASK     1  // an A8 layer: its alpha is for the one layer below it

typedef struct { int none; } EPIC_HandleTypeDef;
typedef struct {
  uint8_t* data;           // the pixel at (x_offset, y_offset)
  uint32_t color_mode;
  uint16_t width, height;
  int16_t x_offset, y_offset;
  uint16_t total_width;    // pixels from one row to the next
  int ax_mode;
  uint8_t alpha;           // the whole layer's
} EPIC_LayerConfigTypeDef;

EPIC_HandleTypeDef* drv_get_epic_handle(void);
static inline int drv_epic_take(int32_t ms) { return 0; }
static inline int drv_epic_release(void) { return 0; }
void HAL_EPIC_LayerConfigInit(EPIC_LayerConfigTypeDef* layer);
int HAL_EPIC_BlendStartEx(EPIC_HandleTypeDef* epic, EPIC_LayerConfigTypeDef* in, uint8_t n, EPIC_LayerConfigTypeDef* out);
