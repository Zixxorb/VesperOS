// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Menu actions, drag scrolling, MenuScreen.

// ---- SF32: menus ----

// What a row does (MenuScreen's rows, UITask::menuAction). 16 bits since 2026-12-26: one byte was
// full, and lists shared codes. Every function that takes one takes a MenuAct, never a number: a
// uint8_t or an int doesn't turn back into one without a cast (ActRows::row is the only one). The
// real codes start at 0x100, so a code cut to 8 bits is none of them (Power off, Reboot and SOS are
// in here).
enum MenuAct : uint16_t {
  ACT_NONE = 0,  // no row (and no second tap waited for: _confirm_act)
  ACT_CLOSE = 0x100, ACT_SCREEN_OFF, ACT_REBOOT, ACT_POWER_OFF, ACT_SETTINGS,
  ACT_READ_MSGS, ACT_GOTO_TZ, ACT_PAGE_PRIMARY, ACT_BT_FORGET, ACT_DISC_NAMES,
  ACT_MSG_CLEAR, ACT_ADVERT,
  ACT_SET_BRIGHTNESS, ACT_SET_TIMEOUT, ACT_SET_RESUME, ACT_SET_CLOCK, ACT_SET_TZ, ACT_SET_BT,
  ACT_SET_DST, ACT_RADIO_EDIT, ACT_THEME, ACT_TIME_MENU, ACT_ABOUT, ACT_SET_ALERTS, ACT_SET_SOUND, ACT_SET_LIFT, ACT_SET_FLIP, ACT_POWER_MENU, ACT_LOGS, ACT_NIGHT_MENU, ACT_NIGHT_TOGGLE, ACT_NIGHT_FROM,
  ACT_NIGHT_UNTIL, ACT_NIGHT_LEVEL, ACT_SET_AOD, ACT_THEME_MENU, ACT_THEME_STYLE, ACT_THEME_BG, ACT_BATT_COLORS, ACT_MENU_BACK, ACT_BT_PAIR, ACT_BOT_MENU, ACT_POWER_OFF_MENU, ACT_BOT_MAX, ACT_BOT_REPEAT, ACT_BOT_GAP, ACT_BATT_ICON, ACT_BATT_MENU, ACT_BATT_GRAPH, ACT_BATT_WARN, ACT_CHG_LIMIT,
  ACT_BOT_TOGGLE, ACT_BOT_DM, ACT_BOT_CHAN,
  ACT_SET_TOUCH_SND, ACT_TAP_WAKE, ACT_LOW_POWER, ACT_LP_MENU, ACT_LP_AUTO, ACT_GLASS_LIGHT, ACT_GAMES_MENU, ACT_PET_SOUND, ACT_PET_RESET, ACT_PET_PLAY, ACT_PET_FRIENDS, ACT_SIG_TOGGLE, ACT_SIG_INTERVAL, ACT_SIG_LOCK, ACT_SIG_CLEAR, ACT_SOS, ACT_SOS_CHAN, ACT_SET_MESH_TIME, ACT_SHARE_QR, ACT_CLOCK_RESET, ACT_SOUND_MENU, ACT_DISPLAY_MENU, ACT_MOTION_MENU, ACT_NIGHT_DND,
  ACT_CLOCK_FACE, ACT_PAGES_MENU, ACT_BAND_SCAN, ACT_POWER_SAVE, ACT_FLASHLIGHT, ACT_ADVERTS_MENU, ACT_ADV_NEARBY, ACT_ADV_MESH, ACT_ADVERT_MESH, ACT_ADV_PAGE_MODE, ACT_USB_APP, ACT_SIG_FINDER, ACT_ROTATION, ACT_MUTE_MENU, ACT_SET_RESEND, ACT_RX_GAIN, ACT_BATT_USE, ACT_INFO, ACT_PAGE_ORDER_MENU, ACT_ORDER_RESET, ACT_SND_THEME, ACT_SND_DIRECT, ACT_SND_CHANNEL, ACT_SND_EVENTS, ACT_LORA_NETS, ACT_SD_MENU, ACT_SD_RETRY, ACT_SD_LOGS, ACT_SD_BACKUPS, ACT_SD_BACKUP_NOW, ACT_WIFI_MENU, ACT_WIFI_AUTO, ACT_WIFI_SYNC, ACT_WIFI_NETS, ACT_WIFI_ADD, ACT_WIFI_OTHER, ACT_WIFI_ZONE, ACT_WIFI_REMOTE, ACT_MSGS, ACT_MSG_NEW, ACT_CONV_OPEN, ACT_MSG_TO, ACT_GPS_MENU, ACT_GPS_TOGGLE, ACT_GPS_ADV, ACT_BT_MENU, ACT_SOS_PRESS, ACT_GPS_COVER, ACT_STORAGE_MENU, ACT_STORAGE_CLEAN,
  ACT_REGION_MENU, ACT_REGION_NONE_INFO, ACT_REGION_NONE, ACT_REGION_FIND, ACT_REGION_ADD, ACT_REGION_FORGET,
  ACT_EV_FREQ, ACT_EV_JOURNAL, ACT_EV_SEASONS, ACT_EV_FREE,
  ACT_NODES_CHECK, ACT_BOT_LIMITS,
  ACT_SPAM_MENU, ACT_SPAM_HIDE, ACT_FACE_MOTION, ACT_BT_NAME, ACT_FACE_PICK, ACT_SETTINGS_ROW,
  ACT_NODE_NAME, ACT_DEVICE_MENU, ACT_CREDITS, ACT_WALL_MENU, ACT_WALL_ON, ACT_WALL_MATCH,
  ACT_SPAM_TOGGLE, ACT_SPAM_REPEATS, ACT_SPAM_BLOCKS, ACT_SPAM_WORDS, ACT_SPAM_HIDDEN, ACT_SPAM_ADD_NAME, ACT_SPAM_ADD_WORD,  // the spam menus' own rows (ui_spam_menu.inc)
  ACT_PET_TUTORIAL, ACT_TOUR,
  ACT_END  // keep as last: the lists' rows (below) come after it
};

