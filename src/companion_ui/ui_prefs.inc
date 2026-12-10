// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Time zone offset, screen resume, the UI settings file (/sf32_ui).

int32_t UITask::localOffsetSecs(uint32_t utc) const {
  int std_m = tzMins(_node_prefs->tz_offset);
  return std_m * 60 + (dstActive(_ui_prefs.dst_rule, std_m, utc) ? 3600 : 0);
}

// Settings > Display > Resume: woken this soon after the screen went off, it's where it was; later,
// the clock. 0: always the clock; RESUME_ALWAYS: always where it was. (Until 2026-12-10 fixed:
// 10 s on the SF32, 5 min on the T-Deck; the user chose 5 min on both, with the setting.)
#define RESUME_ALWAYS 0xFFFF
static const uint16_t RESUME_SECS[] = {0, 10, 60, 300, 900, RESUME_ALWAYS};
#define NUM_RESUME (sizeof(RESUME_SECS) / sizeof(RESUME_SECS[0]))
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

// ---- SF32: UI settings (own file; MeshCore's prefs have no room for them) ----

#define SF32_UI_PREFS_FILE  "/sf32_ui"
#define SF32_UI_PREFS_MAGIC_V1 0x53465531  // "SFU1": up to the theme
#define SF32_UI_PREFS_MAGIC_V2 0x53465532  // "SFU2": + alerts, sound, bt_off
#define SF32_UI_PREFS_MAGIC_V3 0x53465533  // "SFU3": + lift_wake, flip_quiet
#define SF32_UI_PREFS_MAGIC_V4 0x53465534  // "SFU4": + steps_on
#define SF32_UI_PREFS_MAGIC_V5 0x53465535  // "SFU5": + night dim
#define SF32_UI_PREFS_MAGIC_V6 0x53465536  // "SFU6": + aod
#define SF32_UI_PREFS_MAGIC_V7 0x53465537  // "SFU7": + bot
#define SF32_UI_PREFS_MAGIC_V8 0x53465538  // "SFU8": + touch sound, signal tester, SOS channel
#define SF32_UI_PREFS_MAGIC_V9 0x53465539  // "SFU9": + mesh time
#define SF32_UI_PREFS_MAGIC_V10 0x5346553A  // "SFU:": + night do not disturb
#define SF32_UI_PREFS_MAGIC_V11 0x5346553B  // "SFU;": + clock face, hidden pages
#define SF32_UI_PREFS_MAGIC_V12 0x5346553C  // "SFU<": + power saving (sleep)
#define SF32_UI_PREFS_MAGIC_V13 0x5346553D  // "SFU=": + auto adverts
#define SF32_UI_PREFS_MAGIC_V14 0x5346553E  // "SFU>": + Advert page long press: nearby / mesh
#define SF32_UI_PREFS_MAGIC_V15 0x5346553F  // "SFU?": + USB app
#define SF32_UI_PREFS_MAGIC_V16 0x53465540  // "SFU@": + rotation
#define SF32_UI_PREFS_MAGIC_V17 0x53465541  // "SFUA": + glass style and its colour
#define SF32_UI_PREFS_MAGIC_V18 0x53465542  // "SFUB": + glass background
#define SF32_UI_PREFS_MAGIC_V19 0x53465543  // "SFUC": + battery colors
#define SF32_UI_PREFS_MAGIC_V20 0x53465544  // "SFUD": + battery icon on/off
#define SF32_UI_PREFS_MAGIC_V21 0x53465545  // "SFUE": + battery graph span, low alert, charge limit
#define SF32_UI_PREFS_MAGIC_V22 0x53465546  // "SFUF": SOS to #emergency by default (0xFF)
#define SF32_UI_PREFS_MAGIC_V23 0x53465547  // "SFUG": + bot limits (daily max, repeat, gap)
#define SF32_UI_PREFS_MAGIC_V24 0x53465548  // "SFUH": + tap to wake
#define SF32_UI_PREFS_MAGIC_V25 0x53465549  // "SFUI": + low power mode (on, auto level)
#define SF32_UI_PREFS_MAGIC_V26 0x5346554A  // "SFUJ": + Glass tilt light
#define SF32_UI_PREFS_MAGIC_V27 0x5346554B  // "SFUK": + pet sounds; the Games page before Power (its hide bit moved)
#define SF32_UI_PREFS_MAGIC_V28 0x5346554C  // "SFUL": + resend
#define SF32_UI_PREFS_MAGIC_V29 0x5346554D  // "SFUM": + the T-Deck's keyboard light (in what was padding: the same size)
// A new version: add the one it replaces to every "older file" check below (p.magic != ...) too.
// (Missed for V28 when V29 came in: V28 files were taken as ancient and several settings reset,
// fixed with V30.)
#define SF32_UI_PREFS_MAGIC_V30 0x5346554E  // "SFUN": that byte now: triple press = SOS (on; the keyboard light's value dropped)
#define SF32_UI_PREFS_MAGIC     0x5346554F  // "SFUO": + screen resume (Settings > Display > Resume), wallpaper on / match theme

