// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Quick settings: the swipe-down panel, like a phone's (both boards; the user's request,
// 2026-12-01). It replaces the Power menu: everything that opened that (a swipe down on a page,
// the T-Deck's trackball down, the Power page) opens this (openMenu(MENU_POWER) -> openQuick).
//
//   brightness: tap a step
//   tiles: tap = on / off (lit = on); hold = that setting's own page
//   bottom: Screen off | Power (reboot / off) | SOS (red: hold 1 s; the keys: Enter twice)
//
// Close: swipe up (the way it came), swipe right / Back, or Close... The keys (T-Deck trackball,
// SF32 button A) move a focus ring: up / down / next / previous, left / right on the brightness.

enum QuickTile : uint8_t { QT_LIGHT, QT_BT, QT_SOUND, QT_QUIET, QT_LOWPOWER, QT_AOD, QT_WIFI, QT_GPS, QT_COUNT };
#define QUICK_MAX_TILES 8
#define QUICK_HOLD_MS   700   // a hold on a tile or SOS (touch)

class QuickScreen : public UIScreen {
  UITask* _task;
  uint8_t _tiles[QUICK_MAX_TILES];
  int _n = 0;
  int _focus = -1;  // -1: none (touch); 0 brightness, 1.._n the tiles, _n+1.._n+3 the buttons
  unsigned long _sos_confirm = 0;

  // the layout (logical px): the SF32's 128 x 128, the T-Deck's 170 x 128
  static const int TOP = 25, BR_Y = 26, BR_H = 13, TILE_Y = 43, TILE_H = 31, GAP = 4, BTN_Y = 113, BTN_H = 14;
  static int cols() { return UI_W >= 160 ? 4 : 3; }
  static int tileW() { return (UI_W - 8 - (cols() - 1) * GAP) / cols(); }
  static int tileX(int i) { return 4 + (i % cols()) * (tileW() + GAP); }
  static int tileY(int i) { return TILE_Y + (i / cols()) * (TILE_H + GAP); }
  static int btnW() { return (UI_W - 8 - 2 * GAP) / 3; }
  static int btnX(int b) { return 4 + b * (btnW() + GAP); }
  static int steps() { return (int)sizeof(BRIGHTNESS_STEPS); }
  static int segW() { return (UI_W - 26 - (steps() - 1) * 2) / steps(); }
  static int segX(int k) { return 22 + k * (segW() + 2); }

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
  int stepAt(int x, int y) const {
    if (y < BR_Y - 3 || y > BR_Y + BR_H + 3) return -1;
    for (int k = 0; k < steps(); k++) if (x >= segX(k) - 1 && x < segX(k) + segW() + 1) return k;
    return x >= segX(steps() - 1) ? steps() - 1 : (x >= 14 ? 0 : -1);
  }

  void drawIcon(DisplayDriver& d, uint8_t t, int cx, int y, bool on) {
    const char* e = NULL;
    switch (t) {
      case QT_BT: themeBluetooth(d, cx - 4, y); return;
      case QT_QUIET: themeMoon(d, cx - 4, y); return;
      case QT_LOWPOWER: themeLeaf(d, cx - 4, y); return;
      case QT_LIGHT: e = "\xF0\x9F\x94\xA6"; break;                                         // 🔦
      case QT_SOUND: e = on ? "\xF0\x9F\x94\x8A" : "\xF0\x9F\x94\x87"; break;               // 🔊 / 🔇
      case QT_AOD: e = "\xF0\x9F\x94\x86"; break;                                           // 🔆
      case QT_WIFI: e = "\xF0\x9F\x93\xB6"; break;                                          // 📶
      case QT_GPS: e = "\xF0\x9F\x9B\xB0"; break;                                           // 🛰
    }
    if (e) { d.setTextSize(1); d.drawTextCentered(cx, y - 1, e); }
  }
  static const char* label(uint8_t t, bool shortened) {
    static const char* const LONG[QT_COUNT] = {"Light", "Bluetooth", "Sound", "Quiet", "Low power", "Always-on", "Wi-Fi clock", "GPS"};
    static const char* const SHORT[QT_COUNT] = {"Light", "BT", "Sound", "Quiet", "Saver", "AOD", "Wi-Fi", "GPS"};
    return t < QT_COUNT ? (shortened ? SHORT[t] : LONG[t]) : "";
  }

public:
  QuickScreen(UITask* task) : _task(task) {}
  void reset() { _n = _task->quickTiles(_tiles, QUICK_MAX_TILES); _focus = -1; _sos_confirm = 0; }