// A list's rows: a code per row, from `first`, room for `room` of them. Each list has its own range.
struct ActRows {
  uint16_t first, room;
  constexpr bool has(MenuAct a) const { return a >= first && a < first + room; }
  constexpr int index(MenuAct a) const { return a - first; }  // (has(a) first)
  constexpr MenuAct row(int i) const { return i >= 0 && i < room ? (MenuAct)(first + i) : ACT_NONE; }  // (past its room: a row that does nothing)
};
constexpr ActRows ROWS_MUTED{1000, 24};       // Settings > Messages > Muted (UITask::_mute_rows: the channel)
constexpr ActRows ROWS_ORDER{1100, 32};       // Settings > Pages > Order: by position, from the page after the clock
constexpr ActRows ROWS_PAGES{1200, 32};       // Settings > Pages: by page index
constexpr ActRows ROWS_WIFI_SAVED{1300, 8};   // Settings > Wi-Fi > Networks (T-Deck)
constexpr ActRows ROWS_WIFI_FOUND{1400, 16};  // Settings > Wi-Fi > Add network: the scan's rows (T-Deck)
constexpr ActRows ROWS_REGIONS{1500, 16};     // Settings > Radio > Region: the known ones (ui_regions.inc)
constexpr ActRows ROWS_SPAM_NAMES{1600, 24};  // Settings > Spam filter > Blocked (ui_spam_menu.inc)
constexpr ActRows ROWS_SPAM_WORDS{1700, 24};  // Settings > Spam filter > Words
// (a new list: added here too. That each list fits its room is checked where its size is known.)
constexpr ActRows ALL_ROWS[] = {ROWS_MUTED, ROWS_ORDER, ROWS_PAGES, ROWS_WIFI_SAVED, ROWS_WIFI_FOUND, ROWS_REGIONS, ROWS_SPAM_NAMES, ROWS_SPAM_WORDS};
constexpr bool actRowsApart() {  // in order, none over the next, all after the single codes
  int from = ACT_END;
  for (const ActRows& r : ALL_ROWS) {
    if (r.first < from || r.first + r.room > 0xFFFF) return false;
    from = r.first + r.room;
  }
  return true;
}
static_assert(actRowsApart(), "menu action ranges overlap");
static_assert(ACT_CLOSE > 0xFF, "a menu action cut to 8 bits must not be another one");
#define WIFI_FOUND_ROWS 16
static_assert(WIFI_FOUND_ROWS <= ROWS_WIFI_FOUND.room, "more Wi-Fi rows than codes");

