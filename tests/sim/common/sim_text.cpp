// The text on the screen (SimDisplay.h), for the script's "texts": each with where it was drawn
// (logical pixels), its width, where to tap it (panel pixels), and "cut" when the firmware
// shortened it with "...".
//
// A scrolling list is drawn on a layer of its own, and the part in view copied from it. Those calls
// are wrapped (build.py), so a row's place is the one on the screen; rows out of view say so
// ("seen": false, with the place they'd have).
#include "SimDisplay.h"
#include "sim.h"
#include <Arduino.h>
#include <string>
#include <vector>

struct Text { int x, y, w, size; bool cut; std::string s; };
struct Window { int x, y, w, h; float src; };  // a piece of the layer on the screen: its row src is at y
static std::vector<Text> s_texts, s_layer;
static std::vector<Window> s_windows;
static bool s_inside = false;  // in drawTextEllipsized: its own print() isn't noted twice
static bool s_on_layer = false;

static void note(int x, int y, int w, int size, bool cut, const char* s) {
  auto& v = s_on_layer ? s_layer : s_texts;
  if (s && *s && v.size() < 2000) v.push_back({x, y, w, size, cut, s});
}

void SimDisplay::startFrame(ColorVal bkg) {
  SF32Display::startFrame(bkg);
  s_windows.clear();
  if (!listFrame()) s_texts.clear();  // (a list's frame: only the list is drawn again)
}
void SimDisplay::print(const char* s) {
  if (!s_inside) note(_x, _y, getTextWidth(s), _sz, false, s);
  SF32Display::print(s);
}
void SimDisplay::drawTextEllipsized(int x, int y, int max_width, const char* s) {
  const int w = getTextWidth(s);
  note(x, y, w > max_width ? max_width : w, _sz, w > max_width, s);
  s_inside = true;
  SF32Display::drawTextEllipsized(x, y, max_width, s);
  s_inside = false;
}

#define LAYER_CALL(ret, name, args) extern "C" ret __real_##name args; extern "C" ret __wrap_##name args
LAYER_CALL(int, _ZN11SF32Display10beginLayerEib, (SF32Display* d, int h, bool clear)) {
  s_layer.clear();
  s_on_layer = true;
  return __real__ZN11SF32Display10beginLayerEib(d, h, clear);
}
LAYER_CALL(void, _ZN11SF32Display11resumeLayerEv, (SF32Display* d)) {
  s_on_layer = true;
  __real__ZN11SF32Display11resumeLayerEv(d);
}
LAYER_CALL(void, _ZN11SF32Display8endLayerEv, (SF32Display* d)) {
  s_on_layer = false;
  __real__ZN11SF32Display8endLayerEv(d);
}
LAYER_CALL(void, _ZN11SF32Display9clearRowsEii, (SF32Display* d, int y, int h)) {
  if (s_on_layer)
    for (size_t i = s_layer.size(); i--;)
      if (s_layer[i].y >= y && s_layer[i].y < y + h) s_layer.erase(s_layer.begin() + i);
  __real__ZN11SF32Display9clearRowsEii(d, y, h);
}
LAYER_CALL(void, _ZN11SF32Display12composeLayerEiiiii, (SF32Display* d, int x, int y, int w, int h, int src)) {
  s_windows.push_back({x, y, w, h, src / (float)SF32Display::SCALE});
  __real__ZN11SF32Display12composeLayerEiiiii(d, x, y, w, h, src);
}
LAYER_CALL(void, _ZN11SF32Display14composeSpritesEiiiii, (SF32Display* d, int x, int y, int w, int h, int src)) {
  s_windows.push_back({x, y, w, h, src / (float)SF32Display::SCALE});
  __real__ZN11SF32Display14composeSpritesEiiiii(d, x, y, w, h, src);
}
LAYER_CALL(bool, _ZN11SF32Display11composeListEiii, (SF32Display* d, int y, int h, int src)) {
  const bool done = __real__ZN11SF32Display11composeListEiii(d, y, h, src);
  if (done) s_windows.push_back({4, y, 120, h, src / (float)SF32Display::SCALE});
  return done;
}

// a name too long for its row scrolls sideways in it (drawMarquee), placed to a fraction of a pixel
LAYER_CALL(void, _ZN11SF32Display13setCursorFineEfi, (SF32Display* d, float x, int y)) {
  ((SimDisplay*)d)->movedTo((int)lroundf(x), y);
  __real__ZN11SF32Display13setCursorFineEfi(d, x, y);
}

static void dump(const Text& t, int y, bool seen) {
  int px = 0, py = 0, lx = 0, ly = 0;  // the panel pixel at the text's middle
  while (px < LCD_HOR_RES_MAX - 1 && (SF32Display::panelToLogical(px, 0, lx, ly), lx < t.x + t.w / 2)) px++;
  while (py < LCD_VER_RES_MAX - 1 && (SF32Display::panelToLogical(0, py, lx, ly), ly < y + 5)) py++;
  printf("{\"x\":%d,\"y\":%d,\"w\":%d,\"size\":%d,\"cut\":%s,\"seen\":%s,\"tap\":[%d,%d],\"text\":\"", t.x, y, t.w, t.size,
         t.cut ? "true" : "false", seen ? "true" : "false", px, py);
  for (unsigned char c : t.s) {
    if (c == '"' || c == '\\') printf("\\%c", c);
    else if (c < 32 || c > 126) printf("\\u%04x", c);  // (the display's own codes for emoji and blocks)
    else putchar(c);
  }
  printf("\"}\n");
}

void simTextDump() {
  for (const Text& t : s_texts) dump(t, t.y, true);
  if (s_windows.empty()) return;  // (the layer's text is from a screen left since)
  for (const Text& t : s_layer) {
    bool seen = false;
    int y = 0;
    for (const Window& w : s_windows) {
      y = w.y + (int)lroundf(t.y - w.src);
      seen = y + 2 >= w.y && y + 7 <= w.y + w.h;
      if (seen) break;
    }
    dump(t, y, seen);
  }
}
