// The devices the shared code opens: the panel ("lcd"), touch and the clock ("rtc").
#include "sim.h"
#include <Arduino.h>
#include <rtdevice.h>
#include <bf0_hal.h>
#include <drv_touch.h>
#include <deque>
#include <stdarg.h>

#define W LCD_HOR_RES_MAX
#define H LCD_VER_RES_MAX

static uint16_t s_px[W * H];
SimPanel sim_panel = {W, H, s_px, false, 0, 0, 0};

// ---- the panel ----
static LCDC_HandleTypeDef s_lcdc = {{{W}}};
static rt_err_t (*s_done)(rt_device_t, void*) = nullptr;
static int s_x0, s_y0, s_x1, s_y1;  // the window (set_window)

static rt_err_t lcd_control(rt_device_t, int cmd, void* arg) {
  if (cmd == RTGRAPHIC_CTRL_POWERON) { sim_panel.on = true; memset(s_px, 0, sizeof(s_px)); }  // (its memory is lost)
  else if (cmd == RTGRAPHIC_CTRL_POWEROFF) { sim_panel.on = false; sim_panel.brightness = 0; }
  else if (cmd == RTGRAPHIC_CTRL_SET_BRIGHTNESS) sim_panel.brightness = *(uint8_t*)arg;
  return RT_EOK;
}
static struct rt_device s_lcd = {0, 0, lcd_control, nullptr, nullptr};

static void put(const uint16_t* src, int stride, int x0, int y0, int x1, int y1) {
  if (x0 < 0 || y0 < 0 || x1 >= W || y1 >= H || x1 < x0 || y1 < y0) {
    fprintf(stderr, "sim: a send outside the panel: %d,%d..%d,%d\n", x0, y0, x1, y1);
    abort();
  }
  for (int y = y0; y <= y1; y++) memcpy(s_px + y * W + x0, src + (y - y0) * stride, (x1 - x0 + 1) * 2);
  sim_panel.sends++;
  sim_panel.rows += y1 - y0 + 1;
  // about what the board's bus takes for it (a whole frame: the T-Deck 31 ms, the SF32 15.4), so animations have its pace
  simAdvanceUs((uint64_t)(x1 - x0 + 1) * (y1 - y0 + 1) * (W == 320 ? 31000 : 15400) / (W * H) + 200);
}
static void set_window(rt_uint16_t x1, rt_uint16_t y1, rt_uint16_t x2, rt_uint16_t y2) { s_x0 = x1; s_y0 = y1; s_x1 = x2; s_y1 = y2; }
static void draw_rect_async(const char* px, int, int, int, int) {
  put((const uint16_t*)px, s_lcdc.Layer[0].total_width, s_x0, s_y0, s_x1, s_y1);
  if (s_done) s_done(&s_lcd, (void*)px);
}
static struct rt_device_graphic_ops s_ops = {set_window, draw_rect_async};
struct rt_device_graphic_ops* rt_graphix_ops(rt_device_t) { return &s_ops; }
rt_err_t rt_device_set_tx_complete(rt_device_t, rt_err_t (*done)(rt_device_t, void*)) { s_done = done; return RT_EOK; }
extern "C" LCDC_HandleTypeDef* get_drv_lcd_handler(void) { return &s_lcdc; }
void HAL_LCDC_WriteU32Reg(LCDC_HandleTypeDef*, uint32_t, uint8_t*, int) {}

#ifdef VESPER_TDECK
// TDeckPanel.cpp's calls. A whole frame: only the rows that differ from what the firmware believes is
// on the panel are sent (`was`), then the next frame's buffer is cleared, as its core 0 task does.
extern "C" {
volatile bool tdeck_hw_slide = false;  // slides drawn in full: the panel's own scrolling isn't simulated
void tdeck_panel_frame(const uint16_t* now, const uint16_t* was, uint16_t* clr, const uint16_t* wall, uint16_t color) {
  int y0 = 0, y1 = H - 1;
  if (was) {
    while (y0 < H && memcmp(now + y0 * W, was + y0 * W, W * 2) == 0) y0++;
    while (y1 > y0 && memcmp(now + y1 * W, was + y1 * W, W * 2) == 0) y1--;
  }
  if (y0 < H) put(now + y0 * W, W, 0, y0, W - 1, y1);
  if (clr) for (int i = 0; i < W * H; i++) clr[i] = wall ? wall[i] : color;
  if (s_done) s_done(&s_lcd, (void*)now);
}
void tdeck_panel_prep_wait() {}
void tdeck_panel_reveal(bool) {}
void tdeck_panel_scroll(int) {}
bool tdeck_panel_wait_line(int, int, uint32_t) { return true; }
void tdeck_panel_wait_gap() {}
void tdeck_panel_rescue(uint8_t) {}
}
#endif

