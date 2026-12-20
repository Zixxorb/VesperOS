// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Quick settings: the swipe-down panel (both boards; the user's request, 2026-12-01; its look
// 2026-12-03: Android's layout, iPhone-like glass). It replaces the Power menu: everything that
// opened that (a swipe down on a page, the T-Deck's trackball down, the Power page) opens this
// (openMenu(MENU_POWER) -> openQuick).
//
//   brightness: a slider (drag along it, or tap a place; 10-100 %, saved when let go)
//   tiles: rounded, lit in the theme's colour when on (frosted panes when off, in Glass); line
//          icons; tap = on / off, hold = that setting's page
//   bottom: Screen off | Power (reboot / off) | SOS (red: hold 1 s; the keys: Enter twice)
//
// Close: swipe up (the way it came), swipe right, Back. The keys (T-Deck trackball, SF32 button
// A) move a focus ring: up / down / next / previous; left / right on the slider.

enum QuickTile : uint8_t { QT_LIGHT, QT_BT, QT_SOUND, QT_QUIET, QT_LOWPOWER, QT_AOD, QT_WIFI, QT_GPS, QT_COUNT };
#define QUICK_MAX_TILES 8
#define QUICK_HOLD_MS   700   // a hold on a tile or SOS (touch)

// A tile's icon: smooth strokes (as the Glass style's big icons), drawn in a 16 x 16 unit box
// around cx, cy, k logical px a unit, in the colour already set.
static void quickIcon(SF32Display& d, uint8_t t, float cx, float cy, float k, bool on) {
  auto L = [&](float x0, float y0, float x1, float y1, float w = 1.9f) { d.drawLineAA(cx + x0 * k, cy + y0 * k, cx + x1 * k, cy + y1 * k, w * k); };
  auto A = [&](float x, float y, float r, float a0, float a1, float w = 1.9f) { iconArc(d, cx + x * k, cy + y * k, r * k, a0, a1, w * k); };
  auto dot = [&](float x, float y, float r) { d.drawLineAA(cx + x * k, cy + y * k, cx + x * k, cy + y * k, 2 * r * k); };
  switch (t) {
    case QT_LIGHT:  // a torch: its head, its body, the switch
      L(-5, -7, 5, -7); L(-5, -7, -2.5f, -2); L(5, -7, 2.5f, -2);
      L(-2.5f, -2, -2.5f, 7.5f); L(2.5f, -2, 2.5f, 7.5f); L(-2.5f, 7.5f, 2.5f, 7.5f);
      L(0, 1, 0, 3.2f);
      break;
    case QT_BT:  // the Bluetooth rune
      L(-4.5f, -4, 4.5f, 4); L(4.5f, 4, 0, 8); L(0, 8, 0, -8); L(0, -8, 4.5f, -4); L(4.5f, -4, -4.5f, 4);
      break;
    case QT_SOUND:  // a speaker; waves, or struck out
      L(-7.5f, -2.5f, -7.5f, 2.5f); L(-7.5f, -2.5f, -4.5f, -2.5f); L(-7.5f, 2.5f, -4.5f, 2.5f);
      L(-4.5f, -2.5f, 0.5f, -6.5f); L(-4.5f, 2.5f, 0.5f, 6.5f); L(0.5f, -6.5f, 0.5f, 6.5f);
      if (on) { A(0.5f, 0, 4, 50, 130); A(0.5f, 0, 7.5f, 45, 135); }
      else { L(3.5f, -3, 8, 3); L(3.5f, 3, 8, -3); }
      break;
    case QT_QUIET:  // do not disturb: a circle, a bar across it
      A(0, 0, 7.5f, 0, 360); L(-4, 0, 4, 0, 2.3f);
      break;
    case QT_LOWPOWER:  // battery saver: a battery, a plus in it
      L(-4.5f, -6, 4.5f, -6); L(4.5f, -6, 4.5f, 8); L(4.5f, 8, -4.5f, 8); L(-4.5f, 8, -4.5f, -6);
      L(-1.8f, -8, 1.8f, -8, 2.2f);
      L(-2.3f, 1, 2.3f, 1); L(0, -1.3f, 0, 3.3f);
      break;
    case QT_AOD:  // always-on: a clock
      A(0, 0, 7.5f, 0, 360); L(0, 0, 0, -4.5f); L(0, 0, 3.2f, 2);
      break;
    case QT_WIFI:  // Wi-Fi: a fan of arcs over a dot
      dot(0, 6, 1.4f); A(0, 6, 5.5f, -45, 45); A(0, 6, 10.5f, -45, 45);
      break;
    case QT_GPS:  // a location pin
      A(0, -2.5f, 5.5f, -130, 130); L(-4.2f, 1.04f, 0, 8); L(4.2f, 1.04f, 0, 8); dot(0, -2.5f, 1.6f);
      break;
  }
}
static void quickSun(SF32Display& d, float cx, float cy, float k) {  // the brightness slider's
  iconArc(d, cx, cy, 2.6f * k, 0, 360, 1.5f * k);
  for (int i = 0; i < 8; i++) {
    float a = i * 0.785398f, c = cosf(a), s = sinf(a);
    d.drawLineAA(cx + c * 4.6f * k, cy + s * 4.6f * k, cx + c * 6.2f * k, cy + s * 6.2f * k, 1.4f * k);
  }
}

