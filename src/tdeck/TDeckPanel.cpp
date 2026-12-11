// The T-Deck's screen as the "lcd" device SF32Display drives (compat/rtthread.h, rtdevice.h):
// an ST7789 IPS panel, 320x240 landscape, on the SPI bus it shares with the radio and microSD.
// Every send is synchronous, from the main loop only, so it never collides with the radio
// (RadioLib uses the same bus from the same loop). Backlight: an AW9364 on GPIO42, 16 levels
// set by counting pulses.
#include "VesperConsole.h"  // (console text: paused on the T-Deck while a PC app is linked)
#include <Arduino.h>
#include <SPI.h>
#include "compat/rtdevice.h"
#include "compat/bf0_hal.h"
#include "target.h"
#include "TDeckDevices.h"
#include "TDeckColor.h"

#define TFT_DC     11
#define TFT_BL     42
#define TFT_W      LCD_HOR_RES_MAX
#define TFT_H      LCD_VER_RES_MAX
#define SPI_HZ     40000000
#define BL_LEVELS  16

static LCDC_HandleTypeDef s_lcdc = {{{TFT_W}}};
static rt_err_t (*s_done)(rt_device_t, void*) = nullptr;
static int s_x0, s_y0, s_x1, s_y1;  // the window (set_window)
static uint8_t s_level = 0;         // backlight level now, 0 = off

static uint32_t s_spi_hz = SPI_HZ;  // (debug builds: pverify tries others)
extern "C" { volatile bool tdeck_bus_share = true; }
extern "C" volatile bool tdeck_panel_touched;  // (SF32Display.cpp: set after writing outside frames, so the next frame goes whole)  // the bus given up during a frame's send (draw_rect; debug: busshare 0/1)
// The panel, one user at a time: frames are sent by a task on core 0 (tx_task below) while the UI
// draws the next one, so anything else that talks to the panel (a scroll, the scan line, a
// register) waits until a frame's window, pixels and all have gone out. Recursive: a frame's
// send uses command() and scroll_to() itself. (The bus itself: SPIClass's own lock, per
// transaction, shared with the radio and microSD.)
extern "C" uint16_t* volatile sf32_shown_fb;  // SF32Display.cpp: the frame on the panel
static SemaphoreHandle_t panel_mx() { static SemaphoreHandle_t m = xSemaphoreCreateRecursiveMutex(); return m; }
struct PanelLock {
  PanelLock() { xSemaphoreTakeRecursive(panel_mx(), portMAX_DELAY); }
  ~PanelLock() { xSemaphoreGiveRecursive(panel_mx()); }
};