// ---- touch ----
static std::deque<touch_message> s_touches;
static bool s_down = false;
static int s_tx, s_ty;
static struct rt_device s_touch = {0, 0, nullptr, [](rt_device_t, void* buf, rt_size_t) -> rt_size_t {
  if (s_touches.empty()) return 0;
  *(touch_message*)buf = s_touches.front();
  s_touches.pop_front();
  return 1;
}, nullptr};
static void touch(uint8_t event) {
  touch_message m = {};
  m.x = (uint16_t)s_tx; m.y = (uint16_t)s_ty; m.event = event;
  s_touches.push_back(m);
  if (s_touch.rx_indicate) s_touch.rx_indicate(&s_touch, 1);
}
void simTouchDown(int x, int y) { s_tx = x; s_ty = y; s_down = true; touch(TOUCH_EVENT_DOWN); }
void simTouchMove(int x, int y) { if (!s_down) return; s_tx = x; s_ty = y; touch(TOUCH_EVENT_MOVE); }
void simTouchUp() { if (!s_down) return; s_down = false; touch(TOUCH_EVENT_UP); }
extern "C" uint32_t cst922_i2c_write(uint16_t, uint8_t*, uint16_t) { return RT_EOK; }
extern "C" void BSP_TP_Reset(uint8_t) {}

// ---- the clock ----
static struct rt_device s_rtc = {0, 0, [](rt_device_t, int cmd, void* arg) -> rt_err_t {
  if (cmd == RT_DEVICE_CTRL_RTC_GET_TIME) *(time_t*)arg = (time_t)simClock();
  else if (cmd == RT_DEVICE_CTRL_RTC_SET_TIME && *(time_t*)arg != (time_t)simClock()) simSetClock((uint32_t)*(time_t*)arg);
  return RT_EOK;
}, nullptr, nullptr};

rt_device_t rt_device_find(const char* name) {
  if (strcmp(name, "lcd") == 0) return &s_lcd;
  if (strcmp(name, "touch") == 0) return &s_touch;
  if (strcmp(name, "rtc") == 0) return &s_rtc;
  return nullptr;
}
rt_err_t rt_device_open(rt_device_t, uint16_t) { return RT_EOK; }
rt_err_t rt_device_control(rt_device_t d, int cmd, void* arg) { return d->control ? d->control(d, cmd, arg) : RT_EOK; }
rt_err_t rt_device_set_rx_indicate(rt_device_t d, rt_err_t (*ind)(rt_device_t, rt_size_t)) { d->rx_indicate = ind; return RT_EOK; }
rt_size_t rt_device_read(rt_device_t d, int, void* buf, rt_size_t n) { return d->read ? d->read(d, buf, n) : 0; }

// ---- the console: what the firmware prints, to stderr (stdout is the script's answers) ----
static struct rt_device s_console = {};
rt_device_t rt_console_get_device() { return &s_console; }
rt_size_t rt_device_write(rt_device_t, int, const void* buf, rt_size_t n) { return (rt_size_t)fwrite(buf, 1, n, stderr); }
int rt_kprintf(const char* fmt, ...) { va_list a; va_start(a, fmt); int n = vfprintf(stderr, fmt, a); va_end(a); return n; }

// ---- pins: the buttons, none pressed ----
void rt_pin_mode(int, int) {}
// (all active low but the SF32's A: read as 0 they'd be held down from the start, which opens
// MeshCore's CLI rescue)
int sim_pin_pressed = -1;  // (a button held down: the script's "press")
int rt_pin_read(int pin) { return (pin == 34) != (pin == sim_pin_pressed) ? PIN_LOW : PIN_HIGH; }
void rt_pin_write(int, int) {}
