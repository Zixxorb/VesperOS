#include "UiPrefs.h"

#include "Battery.h"       // NUM_CHG_LIMITS
#include "BatteryWatch.h"  // NUM_BATT_WARN, NUM_LP_AUTO
#include "TimeRules.h"     // DST_RULES

namespace vesper {

void uiPrefsLoad(SF32UIPrefs& ui, const SF32UIPrefs& p, int n, const UiPrefsLimits& lim) {
  if (n >= SF32_UI_PREFS_SIZE_60 && p.magic == SF32_UI_PREFS_MAGIC) {  // (60 bytes or 64: the last 4 below)
    ui = p;
  } else if (n >= 56 && p.magic == SF32_UI_PREFS_MAGIC_V30) {  // up to sos_press (resume: its default)
    ui = p;
    ui.resume_idx = SF32UIPrefs().resume_idx;
  } else if (n >= 56 && p.magic == SF32_UI_PREFS_MAGIC_V29) {  // its last byte the dropped keyboard light
    ui = p;
    ui.sos_press = SF32UIPrefs().sos_press;
  } else if (n >= 55 && p.magic == SF32_UI_PREFS_MAGIC_V28) {  // up to resend (the last byte was padding: anything)
    ui = p;
    ui.sos_press = SF32UIPrefs().sos_press;
  } else if (n >= 54 && p.magic == SF32_UI_PREFS_MAGIC_V27) {  // up to pet_sound
    ui = p;
    ui.resend = SF32UIPrefs().resend;
  } else if (n >= 53 && p.magic == SF32_UI_PREFS_MAGIC_V26) {  // up to glass_light
    ui = p;
  } else if (n >= 52 && p.magic == SF32_UI_PREFS_MAGIC_V25) {  // up to lp_auto (glass_light: its default)
    ui = p;
  } else if (n >= 50 && p.magic == SF32_UI_PREFS_MAGIC_V24) {  // up to tap_wake
    ui = p;
  } else if (n >= 49 && p.magic == SF32_UI_PREFS_MAGIC_V23) {  // up to bot_gap
    ui = p;
  } else if (n >= 46 && p.magic == SF32_UI_PREFS_MAGIC_V22) {  // up to chg_limit
    ui = p;
  } else if (n >= 46 && p.magic == SF32_UI_PREFS_MAGIC_V21) {  // same fields
    ui = p;
  } else if (n >= 43 && p.magic == SF32_UI_PREFS_MAGIC_V20) {  // up to batt_icon
    SF32UIPrefs defaults;
    ui = p;
    ui.batt_graph = defaults.batt_graph;
    ui.batt_warn = defaults.batt_warn;
    ui.chg_limit = defaults.chg_limit;
  } else if (n >= 42 && p.magic == SF32_UI_PREFS_MAGIC_V19) {  // up to batt_colors
    ui = p;
    ui.batt_icon = SF32UIPrefs().batt_icon;
    ui.batt_graph = SF32UIPrefs().batt_graph;
  } else if (n >= 41 && p.magic == SF32_UI_PREFS_MAGIC_V18) {  // up to glass_bg
    ui = p;
    ui.batt_colors = SF32UIPrefs().batt_colors;
    ui.batt_icon = SF32UIPrefs().batt_icon;
  } else if (n >= 40 && p.magic == SF32_UI_PREFS_MAGIC_V17) {  // up to glass_theme
    ui = p;
    ui.glass_bg = SF32UIPrefs().glass_bg;
    ui.batt_colors = SF32UIPrefs().batt_colors;
    ui.batt_icon = SF32UIPrefs().batt_icon;
  } else if (n >= 39 && p.magic == SF32_UI_PREFS_MAGIC_V16) {  // up to rotation
    ui = p;
    ui.glass = SF32UIPrefs().glass;
    ui.glass_theme = SF32UIPrefs().glass_theme;
  } else if (n >= 37 && p.magic == SF32_UI_PREFS_MAGIC_V15) {  // up to usb_app (37..39 were padding)
    ui = p;
    ui.rotation = SF32UIPrefs().rotation;
    ui.glass = SF32UIPrefs().glass;
    ui.glass_theme = SF32UIPrefs().glass_theme;
  } else if (n >= 36 && p.magic == SF32_UI_PREFS_MAGIC_V14) {  // up to adv_page_mesh
    ui = p;
    ui.usb_app = SF32UIPrefs().usb_app;
    ui.rotation = SF32UIPrefs().rotation;
  } else if (n >= 36 && p.magic == SF32_UI_PREFS_MAGIC_V13) {  // up to adv_mesh
    ui = p;
    ui.adv_page_mesh = SF32UIPrefs().adv_page_mesh;
    ui.usb_app = SF32UIPrefs().usb_app;
    ui.rotation = SF32UIPrefs().rotation;
  } else if (n >= 34 && p.magic == SF32_UI_PREFS_MAGIC_V12) {  // up to power_save (the rest was padding)
    SF32UIPrefs defaults;
    ui = p;
    ui.adv_nearby = defaults.adv_nearby;
    ui.adv_mesh = defaults.adv_mesh;
    ui.adv_page_mesh = defaults.adv_page_mesh;
    ui.usb_app = defaults.usb_app;
    ui.rotation = defaults.rotation;
  } else if (n >= 32 && p.magic == SF32_UI_PREFS_MAGIC_V11) {  // up to hidden_pages (the rest: defaults)
    SF32UIPrefs defaults;
    ui = p;
    ui.power_save = defaults.power_save;
    ui.adv_nearby = defaults.adv_nearby;
    ui.adv_mesh = defaults.adv_mesh;
  } else if (n >= 28 && p.magic == SF32_UI_PREFS_MAGIC_V10) {  // up to night_dnd (the rest was padding)
    SF32UIPrefs defaults;
    ui = p;
    ui.clock_face = defaults.clock_face;
    ui.hidden_pages = defaults.hidden_pages;
  } else if (n >= 28 && p.magic == SF32_UI_PREFS_MAGIC_V9) {  // up to mesh_time (the rest: defaults)
    ui = p;
    ui.night_dnd = SF32UIPrefs().night_dnd;
  } else if (n >= 27 && p.magic == SF32_UI_PREFS_MAGIC_V8) {  // up to sos_chan (the rest was padding)
    ui = p;
    ui.mesh_time = SF32UIPrefs().mesh_time;
    ui.night_dnd = SF32UIPrefs().night_dnd;  // (byte 27 was padding)
  } else if (n >= 24 && p.magic == SF32_UI_PREFS_MAGIC_V7) {  // up to bot (the rest: defaults)
    ui = p;
    ui.touch_snd = SF32UIPrefs().touch_snd;  // (byte 23 was padding)
  } else if (n >= 20 && p.magic == SF32_UI_PREFS_MAGIC_V6) {  // up to aod (the rest was padding)
    SF32UIPrefs defaults;
    ui = p;
    ui.bot_on = defaults.bot_on;
    ui.bot_dm = defaults.bot_dm;
    ui.bot_chan = defaults.bot_chan;
  } else if (n >= 19 && p.magic == SF32_UI_PREFS_MAGIC_V5) {  // up to night dim
    uint8_t aod = ui.aod;
    ui = p;
    ui.aod = aod;
  } else if (n >= 15 && p.magic == SF32_UI_PREFS_MAGIC_V4) {  // up to steps_on
    SF32UIPrefs defaults;
    ui = p;
    ui.night_on = defaults.night_on;
    ui.night_from = defaults.night_from;
    ui.night_until = defaults.night_until;
    ui.night_level = defaults.night_level;
  } else if (n >= 14 && p.magic == SF32_UI_PREFS_MAGIC_V3) {  // up to flip_quiet
    uint32_t keep = ui.magic;
    uint8_t steps = ui.steps_on;
    ui = p;
    ui.magic = keep;
    ui.steps_on = steps;
    ui.night_on = SF32UIPrefs().night_on;  // (byte 15 was padding)
  } else if (n >= 12 && p.magic == SF32_UI_PREFS_MAGIC_V2) {  // up to bt_off: keep it all
    ui.brightness_idx = p.brightness_idx;
    ui.timeout_idx = p.timeout_idx;
    ui.clock24 = p.clock24;
    ui.dst_rule = p.dst_rule;
    ui.theme = p.theme;
    ui.alerts = p.alerts;
    ui.sound = p.sound;
    ui.bt_off = p.bt_off;
  } else if (n >= 9 && p.magic == SF32_UI_PREFS_MAGIC_V1) {  // older file: keep what it had
    ui.brightness_idx = p.brightness_idx;
    ui.timeout_idx = p.timeout_idx;
    ui.clock24 = p.clock24;
    ui.dst_rule = p.dst_rule;
    ui.theme = p.theme;
  }
  // pages 16 and up, the tutorial seen: only in a whole file of the current size
  if (n > 0 && (p.magic != SF32_UI_PREFS_MAGIC || n < (int)sizeof(p))) {
    ui.hidden_pages_hi = SF32UIPrefs().hidden_pages_hi;
    ui.starlit_seen = SF32UIPrefs().starlit_seen;
    ui.tour_due = SF32UIPrefs().tour_due;
  }
  // older files: SOS went to the first channel (usually Public) unless chosen: now #emergency
  if (n > 0 && p.magic != SF32_UI_PREFS_MAGIC && p.magic != SF32_UI_PREFS_MAGIC_V30 && p.magic != SF32_UI_PREFS_MAGIC_V29 && p.magic != SF32_UI_PREFS_MAGIC_V28 && p.magic != SF32_UI_PREFS_MAGIC_V27 && p.magic != SF32_UI_PREFS_MAGIC_V24 && p.magic != SF32_UI_PREFS_MAGIC_V25 && p.magic != SF32_UI_PREFS_MAGIC_V26 && p.magic != SF32_UI_PREFS_MAGIC_V23 && p.magic != SF32_UI_PREFS_MAGIC_V22 && ui.sos_chan == 0)
    ui.sos_chan = 0xFF;
  if (n > 0 && p.magic != SF32_UI_PREFS_MAGIC && p.magic != SF32_UI_PREFS_MAGIC_V30 && p.magic != SF32_UI_PREFS_MAGIC_V29 && p.magic != SF32_UI_PREFS_MAGIC_V28 && p.magic != SF32_UI_PREFS_MAGIC_V27 && p.magic != SF32_UI_PREFS_MAGIC_V25 && p.magic != SF32_UI_PREFS_MAGIC_V26) {  // older: their bytes were padding
    ui.low_power = 0;
    ui.lp_auto = 0;
  }
  if (n > 0 && p.magic != SF32_UI_PREFS_MAGIC && p.magic != SF32_UI_PREFS_MAGIC_V30 && p.magic != SF32_UI_PREFS_MAGIC_V29 && p.magic != SF32_UI_PREFS_MAGIC_V28 && p.magic != SF32_UI_PREFS_MAGIC_V27 && p.magic != SF32_UI_PREFS_MAGIC_V24 && p.magic != SF32_UI_PREFS_MAGIC_V25 && p.magic != SF32_UI_PREFS_MAGIC_V26) ui.tap_wake = 0;  // older: its byte was padding
  if (n > 0 && p.magic != SF32_UI_PREFS_MAGIC && p.magic != SF32_UI_PREFS_MAGIC_V30 && p.magic != SF32_UI_PREFS_MAGIC_V29 && p.magic != SF32_UI_PREFS_MAGIC_V28 && p.magic != SF32_UI_PREFS_MAGIC_V27 && p.magic != SF32_UI_PREFS_MAGIC_V24 && p.magic != SF32_UI_PREFS_MAGIC_V25 && p.magic != SF32_UI_PREFS_MAGIC_V26 && p.magic != SF32_UI_PREFS_MAGIC_V23) {  // older: no bot limits (their bytes were padding)
    SF32UIPrefs defaults;
    ui.bot_max = defaults.bot_max;
    ui.bot_repeat = defaults.bot_repeat;
    ui.bot_gap = defaults.bot_gap;
  }
  if (n > 0 && p.magic != SF32_UI_PREFS_MAGIC && p.magic != SF32_UI_PREFS_MAGIC_V30 && p.magic != SF32_UI_PREFS_MAGIC_V29 && p.magic != SF32_UI_PREFS_MAGIC_V28 && p.magic != SF32_UI_PREFS_MAGIC_V27 && p.magic != SF32_UI_PREFS_MAGIC_V21 && p.magic != SF32_UI_PREFS_MAGIC_V22 && p.magic != SF32_UI_PREFS_MAGIC_V23 && p.magic != SF32_UI_PREFS_MAGIC_V24 && p.magic != SF32_UI_PREFS_MAGIC_V25 && p.magic != SF32_UI_PREFS_MAGIC_V26) {  // older: these didn't exist (their bytes may be padding)
    SF32UIPrefs defaults;
    ui.batt_graph = defaults.batt_graph;
    ui.batt_warn = defaults.batt_warn;
    ui.chg_limit = defaults.chg_limit;
  }
  if (ui.theme >= lim.themes) ui.theme = 0;
  if (ui.glass_theme >= lim.themes) ui.glass_theme = 0;
  ui.glass = ui.glass ? 1 : 0;
  if (ui.glass_bg >= 6) ui.glass_bg = 0;
  ui.batt_colors = ui.batt_colors ? 1 : 0;
  ui.batt_icon = ui.batt_icon ? 1 : 0;
  ui.tap_wake = ui.tap_wake ? 1 : 0;
  if (ui.low_power > 2) ui.low_power = 0;
  if (ui.lp_auto >= NUM_LP_AUTO) ui.lp_auto = 0;
  ui.glass_light = ui.glass_light ? 1 : 0;
  if (n > 0 && p.magic != SF32_UI_PREFS_MAGIC && p.magic != SF32_UI_PREFS_MAGIC_V30 && p.magic != SF32_UI_PREFS_MAGIC_V29 && p.magic != SF32_UI_PREFS_MAGIC_V28 && p.magic != SF32_UI_PREFS_MAGIC_V27) {
    ui.pet_sound = SF32UIPrefs().pet_sound;  // older: its byte was padding
    ui.resend = SF32UIPrefs().resend;        // (and so was resend's)
    // the Games page went in before Power: Power's hide bit moves up one (Games starts shown)
    const uint16_t power_bit = 1u << 12;
    if (ui.hidden_pages & power_bit) ui.hidden_pages = (ui.hidden_pages & ~power_bit) | (power_bit << 1);
  }
  ui.pet_sound = ui.pet_sound ? 1 : 0;
  ui.starlit_seen = ui.starlit_seen ? 1 : 0;
  ui.tour_due = ui.tour_due ? 1 : 0;
  if (ui.resend >= lim.resend) ui.resend = 0;
  if (ui.batt_graph >= lim.batt_graph) ui.batt_graph = SF32UIPrefs().batt_graph;
  if (ui.batt_warn >= NUM_BATT_WARN) ui.batt_warn = SF32UIPrefs().batt_warn;
  if (ui.chg_limit >= NUM_CHG_LIMITS) ui.chg_limit = 0;
  // the SOS triple press came in V30: an older file's byte there was padding or the keyboard
  // light, never this (2026-12-20: a V27 file of 56 bytes gave it its padding, usually off)
  if (n > 0 && p.magic != SF32_UI_PREFS_MAGIC && p.magic != SF32_UI_PREFS_MAGIC_V30) ui.sos_press = SF32UIPrefs().sos_press;
  if (ui.sos_press > 1) ui.sos_press = SF32UIPrefs().sos_press;
}

void uiPrefsNewBoard(SF32UIPrefs& ui, int theme, uint32_t hide) {
  ui.theme = ui.glass_theme = (uint8_t)theme;
  hide &= ~1u;  // (the clock is always there)
  ui.hidden_pages = (uint16_t)hide;
  ui.hidden_pages_hi = (uint16_t)(hide >> 16);
  ui.tour_due = 1;
}

void uiPrefsFinish(SF32UIPrefs& ui, const SF32UIPrefs& p, int n, const UiPrefsLimits& lim) {
  if (ui.brightness_idx >= sizeof(BRIGHTNESS_STEPS) &&
      (ui.brightness_idx < BRIGHTNESS_MIN_PCT || ui.brightness_idx > 100)) ui.brightness_idx = 2;
  if (ui.timeout_idx >= sizeof(TIMEOUT_SECS) / sizeof(TIMEOUT_SECS[0])) ui.timeout_idx = 0;
  if (ui.resume_idx >= NUM_RESUME) ui.resume_idx = SF32UIPrefs().resume_idx;
  if (n > 0 && p.magic != SF32_UI_PREFS_MAGIC) {
    // before Settings > Display > Wallpaper (2026-12-10): a picture showed only in Glass, and
    // "None" (3) was one of the pictures: on where it showed, the picture kept (None: Aurora)
    ui.wall_on = ui.glass && ui.glass_bg != 3 && ui.glass_bg < 6;
    ui.wall_match = SF32UIPrefs().wall_match;
  }
  if (ui.glass_bg == 3 || ui.glass_bg >= 6) ui.glass_bg = 0;  // (no "None" picture now: the switch)
  ui.wall_on = ui.wall_on ? 1 : 0;
  ui.wall_match = ui.wall_match ? 1 : 0;
  if (ui.bot_chan > 2) ui.bot_chan = 1;
  if (ui.touch_snd > 8) ui.touch_snd = 1;  // (0 off, 1..7 a style, 8 the theme's)
  if (ui.sig_interval >= lim.sig_intervals) ui.sig_interval = 1;
  if (ui.sos_chan >= lim.channels && ui.sos_chan != 0xFF) ui.sos_chan = 0xFF;
  if (ui.dst_rule >= DST_RULES) ui.dst_rule = DST_OFF;
  if (ui.rotation > 4) ui.rotation = 0;
}

}  // namespace vesper
