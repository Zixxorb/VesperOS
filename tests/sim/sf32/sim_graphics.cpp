// The SF32's graphics hardware for SF32Display.cpp: the DMA (fills, copies) and the 2D engine, EPIC
// (blends), as plain loops over the same pixels. Copies and fills are exact, and so is a blend
// where the alpha is 0 or 255; in between, the chip's rounding isn't documented, so a channel can
// be a step off there (the soft edges of text on a glass pane).
#include "sim.h"
#include <rtthread.h>
#include <string.h>
extern "C" {
#include "drv_epic.h"
#include "drv_ext_dma.h"
}

[[noreturn]] static void unknown(const char* what) {  // something the firmware didn't do when this was written
  rt_kprintf("sim: the graphics hardware was asked for something sim_graphics.cpp doesn't do: %s\n", what);
  abort();
}

// ---- DMA: 32-bit words, each address moving on or standing still ----
static bool s_src_inc, s_dst_inc;
extern "C" int EXT_DMA_Config(uint8_t src_inc, uint8_t dst_inc) {
  s_src_inc = src_inc;
  s_dst_inc = dst_inc;
  return RT_EOK;
}
extern "C" int EXT_DMA_TRANS_SYNC(uint32_t src, uint32_t dst, uint32_t words, uint32_t) {
  if ((src | dst) & 3) unknown("a DMA address that isn't a whole word");
  if (!s_dst_inc) unknown("a DMA to one address");
  const uint32_t* s = (const uint32_t*)src;
  uint32_t* d = (uint32_t*)dst;
  if (s_src_inc) memmove(d, s, words * 4);
  else for (uint32_t i = 0; i < words; i++) d[i] = *s;
  return RT_EOK;
}

// ---- EPIC: layers bottom to top onto the output, each at its own place ----
static EPIC_HandleTypeDef s_epic;
extern "C" EPIC_HandleTypeDef* drv_get_epic_handle(void) { return &s_epic; }
extern "C" void HAL_EPIC_LayerConfigInit(EPIC_LayerConfigTypeDef* l) {
  memset(l, 0, sizeof(*l));
  l->alpha = 255;
}

struct Pixel { int r, g, b, a; };  // 8 bits each
static Pixel from565(uint16_t p, int a) {
  const int r = p >> 11, g = (p >> 5) & 63, b = p & 31;
  return {r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2, a};
}
static const uint8_t* at(const EPIC_LayerConfigTypeDef& l, int x, int y, int bytes) {  // null: outside the layer
  x -= l.x_offset;
  y -= l.y_offset;
  return x < 0 || y < 0 || x >= l.width || y >= l.height ? nullptr : l.data + (y * l.total_width + x) * bytes;
}
static int over(int top, int below, int a) { return (top * a + below * (255 - a) + 127) / 255; }

extern "C" int HAL_EPIC_BlendStartEx(EPIC_HandleTypeDef*, EPIC_LayerConfigTypeDef* in, uint8_t n, EPIC_LayerConfigTypeDef* out) {
  if (n < 1 || n > 3) unknown("that many layers");
  if (out->color_mode != EPIC_COLOR_RGB565) unknown("an output that isn't RGB565");
  for (int i = 0; i < n; i++) {
    const EPIC_LayerConfigTypeDef& l = in[i];
    const bool mask = l.color_mode == EPIC_COLOR_A8 && l.ax_mode == ALPHA_BLEND_MASK && i > 0;
    if (!mask && l.color_mode != EPIC_COLOR_RGB565 && l.color_mode != EPIC_COLOR_ARGB8565) unknown("a layer's colour format");
    if (l.alpha != 255) unknown("a see-through layer");
    if (l.width > l.total_width) return RT_ERROR;  // (as the driver)
  }
  for (int y = out->y_offset; y < out->y_offset + out->height; y++) {
    uint16_t* d = (uint16_t*)out->data + (y - out->y_offset) * out->total_width;
    for (int x = out->x_offset; x < out->x_offset + out->width; x++, d++) {
      uint16_t result = 0;  // (nothing there: black)
      for (int i = 0; i < n; i++) {
        const bool rgb = in[i].color_mode == EPIC_COLOR_RGB565;
        const uint8_t* p = in[i].color_mode == EPIC_COLOR_A8 ? nullptr : at(in[i], x, y, rgb ? 2 : 3);
        if (!p) continue;  // (a mask is taken with the layer below it)
        const uint16_t c = (uint16_t)(p[0] | p[1] << 8);
        int a = rgb ? 255 : p[2];
        if (i + 1 < n && in[i + 1].color_mode == EPIC_COLOR_A8) {
          const uint8_t* m = at(in[i + 1], x, y, 1);
          a = m ? (a * *m + 127) / 255 : 0;
        }
        if (a == 0) continue;
        if (a == 255) { result = c; continue; }
        const Pixel t = from565(c, a), b = from565(result, 255);
        result = (uint16_t)(over(t.r, b.r, a) >> 3 << 11 | over(t.g, b.g, a) >> 2 << 5 | over(t.b, b.b, a) >> 3);
      }
      *d = result;
    }
  }
  return 0;  // HAL_OK
}