class QuickScreen : public UIScreen {
  UITask* _task;
  uint8_t _tiles[QUICK_MAX_TILES];
  int _n = 0;
  int _focus = -1;  // -1: none (touch); 0 the slider, 1.._n the tiles, _n+1.._n+3 the buttons
  unsigned long _sos_confirm = 0;

  // the layout (logical px): the SF32's 128 x 128, the T-Deck's 170 x 128
  static const int SL_Y = 26, SL_H = 14, TILE_Y = 44, TILE_H = 31, GAP = 4, BTN_Y = 112, BTN_H = 14;
  static int cols() { return UI_W >= 160 ? 4 : 3; }
  static int tileW() { return (UI_W - 8 - (cols() - 1) * GAP) / cols(); }
  static int tileX(int i) { return 4 + (i % cols()) * (tileW() + GAP); }
  static int tileY(int i) { return TILE_Y + (i / cols()) * (TILE_H + GAP); }
  static int btnW() { return (UI_W - 8 - 2 * GAP) / 3; }
  static int btnX(int b) { return 4 + b * (btnW() + GAP); }
  static const int SL_X = 4;
  static int slW() { return UI_W - 8; }

  int tileAt(int x, int y) const {
    for (int i = 0; i < _n; i++)
      if (x >= tileX(i) - 1 && x < tileX(i) + tileW() + 1 && y >= tileY(i) - 1 && y < tileY(i) + TILE_H + 1) return i;
    return -1;
  }
  int buttonAt(int x, int y) const {
    if (y < BTN_Y - 2 || y > BTN_Y + BTN_H + 2) return -1;
    for (int b = 0; b < 3; b++) if (x >= btnX(b) - 1 && x < btnX(b) + btnW() + 1) return b;
    return -1;
  }
  static const char* label(uint8_t t, bool shortened) {
    static const char* const LONG[QT_COUNT] = {"Light", "Bluetooth", "Sound", "Quiet", "Low power", "Always-on", "Wi-Fi clock", "GPS"};
    static const char* const SHORT[QT_COUNT] = {"Light", "BT", "Sound", "Quiet", "Saver", "AOD", "Wi-Fi", "GPS"};
    return t < QT_COUNT ? (shortened ? SHORT[t] : LONG[t]) : "";
  }

public:
  QuickScreen(UITask* task) : _task(task) {}
  void reset() { _n = _task->quickTiles(_tiles, QUICK_MAX_TILES); _focus = -1; _sos_confirm = 0; }
  // the slider: where it is, and the brightness at a logical x (UITask's drag, a tap)
  static bool onSlider(int x, int y) { return y >= SL_Y - 4 && y < SL_Y + SL_H + 4 && x >= SL_X - 2 && x < SL_X + slW() + 2; }
  static int sliderPct(int x) {
    int p = BRIGHTNESS_MIN_PCT + (x - SL_X - SL_H / 2) * (100 - BRIGHTNESS_MIN_PCT) / (slW() - SL_H);
    return p < BRIGHTNESS_MIN_PCT ? BRIGHTNESS_MIN_PCT : (p > 100 ? 100 : p);
  }

