// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// The tutorial for Vesper itself (asked 2026-12-27): six short steps on getting around, by itself
// on a board Vesper never ran on (SF32UIPrefs::tour_due, UITask::tourLoop), and from Settings >
// System > About after that. The gestures are done here, not only read: each one lights its card.
// They do nothing else meanwhile: no menu opens, nothing is sent, and no SOS can start (openSos's
// callers ask tourTriplePress first).

class TourScreen : public UIScreen {
public:
  enum Step { PAGES, MENUS, HOLD, BACK, SOS, SETUP, STEPS };
  // what's been done: a bit each
  enum Did { D_NEXT, D_PREV, D_UP, D_DOWN, D_HOLD, D_BACK, D_KEY, D_HOME, D_SOS };
  TourScreen(UITask* task, NodePrefs* prefs) : _task(task), _prefs(prefs) {}
  void reset(bool from_menu) { _step = PAGES; _did = 0; _from_menu = from_menu; }
  bool fromMenu() const { return _from_menu; }
  Step step() const { return (Step)_step; }

  void did(Did what) { _did |= 1 << what; }
  bool has(Did what) const { return _did >> what & 1; }

  void next() {
    if (_step + 1 >= STEPS) { _task->closeTour(); return; }
    go(_step + 1);
  }
  // a swipe or a roll sideways: the thing to try on the first step, on or back a step after it
  void sideways(bool fwd) {
    if (_step == PAGES) { did(fwd ? D_NEXT : D_PREV); return; }
    // a roll of the trackball is several of these: one step for the lot, however long it is
    const bool same = millis() - _roll_at < 300;
    _roll_at = millis();
    if (same) return;
    if (!fwd) go(_step - 1);
    else if (_step + 1 < STEPS) go(_step + 1);  // (the last one ends with Done, never a roll too many)
  }
  void vertical(bool up) { if (_step == MENUS) did(up ? D_UP : D_DOWN); }
  bool iconHit(int x, int y) const { return _step == HOLD && x >= UI_CX - 30 && x < UI_CX + 30 && y >= 24 && y < 84; }

  void handleTap(int x, int y) {
    int foot = tutorialFootHit(x, y);
    if (foot > 0) next();
    else if (foot < 0) { if (_step < STEPS - 1) _task->closeTour(); }  // Skip
    else if (iconHit(x, y)) _task->showAlert("Hold it", 1000);
    else if (_step == SETUP) for (int k = 0; k < ROWS; k++) if (y >= rowY(k) && y < rowY(k) + ROW_H) _task->tourSetup(k);
  }
  bool handleInput(char c) override {
    if (c == KEY_LEFT || c == KEY_PREV) { sideways(false); return true; }
    if (c == KEY_NEXT || c == KEY_RIGHT) { sideways(true); return true; }
    if (c == KEY_ENTER) { next(); return true; }  // (Enter, the trackball's press, a long press of a button)
    return false;
  }