#define NUM_CLOCK_FACES 9  // (new ones at the end: the saved face is the index)
// Settings > Display > Wallpaper > Picture, by stored value (glass_bg; 3 was "None": the switch now)
static const char* const WALL_NAMES[6] = {"Aurora", "Dunes", "Blend", "Aurora", "Petals", "Arcane"};
static const char* const CLOCK_FACE_NAMES[NUM_CLOCK_FACES] = {"Digital", "Analog", "Big", "Info", "Color", "Sun", "Starlit", "Arcane", "Alchemy"};  // (the user's names, 2026-12-09)

// Drag scrolling for lists (logical px): the list follows the finger; a flick keeps it
// gliding and slowing down. Lists draw into SF32Display's layer once and copy the visible
// slice each frame, so this runs at the panel's frame rate.
struct DragScroll {
  float pos = 0, vel = 0, start = 0;
  int max = 0;
  bool active = false, from_top = false, from_bottom = false;
  unsigned long last = 0;

  void clamp() { if (pos > max) pos = max; if (pos < 0) pos = 0; }
  void set(float p) { pos = p; clamp(); }
  void begin() { active = true; start = pos; from_top = pos < 1; from_bottom = pos > max - 1; vel = 0; }
  void move(int finger_dy_px) { set(start - finger_dy_px / SF32Display::SCALE); }
  // a flick: a bit livelier than the finger's speed, as on phones
  void end(float v_px_per_ms) { active = false; vel = -1.3f * v_px_per_ms / SF32Display::SCALE; last = millis(); }
  bool step() {  // momentum; true while it still moves
    if (active) return true;
    if (fabsf(vel) < 0.02f) { vel = 0; return false; }
    unsigned long now = millis();
    float dt = now - last;
    last = now;
    if (dt > 50) dt = 50;
    set(pos + vel * dt);
    vel *= expf(-dt / 500.0f);  // glide ~0.5 s
    if (pos <= 0 || pos >= max) vel = 0;
    return true;
  }
};

// A list of tappable rows (title on top, like the pages). Touch: tap a row. Button A /
// taps without coordinates: click = next row, double click = previous, long press = choose.
class MenuScreen : public UIScreen {
public:
  struct Item {
    char label[28];
    char value[16];
    MenuAct action;
    uint16_t sw;  // a switch instead of a value: 0 none, 1 off, 2 on (addSwitch). (16 bits: no padding, the rows are compared with memcmp)
  };
  static const int MAX_ITEMS = 24;  // Settings has 20 with Close; 24 rows (576 px) fit the 2600-row layer
  static_assert(sizeof(Item) == sizeof(Item::label) + sizeof(Item::value) + sizeof(MenuAct) + sizeof(uint16_t), "padding in a menu row (memcmp)");

  MenuScreen(UITask* task) : _task(task) {}

