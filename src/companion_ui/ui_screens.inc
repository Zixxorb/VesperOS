// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Settings screens: themes, About, Logs, Time zone, always-on display, Night mode hours.

// ---- SF32: colour themes ----

#define RGB(r, g, b) (ColorVal)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))
// bg / text / text2 / warn / good: 0 = the usual (black background, light grey text, amber
// highlights, teal-green "good");
// grid: a shorter label for the Color grid when the name doesn't fit its swatch
// ink: the cel look (ui_theme.inc's themeInk: ink outlines, two-tone cards). New themes go at the
// end: the saved choice is the index.
struct UITheme { const char* name; ColorVal accent, card; bool rainbow; ColorVal bg, text, text2, warn, good; const char* grid; bool ink; };
static const UITheme THEMES[] = {
  {"MeshCore", RGB(0x4C, 0x8D, 0xFF), RGB(0x1F, 0x29, 0x37)},
  {"Cyan",     RGB(0x38, 0xBD, 0xF8), RGB(0x14, 0x2A, 0x3A)},
  {"Teal",     RGB(0x2D, 0xD4, 0xBF), RGB(0x13, 0x2E, 0x2C)},
  {"Green",    RGB(0x4A, 0xDE, 0x80), RGB(0x17, 0x2D, 0x20)},
  {"Purple",   RGB(0xA7, 0x8B, 0xFA), RGB(0x27, 0x22, 0x3E)},
  {"Pink",     RGB(0xF4, 0x72, 0xB6), RGB(0x33, 0x1E, 0x2B)},
  {"Red",      RGB(0xF8, 0x71, 0x71), RGB(0x33, 0x1C, 0x1F)},
  {"Orange",   RGB(0xFB, 0x92, 0x3C), RGB(0x33, 0x24, 0x18)},
  {"Mono",     RGB(0xE5, 0xE7, 0xEB), RGB(0x26, 0x26, 0x28)},
  {"Rainbow",  RGB(0xFF, 0x3C, 0xAC), RGB(0x2A, 0x1E, 0x3A), true},  // a hue per page
  // chattamesh.com's colour scheme, in full: navy page, periwinkle accent, gold highlights
  // (lights the whole panel: more power with the screen on than the black-background themes)
  {"ChattaMesh", RGB(0x6E, 0x70, 0xE6), RGB(0x22, 0x27, 0x3A), false,
   RGB(0x1A, 0x1D, 0x2C), RGB(0xED, 0xEE, 0xF2), RGB(0x9D, 0xA4, 0xBA), RGB(0xF2, 0xC8, 0x61),
   RGB(0x4F, 0xB8, 0x60), "Chatta"},
  // (asked 2026-12-04; original colours) Sakura: cherry-blossom pinks on a soft plum dark, leaf
  // green for "good"; best with the Petals wallpaper in Glass
  {"Sakura", RGB(0xFF, 0xA7, 0xC4), RGB(0x3A, 0x22, 0x31), false,
   RGB(0x1E, 0x12, 0x1A), RGB(0xFF, 0xF0, 0xF5), RGB(0xC9, 0xA0, 0xB4), RGB(0xFF, 0xD0, 0x6E),
   RGB(0x8E, 0xD8, 0xA0)},
  // Anime: a bright cel look: vivid magenta on deep indigo, bold ink outlines, flat two-tone cards
  {"Anime", RGB(0xFF, 0x70, 0xB8), RGB(0x2C, 0x2F, 0x72), false,  // (accent lightened: 4.7:1 on its cards)
   RGB(0x14, 0x16, 0x3C), RGB(0xFF, 0xFF, 0xFF), RGB(0xB4, 0xC0, 0xFF), RGB(0xFF, 0xD4, 0x00),
   RGB(0x34, 0xF0, 0xB0), NULL, true},
  // (asked 2026-12-09; original colours, no religious symbols) Magic: arcane violet on violet-black,
  // gold and cyan beside it (the Color face's ring: violet, gold, cyan); its face: Magic
  {"Magic", RGB(0xB8, 0x8C, 0xFF), RGB(0x2A, 0x1F, 0x4A), false,
   RGB(0x12, 0x0C, 0x22), RGB(0xF2, 0xEE, 0xFF), RGB(0xB0, 0xA6, 0xD6), RGB(0xFF, 0xD3, 0x6E),
   RGB(0x5E, 0xEA, 0xD4)},
  // Alchemy, elemental: alchemist's gold on dark stone, parchment text, fire orange and earth
  // green beside it; its face: Elements (fire, water, earth, air)
  {"Alchemy", RGB(0xE8, 0xB8, 0x4A), RGB(0x30, 0x29, 0x22), false,
   RGB(0x15, 0x12, 0x10), RGB(0xF6, 0xEE, 0xDC), RGB(0xC2, 0xB4, 0x9A), RGB(0xFF, 0x7A, 0x3D),
   RGB(0x9C, 0xCB, 0x5A)},
  // Vesper's own, an evening each (2026-12-26, from mock-ups: docs/design; the app has the same three):
  // Night on black, Dusk on indigo, Afterglow plum and peach
  {"Night", RGB(0xB4, 0xA5, 0xFF), RGB(0x20, 0x1C, 0x40), false,
   0, RGB(0xF6, 0xF3, 0xFF), RGB(0xBE, 0xB8, 0xDE), RGB(0xFF, 0xB4, 0x54), RGB(0x7F, 0xDC, 0xB8)},
  {"Dusk", RGB(0xB4, 0xA5, 0xFF), RGB(0x2B, 0x26, 0x58), false,
   RGB(0x14, 0x11, 0x30), RGB(0xF6, 0xF3, 0xFF), RGB(0xC4, 0xBE, 0xE6), RGB(0xFF, 0xB4, 0x54), RGB(0x7F, 0xDC, 0xB8)},
  {"Afterglow", RGB(0xFF, 0xA9, 0x7A), RGB(0x33, 0x20, 0x3E), false,
   RGB(0x12, 0x0A, 0x18), RGB(0xFF, 0xF4, 0xEC), RGB(0xD6, 0xB8, 0xC8), RGB(0xFF, 0xD0, 0x5A), RGB(0x8E, 0xD8, 0xB0), "Glow"},
};
static const int NUM_THEMES = sizeof(THEMES) / sizeof(THEMES[0]);