  int render(DisplayDriver& display) override {
    SF32Display& d = (SF32Display&)display;
    themeHeader(d, "Quick", _task->getBattMilliVolts());
    d.setTextSize(1);
    // the brightness slider: a pill, filled to the level, a sun at its start
    int pct = _task->quickBrightness();
    float r = SL_H / 2.0f;
    d.setColor(THEME_CARD);
    d.fillRounded(SL_X, SL_Y, slW(), SL_H, r);
    int fw = SL_H + (slW() - SL_H) * (pct - BRIGHTNESS_MIN_PCT) / (100 - BRIGHTNESS_MIN_PCT);
    d.setColor(THEME_ACCENT);
    d.fillRounded(SL_X, SL_Y, fw, SL_H, r);
    d.setColor(UIColor::window_bkg);
    quickSun(d, SL_X + r, SL_Y + r, 0.62f);
    if (_focus == 0) { d.setColor(UIColor::primary_txt); d.drawRect(SL_X - 2, SL_Y - 2, slW() + 4, SL_H + 4); }
    // the tiles
    for (int i = 0; i < _n; i++) {
      uint8_t t = _tiles[i];
      bool on = _task->quickOn(t);
      int x = tileX(i), y = tileY(i), w = tileW();
      d.setColor(on ? THEME_ACCENT : THEME_CARD);
      d.fillRounded(x, y, w, TILE_H, 7);
      d.setColor(on ? themeOnAccent() : UIColor::primary_txt);
      quickIcon(d, t, x + w / 2.0f, y + 11.0f, 0.62f, on);
      const char* l = label(t, false);
      if (d.getTextWidth(l) > w - 4) l = label(t, true);
      d.setColor(on ? themeOnAccent() : UIColor::secondary_txt);
      d.drawTextCentered(x + w / 2, y + 21, l);
      if (_focus == i + 1) { d.setColor(UIColor::primary_txt); d.drawRect(x - 2, y - 2, w + 4, TILE_H + 4); }
    }
    // Screen off | Power | SOS: pills
    bool sos_on = _task->sosState() == SOS_ACTIVE;
    for (int b = 0; b < 3; b++) {
      int x = btnX(b), w = btnW();
      d.setColor(b == 2 ? THEME_RED : THEME_CARD);
      d.fillRounded(x, BTN_Y, w, BTN_H, BTN_H / 2.0f);
      d.setColor(UIColor::primary_txt);
      const char* t = b == 0 ? (d.getTextWidth("Screen off") <= w - 6 ? "Screen off" : "Off") : b == 1 ? "Power" : (sos_on ? "SOS on" : "SOS");
      d.drawTextCentered(x + w / 2, BTN_Y + 3, t);
      if (_focus == _n + 1 + b) { d.setColor(UIColor::primary_txt); d.drawRect(x - 2, BTN_Y - 2, w + 4, BTN_H + 4); }
    }
    return 500;  // (states another page may change: Bluetooth, low power)
  }