  int render(DisplayDriver& d) override {
    static const char* const TITLES[STEPS] = {"Pages", "Menus", "Hold", "Going back", "Mesh SOS", "Set up"};
    themeHeader(d, TITLES[_step], _task->getBattMilliVolts());
    d.setTextSize(1);
    int next_ms = 60000;
    switch (_step) {
      case PAGES:
#ifdef VESPER_TDECK
        text(d, 28, "Vesper is a row of pages, the clock first. Swipe, or roll the trackball, to turn them. Try both ways:");
#else
        text(d, 28, "Vesper is a row of pages, the clock first. Swipe to turn them. Try both ways:");
#endif
        card(d, 0, 2, "Swipe left", "next page", D_NEXT);
        card(d, 1, 2, "Swipe right", "page before", D_PREV);
        break;
      case MENUS:
        text(d, 28, "Up: the page's own menu, with Settings in it. Down: brightness and switches.");
        card(d, 0, 2, "Swipe up", "page menu", D_UP);
        card(d, 1, 2, "Swipe down", "quick settings", D_DOWN);
        break;
      case HOLD:
        themeBigIcon(d, ICON_ADVERT, has(D_HOLD) ? THEME_GOOD : THEME_ACCENT);
        text(d, 86, has(D_HOLD) ? "That's it. Nothing was sent." : "Hold a page's big icon to use it. This one sends nothing.");
        break;
      case BACK:
#ifdef VESPER_TDECK
        text(d, 28, "Swipe right from the left edge, or press Backspace, to go back. Twice quickly: the clock, from anywhere.");
        card(d, 0, 3, "Edge swipe", "back", D_BACK);
        card(d, 1, 3, "Backspace", "back", D_KEY);
        card(d, 2, 3, "Twice", "the clock", D_HOME);
#else
        text(d, 28, "Swipe right from the left edge to go back. Any button: the clock, from anywhere.");
        card(d, 0, 2, "Edge swipe", "back", D_BACK);
        card(d, 1, 2, "A button", "the clock", D_HOME);
#endif
        break;
      case SOS:
        // (as it's set: Settings > Safety > "3 presses: SOS")
#ifdef VESPER_TDECK
        text(d, 26, _task->sosPressOn() ? "For emergencies: 3 fast presses of the trackball ask the mesh for help, after 5 seconds. A press in that time cancels it."
                                        : "For emergencies: hold SOS in quick settings to ask the mesh for help. (3 fast presses of the trackball: off now.)");
#else
        text(d, 26, _task->sosPressOn() ? "3 fast presses of a button ask the mesh for help, after 5 seconds. A press in that time cancels it."
                                        : "Hold SOS in quick settings to ask the mesh for help. (3 fast presses: off now.)");
#endif
        if (has(D_SOS)) { d.setColor(THEME_GOOD); d.drawTextCentered(UI_CX, 90, "That's it. Nothing sent."); }
        else { d.setColor(THEME_ACCENT); d.drawTextCentered(UI_CX, 90, "Safe to try here"); }
        break;
      default: {
        static const char* const L[ROWS] = {"Time zone", "Name", "Pair phone"};
        for (int k = 0; k < ROWS; k++) {
          char v[40];
          _task->tourValue(k, v, sizeof(v));
          themeCard(d, 4, rowY(k), UI_W - 8, ROW_H);
          d.setColor(UIColor::primary_txt);
          d.drawTextLeftAlign(9, rowY(k) + 7, L[k]);
          const int room = UI_W - 8 - 14 - d.getTextWidth(L[k]) - 6;
          for (int n = strlen(v); n > 3 && d.getTextWidth(v) > room; n--) strcpy(v + n - 3, "..");
          d.setColor(THEME_ACCENT);
          d.drawTextRightAlign(UI_W - 9, rowY(k) + 7, v);
        }
        next_ms = 1000;  // (the PIN comes and goes; the phone connects)
        break;
      }
    }
    tutorialFoot(d, _step, STEPS);
    return next_ms;
  }

private:
  static const int ROWS = 3, ROW_H = 22;
  static int rowY(int k) { return 27 + k * 26; }
  UITask* _task;
  NodePrefs* _prefs;
  uint8_t _step = 0;
  uint16_t _did = 0;
  bool _from_menu = false;
  unsigned long _roll_at = 0;
  void go(int step) {
    _task->tutorialSlide(step < _step);
    _step = step;
  }
  void text(DisplayDriver& d, int y, const char* s) {
    d.setColor(UIColor::primary_txt);
    d.setCursor(6, y);
    d.printWordWrap(s, UI_W - 12);
  }
  // the k-th of n things to try: green once done
  void card(DisplayDriver& d, int k, int n, const char* how, const char* what, Did bit) {
    const int w = n == 2 ? UI_HALF_W : UI_THIRD_W, x = n == 2 ? (k ? UI_C2 : 4) : UI_C3(k);
    const bool done = has(bit);
    themeCard(d, x, 80, w, 24);
    d.setColor(done ? THEME_GOOD : UIColor::primary_txt);
    d.drawTextCentered(x + w / 2, 83, how);
    d.setColor(done ? THEME_GOOD : UIColor::secondary_txt);
    d.drawTextCentered(x + w / 2, 92, what);
  }
};

bool UITask::onTour() const { return tour_screen && curr == tour_screen; }

void UITask::openTour(bool from_menu) {
  if (!tour_screen) tour_screen = new TourScreen(this, _node_prefs);
  ((TourScreen*)tour_screen)->reset(from_menu);
  if (from_menu) _menu_return_theme = _menu_return;  // where the menus were opened from (closeToMenu)
  tutorialSlide(false);
  setCurrScreen(tour_screen);
}

// Done, skipped, or left on purpose (Back on the first step, Home): not by itself again. (Back on the
// clock because the screen was off for long, resumeOrReset, doesn't come here: it's still due.)
void UITask::closeTour() {
  if (_ui_prefs.tour_due) { _ui_prefs.tour_due = 0; saveUIPrefs(); }
  if (((TourScreen*)tour_screen)->fromMenu()) { closeToMenu(MENU_ABOUT); return; }
  tutorialSlide(true);
  setCurrScreen(home);
}

// A new board: once the clock is there and nothing else is going on
void UITask::tourLoop() {
  static unsigned long since = 0;
  static bool here = false;
  if (!_ui_prefs.tour_due || curr != home || !((HomeScreen*)home)->onClockPage() || !_display || !_display->isOn() ||
      _aod || _drag_on || touch_input.fingerDown() || _sos_state != 0) {
    here = false;
    return;
  }
  if (!here) { here = true; since = millis(); }
  if (millis() - since < 700) return;
  here = false;
  openTour(false);
}