static ColorVal lighten(ColorVal c, int d) {
  int r = ((c >> 11) & 0x1F) + d / 8, g = ((c >> 5) & 0x3F) + d / 4, b = (c & 0x1F) + d / 8;
  return (ColorVal)(((r > 31 ? 31 : r) << 11) | ((g > 63 ? 63 : g) << 5) | (b > 31 ? 31 : b));
}

static void applyTheme(int i) {
  if (i < 0 || i >= NUM_THEMES) i = 0;
  UIColor::corp_blue = THEMES[i].accent;  // THEME_ACCENT
  UIColor::title_bkg = THEMES[i].card;    // THEME_CARD
  UIColor::popup_bkg = lighten(THEMES[i].card, 24);
  static const ColorVal TEXT = RGB(0xF3, 0xF4, 0xF6), TEXT2 = RGB(0x9C, 0xA3, 0xAF), WARN = RGB(0xF5, 0xA5, 0x24);
  UIColor::window_bkg = THEMES[i].bg;  // (0: black)
  UIColor::primary_txt = UIColor::title_txt = UIColor::popup_txt = THEMES[i].text ? THEMES[i].text : TEXT;
  UIColor::secondary_txt = THEMES[i].text2 ? THEMES[i].text2 : TEXT2;
  UIColor::warning_txt = THEMES[i].warn ? THEMES[i].warn : WARN;
  THEME_GOOD = THEMES[i].good ? THEMES[i].good : THEME_GOOD_DEFAULT;
  g_rainbow_theme = THEMES[i].rainbow;
  g_theme_ink = THEMES[i].ink;
  g_theme_ink_col = RGB(0x06, 0x06, 0x14);           // near-black ink
  g_theme_cel_hi = lighten(THEMES[i].card, 28);      // the lit tone of the two
  setRingTheme(THEMES[i].rainbow, THEMES[i].accent, THEMES[i].warn, THEMES[i].good);
}

// A grid of swatches, 3 across, scrolling when there are more than 4 rows (the user's pick,
// 2026-12-09: scroll down to more themes); tapping one applies it right away (live preview).
class ThemeScreen : public UIScreen {
public:
  ThemeScreen(UITask* task) : _task(task) {}
  void open() {  // (no highlight until button A is used); the current theme in view
    _sel = -1;
    _ds = DragScroll();
    _ds.max = maxScroll();
    showCell(_task->themeIndex());
  }
  int maxScroll() const { int rows = (NUM_THEMES + 2) / 3, m = rows * ROW_H - 2 - VIEW_H; return m > 0 ? m : 0; }
  bool scrolls() const { return maxScroll() > 0; }
  DragScroll& drag() { _ds.max = maxScroll(); return _ds; }

  int render(DisplayDriver& d) override {
    themeHeader(d, "Color", _task->getBattMilliVolts());
    int cur = _task->themeIndex();
    _ds.max = maxScroll();
    bool moving = _ds.step();
    SF32Display& sd = (SF32Display&)d;
    sd.setClip(0, VIEW_Y, UI_W, VIEW_H);  // (the grid scrolls under the header and Done)
    for (int i = 0; i < NUM_THEMES; i++) {
      Btn c = cell(i);
      if (c.y + c.h <= VIEW_Y || c.y >= VIEW_Y + VIEW_H) continue;
      d.setColor(THEMES[i].card);
      d.fillRect(c.x, c.y, c.w, c.h);
      d.setColor(THEMES[i].accent);
      if (THEMES[i].rainbow) {  // its swatch: a little rainbow
        for (int k = 0; k < c.w - 10; k++) { d.setColor(hsvColor(k * 360.0f / (c.w - 10), 0.8f, 1)); d.fillRect(c.x + 5 + k, c.y + 3, 1, 3); }
      } else {
        d.setColor(THEMES[i].accent);
        d.fillRect(c.x + 5, c.y + 3, c.w - 10, 3);
      }
      d.setTextSize(1);
      d.setColor(i == cur ? UIColor::primary_txt : UIColor::secondary_txt);
      d.drawTextCentered(c.x + c.w / 2, c.y + 8, THEMES[i].grid ? THEMES[i].grid : THEMES[i].name);
      if (i == cur) {
        d.setColor(UIColor::primary_txt);
        d.drawRect(c.x, c.y, c.w, c.h);
      }
    }
    if (_sel >= 0 && _sel < NUM_THEMES) drawSelBar(d, cell(_sel));
    sd.clearClip();
    if (scrolls()) {  // the scroll bar, at the right edge
      int thumb = VIEW_H * VIEW_H / (VIEW_H + maxScroll());
      int ty = VIEW_Y + (int)((VIEW_H - thumb) * (_ds.pos / maxScroll()));
      d.setColor(THEME_DIM);
      d.fillRect(UI_RX(126), VIEW_Y, 1, VIEW_H);
      d.setColor(THEME_ACCENT);
      d.fillRect(UI_RX(126), ty, 1, thumb);
    }
    drawBtn(d, B_DONE, "Done", 1, true);
    if (_sel == NUM_THEMES) drawSelBar(d, B_DONE);
    return moving || _ds.active ? 16 : 2000;
  }