static void begin_tx() {
  tdeck_spi.beginTransaction(SPISettings(s_spi_hz, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_TFT_CS, LOW);
}
static void end_tx() {
  digitalWrite(PIN_TFT_CS, HIGH);
  tdeck_spi.endTransaction();
}
static void command(uint8_t c, const uint8_t* data = nullptr, int n = 0) {
  PanelLock lock;
  begin_tx();
  digitalWrite(TFT_DC, LOW);
  tdeck_spi.write(c);
  if (n) {
    digitalWrite(TFT_DC, HIGH);
    tdeck_spi.writeBytes(data, n);
  }
  end_tx();
}

// AW9364: high = on at full brightness; each low-high pulse steps one level down, wrapping
static void backlight(uint8_t level) {
  if (level > BL_LEVELS) level = BL_LEVELS;
  if (level == s_level) return;
  if (level == 0) {
    digitalWrite(TFT_BL, LOW);
    delay(3);  // (held low > 2.5 ms: off, and the count starts again)
    s_level = 0;
    return;
  }
  if (s_level == 0) {
    digitalWrite(TFT_BL, HIGH);
    delayMicroseconds(30);
    s_level = BL_LEVELS;
  }
  int pulses = (BL_LEVELS + (BL_LEVELS - level) - (BL_LEVELS - s_level)) % BL_LEVELS;
  for (int i = 0; i < pulses; i++) {
    digitalWrite(TFT_BL, LOW);
    delayMicroseconds(1);
    digitalWrite(TFT_BL, HIGH);
    delayMicroseconds(1);
  }
  s_level = level;
}

// Page slides by the panel's own scrolling (SF32Display.cpp, slideTo). The ST7789 scrolls along
// its 320 gate lines, which in this landscape mode run across the screen: VSCSAD = o shows memory
// column (x + o) mod 320 at screen column x (or x - o: tdeck_scroll_sign). A slide then only
// sends the strip of the incoming page that's newly in view and moves the scroll, instead of
// sending both pages whole each step (~42 ms a step over SPI, 5 steps a slide, and the old
// page's edge showed twice until the new part arrived: it looked stretched). Every other write
// puts the scroll back to 0 first.
// MADCTL: landscape (MV + MX). (ML, 0x10, reverses the refresh order and the scroll with it:
// tried 2026-11-28, no use.)
static uint8_t s_madctl = 0x60;
static int s_scroll = 0;      // the scroll now (panel columns)
static bool s_reveal = false; // writes are a slide's strips: keep the scroll
extern "C" {
volatile bool tdeck_hw_slide = true;  // (debug: remote.py hwslide 0 for the old slides)
volatile int tdeck_scroll_sign = 1;   // (debug: remote.py scrollsign -1)
}
#ifdef TDECK_SHOT
// debug firmware (remote.py panellog): every write, fill and scroll sent to the panel, timed, to
// replay a slide on the PC (what the panel's memory and scroll were at each moment)
struct PanelOp { uint32_t t0, t1; char op; uint16_t x0, y0, x1, y1; uint32_t ptr; uint16_t v; };
#define PANEL_LOG_N 600
static PanelOp* s_plog = nullptr;
static int s_plog_n = 0;
static bool s_plog_on = false;
static void plog(char op, int x0, int y0, int x1, int y1, const void* ptr, uint16_t v, uint32_t t0) {
  if (!s_plog_on || !s_plog || s_plog_n >= PANEL_LOG_N) return;
  s_plog[s_plog_n++] = {t0, (uint32_t)micros(), op, (uint16_t)x0, (uint16_t)y0, (uint16_t)x1, (uint16_t)y1, (uint32_t)ptr, v};
}
void tdeck_panel_log_start() {
  if (!s_plog) s_plog = (PanelOp*)malloc(sizeof(PanelOp) * PANEL_LOG_N);
  s_plog_n = 0;
  s_plog_on = true;
}
void tdeck_panel_log_dump() {  // "PLOG n", then a line per op, then "END"
  s_plog_on = false;
  VCON_PRINTF("PLOG %d\n", s_plog_n);
  for (int i = 0; i < s_plog_n; i++) {
    const PanelOp& o = s_plog[i];
    VCON_PRINTF("%c %lu %lu %u %u %u %u %lx %u\n", o.op, (unsigned long)o.t0, (unsigned long)o.t1, o.x0, o.y0, o.x1, o.y1,
                  (unsigned long)o.ptr, o.v);
  }
  VCON_PRINTLN("END");
}
#define PLOG(op, x0, y0, x1, y1, ptr, v, t0) plog(op, x0, y0, x1, y1, ptr, v, t0)
#else
#define PLOG(op, x0, y0, x1, y1, ptr, v, t0)
#endif
static void scroll_to(int o) {
  PanelLock lock;
  o %= TFT_W;
  if (o < 0) o += TFT_W;
  if (o == s_scroll) return;
  if (s_scroll == 0) {  // the scroll area: all 320 lines, no fixed parts
    const uint8_t def[] = {0, 0, (uint8_t)(TFT_W >> 8), (uint8_t)TFT_W, 0, 0};
    command(0x33, def, 6);
  }
  uint32_t t0 = micros();
  const uint8_t sa[] = {(uint8_t)(o >> 8), (uint8_t)o};
  command(0x37, sa, 2);
  s_scroll = o;
  PLOG('S', 0, 0, 0, 0, nullptr, (uint16_t)o, t0);
}
// The line the panel is refreshing now (RDSCL, 45h): its SDO is on the shared MISO (LilyGo's
// schematic, P2 pin 7). Read slowly (the ST7789's reads are slower than its writes). Raw: the
// three bytes after the command.
// Reads come back on SDA (the MOSI pin; the panel doesn't drive SDO in this mode): the command
// through the SPI hardware, then SCK and MOSI by hand for `bits` clocks, MOSI as an input, then
// both pins back to the SPI hardware. CS stays low throughout.
static uint32_t read_reg_raw(uint8_t reg, int bits = 25) {
  PanelLock lock;
  tdeck_spi.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_TFT_CS, LOW);
  digitalWrite(TFT_DC, LOW);
  tdeck_spi.transfer(reg);
  digitalWrite(TFT_DC, HIGH);
  pinMode(P_LORA_MOSI, INPUT);
  pinMode(P_LORA_SCLK, OUTPUT);
  digitalWrite(P_LORA_SCLK, LOW);
  uint32_t v = 0;
  for (int i = 0; i < bits; i++) {
    digitalWrite(P_LORA_SCLK, HIGH);
    v = (v << 1) | (digitalRead(P_LORA_MOSI) ? 1 : 0);
    digitalWrite(P_LORA_SCLK, LOW);
  }
  digitalWrite(PIN_TFT_CS, HIGH);
  spiAttachSCK(tdeck_spi.bus(), P_LORA_SCLK);
  spiAttachMOSI(tdeck_spi.bus(), P_LORA_MOSI);
  tdeck_spi.endTransaction();
  return v;
}
static uint32_t read_scan_raw() { return read_reg_raw(0x45); }