static const uint8_t  BRIGHTNESS_STEPS[] = {25, 50, 80, 100};
// brightness_idx: 0-3 one of the steps (Settings > Display > Brightness); 10-100 a percentage (the
// quick settings slider, since 2026-12-03: the same byte, so no new prefs format). Its percent:
#define BRIGHTNESS_MIN_PCT 10
static int brightnessPct(uint8_t v) { return v < sizeof(BRIGHTNESS_STEPS) ? BRIGHTNESS_STEPS[v] : v; }
static const uint16_t TIMEOUT_SECS[] = {15, 30, 60, 300, 0};  // 0 = on while on USB power (else 60 s)

void UITask::loadUIPrefs() {
  File f = InternalFS.open(SF32_UI_PREFS_FILE, "r");
  SF32UIPrefs p;
  int n = f ? f.read((uint8_t*)&p, sizeof(p)) : 0;
  if (n == sizeof(p) && p.magic == SF32_UI_PREFS_MAGIC) {
    _ui_prefs = p;
  } else if (n >= 56 && p.magic == SF32_UI_PREFS_MAGIC_V30) {  // up to sos_press (resume: its default)
    _ui_prefs = p;
    _ui_prefs.resume_idx = SF32UIPrefs().resume_idx;
  } else if (n >= 56 && p.magic == SF32_UI_PREFS_MAGIC_V29) {  // its last byte the dropped keyboard light
    _ui_prefs = p;
    _ui_prefs.sos_press = SF32UIPrefs().sos_press;
  } else if (n >= 55 && p.magic == SF32_UI_PREFS_MAGIC_V28) {  // up to resend (the last byte was padding: anything)
    _ui_prefs = p;
    _ui_prefs.sos_press = SF32UIPrefs().sos_press;
  } else if (n >= 54 && p.magic == SF32_UI_PREFS_MAGIC_V27) {  // up to pet_sound
    _ui_prefs = p;
    _ui_prefs.resend = SF32UIPrefs().resend;
  } else if (n >= 53 && p.magic == SF32_UI_PREFS_MAGIC_V26) {  // up to glass_light
    _ui_prefs = p;
  } else if (n >= 52 && p.magic == SF32_UI_PREFS_MAGIC_V25) {  // up to lp_auto (glass_light: its default)
    _ui_prefs = p;
  } else if (n >= 50 && p.magic == SF32_UI_PREFS_MAGIC_V24) {  // up to tap_wake
    _ui_prefs = p;
  } else if (n >= 49 && p.magic == SF32_UI_PREFS_MAGIC_V23) {  // up to bot_gap
    _ui_prefs = p;
  } else if (n >= 46 && p.magic == SF32_UI_PREFS_MAGIC_V22) {  // up to chg_limit
    _ui_prefs = p;
  } else if (n >= 46 && p.magic == SF32_UI_PREFS_MAGIC_V21) {  // same fields
    _ui_prefs = p;
  } else if (n >= 43 && p.magic == SF32_UI_PREFS_MAGIC_V20) {  // up to batt_icon
    SF32UIPrefs defaults;
    _ui_prefs = p;
    _ui_prefs.batt_graph = defaults.batt_graph;
    _ui_prefs.batt_warn = defaults.batt_warn;
    _ui_prefs.chg_limit = defaults.chg_limit;
  } else if (n >= 42 && p.magic == SF32_UI_PREFS_MAGIC_V19) {  // up to batt_colors
    _ui_prefs = p;
    _ui_prefs.batt_icon = SF32UIPrefs().batt_icon;
    _ui_prefs.batt_graph = SF32UIPrefs().batt_graph;
  } else if (n >= 41 && p.magic == SF32_UI_PREFS_MAGIC_V18) {  // up to glass_bg
    _ui_prefs = p;
    _ui_prefs.batt_colors = SF32UIPrefs().batt_colors;
    _ui_prefs.batt_icon = SF32UIPrefs().batt_icon;
  } else if (n >= 40 && p.magic == SF32_UI_PREFS_MAGIC_V17) {  // up to glass_theme
    _ui_prefs = p;
    _ui_prefs.glass_bg = SF32UIPrefs().glass_bg;
    _ui_prefs.batt_colors = SF32UIPrefs().batt_colors;
    _ui_prefs.batt_icon = SF32UIPrefs().batt_icon;
  } else if (n >= 39 && p.magic == SF32_UI_PREFS_MAGIC_V16) {  // up to rotation
    _ui_prefs = p;
    _ui_prefs.glass = SF32UIPrefs().glass;
    _ui_prefs.glass_theme = SF32UIPrefs().glass_theme;
  } else if (n >= 37 && p.magic == SF32_UI_PREFS_MAGIC_V15) {  // up to usb_app (37..39 were padding)
    _ui_prefs = p;
    _ui_prefs.rotation = SF32UIPrefs().rotation;
    _ui_prefs.glass = SF32UIPrefs().glass;
    _ui_prefs.glass_theme = SF32UIPrefs().glass_theme;
  } else if (n >= 36 && p.magic == SF32_UI_PREFS_MAGIC_V14) {  // up to adv_page_mesh
    _ui_prefs = p;
    _ui_prefs.usb_app = SF32UIPrefs().usb_app;
    _ui_prefs.rotation = SF32UIPrefs().rotation;
  } else if (n >= 36 && p.magic == SF32_UI_PREFS_MAGIC_V13) {  // up to adv_mesh
    _ui_prefs = p;
    _ui_prefs.adv_page_mesh = SF32UIPrefs().adv_page_mesh;
    _ui_prefs.usb_app = SF32UIPrefs().usb_app;
    _ui_prefs.rotation = SF32UIPrefs().rotation;
  } else if (n >= 34 && p.magic == SF32_UI_PREFS_MAGIC_V12) {  // up to power_save (the rest was padding)
    SF32UIPrefs defaults;
    _ui_prefs = p;
    _ui_prefs.adv_nearby = defaults.adv_nearby;
    _ui_prefs.adv_mesh = defaults.adv_mesh;
    _ui_prefs.adv_page_mesh = defaults.adv_page_mesh;
    _ui_prefs.usb_app = defaults.usb_app;
    _ui_prefs.rotation = defaults.rotation;
  } else if (n >= 32 && p.magic == SF32_UI_PREFS_MAGIC_V11) {  // up to hidden_pages (the rest: defaults)
    SF32UIPrefs defaults;
    _ui_prefs = p;
    _ui_prefs.power_save = defaults.power_save;
    _ui_prefs.adv_nearby = defaults.adv_nearby;
    _ui_prefs.adv_mesh = defaults.adv_mesh;
  } else if (n >= 28 && p.magic == SF32_UI_PREFS_MAGIC_V10) {  // up to night_dnd (the rest was padding)
    SF32UIPrefs defaults;
    _ui_prefs = p;
    _ui_prefs.clock_face = defaults.clock_face;
    _ui_prefs.hidden_pages = defaults.hidden_pages;
  } else if (n >= 28 && p.magic == SF32_UI_PREFS_MAGIC_V9) {  // up to mesh_time (the rest: defaults)
    _ui_prefs = p;
    _ui_prefs.night_dnd = SF32UIPrefs().night_dnd;
  } else if (n >= 27 && p.magic == SF32_UI_PREFS_MAGIC_V8) {  // up to sos_chan (the rest was padding)
    _ui_prefs = p;
    _ui_prefs.mesh_time = SF32UIPrefs().mesh_time;
    _ui_prefs.night_dnd = SF32UIPrefs().night_dnd;  // (byte 27 was padding)
  } else if (n >= 24 && p.magic == SF32_UI_PREFS_MAGIC_V7) {  // up to bot (the rest: defaults)
    _ui_prefs = p;
    _ui_prefs.touch_snd = SF32UIPrefs().touch_snd;  // (byte 23 was padding)
  } else if (n >= 20 && p.magic == SF32_UI_PREFS_MAGIC_V6) {  // up to aod (the rest was padding)
    SF32UIPrefs defaults;
    _ui_prefs = p;
    _ui_prefs.bot_on = defaults.bot_on;
    _ui_prefs.bot_dm = defaults.bot_dm;
    _ui_prefs.bot_chan = defaults.bot_chan;
  } else if (n >= 19 && p.magic == SF32_UI_PREFS_MAGIC_V5) {  // up to night dim
    uint8_t aod = _ui_prefs.aod;
    _ui_prefs = p;
    _ui_prefs.aod = aod;
  } else if (n >= 15 && p.magic == SF32_UI_PREFS_MAGIC_V4) {  // up to steps_on
    SF32UIPrefs defaults;
    _ui_prefs = p;
    _ui_prefs.night_on = defaults.night_on;
    _ui_prefs.night_from = defaults.night_from;
    _ui_prefs.night_until = defaults.night_until;
    _ui_prefs.night_level = defaults.night_level;
  } else if (n >= 14 && p.magic == SF32_UI_PREFS_MAGIC_V3) {  // up to flip_quiet
    uint32_t keep = _ui_prefs.magic;
    uint8_t steps = _ui_prefs.steps_on;
    _ui_prefs = p;
    _ui_prefs.magic = keep;
    _ui_prefs.steps_on = steps;
    _ui_prefs.night_on = SF32UIPrefs().night_on;  // (byte 15 was padding)
  } else if (n >= 12 && p.magic == SF32_UI_PREFS_MAGIC_V2) {  // up to bt_off: keep it all
    _ui_prefs.brightness_idx = p.brightness_idx;
    _ui_prefs.timeout_idx = p.timeout_idx;
    _ui_prefs.clock24 = p.clock24;
    _ui_prefs.dst_rule = p.dst_rule;
    _ui_prefs.theme = p.theme;
    _ui_prefs.alerts = p.alerts;
    _ui_prefs.sound = p.sound;
    _ui_prefs.bt_off = p.bt_off;
  } else if (n >= 9 && p.magic == SF32_UI_PREFS_MAGIC_V1) {  // older file: keep what it had
    _ui_prefs.brightness_idx = p.brightness_idx;
    _ui_prefs.timeout_idx = p.timeout_idx;
    _ui_prefs.clock24 = p.clock24;
    _ui_prefs.dst_rule = p.dst_rule;
    _ui_prefs.theme = p.theme;
  }
  // older files: SOS went to the first channel (usually Public) unless chosen: now #emergency
  if (n > 0 && p.magic != SF32_UI_PREFS_MAGIC && p.magic != SF32_UI_PREFS_MAGIC_V30 && p.magic != SF32_UI_PREFS_MAGIC_V29 && p.magic != SF32_UI_PREFS_MAGIC_V28 && p.magic != SF32_UI_PREFS_MAGIC_V27 && p.magic != SF32_UI_PREFS_MAGIC_V24 && p.magic != SF32_UI_PREFS_MAGIC_V25 && p.magic != SF32_UI_PREFS_MAGIC_V26 && p.magic != SF32_UI_PREFS_MAGIC_V23 && p.magic != SF32_UI_PREFS_MAGIC_V22 && _ui_prefs.sos_chan == 0)
    _ui_prefs.sos_chan = 0xFF;
  if (n > 0 && p.magic != SF32_UI_PREFS_MAGIC && p.magic != SF32_UI_PREFS_MAGIC_V30 && p.magic != SF32_UI_PREFS_MAGIC_V29 && p.magic != SF32_UI_PREFS_MAGIC_V28 && p.magic != SF32_UI_PREFS_MAGIC_V27 && p.magic != SF32_UI_PREFS_MAGIC_V25 && p.magic != SF32_UI_PREFS_MAGIC_V26) {  // older: their bytes were padding
    _ui_prefs.low_power = 0;
    _ui_prefs.lp_auto = 0;
  }
  if (n > 0 && p.magic != SF32_UI_PREFS_MAGIC && p.magic != SF32_UI_PREFS_MAGIC_V30 && p.magic != SF32_UI_PREFS_MAGIC_V29 && p.magic != SF32_UI_PREFS_MAGIC_V28 && p.magic != SF32_UI_PREFS_MAGIC_V27 && p.magic != SF32_UI_PREFS_MAGIC_V24 && p.magic != SF32_UI_PREFS_MAGIC_V25 && p.magic != SF32_UI_PREFS_MAGIC_V26) _ui_prefs.tap_wake = 0;  // older: its byte was padding
  if (n > 0 && p.magic != SF32_UI_PREFS_MAGIC && p.magic != SF32_UI_PREFS_MAGIC_V30 && p.magic != SF32_UI_PREFS_MAGIC_V29 && p.magic != SF32_UI_PREFS_MAGIC_V28 && p.magic != SF32_UI_PREFS_MAGIC_V27 && p.magic != SF32_UI_PREFS_MAGIC_V24 && p.magic != SF32_UI_PREFS_MAGIC_V25 && p.magic != SF32_UI_PREFS_MAGIC_V26 && p.magic != SF32_UI_PREFS_MAGIC_V23) {  // older: no bot limits (their bytes were padding)
    SF32UIPrefs defaults;
    _ui_prefs.bot_max = defaults.bot_max;
    _ui_prefs.bot_repeat = defaults.bot_repeat;
    _ui_prefs.bot_gap = defaults.bot_gap;
  }
  if (n > 0 && p.magic != SF32_UI_PREFS_MAGIC && p.magic != SF32_UI_PREFS_MAGIC_V30 && p.magic != SF32_UI_PREFS_MAGIC_V29 && p.magic != SF32_UI_PREFS_MAGIC_V28 && p.magic != SF32_UI_PREFS_MAGIC_V27 && p.magic != SF32_UI_PREFS_MAGIC_V21 && p.magic != SF32_UI_PREFS_MAGIC_V22 && p.magic != SF32_UI_PREFS_MAGIC_V23 && p.magic != SF32_UI_PREFS_MAGIC_V24 && p.magic != SF32_UI_PREFS_MAGIC_V25 && p.magic != SF32_UI_PREFS_MAGIC_V26) {  // older: these didn't exist (their bytes may be padding)
    SF32UIPrefs defaults;
    _ui_prefs.batt_graph = defaults.batt_graph;
    _ui_prefs.batt_warn = defaults.batt_warn;
    _ui_prefs.chg_limit = defaults.chg_limit;
  }
  if (_ui_prefs.theme >= NUM_THEMES) _ui_prefs.theme = 0;
  if (_ui_prefs.glass_theme >= NUM_THEMES) _ui_prefs.glass_theme = 0;
  _ui_prefs.glass = _ui_prefs.glass ? 1 : 0;
  if (_ui_prefs.glass_bg >= 6) _ui_prefs.glass_bg = 0;
  _ui_prefs.batt_colors = _ui_prefs.batt_colors ? 1 : 0;
  _ui_prefs.batt_icon = _ui_prefs.batt_icon ? 1 : 0;
  _ui_prefs.tap_wake = _ui_prefs.tap_wake ? 1 : 0;
  if (_ui_prefs.low_power > 2) _ui_prefs.low_power = 0;
  if (_ui_prefs.lp_auto >= NUM_LP_AUTO) _ui_prefs.lp_auto = 0;
  _ui_prefs.glass_light = _ui_prefs.glass_light ? 1 : 0;
  if (n > 0 && p.magic != SF32_UI_PREFS_MAGIC && p.magic != SF32_UI_PREFS_MAGIC_V30 && p.magic != SF32_UI_PREFS_MAGIC_V29 && p.magic != SF32_UI_PREFS_MAGIC_V28 && p.magic != SF32_UI_PREFS_MAGIC_V27) {
    _ui_prefs.pet_sound = SF32UIPrefs().pet_sound;  // older: its byte was padding
    _ui_prefs.resend = SF32UIPrefs().resend;        // (and so was resend's)
    // the Games page went in before Power: Power's hide bit moves up one (Games starts shown)
    const uint16_t power_bit = 1u << 12;
    if (_ui_prefs.hidden_pages & power_bit) _ui_prefs.hidden_pages = (_ui_prefs.hidden_pages & ~power_bit) | (power_bit << 1);
  }
  _ui_prefs.pet_sound = _ui_prefs.pet_sound ? 1 : 0;
  if (_ui_prefs.resend >= NUM_RESEND) _ui_prefs.resend = 0;
  touch_input.setTapWake(_ui_prefs.tap_wake);
  if (_ui_prefs.batt_graph >= NUM_BATT_GRAPH) _ui_prefs.batt_graph = SF32UIPrefs().batt_graph;
  if (_ui_prefs.batt_warn >= NUM_BATT_WARN) _ui_prefs.batt_warn = SF32UIPrefs().batt_warn;
  if (_ui_prefs.chg_limit >= NUM_CHG_LIMITS) _ui_prefs.chg_limit = 0;
  if (_ui_prefs.sos_press > 1) _ui_prefs.sos_press = SF32UIPrefs().sos_press;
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
  if (_ui_prefs.brightness_idx >= sizeof(BRIGHTNESS_STEPS) &&
      (_ui_prefs.brightness_idx < BRIGHTNESS_MIN_PCT || _ui_prefs.brightness_idx > 100)) _ui_prefs.brightness_idx = 2;
  if (_ui_prefs.timeout_idx >= sizeof(TIMEOUT_SECS) / sizeof(TIMEOUT_SECS[0])) _ui_prefs.timeout_idx = 0;
  if (_ui_prefs.resume_idx >= NUM_RESUME) _ui_prefs.resume_idx = SF32UIPrefs().resume_idx;
  if (n > 0 && p.magic != SF32_UI_PREFS_MAGIC) {
    // before Settings > Display > Wallpaper (2026-12-10): a picture showed only in Glass, and
    // "None" (3) was one of the pictures: on where it showed, the picture kept (None: Aurora)
    _ui_prefs.wall_on = _ui_prefs.glass && _ui_prefs.glass_bg != 3 && _ui_prefs.glass_bg < 6;
    _ui_prefs.wall_match = SF32UIPrefs().wall_match;
  }
  if (_ui_prefs.glass_bg == 3 || _ui_prefs.glass_bg >= 6) _ui_prefs.glass_bg = 0;  // (no "None" picture now: the switch)
  _ui_prefs.wall_on = _ui_prefs.wall_on ? 1 : 0;
  _ui_prefs.wall_match = _ui_prefs.wall_match ? 1 : 0;
  if (_ui_prefs.bot_chan > 2) _ui_prefs.bot_chan = 1;
  if (_ui_prefs.touch_snd > 8) _ui_prefs.touch_snd = 1;  // (0 off, 1..7 a style, 8 the theme's)
  if (_ui_prefs.sig_interval >= NUM_SIG_INTERVALS) _ui_prefs.sig_interval = 1;
  if (_ui_prefs.sos_chan >= MAX_GROUP_CHANNELS && _ui_prefs.sos_chan != 0xFF) _ui_prefs.sos_chan = 0xFF;
  if (_ui_prefs.dst_rule >= DST_RULES) _ui_prefs.dst_rule = DST_OFF;
  if (_ui_prefs.rotation > 4) _ui_prefs.rotation = 0;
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