  int render(DisplayDriver& d) override {
    themeHeader(d, "Quick", _task->getBattMilliVolts());
    d.setTextSize(1);
    // brightness
    int idx = _task->quickBrightness(), n = steps();
    d.setColor(UIColor::secondary_txt);
    d.drawTextCentered(11, BR_Y + 2, "\xF0\x9F\x94\x85");  // 🔅
    for (int k = 0; k < n; k++) {
      d.setColor(k <= idx ? THEME_ACCENT : THEME_CARD);
      d.fillRect(segX(k), BR_Y + 3, segW(), BR_H - 6);
    }
    if (_focus == 0) { d.setColor(UIColor::primary_txt); d.drawRect(19, BR_Y, UI_W - 21, BR_H); }
    // tiles
    for (int i = 0; i < _n; i++) {
      uint8_t t = _tiles[i];
      bool on = _task->quickOn(t);
      int x = tileX(i), y = tileY(i), w = tileW();
      if (on) { d.setColor(THEME_ACCENT); d.fillRect(x, y, w, TILE_H); } else themeCard(d, x, y, w, TILE_H);
      d.setColor(on ? UIColor::window_bkg : UIColor::primary_txt);
      drawIcon(d, t, x + w / 2, y + 5, on);
      const char* l = label(t, false);
      if (d.getTextWidth(l) > w - 4) l = label(t, true);
      d.setColor(on ? UIColor::window_bkg : UIColor::secondary_txt);
      d.drawTextCentered(x + w / 2, y + 18, l);
      if (_focus == i + 1) { d.setColor(UIColor::primary_txt); d.drawRect(x - 1, y - 1, w + 2, TILE_H + 2); }
    }
    // Screen off | Power | SOS
    static const char* const BTN[3] = {"Off", "Power", "SOS"};
    bool sos_on = _task->sosState() == SOS_ACTIVE;
    for (int b = 0; b < 3; b++) {
      int x = btnX(b), w = btnW();
      if (b == 2) { d.setColor(THEME_RED); d.fillRect(x, BTN_Y, w, BTN_H); d.setColor(UIColor::primary_txt); }
      else { themeCard(d, x, BTN_Y, w, BTN_H); d.setColor(UIColor::primary_txt); }
      d.drawTextCentered(x + w / 2, BTN_Y + 3, b == 0 && d.getTextWidth("Screen off") <= w - 4 ? "Screen off" : b == 2 && sos_on ? "SOS on" : BTN[b]);
      if (_focus == _n + 1 + b) { d.setColor(UIColor::primary_txt); d.drawRect(x - 1, BTN_Y - 1, w + 2, BTN_H + 2); }
    }
    return 500;  // (states another page may change: Bluetooth, low power)
  }

  void handleTap(int x, int y) {
    _focus = -1;
    int k = stepAt(x, y);
    if (k >= 0) { _task->quickSetBrightness(k); return; }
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
      int k = _task->quickBrightness() + (c == KEY_RIGHT ? 1 : -1);
      if (k >= 0 && k < steps()) _task->quickSetBrightness(k);
      return true;
    }
    if (c == KEY_LEFT || c == KEY_RIGHT) { _focus = _focus < 0 ? 0 : (c == KEY_RIGHT ? (_focus + 1) % (last + 1) : (_focus <= 0 ? last : _focus - 1)); return true; }
    if (c == KEY_ENTER || c == KEY_SELECT) {
      if (_focus < 0) { _focus = 0; return true; }
      if (_focus == 0) { _task->quickSetBrightness((_task->quickBrightness() + 1) % steps()); return true; }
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
    case QT_LOWPOWER:  // (as Settings > Power > Low power)
      if (lowPower()) { if (_ui_prefs.low_power == 2) _lp_declined = true; setLowPower(0); }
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
    case QT_SOUND: case QT_QUIET: openMenu(MENU_SOUND); return;
    case QT_LOWPOWER: openMenu(MENU_LOW_POWER); return;
    case QT_AOD: openMenu(MENU_DISPLAY); return;
#ifdef VESPER_TDECK
    case QT_WIFI: openMenu(MENU_WIFI); return;
    case QT_GPS: openMenu(MENU_GPS); return;
#endif
  }
}

int UITask::quickBrightness() { return _ui_prefs.brightness_idx; }
void UITask::quickSetBrightness(int k) {
  if (k < 0 || k >= (int)sizeof(BRIGHTNESS_STEPS) || k == _ui_prefs.brightness_idx) return;
  _ui_prefs.brightness_idx = (uint8_t)k;
  applyBrightness();
  saveUIPrefs();
  _next_refresh = 0;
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
