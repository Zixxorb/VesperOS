// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// The Starlit's tutorial (asked 2026-12-20): four short steps, by itself the first time the Starlit's
// page is opened (UITask::tutorialLoop), and from its settings after that. On the second step the
// Starlit is really there to try: a tap, a stroke and a hold do what they do on its page.

// Skip, where it is, Next / Done: along the bottom of a tutorial's steps (Vesper's own too: ui_tour.inc)
#define TUT_BTN_Y 112
#define TUT_BTN_W 36
static void tutorialFoot(DisplayDriver& d, int step, int steps) {
  auto button = [&](int x, const char* s, ColorVal c) {
    themeCard(d, x, TUT_BTN_Y, TUT_BTN_W, 14);
    d.setColor(c);
    d.drawTextCentered(x + TUT_BTN_W / 2, TUT_BTN_Y + 3, s);
  };
  d.setTextSize(1);
  if (step < steps - 1) button(4, "Skip", UIColor::secondary_txt);
  button(UI_W - 4 - TUT_BTN_W, step < steps - 1 ? "Next" : "Done", THEME_ACCENT);
  const int gap = steps > 4 ? 6 : 8;  // (six of them: clear of the buttons on the SF32)
  for (int k = 0; k < steps; k++) {
    d.setColor(k == step ? THEME_ACCENT : THEME_DIM);
    d.fillRect(UI_CX - (steps * gap - gap + 3) / 2 + k * gap, TUT_BTN_Y + 6, 3, 3);
  }
}
static int tutorialFootHit(int x, int y) {  // -1 Skip, 1 Next, 0 neither
  if (y < TUT_BTN_Y - 4) return 0;
  return x >= UI_W - 4 - TUT_BTN_W - 6 ? 1 : x < 4 + TUT_BTN_W + 6 ? -1 : 0;
}

class TutorialScreen : public UIScreen {
public:
  enum Step { YOURS, TOUCH, NEEDS, FRIENDS, STEPS };
  TutorialScreen(UITask* task, NodePrefs* prefs) : _task(task), _prefs(prefs) {}
  void reset(bool from_menu) { _step = YOURS; _did = 0; _from_menu = from_menu; }
  bool fromMenu() const { return _from_menu; }  // (opened from the settings: back to them)

  // the step with the Starlit to touch (UITask::petStroke has the strokes)
  bool petHit(int x, int y) const { return _step == TOUCH && x >= UI_CX - 34 && x < UI_CX + 34 && y >= 24 && y < PET_END; }
  void did(int what) { _did |= 1 << what; }  // 0 a tap, 1 a stroke, 2 a hold

  void next() {
    if (_step + 1 >= STEPS) { _task->closeTutorial(); return; }
    _step++;
    _task->tutorialSlide(false);
  }
  void back() {
    if (_step == 0) return;
    _step--;
    _task->tutorialSlide(true);
  }
  void handleTap(int x, int y) {
    if (petHit(x, y)) {
      pet.look(x, y);
      if (pet.boop()) _task->petSound(3);
      did(0);
    } else if (tutorialFootHit(x, y) > 0) next();
    else if (tutorialFootHit(x, y) < 0 && _step < STEPS - 1) _task->closeTutorial();  // Skip
  }
  // (a swipe left or right, the buttons, the trackball: on or back a step; Back leaves it)
  bool handleInput(char c) override {
    if (c == KEY_LEFT || c == KEY_PREV) { back(); return true; }
    if (c == KEY_NEXT || c == KEY_RIGHT || c == KEY_ENTER) { next(); return true; }
    return false;
  }

