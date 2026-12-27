// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Time zone offset, screen resume, the UI settings file (/sf32_ui).

int32_t UITask::localOffsetSecs(uint32_t utc) const {
  return vesper::localOffsetSecs(tzMins(_node_prefs->tz_offset), _ui_prefs.dst_rule, utc);
}

// Settings > Display > Resume (RESUME_SECS: src/vesper/UiPrefs.h)
static void resumeLabel(char* buf, uint8_t idx) {
  uint16_t secs = RESUME_SECS[idx % NUM_RESUME];
  if (secs == 0) strcpy(buf, "Off");
  else if (secs == RESUME_ALWAYS) strcpy(buf, "Always");
  else if (secs < 60) sprintf(buf, "%d s", secs);
  else sprintf(buf, "%d min", secs / 60);
}

void UITask::resumeOrReset() {
  // woken soon after turning off (Settings > Display > Resume, 5 min unless changed): carry on
  // where it was; otherwise the clock
  if (isRadioScreen() && radioHasChanges()) return;  // unsaved radio changes: never drop them
  if (_sos_state != 0) { setCurrScreen(sos_screen); return; }  // an SOS in progress stays up
#ifdef VESPER_TDECK
  // the T-Deck: always back to a conversation with something typed in it
  if (curr == conv_screen && conv_screen && ((ConversationScreen*)conv_screen)->text()[0]) return;
#endif
  uint16_t keep_s = RESUME_SECS[_ui_prefs.resume_idx % NUM_RESUME];
  if (keep_s == RESUME_ALWAYS) return;
  if (curr != splash && millis() - _display_off_at > keep_s * 1000UL) {
    ((HomeScreen*)home)->showClock();
    _menu_return = NULL;
    setCurrScreen(home);
  }
}

// ---- UI settings (own file; MeshCore's prefs have no room for them): the versions and checks are
// Vesper's logic (src/vesper/UiPrefs, with its tests); here, the file and what's applied ----

#define SF32_UI_PREFS_FILE  "/sf32_ui"

// the counts the file's checks need: from the screens and this board
static UiPrefsLimits uiPrefsLimits() {
  UiPrefsLimits lim;
  lim.themes = NUM_THEMES;
  lim.resend = NUM_RESEND;
  lim.batt_graph = NUM_BATT_GRAPH;
  lim.sig_intervals = NUM_SIG_INTERVALS;
  lim.channels = MAX_GROUP_CHANNELS;
  return lim;
}

// Has Vesper run here before? Any file it leaves says so (a settings file too: also one that can't
// be read), its record of how it last stopped above all: written at every start, but only once the
// screens are up (the board's loop), so not yet on the first. In doubt: yes, and nothing changes.
static bool vesperRanBefore() {
  static const char* const LEFT[] = {SF32_UI_PREFS_FILE, PAGE_ORDER_FILE, "/sf32_boot", "/sf32_log", "/sf32_batt",
                                     "/sf32_snd", "/sf32_pet", "/sf32_hsz", "/sf32_finds", "/sf32_mute", "/sf32_timeok"};
  for (const char* f : LEFT) if (InternalFS.exists(f)) return true;
  return false;
}

void UITask::loadUIPrefs() {
  const bool fresh = !vesperRanBefore();  // (before anything here writes a file)
  File f = InternalFS.open(SF32_UI_PREFS_FILE, "r");
  SF32UIPrefs p;
  int n = f ? f.read((uint8_t*)&p, sizeof(p)) : 0;
  UiPrefsLimits lim = uiPrefsLimits();
  uiPrefsLoad(_ui_prefs, p, n, lim);  // (every older version, then the checks: src/vesper/UiPrefs)
  touch_input.setTapWake(_ui_prefs.tap_wake);
#ifdef VESPER_TDECK
  // settings the T-Deck hides (no motion sensor, LCD, one screen direction; PC link in debug builds):
  // off, so one set before can't stay on with no way to change it
  _ui_prefs.aod = 0;
  _ui_prefs.rotation = 0;
#ifdef TDECK_SHOT
  _ui_prefs.usb_app = 0;  // (debug builds: the port is the debug tools')
#endif
  _ui_prefs.lift_wake = 0;
  _ui_prefs.flip_quiet = 0;
  _ui_prefs.glass_light = 0;
#endif
  applyBattery();
  applyStyle();
#ifdef SF32_RAINBOW_TEST
  for (int t = 0; t < NUM_THEMES; t++) if (THEMES[t].rainbow) applyTheme(t);  // test builds: show Rainbow without saving it
#endif
  uiPrefsFinish(_ui_prefs, p, n, lim);
  if (fresh) {
    int night = 0;
    for (int t = 0; t < NUM_THEMES; t++) if (strcmp(THEMES[t].name, "Night") == 0) night = t;
    uiPrefsNewBoard(_ui_prefs, night, HomeScreen::extraPages());
    applyStyle();
    saveUIPrefs();  // (now: from the next start on it isn't new)
  }
  applyBrightness();
}

void UITask::saveUIPrefs() {
  _ui_prefs.magic = SF32_UI_PREFS_MAGIC;
  File f = InternalFS.open(SF32_UI_PREFS_FILE, "w", true);
  if (f) f.write((const uint8_t*)&_ui_prefs, sizeof(_ui_prefs));
}

unsigned long UITask::autoOffMillis() const {
#ifdef SF32_UI_TEST
  return 300000UL;  // scripted test builds: the screen stays on through the script
#endif
  uint16_t secs = TIMEOUT_SECS[_ui_prefs.timeout_idx];
  if (secs == 0) return board.isExternalPowered() ? 24UL * 60 * 60 * 1000 : 60000UL;
  return secs * 1000UL;
}

static void timeoutLabel(char* buf, uint8_t idx) {
  uint16_t secs = TIMEOUT_SECS[idx];
  if (secs == 0) strcpy(buf, "never\non USB");  // on USB power: stays on (dims after 1 min); two lines in the menu
  else if (secs < 60) sprintf(buf, "%d s", secs);
  else sprintf(buf, "%d min", secs / 60);
}