  bool handleTap(int x, int y) {
    if (inBtn(B_DONE, x, y)) { _task->closeTheme(); return true; }
    if (y < VIEW_Y || y >= VIEW_Y + VIEW_H) return true;
    for (int i = 0; i < NUM_THEMES; i++) {
      if (inBtn(cell(i), x, y)) { _task->setTheme(i); return true; }
    }
    return true;
  }

  // button A, as in menus: click = highlight the next swatch (or Done), double = the one before,
  // long press = choose it. (A click used to apply and save the next theme: a stray press changed it.)
  bool handleInput(char c) override {
    if (_sel < 0) _sel = _task->themeIndex();
    if (c == KEY_NEXT || c == KEY_RIGHT) { _sel = (_sel + 1) % (NUM_THEMES + 1); showCell(_sel); return true; }
    if (c == KEY_PREV || c == KEY_LEFT) { _sel = (_sel + NUM_THEMES) % (NUM_THEMES + 1); showCell(_sel); return true; }
#ifdef VESPER_TDECK
    if (c == KEY_DOWN || c == KEY_UP) {  // the trackball up / down: a row at a time
      int n = _sel + (c == KEY_DOWN ? 3 : -3);
      if (n >= 0 && n <= NUM_THEMES) { _sel = n < NUM_THEMES ? n : NUM_THEMES; showCell(_sel); }
      return true;
    }
#endif
    if (c == KEY_ENTER) {
      if (_sel < NUM_THEMES) _task->setTheme(_sel);
      else _task->closeTheme();
      return true;
    }
    return false;
  }

private:
  static const int VIEW_Y = 27, VIEW_H = 77, ROW_H = 19;  // 4 rows in view, Done below
  Btn cell(int i) const { return Btn{UI_C3(i % 3), VIEW_Y + (i / 3) * ROW_H - (int)lroundf(_ds.pos), UI_THIRD_W, 17}; }
  void showCell(int i) {  // scrolled so swatch i is in view (Done: always is)
    if (i < 0 || i >= NUM_THEMES) return;
    _ds.max = maxScroll();
    int top = (i / 3) * ROW_H;
    if (top < _ds.pos) _ds.set(top);
    else if (top + ROW_H - 2 > _ds.pos + VIEW_H) _ds.set(top + ROW_H - 2 - VIEW_H);
  }
  static constexpr Btn B_DONE = {4, 106, UI_W - 8, 15};
  UITask* _task;
  int _sel = -1;
  DragScroll _ds;
};

// a theme's own wallpaper (Settings > Display > Wallpaper > Match theme): -1 none
static int themeWallpaper(int i) {
  if (i < 0 || i >= NUM_THEMES) return -1;
  if (strcmp(THEMES[i].name, "Sakura") == 0) return 4;  // Petals
  if (strcmp(THEMES[i].name, "Magic") == 0) return 5;   // Arcane
  return -1;
}
void UITask::matchWallpaper() {
  int w = _ui_prefs.wall_match ? themeWallpaper(themeIndex()) : -1;
  if (w >= 0) _ui_prefs.glass_bg = (uint8_t)w;
}
void UITask::setTheme(int i) {
  if (_ui_prefs.glass) _ui_prefs.glass_theme = (uint8_t)i;
  else _ui_prefs.theme = (uint8_t)i;
  matchWallpaper();
  applyStyle();
  saveUIPrefs();
}
void UITask::applyBattery() {
  g_batt_icon = _ui_prefs.batt_icon;
#ifdef VESPER_TDECK
  g_chg_full_pct = 100;  // (no charge limit on the T-Deck)
#else
  g_chg_full_pct = CHG_LIMITS[_ui_prefs.chg_limit % NUM_CHG_LIMITS];
  board.setChargeLimit(CHG_LIMIT_MV[_ui_prefs.chg_limit % NUM_CHG_LIMITS]);
#endif
}
void UITask::applyStyle() {
  g_batt_colors = _ui_prefs.batt_colors;
  int i = themeIndex();
  bool glass = _ui_prefs.glass;
#if defined(TDECK_SHOT) && defined(VESPER_TDECK)
  if (sf32_glass_force >= 0) glass = sf32_glass_force;
#endif
#ifdef SF32_SHOT_THEME  // README screenshot builds: Rainbow + Glass, whatever is saved (and nothing saved)
  for (int t = 0; t < NUM_THEMES; t++) if (THEMES[t].rainbow) i = t;
  glass = true;
#endif
  applyTheme(i);
  SF32Display::setCap30(lowPower());  // (applyStyle runs whenever low power mode changes)
  // the wallpaper (Display > Wallpaper): Glass with it off shows the theme's plain background
  // (the picture "None"); Normal with it on gets it dimmed behind its cards
  bool wall = _ui_prefs.wall_on && !lowPower();
  if (_display) ((SF32Display*)_display)->setGlass(glass && !lowPower(), THEMES[i].accent, THEMES[i].rainbow,
                                                   wall ? _ui_prefs.glass_bg : 3, wall && !glass);
}
void UITask::openTheme() {
  ((ThemeScreen*)theme_screen)->open();
  _menu_return_theme = _menu_return;
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_LEFT);
  setCurrScreen(theme_screen);
}
void UITask::closeTheme() { closeToMenu(MENU_THEME); }  // Settings > Theme > Color
void UITask::closeToMenu(MenuKind kind) {
  _menu_return = _menu_return_theme;
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_RIGHT);
  setCurrScreen(home);  // openMenu needs curr != menu to remember where to return
  UIScreen* back = _menu_return;
  openMenu(kind);
  _menu_return = back;
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_RIGHT);
}

