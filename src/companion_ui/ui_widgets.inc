// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// On-screen buttons (the daylight-saving rules: src/vesper/TimeRules).

// ---- mentions: the app writes "@[name]"; shown as "@name" (banners, previews, conversations) ----
static void plainMentions(char* out, size_t n, const char* in) {
  size_t o = 0;
  while (*in && o + 1 < n) {
    if (in[0] == '@' && in[1] == '[') {
      const char* e = strchr(in + 2, ']');
      if (e && e - in <= 34) {  // (a name: up to 32)
        out[o++] = '@';
        for (const char* p = in + 2; p < e && o + 1 < n; p++) out[o++] = *p;
        in = e + 1;
        continue;
      }
    }
    out[o++] = *in++;
  }
  out[o] = 0;
}

// ---- SF32: on-screen buttons (logical px, square layout) ----

struct Btn { int x, y, w, h; };
static bool inBtn(const Btn& b, int x, int y) {
  return x >= b.x - 2 && x < b.x + b.w + 2 && y >= b.y - 2 && y < b.y + b.h + 2;
}
static void drawBtn(DisplayDriver& d, const Btn& b, const char* label, int size, bool primary) {
  d.setColor(primary ? THEME_ACCENT : THEME_CARD);
  d.fillRect(b.x, b.y, b.w, b.h);
  themeInk(d, b.x, b.y, b.w, b.h, !primary);  // (Anime: outlined)
  d.setTextSize(size);
  d.setColor(primary ? themeOnAccent() : UIColor::primary_txt);
  d.drawTextCentered(b.x + b.w / 2, b.y + (b.h - 8 * size) / 2, label);
}
static void drawMinusPlus(DisplayDriver& d, const Btn& minus, const Btn& plus) {
  drawBtn(d, minus, "", 1, false);
  drawBtn(d, plus, "", 1, false);
  d.setColor(UIColor::primary_txt);  // drawn: the font's '-' is too small
  int cy = minus.y + minus.h / 2;
  d.fillRect(minus.x + minus.w / 2 - 6, cy - 1, 12, 3);
  d.fillRect(plus.x + plus.w / 2 - 6, cy - 1, 12, 3);
  d.fillRect(plus.x + plus.w / 2 - 1, cy - 6, 3, 13);
}
// selection marker for button-A navigation
static void drawSelBar(DisplayDriver& d, const Btn& b) {
  d.setColor(THEME_ACCENT);
  d.fillRect(b.x, b.y + 2, 2, b.h - 4);
}

// ---- daylight saving, time zone offsets, hours of the day: src/vesper/TimeRules (shared logic,
// no screen: every board, and tests/host) ----
#include "../vesper/TimeRules.h"  // (its names used as they are: UITask.cpp says so)