#ifdef TDECK_SHOT
// ---- debug: does the panel take what's written at a given SPI clock? (remote.py pverify HZ N)
// Writes a row of random colours at that clock, reads the panel's memory back (RAMRD, bit by bit
// on the data line, as read_reg_raw), counts the pixels that differ. The screenshots can't show
// this: they're the frame buffer, not the panel. The first round finds where the read's bits
// start (dummy bits; 18-bit read format), at the known-good clock.
static int s_pv_off = -1;
static int pv_bad(const uint8_t* bits, int off, const uint16_t* pat, int n) {
  int bad = 0;
  for (int i = 0; i < n; i++) {
    uint8_t c[3] = {0, 0, 0};
    for (int k = 0; k < 3; k++) for (int b = 0; b < 8; b++) c[k] = (c[k] << 1) | bits[off + i * 24 + k * 8 + b];
    uint16_t p = pat[i];
    if ((c[0] >> 3) != (p >> 11) || (c[1] >> 2) != ((p >> 5) & 63) || (c[2] >> 3) != (p & 31)) bad++;
  }
  return bad;
}
extern "C" void tdeck_panel_verify(uint32_t hz, int rounds) {
  PanelLock lock;
  const int N = 48, ROW = 230, NB = 32 + N * 24;
  static uint8_t bits[32 + 48 * 24];
  uint16_t pat[N], wire[N];
  uint32_t keep = s_spi_hz;
  int bad_total = 0, px = 0;
  if (s_scroll) scroll_to(0);
  for (int r = 0; r < rounds; r++) {
    for (int i = 0; i < N; i++) { pat[i] = (uint16_t)esp_random(); wire[i] = __builtin_bswap16(pat[i]); }
    s_spi_hz = hz;
    const uint8_t ca[] = {0, 0, 0, (uint8_t)(N - 1)}, ra[] = {0, ROW, 0, ROW};
    command(0x2A, ca, 4);
    command(0x2B, ra, 4);
    begin_tx();
    digitalWrite(TFT_DC, LOW);
    tdeck_spi.write(0x2C);
    digitalWrite(TFT_DC, HIGH);
    tdeck_spi.writeBytes((const uint8_t*)wire, sizeof(wire));
    end_tx();
    s_spi_hz = keep;
    command(0x2A, ca, 4);  // (the window again: RAMRD starts at its corner)
    command(0x2B, ra, 4);
    tdeck_spi.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
    digitalWrite(PIN_TFT_CS, LOW);
    digitalWrite(TFT_DC, LOW);
    tdeck_spi.transfer(0x2E);
    digitalWrite(TFT_DC, HIGH);
    pinMode(P_LORA_MOSI, INPUT);
    pinMode(P_LORA_SCLK, OUTPUT);
    digitalWrite(P_LORA_SCLK, LOW);
    for (int i = 0; i < NB; i++) {
      digitalWrite(P_LORA_SCLK, HIGH);
      bits[i] = digitalRead(P_LORA_MOSI) ? 1 : 0;
      digitalWrite(P_LORA_SCLK, LOW);
    }
    digitalWrite(PIN_TFT_CS, HIGH);
    spiAttachSCK(tdeck_spi.bus(), P_LORA_SCLK);
    spiAttachMOSI(tdeck_spi.bus(), P_LORA_MOSI);
    tdeck_spi.endTransaction();
    if (s_pv_off < 0) {  // (calibrating: the offset where the read matches)
      int best = 1 << 30;
      for (int off = 0; off <= 31; off++) { int b = pv_bad(bits, off, pat, N); if (b < best) { best = b; s_pv_off = off; } }
      VCON_PRINTF("PVERIFY calibrated: offset %d, %d of %d differ\n", s_pv_off, best, N);
    }
    bad_total += pv_bad(bits, s_pv_off, pat, N);
    tdeck_panel_touched = true;
    px += N;
  }
  VCON_PRINTF("PVERIFY %lu Hz: %d of %d pixels differ\n", (unsigned long)hz, bad_total, px);
  VCON_PRINTLN("END");
}
extern "C" void tdeck_panel_set_hz(uint32_t hz) { s_spi_hz = hz; }
// debug: does the panel hold the frame the UI thinks is on it? (remote.py pcompare) Rows read
// back (48 px at the left and at the right of 5 rows) against the shown buffer through the
// colour table: a frame sent while it was still being drawn into, or a send cut short, shows.
extern "C" void tdeck_panel_compare() {
  PanelLock lock;
  const int N = 48, NB = 32 + N * 24;
  static uint8_t bits[32 + 48 * 24];
  if (s_pv_off < 0) { VCON_PRINTLN("PCOMPARE: run pverify 40000000 1 first (calibrates the read)"); VCON_PRINTLN("END"); return; }
  if (s_scroll) { VCON_PRINTLN("PCOMPARE: the panel is scrolled (a slide): try again"); VCON_PRINTLN("END"); return; }
  const int ROWS[] = {12, 60, 120, 180, 228}, XS[] = {0, TFT_W - N};
  int bad = 0, px = 0;
  for (int ry : ROWS) for (int x0 : XS) {
    uint16_t want[N];
    for (int i = 0; i < N; i++) {
      uint16_t v = sf32_shown_fb[ry * TFT_W + x0 + i];
      want[i] = __builtin_bswap16(tdeck_color_lut ? tdeck_color_lut[v] : __builtin_bswap16(v));
    }
    const uint8_t ca[] = {(uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)((x0 + N - 1) >> 8), (uint8_t)(x0 + N - 1)};
    const uint8_t ra[] = {0, (uint8_t)ry, 0, (uint8_t)ry};
    command(0x2A, ca, 4);
    command(0x2B, ra, 4);
    tdeck_spi.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
    digitalWrite(PIN_TFT_CS, LOW);
    digitalWrite(TFT_DC, LOW);
    tdeck_spi.transfer(0x2E);
    digitalWrite(TFT_DC, HIGH);
    pinMode(P_LORA_MOSI, INPUT);
    pinMode(P_LORA_SCLK, OUTPUT);
    digitalWrite(P_LORA_SCLK, LOW);
    for (int i = 0; i < NB; i++) {
      digitalWrite(P_LORA_SCLK, HIGH);
      bits[i] = digitalRead(P_LORA_MOSI) ? 1 : 0;
      digitalWrite(P_LORA_SCLK, LOW);
    }
    digitalWrite(PIN_TFT_CS, HIGH);
    spiAttachSCK(tdeck_spi.bus(), P_LORA_SCLK);
    spiAttachMOSI(tdeck_spi.bus(), P_LORA_MOSI);
    tdeck_spi.endTransaction();
    int b = pv_bad(bits, s_pv_off, want, N);
    if (b) VCON_PRINTF("PCOMPARE row %d x %d: %d of %d differ\n", ry, x0, b, N);
    bad += b;
    px += N;
  }
  VCON_PRINTF("PCOMPARE %d of %d pixels differ\n", bad, px);
  VCON_PRINTLN("END");
}  // (debug: try a clock for everything)
#endif
// The line being refreshed: 1..~325, held at 1 in the gap between frames (~1.4 ms; a frame is
// ~17.4 ms). The answer has a dummy bit first (as the ID's: 0x858552). -1: no sensible answer.
static int scan_line() {
  int n = (int)((read_scan_raw() >> 8) & 0x3FF);
  return n < 1000 ? n : -1;  // (all ones: no answer)
}
// Wait (at most max_us) until the refresh is on a line in [lo, hi]; false if it never was.
extern "C" bool tdeck_panel_wait_line(int lo, int hi, uint32_t max_us) {
  PanelLock lock;
  uint32_t t0 = micros();
  int in_a_row = 0;  // two answers in a row in range (one can be misread)
  for (;;) {
    int n = scan_line();
    if (n < 0) return false;
    in_a_row = n >= lo && n <= hi ? in_a_row + 1 : 0;
    if (in_a_row >= 2) return true;
    if (micros() - t0 > max_us) return false;
  }
}
// Until the start of the gap between frames: the last lines, then the gap (the scan line reads 1
// through it). Without sensible answers from the panel: no waiting.
extern "C" void tdeck_panel_wait_gap() {
  if (tdeck_panel_wait_line(200, 1000, 40000)) tdeck_panel_wait_line(0, 1, 40000);
}
#ifdef TDECK_SHOT
// remote.py scrolltest N: 10 px bars across the screen (white every 80 px, between them red,
// orange, yellow, green, cyan, blue, magenta), then the scroll at N for 20 s (blocking), then back
static void fill_cols(int x, int w, uint16_t color) {
  PanelLock lock;
  const uint8_t ca[] = {(uint8_t)(x >> 8), (uint8_t)x, (uint8_t)((x + w - 1) >> 8), (uint8_t)(x + w - 1)};
  const uint8_t ra[] = {0, 0, (uint8_t)((TFT_H - 1) >> 8), (uint8_t)(TFT_H - 1)};
  command(0x2A, ca, 4);
  command(0x2B, ra, 4);
  static uint16_t chunk[TFT_W];
  for (int i = 0; i < TFT_W; i++) chunk[i] = __builtin_bswap16(color);
  begin_tx();
  digitalWrite(TFT_DC, LOW);
  tdeck_spi.write(0x2C);
  digitalWrite(TFT_DC, HIGH);
  for (int left = w * TFT_H; left > 0; left -= TFT_W) tdeck_spi.writeBytes((const uint8_t*)chunk, (left < TFT_W ? left : TFT_W) * 2);
  end_tx();
  tdeck_panel_touched = true;
}
void tdeck_panel_scroll_test(int n) {
  static const uint16_t cols[] = {0xFFFF, 0xF800, 0xFC00, 0xFFE0, 0x07E0, 0x07FF, 0x001F, 0xF81F};
  scroll_to(0);
  for (int b = 0; b < TFT_W / 10; b++) fill_cols(b * 10, 10, cols[b % 8]);
  scroll_to(n);
  delay(20000);
  scroll_to(0);
}
void tdeck_panel_madctl(uint8_t m) { s_madctl = m; command(0x36, &s_madctl, 1); tdeck_panel_touched = true; }  // remote.py madctl 0x60/0x70
void tdeck_panel_scan_test() {
  VCON_PRINTF("SCAN id04 %06lx st09 %06lx madctl0b %06lx\n", (unsigned long)read_reg_raw(0x04), (unsigned long)read_reg_raw(0x09), (unsigned long)read_reg_raw(0x0B));  // remote.py scantest: 60 readings with their times
  uint32_t t[60], v[60];
  for (int i = 0; i < 60; i++) { t[i] = micros(); v[i] = read_scan_raw(); delayMicroseconds(400); }
  for (int i = 0; i < 60; i++) VCON_PRINTF("SCAN %lu %06lx\n", (unsigned long)(t[i] - t[0]), (unsigned long)v[i]);
  VCON_PRINTLN("END");
}
#endif
extern "C" void tdeck_panel_reveal(bool on) { s_reveal = on; }
extern "C" void tdeck_panel_scroll(int o) { scroll_to(tdeck_scroll_sign >= 0 ? o : TFT_W - o); }