  void begin(const char* title) {
    strncpy(_title, title, sizeof(_title) - 1);
    _title[sizeof(_title) - 1] = 0;
    _n = 0;
    _sel = 0;
    _dirty = true;  // compared with what's drawn at the next render: only changes are redrawn
  }
  // keep the scroll position when the same menu is rebuilt (a setting changed)
  void resetScroll() { _ds = DragScroll(); }
  void add(const char* label, MenuAct action, const char* value = "") {
    if (_n >= MAX_ITEMS) return;
    strncpy(_items[_n].label, label, sizeof(_items[_n].label) - 1);
    _items[_n].label[sizeof(_items[_n].label) - 1] = 0;
    utf8Trim(_items[_n].label);  // (cut to fit: never half a character)
    strncpy(_items[_n].value, value, sizeof(_items[_n].value) - 1);
    _items[_n].value[sizeof(_items[_n].value) - 1] = 0;
    utf8Trim(_items[_n].value);
    _items[_n].action = action;
    _items[_n].sw = 0;
    _n++;
  }
  // an on / off row whose tap flips it: drawn as a switch (as Wear OS's), not "On" / "Off".
  // (A row that opens a submenu keeps its "On" / "Off" as text: a switch means a tap flips it.)
  void addSwitch(const char* label, MenuAct action, bool on) {
    add(label, action);
    if (_n > 0 && _items[_n - 1].action == action) _items[_n - 1].sw = on ? 2 : 1;
  }
  void setSelected(int i) {
    if (i < 0 || i >= _n) return;
    _sel = i;
    _dirty = true;
    if (_keep_scroll) {  // rebuilt in place: the list stays where it was (it may have got shorter)
      _keep_scroll = false;
      if (_ds.pos > maxScroll()) _ds.set(maxScroll());
    } else {
      ensureVisible(i);
    }
  }
  // the same menu rebuilt in place (a setting changed, a status updated): keep the scroll as it
  // is rather than bring the selected row into view. A list scrolled by touch keeps its selection
  // where it was, so following it made the rows jump under the finger (the Wi-Fi menu rebuilds
  // itself every 30 s while remote access is on: a tap landed on the row below).
  void keepScrollOnce() { _keep_scroll = true; }
  MenuAct items_action(int i) const { return _items[i].action; }
  int selected() const { return _sel; }
  const char* title() const { return _title; }

  // Row geometry, logical px (square layout): big rows; menus with more rows than fit
  // the list area scroll (swipe up/down, or following the selection with button A).
  static const int ROW_H = 22, ROW_GAP = 2, LIST_Y = 27, LIST_HEIGHT = 96;  // 4 rows fit
  int rowY(int i) const { return LIST_Y + i * (ROW_H + ROW_GAP) - (int)(_ds.pos + 0.5f); }
  int maxScroll() const { int h = _n * (ROW_H + ROW_GAP) - ROW_GAP - LIST_HEIGHT; return h > 0 ? h : 0; }
  bool scrolls() const { return maxScroll() > 0; }

  // dir > 0: show later rows (button / no-touch use)
  void scrollBy(int dir) { _ds.max = maxScroll(); _ds.set(_ds.pos + dir * 2 * (ROW_H + ROW_GAP)); }
  void ensureVisible(int i) {
    // (the limit first: after resetScroll() it's 0, and set() clamped every row back to the top:
    // after Back the list showed its top with the selection below it, off-screen)
    _ds.max = maxScroll();
    int top = i * (ROW_H + ROW_GAP), bottom = top + ROW_H;
    if (top < _ds.pos) _ds.set(top);
    if (bottom > _ds.pos + LIST_HEIGHT) _ds.set(bottom - LIST_HEIGHT);
  }
  DragScroll& drag() { _ds.max = maxScroll(); return _ds; }

  int hitTest(int x, int y) const {
    if (x < 4 || x >= UI_RX(124) || y < LIST_Y - 1 || y >= LIST_Y + LIST_HEIGHT + 1) return -1;
    for (int i = 0; i < _n; i++) {
      if (y >= rowY(i) - 1 && y < rowY(i) + ROW_H + 2) return i;
    }
    return -1;
  }