// ---- About > Credits (both boards) ----

#ifndef SF32_CREDIT_PORT
  #define SF32_CREDIT_PORT "Zixxorb"  // port & design
#endif

struct AboutLine { uint8_t kind; const char* text; };  // 0 heading, 1 big, 2 small, 3 gap
static const AboutLine ABOUT_LINES[] = {
  {0, "Powered by"},
  {1, "VesperOS"},
  {2, "v" VESPER_VERSION " - MeshCore " FIRMWARE_VERSION},
  {2, "LilyGo " UI_BOARD},
  {3, ""},
  {0, "Port & design"},
  {1, SF32_CREDIT_PORT},
  {2, "ko-fi.com/zixxorb"},
  {0, "Special thanks"},
  {1, "Xach"},
  {0, "Written with"},
  {1, "Claude"},
  {2, "by Anthropic"},
  {0, "MeshCore"},
  {1, "Scott Powell"},
  {2, "rippleradios.com"},
  {2, "and MeshCore contributors"},
  {0, "Hardware & SDK"},
  {1, "LilyGo"},
  {2, "SiFli SDK, RT-Thread"},
  {0, "Libraries & font"},
  {2, "Crypto - Rhys Weatherley"},
  {2, "ed25519 - Orson Peters"},
  {2, "CayenneLPP - Electronic Cats"},
  {2, "base64 - Densaugeo"},
  {2, "QR codes - Project Nayuki"},
  {2, "Noto Sans - Google (OFL)"},
  {3, ""},
  {2, "Thank you!"},
};
static const int NUM_ABOUT = sizeof(ABOUT_LINES) / sizeof(ABOUT_LINES[0]);
static int aboutLineH(uint8_t kind) { return kind == 1 ? 18 : (kind == 0 ? 13 : (kind == 2 ? 10 : 6)); }

class AboutScreen : public UIScreen {
public:
  AboutScreen(UITask* task) : _task(task) {
    _content_h = 0;
    for (int i = 0; i < NUM_ABOUT; i++) _content_h += aboutLineH(ABOUT_LINES[i].kind);
  }
  void reset() { _ds = DragScroll(); _dirty = true; }
  int maxScroll() const { int m = _content_h - LIST_HEIGHT; return m > 0 ? m : 0; }
  bool scrolls() const { return maxScroll() > 0; }
  void scrollBy(int dir) { _ds.max = maxScroll(); _ds.set(_ds.pos + dir * 60); }
  DragScroll& drag() { _ds.max = maxScroll(); return _ds; }

  int render(DisplayDriver& d) override {
    themeHeader(d, "Credits", _task->getBattMilliVolts());  // About > Credits
    _ds.max = maxScroll();
    bool moving = _ds.step();
    SF32Display& sd = (SF32Display&)d;
    if (_dirty) {  // the text, once, into the layer
      _dirty = false;
      sd.beginLayer(_content_h + 4);
      int y = 2;
      for (int i = 0; i < NUM_ABOUT; i++) {
        const AboutLine& l = ABOUT_LINES[i];
        if (l.kind != 3) {
          d.setTextSize(l.kind == 1 ? 2 : 1);
          d.setColor(l.kind == 0 ? THEME_ACCENT : (l.kind == 1 ? UIColor::primary_txt : UIColor::secondary_txt));
          d.drawTextCentered(UI_CX - 2, y + (l.kind == 0 ? 3 : 0), l.text);
        }
        y += aboutLineH(l.kind);
      }
      sd.endLayer();
      sd.layerSpans();
    } else if (moving || _ds.active) {
      sd.setFlushBand(LIST_Y, LIST_HEIGHT);  // only the list moves: send just its band
    }
    sd.composeLayer(0, LIST_Y, UI_RX(124), LIST_HEIGHT, (int)lroundf(_ds.pos * SF32Display::SCALE));
    if (scrolls()) {
      int thumb = LIST_HEIGHT * LIST_HEIGHT / (LIST_HEIGHT + maxScroll());
      int ty = LIST_Y + (int)((LIST_HEIGHT - thumb) * (_ds.pos / maxScroll()));
      d.setColor(THEME_DIM);
      d.fillRect(UI_RX(125), LIST_Y, 2, LIST_HEIGHT);
      d.setColor(THEME_ACCENT);
      d.fillRect(UI_RX(125), ty, 2, thumb);
    }
    return moving ? 16 : 2000;
  }

  // button A: click = scroll down (wraps to the top), long press = back
  bool handleInput(char c) override {
    if (c == KEY_NEXT || c == KEY_RIGHT) {
      if (_ds.pos >= maxScroll()) scrollBy(-1000); else scrollBy(+1);
      return true;
    }
    if (c == KEY_PREV || c == KEY_LEFT) { scrollBy(-1); return true; }
    if (c == KEY_ENTER) { _task->closeAbout(); return true; }
    return false;
  }

private:
  static const int LIST_Y = 26, LIST_HEIGHT = 98;
  UITask* _task;
  int _content_h;
  DragScroll _ds;
  bool _dirty = true;
};

void UITask::openAbout() {
  ((AboutScreen*)about_screen)->reset();
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_LEFT);
  setCurrScreen(about_screen);  // _menu_return still says where the menu was opened
}
void UITask::closeAbout() {
  closeToMenu(MENU_ABOUT);  // (Credits opens only from About)
}

// ---- SF32: Settings > Logs (the board's event log, newest first) ----