static void set_window(rt_uint16_t x1, rt_uint16_t y1, rt_uint16_t x2, rt_uint16_t y2) {
  s_x0 = x1; s_y0 = y1; s_x1 = x2; s_y1 = y2;
}

// the panel wants each pixel high byte first; the frame buffers hold them little endian
static void draw_rect(const char* pixels, int x1, int y1, int x2, int y2) {
  PanelLock lock;
  uint32_t t_start = micros();
  if (s_scroll && !s_reveal) scroll_to(0);  // (not a slide's strip: the frame as it is)
  const uint8_t ca[] = {(uint8_t)(s_x0 >> 8), (uint8_t)s_x0, (uint8_t)(s_x1 >> 8), (uint8_t)s_x1};
  const uint8_t ra[] = {(uint8_t)(s_y0 >> 8), (uint8_t)s_y0, (uint8_t)(s_y1 >> 8), (uint8_t)s_y1};
  command(0x2A, ca, 4);
  command(0x2B, ra, 4);
  const int w = s_x1 - s_x0 + 1, h = s_y1 - s_y0 + 1, stride = s_lcdc.Layer[0].total_width;
  static uint16_t chunk[TFT_W * 8];  // (internal RAM: PSRAM rows are copied through it)
  begin_tx();
  digitalWrite(TFT_DC, LOW);
  tdeck_spi.write(0x2C);
  digitalWrite(TFT_DC, HIGH);
  const uint16_t* src = (const uint16_t*)pixels;
  int n = 0;
  for (int r = 0; r < h; r++) {
    const uint16_t* row = src + r * stride;
    const uint16_t* lut = tdeck_color_lut;  // the colour correction (TDeckColor.h), panel byte order
    if (lut) for (int i = 0; i < w; i++) chunk[n++] = lut[row[i]];
    else for (int i = 0; i < w; i++) chunk[n++] = __builtin_bswap16(row[i]);
    if (n + w > TFT_W * 8 || r == h - 1) {
      tdeck_spi.writeBytes((const uint8_t*)chunk, n * 2);
      n = 0;
      // the bus given up every 16 rows (~2 ms) for a moment: the radio (MeshCore's loop, core 1)
      // waited for the whole frame (~31 ms) otherwise, every pass, which held the main loop and so
      // the UI to ~13 fps on full-screen animations (the Starlit page, 2026-12-03). The rest of
      // the frame then goes to a window of its own (columns, its first row on), not "carry on"
      // (0x3C): each part says where it goes, so nothing that happens between parts can shift it.
      if (r != h - 1 && (r & 15) >= 8 && tdeck_bus_share) {
        end_tx();
        delayMicroseconds(20);  // (long enough for a waiting core to take the bus)
        const int ny = s_y0 + r + 1;
        const uint8_t ra2[] = {(uint8_t)(ny >> 8), (uint8_t)ny, (uint8_t)(s_y1 >> 8), (uint8_t)s_y1};
        begin_tx();
        digitalWrite(TFT_DC, LOW);
        tdeck_spi.write(0x2A);
        digitalWrite(TFT_DC, HIGH);
        tdeck_spi.writeBytes(ca, 4);
        digitalWrite(TFT_DC, LOW);
        tdeck_spi.write(0x2B);
        digitalWrite(TFT_DC, HIGH);
        tdeck_spi.writeBytes(ra2, 4);
        digitalWrite(TFT_DC, LOW);
        tdeck_spi.write(0x2C);
        digitalWrite(TFT_DC, HIGH);
      }
    }
  }
  end_tx();
  PLOG('W', s_x0, s_y0, s_x1, s_y1, pixels, 0, t_start);
  if (s_done) s_done(&tdeck_lcd_device, (void*)pixels);
}