  void handleTap(int x, int y) {
    _focus = -1;
    if (onSlider(x, y)) { _task->quickSetBrightness(sliderPct(x), true); return; }
    int i = tileAt(x, y);
    if (i >= 0) { _task->quickTap(_tiles[i]); return; }
    int b = buttonAt(x, y);
    if (b == 2 && _task->sosState() == SOS_ACTIVE) { _task->quickButton(2); return; }  // (one running: its screen, at a tap)
    if (b == 2) { _task->showAlert("Hold to send SOS", 1500); return; }
    if (b >= 0) _task->quickButton(b);
  }
  void handleHold(int x, int y) {  // (touch_input: held still QUICK_HOLD_MS)
    int i = tileAt(x, y);
    if (i >= 0) { _task->quickHold(_tiles[i]); return; }
    if (buttonAt(x, y) == 2) _task->quickButton(2);  // SOS: its screen (its own countdown first)
  }

  bool handleInput(char c) override {
    int last = _n + 3;
    if (c == KEY_NEXT || c == KEY_DOWN) { _focus = _focus < 0 ? 0 : (_focus + 1) % (last + 1); return true; }
    if (c == KEY_PREV || c == KEY_UP) { _focus = _focus <= 0 ? last : _focus - 1; return true; }
    if ((c == KEY_LEFT || c == KEY_RIGHT) && _focus == 0) {
      _task->quickSetBrightness(_task->quickBrightness() + (c == KEY_RIGHT ? 10 : -10), true);
      return true;
    }
    if (c == KEY_LEFT || c == KEY_RIGHT) { _focus = _focus < 0 ? 0 : (c == KEY_RIGHT ? (_focus + 1) % (last + 1) : (_focus <= 0 ? last : _focus - 1)); return true; }
    if (c == KEY_ENTER || c == KEY_SELECT) {
      if (_focus < 0) { _focus = 0; return true; }
      if (_focus == 0) { int p = _task->quickBrightness() + 30; _task->quickSetBrightness(p > 100 ? BRIGHTNESS_MIN_PCT : p, true); return true; }
      if (_focus <= _n) { _task->quickTap(_tiles[_focus - 1]); return true; }
      int b = _focus - _n - 1;
      if (b == 2) {  // SOS from the keys: a second press within 3 s
        if (_sos_confirm && millis() - _sos_confirm < 3000) { _sos_confirm = 0; _task->quickButton(2); }
        else { _sos_confirm = millis(); _task->showAlert("Press again to send SOS", 2500); }
        return true;
      }
      _task->quickButton(b);
      return true;
    }
    return false;
  }
};

// ---- UITask: what the tiles do ----
uint8_t UITask::quickTiles(uint8_t* out, uint8_t max) {
  uint8_t n = 0;
  auto add = [&](uint8_t t) { if (n < max) out[n++] = t; };
  add(QT_LIGHT); add(QT_BT); add(QT_SOUND); add(QT_QUIET); add(QT_LOWPOWER);
#ifdef VESPER_TDECK
  add(QT_WIFI);
  if (sensors.isGPSDetected()) add(QT_GPS);
#else
  add(QT_AOD);  // (the SF32's AMOLED)
#endif
  return n;
}

static uint8_t s_quick_sound = 1, s_quick_alerts = 1;  // what Sound / Quiet go back to (this session)

bool UITask::quickOn(uint8_t t) {
  switch (t) {
    case QT_BT: return isBluetoothEnabled();
    case QT_SOUND: return _ui_prefs.sound != 0;
    case QT_QUIET: return _ui_prefs.alerts == 2;
    case QT_LOWPOWER: return lowPower();
    case QT_AOD: return _ui_prefs.aod;
#ifdef VESPER_TDECK
    case QT_WIFI: return tdeck_wifi::autoSync();
    case QT_GPS: return sensors.enabled();
#endif
  }
  return false;
}