  int render(DisplayDriver& display) override {
#ifdef SF32_FRAME_LOG
    rt_tick_t m0 = rt_tick_get();
#endif
    if (!((SF32Display&)display).listFrame()) themeHeader(display, _title, _task->getBattMilliVolts());  // (a list frame only sends the list)
#ifdef SF32_FRAME_LOG
    rt_tick_t m1 = rt_tick_get();
    uint32_t mrows = _marquee_rows;
    bool was_dirty = _dirty;
#endif
    _ds.max = maxScroll();
    bool moving = _ds.step();
    SF32Display& sd = (SF32Display&)display;
    if (_entering && sd.transitionPending()) _entering = false;  // a slide instead: no glide on top

    // The rows live in the layer, redrawn only when they change. A new list draws just the
    // rows in view first (it appears sooner), then the rest a few per frame. A label too
    // long for its row scrolls sideways; only that row is redrawn, and only when it moves.
    uint32_t all = _n >= 32 ? 0xFFFFFFFFUL : (1UL << _n) - 1;
    int first = (int)(_ds.pos / (ROW_H + ROW_GAP)), last = (int)((_ds.pos + LIST_HEIGHT - 1) / (ROW_H + ROW_GAP));
    bool fresh = false;
    if (_dirty) {  // rebuilt: still the list in the layer? then only redraw rows that changed
      _dirty = false;
      int vs = valueSize(display);
      // the theme's colours (Rainbow changes them with the page it was opened from): rows
      // drawn in other colours can't be kept
      uint32_t colors = ((uint32_t)THEME_CARD << 16) ^ (uint32_t)THEME_ACCENT ^ ((uint32_t)UIColor::primary_txt << 5) ^
                        ((uint32_t)UIColor::secondary_txt << 11) ^ ((uint32_t)UIColor::window_bkg << 3) ^ (sd.glassOn() ? 0x5A5A5A5AUL : 0);
      bool vs_changed = vs != _vs || colors != _colors;
      _vs = vs;
      _colors = colors;
      if (sd.layerGen() == _layer_gen && _n == _shown_n && !vs_changed) {
        for (int i = 0; i < _n; i++) {
          if (memcmp(&_items[i], &_shown[i], sizeof(Item)) != 0 || (i == _sel) != (i == _shown_sel))
            _drawn &= ~(1UL << i);
          if (_items[i].sw && _shown[i].sw && _items[i].sw != _shown[i].sw) { _sw_row = i; _sw_at = millis(); }
        }
      } else {  // a different list: start over, the rows in view first
        fresh = true;
        _drawn = 0;
        _sw_row = -1;
        _marquee_rows = 0;
        _marquee_set = false;
        sd.beginLayer(_n * (ROW_H + ROW_GAP), false);  // each row clears its own strip
        _layer_gen = sd.layerGen();
        // (gliding in: each row is drawn when its turn comes, so the first frame comes at once)
        if (!_entering) for (int i = first; i <= last && i < _n; i++) drawRow(display, i);
        sd.endLayer();
      }
      memcpy(_shown, _items, sizeof(Item) * _n);
      _shown_n = _n;
      _shown_sel = _sel;
    }
    if (!fresh && !_entering) {  // (nothing else while rows glide in: the frames are for that)
      bool urgent = _ds.active || moving;  // scrolling: the rest are needed now
      // only the list changes while it scrolls: send just its band to the panel
      if (urgent) sd.setFlushBand(LIST_Y, LIST_HEIGHT);
      uint32_t due = (_marquee_rows && (long)(millis() - _marquee_at) >= 0) ? _marquee_rows : 0;
      if ((_drawn & all) != all || due) {
        if (due) _marquee_set = false;  // the redraw below sets the next time
        sd.resumeLayer();
        for (int i = first; i <= last && i < _n; i++)  // rows in view: always now
          if (!(_drawn & (1UL << i))) drawRow(display, i);
        int budget = urgent ? _n : 3;                  // the others: a few per frame
        for (int i = 0; i < _n && budget > 0; i++) {
          if (!(_drawn & (1UL << i))) { drawRow(display, i); budget--; }
        }
        for (int i = 0; i < _n; i++) if ((due & (1UL << i)) && (_drawn & (1UL << i))) drawRow(display, i);
        sd.endLayer();
      }
    }
#ifdef SF32_FRAME_LOG
    rt_tick_t m2 = rt_tick_get();
#endif
    if (_entering) {
      // rows glide up into place, one after another
      unsigned long el = millis() - _enter_at;
      bool busy = false;
      for (int i = first, k = 0; i <= last && i < _n; i++, k++) {
        long since = (long)el - k * 30;
        if (since <= 0) { busy = true; continue; }
        if (!(_drawn & (1UL << i))) {  // its turn
          sd.resumeLayer();
          drawRow(display, i);
          sd.endLayer();
        }
        float t = since / 150.0f;
        if (t < 1) busy = true; else t = 1;
        int y = rowY(i) + (int)((1 - t) * (1 - t) * (1 - t) * 24 + 0.5f), h = ROW_H, src = i * (ROW_H + ROW_GAP);
        if (y < LIST_Y) { h -= LIST_Y - y; src += LIST_Y - y; y = LIST_Y; }
        if (y + h > LIST_Y + LIST_HEIGHT) h = LIST_Y + LIST_HEIGHT - y;
        if (h > 0 && !sd.composeList(y, h, (int)lroundf(src * SF32Display::SCALE)))
          sd.composeLayer(4, y, UI_W - 8, h, (int)lroundf(src * SF32Display::SCALE));
      }
      if (!_enter_first) sd.setFlushBand(LIST_Y, LIST_HEIGHT);  // the first frame has the new header to send
      _enter_first = false;
      if (!busy) _entering = false;
    } else {
      int src = (int)lroundf(_ds.pos * SF32Display::SCALE);
      // only as far as the rows go: below the last one the layer still holds an older list's
      int h = _n * (ROW_H + ROW_GAP) - (int)_ds.pos;
      if (h > LIST_HEIGHT) h = LIST_HEIGHT;
      if (h > 0 && !sd.composeList(LIST_Y, h, src)) sd.composeLayer(4, LIST_Y, UI_W - 8, h, src);
    }
#ifdef SF32_FRAME_LOG
    rt_kprintf("menu: header %d, rows %d (dirty %d, marquee %lx), compose %d ms\n", (int)(m1 - m0), (int)(m2 - m1),
               was_dirty, (unsigned long)mrows, (int)(rt_tick_get() - m2));
#endif

    if (_handle) {  // a grab handle: swipe up to put the menu back
      display.setColor(THEME_DIM);
      display.fillRect(UI_CX - 12, 124, 24, 2);
    }
    if (scrolls()) {  // scrollbar on the right edge
      int track = LIST_HEIGHT, total = track + maxScroll();
      int thumb = track * track / total;
      int ty = LIST_Y + (int)((track - thumb) * (_ds.pos / maxScroll()));
      display.setColor(THEME_DIM);
      display.fillRect(UI_RX(125), LIST_Y, 2, track);
      display.setColor(THEME_ACCENT);
      display.fillRect(UI_RX(125), ty, 2, thumb);
    }
    // still moving: the next frame only changes the list. The frame that was told so must go out
    // as just its band, moving or not: nothing else in it was drawn.
    if (sd.listFrame()) sd.setFlushBand(LIST_Y, LIST_HEIGHT);
    if (!_entering && (moving || _ds.active)) sd.nextFrameIsList();
    if (_entering || moving || (_drawn & all) != all) return 16;  // rows gliding in / follow the finger / glide / finish the rows
    if (_marquee_rows) {                              // a long label: when it next moves
      long wait = (long)(_marquee_at - millis());
      return wait < 16 ? 16 : wait > 1000 ? 1000 : (int)wait;
    }
    return 1000;
  }