// Frames in the background: draw_rect_async hands the frame to tx_task (core 0) and returns; the
// UI draws the next into the other buffer meanwhile, and waits (SF32Display::waitFlush, on the
// "send done" semaphore draw_rect releases through s_done) before sending again or touching the
// one being sent. A list drag was ~32 ms sending + ~10 ms drawing a frame one after the other
// (~24 fps): overlapped, ~32 ms (~30 fps). The window (set_window) and the frame's row length are
// set by the UI before each send, while nothing is being sent.
static TaskHandle_t s_tx = nullptr;
static SemaphoreHandle_t s_tx_go = nullptr;
static const char* volatile s_tx_px = nullptr;
static volatile bool s_tx_busy = false;  // a frame handed over and not sent yet
// A whole frame (tdeck_panel_frame, from SF32Display::endFrame), on this core so the UI's can draw
// the next one meanwhile: compared with the frame on the panel (`was`: only the rows between the
// first and last that differ are sent, none when none do), then the buffer the UI draws into next
// (`clr`, the one compared against) cleared to a colour or copied from the wallpaper, then sent.
// The UI waits (tdeck_panel_prep_wait) for the first two before drawing into `clr`. (Both were
// ~7 ms a frame of the UI's: clearing a frame is PSRAM-bound, ~4.4 ms however it's done; a
// wallpaper copy ~7 ms; the comparison ~2.8 ms. 2026-12-04.)
struct FrameJob {
  const uint16_t* now;   // the new frame
  const uint16_t* was;   // the frame on the panel, or nullptr: send all of it
  uint16_t* clr;         // cleared afterwards (nullptr: not)
  const uint16_t* wall;  // copied into clr, or nullptr: clr filled with color
  uint16_t color;
};
static FrameJob s_job;
static volatile bool s_job_on = false;
static SemaphoreHandle_t s_prep_done = nullptr;  // given when `was` and `clr` are free again
extern "C" volatile unsigned long sf32_diff_us, sf32_diff_rows, sf32_diff_frames;  // (SF32Display.cpp: debug FRAMED)
static bool rows_same(const uint16_t* a, const uint16_t* b) {  // one panel row
  const uint32_t* x = (const uint32_t*)a;
  const uint32_t* y = (const uint32_t*)b;
  for (int i = 0; i < TFT_W / 2; i++) if (x[i] != y[i]) return false;
  return true;
}
static void frame_job() {
  const FrameJob j = s_job;
  int y0 = 0, y1 = TFT_H - 1;
  bool same = false;
  const uint32_t two = ((uint32_t)j.color << 16) | j.color;
  auto clear_row = [&](int y) {  // a row of clr: the wallpaper's or the colour
    if (!j.clr) return;
    if (j.wall) memcpy(j.clr + y * TFT_W, j.wall + y * TFT_W, TFT_W * 2);
    else { uint32_t* q = (uint32_t*)(j.clr + y * TFT_W); for (int i = 0; i < TFT_W / 2; i++) q[i] = two; }
  };
  // compared row by row from the top and from the bottom; a row of `was` (when it's also the one
  // to clear) cleared right after it's compared, while it's in the cache: no second read from PSRAM
  // (the UI's wait for the cleared buffer ~3.5 -> ~2.75 ms a frame on the Starlit's aurora)
  const bool fused = j.was && j.clr == j.was;
  int cleared_to = -1, cleared_from = TFT_H;  // rows 0..cleared_to and cleared_from..H-1 already cleared
  if (j.was) {
    unsigned long d0 = micros();
    while (y0 < TFT_H) {
      bool s = rows_same(j.now + y0 * TFT_W, j.was + y0 * TFT_W);
      if (fused) { clear_row(y0); cleared_to = y0; }
      if (!s) break;
      y0++;
    }
    if (y0 == TFT_H) same = true;
    else {
      while (y1 > y0) {
        bool s = rows_same(j.now + y1 * TFT_W, j.was + y1 * TFT_W);
        if (fused) { clear_row(y1); cleared_from = y1; }
        if (!s) break;
        y1--;
      }
      y0 &= ~1; y1 |= 1;  // (even start, even height, as the UI's bands)
      if (y1 > TFT_H - 1) y1 = TFT_H - 1;
    }
    sf32_diff_us += micros() - d0;
    sf32_diff_rows += same ? 0 : y1 - y0 + 1;
    sf32_diff_frames++;
  }
  if (j.clr) for (int y = cleared_to + 1; y < cleared_from; y++) clear_row(y);
  if (s_prep_done) xSemaphoreGive(s_prep_done);
  if (same) {  // nothing to send: done
    if (s_done) s_done(&tdeck_lcd_device, (void*)j.now);
    return;
  }
  s_x0 = 0; s_x1 = TFT_W - 1; s_y0 = y0; s_y1 = y1;
  draw_rect((const char*)(j.now + y0 * TFT_W), 0, y0, TFT_W - 1, y1);
}
static void tx_task(void*) {
  for (;;) {
    xSemaphoreTake(s_tx_go, portMAX_DELAY);
    if (s_job_on) { frame_job(); s_job_on = false; }
    else draw_rect(s_tx_px, 0, 0, 0, 0);  // (the window: s_x0.. from set_window)
    s_tx_busy = false;
    // a moment off after each frame: animating flat out (the compare, the clear and the send
    // nearly back to back, and the bus's clock recalculated each time it changes hands with the
    // microSD) this task could keep core 0 for seconds, and its idle task with it: the watchdog
    // restarted the T-Deck (2026-12-04, the ESP-IDF build, core dump: tx_task -> draw_rect)
    vTaskDelay(1);
  }
}
extern "C" TaskHandle_t tdeck_panel_task() { return s_tx; }  // (the memory report: its stack)
// SF32Display::endFrame (after waitFlush: nothing being sent) hands over a whole frame
extern "C" void tdeck_panel_frame(const uint16_t* now, const uint16_t* was, uint16_t* clr, const uint16_t* wall, uint16_t color) {
  s_job = FrameJob{now, was, clr, wall, color};
  if (!s_tx || !s_prep_done) { frame_job(); return; }  // (no task: here)
  s_job_on = true;
  s_tx_busy = true;
  xSemaphoreGive(s_tx_go);
}
// ... and before drawing into the cleared buffer
// (no giving up: drawing into the buffer while core 0 still compares or clears it would be a race;
// a send can wait a second behind the microSD's start-up, which holds the bus at 400 kHz)
extern "C" void tdeck_panel_prep_wait() {
  if (!s_prep_done) return;
  for (int waited = 0; xSemaphoreTake(s_prep_done, pdMS_TO_TICKS(500)) != pdTRUE; ) {
    waited += 500;
#ifdef TDECK_SHOT
    VCON_PRINTF("panel: still waiting for the cleared buffer, %d ms\n", waited);
#endif
  }
}
static void tx_idle();
static void draw_rect_async(const char* pixels, int x1, int y1, int x2, int y2) {
  if (!s_tx) { draw_rect(pixels, x1, y1, x2, y2); return; }  // (no task: as before)
  // A slide's strip (tdeck_panel_reveal on): sent here and now, not handed to core 0. Handed over,
  // it went out after the slide had turned reveal off again, so draw_rect put the scroll back to 0
  // and the panel showed its memory unscrolled (the incoming columns at the wrong edge) until the
  // next step: a flicker each step, and a doubled screen while a slow drag paused (2026-12-10).
  // Its timing matters too: written in the gap SF32Display::slideTo waited for.
  if (s_reveal) { tx_idle(); draw_rect(pixels, x1, y1, x2, y2); return; }
  s_tx_px = pixels;
  s_tx_busy = true;
  xSemaphoreGive(s_tx_go);
}
static void tx_idle() { while (s_tx_busy) vTaskDelay(1); }  // (before setting the window outside the UI's own sends)