// its practice icon, held: as on the pages (handleTouchMenus), but it does nothing
void UITask::tourTouch() {
  if (touch_input.touchConsumed() || touch_input.stillHeldMs() < 500) return;
  TourScreen* t = (TourScreen*)tour_screen;
  int x, y;
  SF32Display::panelToLogical(touch_input.fingerX0(), touch_input.fingerY0(), x, y);
  if (!t->iconHit(x, y)) return;
  touch_input.consumeTouch();
  t->did(TourScreen::D_HOLD);
  if (tapSnd()) sound.chime(SF32Sound::CHIME_POP, tapVolume());
  _auto_off = millis() + autoOffMillis();
  _next_refresh = 0;
}

void UITask::tourSwipe(bool fwd, bool from_edge) {
  TourScreen* t = (TourScreen*)tour_screen;
  if (!fwd && from_edge && t->step() != TourScreen::PAGES) tourBack(false);  // (there it's just a swipe right)
  else t->sideways(fwd);
  _auto_off = millis() + autoOffMillis();
  _next_refresh = 0;
}
void UITask::tourVertical(bool up) {
  ((TourScreen*)tour_screen)->vertical(up);
  _auto_off = millis() + autoOffMillis();
  _next_refresh = 0;
}

// Back (the edge swipe, Backspace): the thing to try on its step; elsewhere a step back, or out of the first
void UITask::tourBack(bool key) {
  TourScreen* t = (TourScreen*)tour_screen;
  if (t->step() == TourScreen::BACK) t->did(key ? TourScreen::D_KEY : TourScreen::D_BACK);
  else if (t->step() == TourScreen::PAGES) closeTour();
  else t->sideways(false);
  _auto_off = millis() + autoOffMillis();
  _next_refresh = 0;
}
// Home (goHome): true if it was the thing to try
bool UITask::tourHome() {
  TourScreen* t = (TourScreen*)tour_screen;
  if (t->step() != TourScreen::BACK) return false;
  t->did(TourScreen::D_HOME);
  _auto_off = millis() + autoOffMillis();
  _next_refresh = 0;
  return true;
}
// three presses: true while the tutorial is up, where they start nothing
bool UITask::tourTriplePress() {
  if (!onTour() || _sos_state != 0) return false;
  TourScreen* t = (TourScreen*)tour_screen;
  if (_display && _display->isOn()) {
    if (t->step() == TourScreen::SOS) t->did(TourScreen::D_SOS);
    else showAlert("SOS: not in the tutorial", 1500);
  }
  _next_refresh = 0;
  return true;
}

// one press or two on its SOS step: three that were too slow. They stay there: gone to the clock (as a
// press goes, or Next and Done), the next, faster try would start a real one.
bool UITask::tourSlowPress() {
  if (!onTour() || _sos_state != 0 || !_display || !_display->isOn() || _aod) return false;  // (dark: it wakes it)
  if (((TourScreen*)tour_screen)->step() != TourScreen::SOS) return false;
  showAlert("Faster: 3 quick presses", 1500);
  _auto_off = millis() + autoOffMillis();
  _next_refresh = 0;
  return true;
}

// ---- "Set up": 0 the time zone, 1 the node's name, 2 a phone ----

void UITask::tourValue(int row, char* v, int size) {
  if (row == 0) {
    tzText(v, size, tzMins(_node_prefs->tz_offset));
  } else if (row == 1) {
    _display->translateUTF8ToBlocks(v, _node_prefs->node_name, size);
  } else if (hasConnection()) snprintf(v, size, "Connected");
  else if (!isBluetoothEnabled()) snprintf(v, size, "Off");
  else if (the_mesh.getBLEPin() != 0 && bluetooth_interface.pairingOpen()) snprintf(v, size, "PIN %06u", (unsigned)the_mesh.getBLEPin());
  else snprintf(v, size, "Tap for a PIN");
}

void UITask::tourSetup(int row) {
  if (row == 0) openTimezone();  // (it comes back here)
  else if (row == 1) {
#ifdef VESPER_TDECK
    openText(TEXT_NODE_NAME, "Name", "what others see on the mesh", sizeof(_node_prefs->node_name) - 1, _node_prefs->node_name);  // (and it: textDone)
#else
    showAlert("Set it in the Vesper app", 2000);
#endif
  } else if (!hasConnection()) {
    if (!isBluetoothEnabled()) enableBluetooth();
    bluetooth_interface.openPairing(2UL * 60 * 1000);  // (as Bluetooth > Pair phone; the PIN shows in the row)
  }
}