  void startEnter() { _entering = _enter_first = true; _enter_at = millis(); }  // rows glide in

  // a hint at the bottom edge: this menu came down from the top, swipe up to put it back
  void setHandle(bool on) { _handle = on; }

  bool handleInput(char c) override;  // after UITask's methods

private:
  // one size for all the values in a menu (mixed sizes look untidy): big if every label
  // still fits beside its value at that size, else small. Two-line values are always small.
  int valueSize(DisplayDriver& display) {
    display.setTextSize(SF32Display::TEXT_MID);
    for (int i = 0; i < _n; i++) {
      if (!_items[i].value[0] || strchr(_items[i].value, '\n')) continue;
      if (10 + display.getTextWidth(_items[i].label) + 6 + display.getTextWidth(_items[i].value) > UI_RX(119)) return 1;
    }
    return SF32Display::TEXT_MID;
  }

  // the switch at the row's right end; returns its left edge. Just flipped: the knob slides
  // (redrawn each frame for SW_MS, through the long labels' redraw timer)
  int drawSwitch(DisplayDriver& display, int i, int y) {
    static const int SW_W = 21, SW_H = 12, SW_MS = 160;
    SF32Display& sd = (SF32Display&)display;
    int x = UI_RX(119) - SW_W, sy = y + (ROW_H - SW_H) / 2;
    float t = _items[i].sw == 2 ? 1.0f : 0.0f;
    if (i == _sw_row) {
      unsigned long el = millis() - _sw_at;
      if (el < (unsigned long)SW_MS) {
        float p = el / (float)SW_MS;
        p = 1 - (1 - p) * (1 - p);  // eased: quick, then settling
        t = _items[i].sw == 2 ? p : 1 - p;
        _marquee_rows |= 1UL << i;  // drawn again next frame
        unsigned long at = millis() + 16;
        if (!_marquee_set || (long)(at - _marquee_at) < 0) _marquee_at = at;
        _marquee_set = true;
      } else {
        _sw_row = -1;
      }
    }
    // the theme's colours, as its Quick settings tiles: on, its accent with the knob in the
    // colour that reads on it (themeOnAccent: Mono's, Green's, Sakura's accents are light); off,
    // a muted shade of the same accent (its second text colour a third of the way to the accent:
    // the ten themes that share the default grey text still look their own), the track that over
    // its card. Rainbow: the accent of the page the menu came from; Glass: the same pills over
    // the frosted row. (Previewed for all 15 themes, 2026-12-10.)
    bool on = t >= 0.5f;
    ColorVal muted = mix565(UIColor::secondary_txt, THEME_ACCENT, 0.35f);
    display.setColor(on ? THEME_ACCENT : mix565(THEME_CARD, muted, 0.38f));
    sd.fillRounded(x, sy, SW_W, SW_H, SW_H / 2.0f);
    int k = SW_H - 4;  // the knob
    int kx = x + 2 + (int)(t * (SW_W - 4 - k) + 0.5f);
    display.setColor(on ? themeOnAccent() : muted);
    sd.fillRounded(kx, sy + 2, k, k, k / 2.0f);
    return x;
  }