static struct rt_device_graphic_ops s_ops = {set_window, draw_rect_async};

struct rt_device_graphic_ops* rt_graphix_ops(rt_device_t) { return &s_ops; }
extern "C" LCDC_HandleTypeDef* get_drv_lcd_handler(void) { return &s_lcdc; }
rt_err_t rt_device_set_tx_complete(rt_device_t, rt_err_t (*done)(rt_device_t, void*)) {
  s_done = done;
  return RT_EOK;
}

void HAL_LCDC_WriteU32Reg(LCDC_HandleTypeDef*, uint32_t cmd, uint8_t* data, int n) {
  uint8_t reg = (cmd >> 8) & 0xFF;
  if (reg == 0x36 && n == 1) {  // MADCTL: the SF32's rotations are from its panel's portrait;
    // the T-Deck's own landscape is 0x60 (+ ML: s_madctl). Its quarter turns: (not used yet: rotation 0 only)
    uint8_t m = s_madctl;
    command(0x36, &m, 1);
    return;
  }
  command(reg, data, n);
}

// The panel's tuning, from LilyGo's T-Deck firmware (TFT_eSPI) and Meshtastic's (LovyanGFX), in
// groups (debug firmware: remote.py tune N tries them). Compared by eye on the T-Deck
// (2026-11-21): the chip's defaults look washed out, all of it too orange; the gamma curves
// alone look best. (TIMING with RAM left the panel black.)
#define TUNE_TIMING  1  // display function, porches, gate voltages, LCM, frame rate, power
#define TUNE_VCOM    2  // VCOM 1.1 V
#define TUNE_VRH     4  // VRH and VDV (the gamma reference voltages)
#define TUNE_GAMMA   8  // gamma curves
#define TUNE_RAM     16 // 16 to 18 bit colour: r0 = r5, b0 = b5
#ifndef TUNING_GROUPS
#define TUNING_GROUPS TUNE_GAMMA
#endif
static uint8_t s_tuning = TUNING_GROUPS;
static const uint8_t TUNING[] = {  // group, command, length, data
  TUNE_TIMING, 0xB6, 2, 0x0A, 0x82,
  TUNE_RAM,    0xB0, 2, 0x00, 0xE0,
  TUNE_TIMING, 0xB2, 5, 0x0C, 0x0C, 0x00, 0x33, 0x33,
  TUNE_TIMING, 0xB7, 1, 0x35,
  TUNE_VCOM,   0xBB, 1, 0x28,
  TUNE_TIMING, 0xC0, 1, 0x0C,
  TUNE_VRH,    0xC2, 2, 0x01, 0xFF,
  TUNE_VRH,    0xC3, 1, 0x10,
  TUNE_VRH,    0xC4, 1, 0x20,
  TUNE_TIMING, 0xC6, 1, 0x0F,
  TUNE_TIMING, 0xD0, 2, 0xA4, 0xA1,
  TUNE_GAMMA,  0xE0, 14, 0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x32, 0x44, 0x42, 0x06, 0x0E, 0x12, 0x14, 0x17,
  TUNE_GAMMA,  0xE1, 14, 0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x31, 0x54, 0x47, 0x0E, 0x1C, 0x17, 0x1B, 0x1E,
};