#define LOG_SHOW 20  // both boards (the user's choice, 2026-12-10: the T-Deck showed 40, its layer holds that many)
class LogScreen : public UIScreen {
public:
  LogScreen(UITask* task) : _task(task) {}
  void reload() {
    _hidden = false;
    _n = board.readLog(_times, _texts, LOG_SHOW, _snaps);
    _ds = DragScroll();
    _dirty = true;
    _detail = -1;
  }
  // Spam filter > Hidden: the same list, of what the filter hid (newest first; ui_spam.inc)
  void reloadHidden() {
    _hidden = true;
    _n = 0;
    for (int k = 0; k < spam_filter.hiddenCount() && _n < LOG_SHOW; k++) {
      const SpamFilter::Hidden* h = spam_filter.hidden(k);
      if (!h) break;
      _times[_n] = h->when;
      snprintf(_texts[_n], sizeof(_texts[0]), "%s: %s", h->from[0] ? h->from : "?", h->text);
      _snaps[_n][0] = 0;
      _n++;
    }
    _ds = DragScroll();
    _dirty = true;
    _detail = -1;
  }
  bool hiddenList() const { return _hidden; }
  bool inDetail() const { return _detail >= 0; }
  void closeDetail() { _detail = -1; _dirty = true; }

  // a tap: on an entry opens its details; in the details, back to the list
  void handleTap(int x, int y) {
    if (_detail >= 0) { closeDetail(); return; }
    if (y < LIST_Y) { _task->closeLogs(); return; }  // the header: back to Settings
    int i = (int)((y - LIST_Y + _ds.pos) / ENTRY_H);
    if (i >= 0 && i < _n) _detail = i;
  }
  int contentH() const { return _n ? _n * ENTRY_H : 30; }
  int maxScroll() const { int m = contentH() - LIST_HEIGHT; return m > 0 ? m : 0; }
  bool scrolls() const { return maxScroll() > 0; }
  DragScroll& drag() { _ds.max = maxScroll(); return _ds; }

  void formatWhen(char* when, uint32_t utc) {
    if (utc) {
      time_t t = (time_t)(utc + _task->localOffsetSecs(utc));
      struct tm tm;
      gmtime_r(&t, &tm);
      static const char* const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                           "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
      if (_task->uiPrefs().clock24) sprintf(when, "%s %d  %d:%02d", months[tm.tm_mon], tm.tm_mday, tm.tm_hour, tm.tm_min);
      else sprintf(when, "%s %d  %d:%02d %s", months[tm.tm_mon], tm.tm_mday, tm.tm_hour % 12 ? tm.tm_hour % 12 : 12,
                   tm.tm_min, tm.tm_hour < 12 ? "AM" : "PM");
    } else {
      strcpy(when, "time unknown");
    }
  }

  // one entry: its text and the board as it was when it was logged
  void renderDetail(DisplayDriver& d) {
    int i = _detail;
    if (_hidden) { renderHiddenDetail(d, i); return; }
    themeHeader(d, "Log entry", _task->getBattMilliVolts());
    char when[32], tmp[48];
    formatWhen(when, _times[i]);
    themeCard(d, 4, 27, UI_W - 8, 30);
    themeLabel(d, 9, 30, when);
    d.setTextSize(1);
    d.setColor(UIColor::primary_txt);
    d.setCursor(9, 40);
    d.printWordWrap(_texts[i], UI_W - 18);

    // the snapshot: uptime_s,mV,usb,charge,chip_C,heap_free,heap_min_free,MHz[,extra...]
    long v[8];
    int nv = 0;
    const char* p = _snaps[i];
    while (*p && nv < 8) {
      char* e;
      v[nv++] = strtol(p, &e, 10);
      if (*e != ',' && *e != 0) break;
      p = *e ? e + 1 : e;
    }
    int y = 61;
    auto row = [&](const char* label, const char* value) {
      themeLabel(d, 6, y, label);
      d.setColor(UIColor::primary_txt);
      d.drawTextRightAlign(UI_RX(122), y, value);
      y += 10;
    };
    if (nv < 8) {
      themeLabel(d, 6, y, "No details: logged by an");
      themeLabel(d, 6, y + 10, "older firmware.");
    } else {
      unsigned long up = (unsigned long)v[0];
      if (up < 3600) sprintf(tmp, "%lum %lus", up / 60, up % 60);
      else if (up < 86400) sprintf(tmp, "%luh %lum", up / 3600, (up / 60) % 60);
      else sprintf(tmp, "%lud %luh", up / 86400, (up / 3600) % 24);
      row("Up for", tmp);
      if (v[1] > 0) sprintf(tmp, "%ld.%02ld V  %d%%", v[1] / 1000, (v[1] % 1000) / 10, (int)sf32OwnPercentF((uint16_t)v[1]));
      else strcpy(tmp, "none");
#ifdef VESPER_TDECK
      if (v[1] >= 4300) strcpy(tmp, "on USB");  // (the USB supply, not the battery: TDeckBoard.h)
#endif
      row("Battery", tmp);
      static const char* const chg[] = {"not charging", "pre-charge", "charging", "charged"};
      if (v[2] < 0) strcpy(tmp, "unknown");
      else if (v[2] == 0) strcpy(tmp, "battery");
      else sprintf(tmp, "USB, %s", v[3] >= 0 && v[3] < 4 ? chg[v[3]] : "?");
      row("Power", tmp);
      if (v[4]) sprintf(tmp, "%ld F  (%ld C)", v[4] * 9 / 5 + 32, v[4]);
      else strcpy(tmp, "?");
      row("Chip temp", tmp);
      sprintf(tmp, "%ld KB (low %ld)", v[5] / 1024, v[6] / 1024);
      row("Free memory", tmp);
      sprintf(tmp, "%ld MHz", v[7]);
      row("CPU", tmp);
      // anything after: name=value pairs (a start: why the chip started)
      if (*p) {
        int mode = -1;
        unsigned long wsr = 0;
        if (sscanf(p, "boot=%d,wsr=%lx", &mode, &wsr) == 2) {
          static const char* const modes[] = {"cold boot", "standby", "hibernate", "shutdown", "reboot"};
          sprintf(tmp, "%s, %08lx", mode >= 0 && mode < 5 ? modes[mode] : "?", wsr);
          row("Start/wake", tmp);
        } else {
          row("More", p);
        }
      }
    }
  }