  static int rowTextY(int size) { return (ROW_H - (int)(8 * SF32Display::textCells(size))) / 2; }  // centred in the row

  void drawRow(DisplayDriver& display, int i) {
    drawRowBody(display, i);
    ((SF32Display&)display).layerRowsDone(i * (ROW_H + ROW_GAP), ROW_H + ROW_GAP);
  }
  void drawRowBody(DisplayDriver& display, int i) {
    _drawn |= 1UL << i;
    _marquee_rows &= ~(1UL << i);  // set again below if its label still scrolls
    int y = i * (ROW_H + ROW_GAP);
    ((SF32Display&)display).clearRows(y, ROW_H + ROW_GAP);  // its strip, gap included
    // a row that only shows something (ACT_INFO): plain text, no card, so it doesn't look like a
    // button (the user, 2026-12-10)
    const bool info = _items[i].action == ACT_INFO;
    if (!info) themeCard(display, 4, y, UI_W - 8, ROW_H);
    if (i == _sel) {  // selection: accent bar on the left
      display.setColor(THEME_ACCENT);
      display.fillRect(4, y + 2, 2, ROW_H - 4);
    }
    int right = UI_RX(119);
    const char* nl = strchr(_items[i].value, '\n');
    if (nl) {  // a two-line value ("never\non USB"): small, stacked
      char first[16];
      int k = nl - _items[i].value;
      memcpy(first, _items[i].value, k);
      first[k] = 0;
      display.setTextSize(1);
      display.setColor(THEME_ACCENT);
      display.drawTextRightAlign(UI_RX(119), y + 3, first);
      display.drawTextRightAlign(UI_RX(119), y + 12, nl + 1);
      int w = display.getTextWidth(first), w2 = display.getTextWidth(nl + 1);
      right = UI_RX(119) - (w > w2 ? w : w2) - 6;
    } else if (_items[i].sw) {  // a switch: a pill, the knob at the end it's set to
      right = drawSwitch(display, i, y) - 6;
    } else if (_items[i].value[0]) {  // value: the menu's size (valueSize)
      display.setTextSize(_vs);
      display.setColor(THEME_ACCENT);
      display.drawTextRightAlign(UI_RX(119), y + rowTextY(_vs), _items[i].value);
      right = UI_RX(119) - display.getTextWidth(_items[i].value) - 6;
    }
    display.setTextSize(SF32Display::TEXT_MID);  // (a step under the title: messages and titles stand out)
    display.setColor(_items[i].action == ACT_POWER_OFF ? UIColor::warning_txt : info ? UIColor::secondary_txt : UIColor::primary_txt);
    int ts = SF32Display::TEXT_MID;
    if (info && !_items[i].value[0] && display.getTextWidth(_items[i].label) > right - 10) {
      display.setTextSize(1);  // a note: smaller rather than scrolling
      ts = 1;
    }
    int wait = drawMarquee(display, 10, y + rowTextY(ts), right - 10, _items[i].label);
    if (wait) {  // the soonest any scrolling label moves again
      _marquee_rows |= 1UL << i;
      unsigned long at = millis() + wait;
      if (!_marquee_set || (long)(at - _marquee_at) < 0) _marquee_at = at;
      _marquee_set = true;
    }
  }

private:
  UITask* _task;
  bool _keep_scroll = false;
  char _title[16] = "";
  Item _items[MAX_ITEMS];
  int _n = 0, _sel = 0;
  DragScroll _ds;
  bool _dirty = true, _handle = false;
  int _vs = SF32Display::TEXT_MID;  // the values' text size in this menu (valueSize)
  bool _entering = false, _enter_first = false;
  unsigned long _enter_at = 0;
  uint32_t _colors = 0;  // theme colours the rows in the layer were drawn in
  uint32_t _marquee_rows = 0;  // rows whose label scrolls sideways
  unsigned long _marquee_at = 0;  // when one of them next moves
  bool _marquee_set = false;
  int _sw_row = -1;  // a switch just flipped: its knob slides (drawSwitch)
  unsigned long _sw_at = 0;
  uint32_t _drawn = 0;  // rows drawn into the layer since it was last cleared
  // what the layer shows (to redraw only rows that changed when a menu is rebuilt)
  Item _shown[MAX_ITEMS];
  int _shown_n = -1, _shown_sel = -1;
  uint32_t _layer_gen = 0;
};