static void panel_setup() {
  command(0x01); delay(150);                         // software reset
  s_scroll = 0;                                      // (the reset clears the scroll)
  command(0x11); delay(120);                         // out of sleep
  const uint8_t colmod = 0x55;  command(0x3A, &colmod, 1);  // 16 bits per pixel
  command(0x36, &s_madctl, 1);                       // landscape (s_madctl)
  for (size_t i = 0; i < sizeof(TUNING); i += 3 + TUNING[i + 2])
    if (TUNING[i] & s_tuning) command(TUNING[i + 1], &TUNING[i + 3], TUNING[i + 2]);
  // A long gap between frames, for page slides (SF32Display.cpp, slideTo): the strip changing
  // page and the scroll are both sent in it, while the panel draws nothing. Porches 127 + 127
  // lines (default 12 + 12) at a faster line rate (FRCTRL2 RTNA 1, default 15): a frame of
  // 574 lines of ~26.6 us, ~15.3 ms (65 Hz), ~6.8 ms of it the gap.
  { const uint8_t porch[] = {0x7F, 0x7F, 0x00, 0x33, 0x33}; command(0xB2, porch, 5); }
  { const uint8_t frctrl = 0x01; command(0xC6, &frctrl, 1); }
  command(0x21);                                     // inversion on (this IPS panel needs it)
  command(0x13);                                     // normal mode
}