  // a hidden message in full: when, who, where, why
  void renderHiddenDetail(DisplayDriver& d, int i) {
    const SpamFilter::Hidden* h = spam_filter.hidden(i);
    themeHeader(d, "Hidden", _task->getBattMilliVolts());
    if (!h) return;
    char when[32], line[64];
    formatWhen(when, h->when);
    themeCard(d, 4, 27, UI_W - 8, 94);
    themeLabel(d, 9, 30, when);
    snprintf(line, sizeof(line), "%s %s%s", h->from[0] ? h->from : "?", h->chan ? "in " : "", h->chan ? h->where : "(direct)");
    d.setTextSize(1);
    d.setColor(UIColor::primary_txt);
    d.drawTextEllipsized(9, 40, UI_W - 18, line);
    snprintf(line, sizeof(line), "why: %s", spamWhyText(h->why));
    themeLabel(d, 9, 50, line);
    d.setColor(UIColor::primary_txt);
    d.setCursor(9, 62);
    d.printWordWrap(h->text, UI_W - 18);
  }

  int render(DisplayDriver& d) override {
    if (_detail >= 0) { renderDetail(d); return 5000; }
    if (!((SF32Display&)d).listFrame()) themeHeader(d, _hidden ? "Hidden" : "Logs", _task->getBattMilliVolts());  // (a list frame: just the list)
    _ds.max = maxScroll();
    bool moving = _ds.step();
    SF32Display& sd = (SF32Display&)d;
    if (_dirty) {
      _dirty = false;
      sd.beginLayer(contentH() + 2);
      if (_n == 0) {
        d.setTextSize(1);
        d.setColor(UIColor::secondary_txt);
        d.drawTextCentered(UI_CX, 10, _hidden ? "Nothing hidden yet" : "Nothing logged yet");
      }
      for (int i = 0; i < _n; i++) {
        int y = i * ENTRY_H;
        themeCard(d, 4, y, UI_W - 8, ENTRY_H - 2);
        char when[32];
        formatWhen(when, _times[i]);
        themeLabel(d, 9, y + 3, when);
        d.setTextSize(1);
        d.setColor(UIColor::primary_txt);
        d.setCursor(9, y + 13);
        d.printWordWrap(_texts[i], UI_W - 18);  // up to two lines
      }
      sd.endLayer();
      sd.layerRowsDone(0, contentH() + 2);  // for the graphics hardware's copy (cards, as in the menus)
      sd.layerSpans();
    } else if (moving || _ds.active) {
      sd.setFlushBand(LIST_Y, LIST_HEIGHT);  // only the list moves: send just its band
    }
    int src = (int)lroundf(_ds.pos * SF32Display::SCALE);
    bool hw = sd.composeList(LIST_Y, LIST_HEIGHT, src);  // the graphics hardware where it can (the first ~14)
    if (!hw) sd.composeLayer(4, LIST_Y, UI_W - 8, LIST_HEIGHT, src);
    if (sd.listFrame()) sd.setFlushBand(LIST_Y, LIST_HEIGHT);
    // still moving, by hardware, with room to spare: the next frame is just the list, as in the menus
    if ((moving || _ds.active) && hw && src + (int)(LIST_HEIGHT * SF32Display::SCALE) + 200 < SF32Display::listRows()) sd.nextFrameIsList();
    if (scrolls()) {
      int thumb = LIST_HEIGHT * LIST_HEIGHT / (LIST_HEIGHT + maxScroll());
      int ty = LIST_Y + (int)((LIST_HEIGHT - thumb) * (_ds.pos / maxScroll()));
      d.setColor(THEME_DIM);
      d.fillRect(UI_RX(125), LIST_Y, 2, LIST_HEIGHT);
      d.setColor(THEME_ACCENT);
      d.fillRect(UI_RX(125), ty, 2, thumb);
    }
    return moving ? 16 : 5000;
  }

  // button A: click = scroll down (wraps), long press = back (in the details: back to the list)
  bool handleInput(char c) override {
    if (_detail >= 0) { if (c) closeDetail(); return c != 0; }
    _ds.max = maxScroll();
    if (c == KEY_NEXT || c == KEY_RIGHT) { _ds.set(_ds.pos >= maxScroll() ? 0 : _ds.pos + 48); return true; }
    if (c == KEY_PREV || c == KEY_LEFT) { _ds.set(_ds.pos - 48); return true; }
    if (c == KEY_ENTER) { _task->closeLogs(); return true; }
    return false;
  }

private:
  static const int LIST_Y = 27, LIST_HEIGHT = 96, ENTRY_H = 34;
  UITask* _task;
  uint32_t _times[LOG_SHOW];
  char _texts[LOG_SHOW][48];
  char _snaps[LOG_SHOW][SF32Board::LOG_SNAP_LEN];
  int _n = 0, _detail = -1;
  DragScroll _ds;
  bool _dirty = true, _hidden = false;
};