void UITask::quickTap(uint8_t t) {
  switch (t) {
    case QT_LIGHT: openFlashlight(); return;
    case QT_BT:
      if (isBluetoothEnabled()) disableBluetooth(); else enableBluetooth();
      break;
    case QT_SOUND:
      if (_ui_prefs.sound) { s_quick_sound = _ui_prefs.sound; _ui_prefs.sound = 0; }
      else { _ui_prefs.sound = s_quick_sound ? s_quick_sound : 1; _audio_grace_until = millis() + 60000; sound.chime(SF32Sound::CHIME_TEST, (SF32Sound::Volume)_ui_prefs.sound); }
      saveUIPrefs();
      break;
    case QT_QUIET:  // message alerts off (no banner, no chime, no wake) / back as they were
      if (_ui_prefs.alerts == 2) _ui_prefs.alerts = s_quick_alerts < 2 ? s_quick_alerts : 1;
      else { s_quick_alerts = _ui_prefs.alerts; _ui_prefs.alerts = 2; }
      saveUIPrefs();
      showAlert(_ui_prefs.alerts == 2 ? "Quiet: no message alerts" : "Message alerts back on", 1200);
      break;
    case QT_LOWPOWER:  // (as Settings > Modes > Low power)
      if (lowPower()) { if (_ui_prefs.low_power == 2) _batt_watch.lowPowerOffByHand(); setLowPower(0); }
      else setLowPower(1);
      break;
    case QT_AOD:
      _ui_prefs.aod = !_ui_prefs.aod;
      saveUIPrefs();
      break;
#ifdef VESPER_TDECK
    case QT_WIFI:
      tdeck_wifi::setAutoSync(!tdeck_wifi::autoSync());
      showAlert(tdeck_wifi::autoSync() ? "Clock from Wi-Fi: on" : "Clock from Wi-Fi: off", 1200);
      break;
    case QT_GPS:
      sensors.setEnabled(!sensors.enabled());
      board.logEvent(sensors.enabled() ? "GPS on" : "GPS off");
      break;
#endif
  }
  _next_refresh = 0;
}

void UITask::quickHold(uint8_t t) {  // that setting's own page (Back: here again)
  switch (t) {
    case QT_LIGHT: openFlashlight(); return;
    case QT_BT: openMenu(MENU_BLUETOOTH); return;
    case QT_SOUND: openMenu(MENU_SOUND); return;
    case QT_QUIET: openMenu(MENU_G_MSGS); return;  // (alerts, muted channels: Settings > Messages)
    case QT_LOWPOWER: openMenu(MENU_G_MODES); return;  // (low power's rows: Settings > Modes)
    case QT_AOD: openMenu(MENU_DISPLAY); return;
#ifdef VESPER_TDECK
    case QT_WIFI: openMenu(MENU_WIFI); return;
    case QT_GPS: openMenu(MENU_GPS); return;
#endif
  }
}

int UITask::quickBrightness() { return brightnessPct(_ui_prefs.brightness_idx); }
void UITask::quickSetBrightness(int pct, bool save) {  // (the slider: live while dragged, saved when let go)
  if (pct < BRIGHTNESS_MIN_PCT) pct = BRIGHTNESS_MIN_PCT;
  if (pct > 100) pct = 100;
  if (pct != quickBrightness()) {
    _ui_prefs.brightness_idx = (uint8_t)pct;
    applyBrightness();
    _next_refresh = 0;
  }
  if (save) saveUIPrefs();
}

void UITask::quickButton(int b) {
  if (b == 0) { menuAction(ACT_SCREEN_OFF); return; }
  if (b == 1) { openMenu(MENU_POWER_OFF); return; }  // reboot / power off (Back: here)
  if (b == 2) { menuAction(ACT_SOS); return; }        // its screen: a 5 s countdown to cancel
}

void UITask::openQuick() {
  if (!quick_screen) quick_screen = new QuickScreen(this);
  ((QuickScreen*)quick_screen)->reset();
  if (curr != quick_screen && curr != menu) _quick_return = curr;  // (from a page, or one of its menus)
  if (!_quick_return) _quick_return = home;
  _menu_return = NULL;
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_DOWN);
  setCurrScreen(quick_screen);
}

void UITask::closeQuick() {
  UIScreen* back = _quick_return ? _quick_return : home;
  if (back == msg_preview && getUnreadCount() == 0) back = home;
  _quick_return = NULL;
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_UP);
  setCurrScreen(back);
}