static rt_err_t lcd_open(rt_device_t dev) {
  // the shared bus: started here (the screen comes up before the radio), the radio's
  // begin() then finds it running
  tdeck_spi.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI);
  pinMode(PIN_TFT_CS, OUTPUT);
  digitalWrite(PIN_TFT_CS, HIGH);
  pinMode(TFT_DC, OUTPUT);
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, LOW);
  panel_setup();
  tdeckColorSet(-1);  // (the default)
  if (!s_tx) {  // the frames' sender (core 0, beside Wi-Fi and Bluetooth; the UI is on core 1)
    s_tx_go = xSemaphoreCreateBinary();
    s_prep_done = xSemaphoreCreateBinary();
    if (s_tx_go) xTaskCreatePinnedToCore(tx_task, "paneltx", 2560, NULL, 3, &s_tx, 0);
  }
  return RT_EOK;
}

// Remote "wake hard" (TDeckRemote / TDeckNetRemote, via UITask): for a screen a normal wake
// doesn't bring back. The panel set up from scratch (reset, out of sleep, on: lost settings or a
// panel left asleep), the frame sent again, and the backlight chip reset (held low > 2.5 ms: its
// step count starts again, in case it and s_level disagree) and set to pct.
extern "C" void tdeck_panel_rescue(uint8_t pct) {
  tx_idle();
  digitalWrite(TFT_BL, LOW);
  delay(3);
  s_level = 0;
  panel_setup();
  command(0x29);  // display on
  s_x0 = 0; s_y0 = 0; s_x1 = TFT_W - 1; s_y1 = TFT_H - 1;
  rt_err_t (*done)(rt_device_t, void*) = s_done;
  s_done = nullptr;
  if (sf32_shown_fb) draw_rect((const char*)sf32_shown_fb, 0, 0, TFT_W - 1, TFT_H - 1);
  s_done = done;
  tdeck_panel_touched = true;  // (the next frame goes whole)
  backlight(pct <= 0 ? BL_LEVELS : (uint8_t)((pct * BL_LEVELS + 99) / 100));  // (never left dark)
}

#ifdef TDECK_SHOT
// debug firmware (remote.py tune N): set the panel up again with tuning groups N, and show
// the frame again
void tdeck_panel_resend() {  // the shown frame again (a colour preset tried)
  tx_idle();
  s_x0 = 0; s_y0 = 0; s_x1 = TFT_W - 1; s_y1 = TFT_H - 1;
  rt_err_t (*done)(rt_device_t, void*) = s_done;
  s_done = nullptr;
  if (sf32_shown_fb) draw_rect((const char*)sf32_shown_fb, 0, 0, TFT_W - 1, TFT_H - 1);
  s_done = done;
}
void tdeck_panel_retune(uint8_t groups) {
  tx_idle();
  s_tuning = groups;
  uint8_t level = s_level;
  panel_setup();
  command(0x29);
  s_x0 = 0; s_y0 = 0; s_x1 = TFT_W - 1; s_y1 = TFT_H - 1;
  rt_err_t (*done)(rt_device_t, void*) = s_done;
  s_done = nullptr;
  if (sf32_shown_fb) draw_rect((const char*)sf32_shown_fb, 0, 0, TFT_W - 1, TFT_H - 1);
  s_done = done;
  s_level = 0;
  backlight(level);
}
#endif

static rt_err_t lcd_control(rt_device_t dev, int cmd, void* arg) {
  switch (cmd) {
    case RTGRAPHIC_CTRL_POWERON:
      command(0x11);  // out of sleep
      delay(5);
      command(0x29);  // display on (the backlight follows with SET_BRIGHTNESS)
      break;
    case RTGRAPHIC_CTRL_POWEROFF:
      backlight(0);
      command(0x28);  // display off
      command(0x10);  // sleep
      break;
    case RTGRAPHIC_CTRL_SET_BRIGHTNESS: {
      int pct = *(uint8_t*)arg;
      backlight(pct <= 0 ? 0 : (uint8_t)((pct * BL_LEVELS + 99) / 100));
      break;
    }
    default:
      break;
  }
  return RT_EOK;
}

struct rt_device tdeck_lcd_device = {lcd_open, lcd_control, false, nullptr, nullptr};