void UITask::openLogs() {
  ((LogScreen*)logs_screen)->reload();
  _menu_return_theme = _menu_return;  // where Settings was opened from
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_LEFT);
  setCurrScreen(logs_screen);
}
void UITask::closeLogs() {  // Settings > Logs (or Spam filter > Hidden)
  closeToMenu(((LogScreen*)logs_screen)->hiddenList() ? MENU_SPAM : MENU_G_SYSTEM);  // (Settings > System > Logs)
}
void UITask::openHidden() {
  ((LogScreen*)logs_screen)->reloadHidden();
  _menu_return_theme = _menu_return;  // where the menus were opened from
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_LEFT);
  setCurrScreen(logs_screen);
}

// ---- SF32: Settings > Clock > Time zone ----

class TimezoneScreen : public UIScreen {
public:
  TimezoneScreen(UITask* task, NodePrefs* prefs) : _task(task), _prefs(prefs) {}

  int render(DisplayDriver& d) override {
    char tmp[32], tz[12];
    int off = tzMins(_prefs->tz_offset);  // (minutes: half-hour zones too)
    tzText(tz, sizeof(tz), off);
    themeHeader(d, "Time zone", _task->getBattMilliVolts());
    themeCard(d, 4, 27, UI_W - 8, 40);
    uint32_t now = rtc_clock.getCurrentTime();
    bool dst = dstActive(_task->uiPrefs().dst_rule, off, now);
    themeLabel(d, 9, 31, dst ? "Offset (+1 DST now)" : "Offset");
    if (rtc_clock.timeKnown() && now >= 1735689600UL) {  // local time preview
      time_t t = (time_t)(now + _task->localOffsetSecs(now));
      struct tm tm;
      gmtime_r(&t, &tm);
      if (_task->uiPrefs().clock24) sprintf(tmp, "%d:%02d", tm.tm_hour, tm.tm_min);
      else sprintf(tmp, "%d:%02d %s", tm.tm_hour % 12 ? tm.tm_hour % 12 : 12, tm.tm_min, tm.tm_hour < 12 ? "AM" : "PM");
      d.setTextSize(1);
      d.setColor(UIColor::secondary_txt);
      d.drawTextRightAlign(UI_RX(119), 31, tmp);
    }
    d.setTextSize(3);
    bool big = d.getTextWidth(tz) <= UI_W - 18;  // (the SF32: "UTC+12:45" is too wide at 3)
    if (!big) d.setTextSize(2);
    d.setColor(UIColor::primary_txt);
    d.setCursor(9, big ? 41 : 45);
    d.print(tz);
    drawMinusPlus(d, B_MINUS, B_PLUS);
    drawBtn(d, B_DONE, "Done", 1, true);
    if (_sel >= 0) drawSelBar(d, _sel == 0 ? B_MINUS : _sel == 1 ? B_PLUS : B_DONE);
    return 5000;
  }

  void bump(int delta) {  // the next zone's offset (whole hours and the :30 / :45 ones: TZ_STEPS)
    _prefs->tz_offset = tzStep(tzMins(_prefs->tz_offset), delta) / 60.0f;
    the_mesh.savePrefs();  // right away: the screen may time out before Done
  }
  void open() { _sel = -1; }
  void done() { _task->closeTimezone(); }  // already saved

  bool handleTap(int x, int y) {
    _sel = -1;  // (touch: no highlight)
    if (inBtn(B_MINUS, x, y)) bump(-1);
    else if (inBtn(B_PLUS, x, y)) bump(+1);
    else if (inBtn(B_DONE, x, y)) done();
    return true;
  }
  // button A, as in menus: click = highlight the next control (-, +, Done), double = the one
  // before, long press = press it. (A click used to add an hour and save it.)
  bool handleInput(char c) override {
    if (c == KEY_NEXT || c == KEY_RIGHT) { _sel = (_sel + 1) % 3; return true; }
    if (c == KEY_PREV || c == KEY_LEFT) { _sel = (_sel + 2) % 3; return true; }
    if (c == KEY_ENTER) {
      if (_sel == 0) bump(-1);
      else if (_sel == 1) bump(+1);
      else done();
      return true;
    }
    return false;
  }
  int _sel = -1;

private:
  static constexpr Btn B_MINUS = {4, 72, UI_HALF_W - 2, 24};
  static constexpr Btn B_PLUS = {UI_C2 + 2, 72, UI_HALF_W - 2, 24};
  static constexpr Btn B_DONE = {4, 99, UI_W - 8, 19};
  UITask* _task;
  NodePrefs* _prefs;
};

void UITask::openTimezone() {
  ((TimezoneScreen*)tz_screen)->open();
  _tz_return = curr;  // a menu (Clock / page menu) or a page
  _tz_return_kind = _menu_kind;
  _tz_menu_return = _menu_return;
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_LEFT);
  setCurrScreen(tz_screen);
}
void UITask::closeTimezone() {
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_RIGHT);
  if (_tz_return == menu) {  // back into the menu it came from, rebuilt (new offset shown)
    setCurrScreen(home);
    openMenu((MenuKind)_tz_return_kind);
    _menu_return = _tz_menu_return;
    ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_RIGHT);
  } else {
    setCurrScreen(_tz_return ? _tz_return : home);
  }
}

// ---- SF32: always-on display ----
// Shown instead of switching the screen off: time, date and the unread envelope on black,
// very dim, redrawn once a minute and moved to a new spot each minute (burn-in).

class AodScreen : public UIScreen {
public:
  AodScreen(UITask* task) : _task(task) {}