  int render(DisplayDriver& d) override {
    static const char* const TITLES[STEPS] = {"Your Starlit", "Say hello", "Its needs", "Friends"};
    unsigned long t0 = millis();
    bool still = _task->lowPower();
    themeHeader(d, TITLES[_step], _task->getBattMilliVolts());
    pet.update(true);   // (opened from the settings after a start: it may not have been looked at yet)
    pet.setContext(0);  // (no envelope, no sleeping, whatever the device is doing: its page sets it again)
    d.setTextSize(1);
    const int hs = _prefs->path_hash_mode + 1;
    switch (_step) {
      case YOURS:
        pet.draw(d, UI_CX, 50, 0.95f, still, 0, -1, hs);
        text(d, 78, "A little creature that lives on your node. Its look comes from your node's own key.");
        break;
      case TOUCH: {
        pet.draw(d, UI_CX, 50, 0.95f, still, 0, -1, hs);
        static const char* const HOW[3] = {"Tap", "Stroke", "Hold"};
        static const char* const WHAT[3] = {"boop", "pet", "play"};
        for (int k = 0; k < 3; k++) {
          bool done = _did >> k & 1;
          themeCard(d, UI_C3(k), 78, UI_THIRD_W, 22);
          d.setColor(done ? THEME_GOOD : UIColor::primary_txt);
          d.drawTextCentered(UI_C3(k) + UI_THIRD_W / 2, 80, HOW[k]);
          d.setColor(done ? THEME_GOOD : UIColor::secondary_txt);
          d.drawTextCentered(UI_C3(k) + UI_THIRD_W / 2, 89, WHAT[k]);
        }
        break;
      }
      case NEEDS: {
        static const char* const L[4][2] = {{"Fed", "mesh packets heard"}, {"Curious", "adverts, new nodes"},
                                            {"Rested", "screen off"}, {"Happy", "you: pets and play"}};
        for (int k = 0; k < 4; k++) {
          int y = 26 + k * 12;
          d.setColor(THEME_ACCENT);
          d.drawTextLeftAlign(6, y, L[k][0]);
          d.setColor(UIColor::primary_txt);
          d.drawTextLeftAlign(46, y, L[k][1]);
        }
        text(d, 76, "The mesh only feeds it so much a day. Low moods recover: you can't hurt it.");
        break;
      }
      default: {  // (the friend: a made-up one)
        float bob = still ? 0 : fabsf(sinf(t0 * 6.2832f / 900)) * -3;
        pet.draw(d, UI_CX - 24, 50, 0.8f, still, 0, -1, hs);
        pet.draw(d, UI_CX + 26, 50 + bob, 0.76f, still, FRIEND_SEED, -1, 0);
        if (!still) pet.drawHearts(d, UI_CX + 1, 42, t0);
        text(d, 76, "Starlits visit when two Vesper boards are near. Its menu shows your contacts' too.");
        break;
      }
    }
    tutorialFoot(d, _step, STEPS);
    if (still) return 60000;
    int left = (pet.reaction() ? 16 : 55) - (int)(millis() - t0);  // (as on its page: ~18 fps, faster in a reaction)
    return _step == NEEDS ? 60000 : left > 1 ? left : 1;
  }

private:
  static const int PET_END = 76;
  static const uint32_t FRIEND_SEED = 0x2F6E2B1D;
  UITask* _task;
  NodePrefs* _prefs;
  uint8_t _step = 0, _did = 0;
  bool _from_menu = false;
  void text(DisplayDriver& d, int y, const char* s) {
    d.setColor(UIColor::primary_txt);
    d.setCursor(6, y);
    d.printWordWrap(s, UI_W - 12);
  }
};

void UITask::openTutorial(bool from_menu) {
  if (!tutorial_screen) tutorial_screen = new TutorialScreen(this, _node_prefs);
  ((TutorialScreen*)tutorial_screen)->reset(from_menu);
  if (from_menu) _menu_return_theme = _menu_return;  // where the menus were opened from (closeToMenu)
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_LEFT);
  setCurrScreen(tutorial_screen);
}

void UITask::tutorialSlide(bool back) {
  ((SF32Display*)_display)->setTransition(back ? SF32Display::TRANSITION_RIGHT : SF32Display::TRANSITION_LEFT);
}

// Done, skipped, or left with Back: seen either way
void UITask::closeTutorial() {
  if (!_ui_prefs.starlit_seen) { _ui_prefs.starlit_seen = 1; saveUIPrefs(); }
  if (((TutorialScreen*)tutorial_screen)->fromMenu()) { closeToMenu(MENU_GAMES); return; }
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_RIGHT);
  setCurrScreen(home);
}

// The first time on the Starlit's page: once it has stayed there a moment (rolling or swiping on past
// it would go through the steps too, unseen; and it's drawn while it's dragged in), nothing else going on.
void UITask::tutorialLoop() {
  static unsigned long since = 0;
  static bool here = false;
  if (_ui_prefs.starlit_seen || curr != home || !((HomeScreen*)home)->gamesPage() || !_display || !_display->isOn() ||
      _aod || _drag_on || touch_input.fingerDown() || _sos_state != 0 || starlit_meet.visiting()) {
    here = false;
    return;
  }
  if (!here) { here = true; since = millis(); }
  if (millis() - since < 700) return;
  here = false;
  openTutorial(false);
}

// Its Starlit held: play (the strokes: petStroke, the tap: its handleTap)
void UITask::tutorialTouch() {
  petStroke();
  if (touch_input.touchConsumed() || touch_input.stillHeldMs() < 500) return;
  TutorialScreen* t = (TutorialScreen*)tutorial_screen;
  int x, y;
  SF32Display::panelToLogical(touch_input.fingerX0(), touch_input.fingerY0(), x, y);
  if (!t->petHit(x, y)) return;
  touch_input.consumeTouch();
  pet.play();
  petSound(2);
  t->did(2);
  _auto_off = millis() + autoOffMillis();
  _next_refresh = 0;
}