  int render(DisplayDriver& d) override {
    char hm[12], tmp[32];
    uint32_t now = rtc_clock.getCurrentTime();
    // a different spot each minute, within +-10 logical px
    static const int8_t SPOTS[][2] = {{0, 0}, {-8, -6}, {7, 5}, {-5, 8}, {9, -7}, {-9, 3}, {4, -9}, {6, 9}};
    int k = (now / 60) % 8;
    int ox = SPOTS[k][0], oy = SPOTS[k][1];
    const ColorVal TXT = RGB(0xC8, 0xCC, 0xD2);
    bool known = rtc_clock.timeKnown() && now >= 1735689600UL;
    struct tm tm;
    if (known) {
      time_t t = (time_t)(now + _task->localOffsetSecs(now));
      gmtime_r(&t, &tm);
      if (_task->uiPrefs().clock24) sprintf(hm, "%d:%02d", tm.tm_hour, tm.tm_min);
      else sprintf(hm, "%d:%02d", tm.tm_hour % 12 ? tm.tm_hour % 12 : 12, tm.tm_min);
    } else {
      strcpy(hm, "--:--");
    }
    d.setTextSize(5);
    d.setColor(TXT);
    d.drawTextCentered(UI_CX + ox, 38 + oy, hm);
    if (known) {
      static const char* const days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
      static const char* const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                           "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
      sprintf(tmp, "%s, %s %d", days[tm.tm_wday], months[tm.tm_mon], tm.tm_mday);
      d.setTextSize(1);
      d.setColor(UIColor::secondary_txt);
      d.drawTextCentered(UI_CX + ox, 82 + oy, tmp);
    }
    int unread = _task->getUnreadCount();
    if (unread > 0) {  // envelope + count, centred under the date
      static const uint8_t envelope[] = {0xFF, 0xFF, 0x7F, 0xFE, 0xBF, 0xFD, 0xDF, 0xFB, 0xEF, 0xF7, 0xF7, 0xEF,
                                         0xFB, 0xDF, 0xFD, 0xBF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
      sprintf(tmp, "%d", unread);
      d.setTextSize(2);
      int w = 16 + 3 + d.getTextWidth(tmp);
      int x = UI_CX + ox - w / 2;
      d.setColor(UIColor::warning_txt);
      d.drawXbm(x, 98 + oy, envelope, 16, 12);
      d.setCursor(x + 19, 96 + oy);
      d.print(tmp);
    }
    if (_task->dndNow()) {  // do not disturb (night hours)
      d.setTextSize(1);
      d.setColor(UIColor::secondary_txt);
      d.drawTextCentered(UI_CX + ox, 114 + oy, "DND");
    }
    // until the next minute
    return known ? (int)(60 - now % 60) * 1000 + 50 : 60000;
  }

  bool handleInput(char c) override {  // any key: back to the full UI
    _task->exitAOD();
    return true;
  }

private:
  UITask* _task;
};

// ---- SF32: night dim (hour screen; the logic is near powerCare) ----

static const uint8_t NIGHT_LEVELS[] = {5, 10, 25, 50};
#define AOD_BRIGHTNESS 6  // always-on display
#define NUM_NIGHT_LEVELS 4

static void fmtHour(char* out, int h, bool h24) {
  if (h24) sprintf(out, "%02d:00", h);
  else sprintf(out, "%d %s", h % 12 ? h % 12 : 12, h < 12 ? "AM" : "PM");
}

// From / Until: an hour with -/+
class HourScreen : public UIScreen {
public:
  HourScreen(UITask* task) : _task(task) {}
  void open(uint8_t* hour, const char* title) { _hour = hour; _title = title; _sel = -1; }

  int render(DisplayDriver& d) override {
    char tmp[16];
    themeHeader(d, _title, _task->getBattMilliVolts());
    themeCard(d, 4, 27, UI_W - 8, 40);
    themeLabel(d, 9, 31, "Hour");
    fmtHour(tmp, *_hour, _task->uiPrefs().clock24);
    d.setTextSize(3);
    d.setColor(UIColor::primary_txt);
    d.setCursor(9, 41);
    d.print(tmp);
    drawMinusPlus(d, B_MINUS, B_PLUS);
    drawBtn(d, B_DONE, "Done", 1, true);
    if (_sel >= 0) drawSelBar(d, _sel == 0 ? B_MINUS : _sel == 1 ? B_PLUS : B_DONE);
    return 5000;
  }
  void bump(int delta) {
    *_hour = (uint8_t)((*_hour + 24 + delta) % 24);
    _task->nightChanged();
  }
  bool handleTap(int x, int y) {
    _sel = -1;
    if (inBtn(B_MINUS, x, y)) bump(-1);
    else if (inBtn(B_PLUS, x, y)) bump(+1);
    else if (inBtn(B_DONE, x, y)) _task->closeHour();
    return true;
  }
  // button A, as in menus: click = highlight the next control, double = the one before, long = press it
  bool handleInput(char c) override {
    if (c == KEY_NEXT || c == KEY_RIGHT) { _sel = (_sel + 1) % 3; return true; }
    if (c == KEY_PREV || c == KEY_LEFT) { _sel = (_sel + 2) % 3; return true; }
    if (c == KEY_ENTER) {
      if (_sel == 0) bump(-1);
      else if (_sel == 1) bump(+1);
      else _task->closeHour();
      return true;
    }
    return false;
  }
  int _sel = -1;

private:
  static constexpr Btn B_MINUS = {4, 72, UI_HALF_W - 2, 24};
  static constexpr Btn B_PLUS = {UI_C2 + 2, 72, UI_HALF_W - 2, 24};
  static constexpr Btn B_DONE = {4, 99, UI_W - 8, 19};
  UITask* _task;
  uint8_t* _hour = nullptr;
  const char* _title = "";
};
