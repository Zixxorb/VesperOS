// Vesper's logic, apart from any screen: the UI settings (SF32UIPrefs) and their saved file's
// format (/sf32_ui): every older version read as it was, then each setting checked. The board
// keeps the file and applies the settings (the theme, the battery, the brightness, the touch
// chip); the settings it doesn't have it turns off itself.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace vesper {

// the UI settings, saved in /sf32_ui (on every board)
struct SF32UIPrefs {
  uint32_t magic = 0;
  uint8_t brightness_idx = 2;  // 80%
  uint8_t timeout_idx = 0;     // 15 s
  uint8_t clock24 = 0;
  uint8_t dst_rule = 0;        // DstRule: off / US / EU
  uint8_t theme = 0;           // THEMES[] index (added later: older files are 8 bytes)
  uint8_t alerts = 1;          // message alerts: 0 all, 1 direct only, 2 off
  uint8_t sound = 1;           // chime volume: 0 off, 1 low, 2 high, 3 medium
  uint8_t bt_off = 0;          // Bluetooth turned off by the user
  uint8_t lift_wake = 1;       // motion: pick up to wake the screen
  uint8_t flip_quiet = 1;      // motion: face down = no alerts, screen off
  uint8_t steps_on = 1;        // unused (was the pedometer; kept for the file layout)
  uint8_t night_on = 0;        // night dim
  uint8_t night_from = 22;     // hour (local)
  uint8_t night_until = 7;
  uint8_t night_level = 1;     // NIGHT_LEVELS index (10 %)
  uint8_t aod = 0;             // always-on display
  uint8_t bot_on = 0;          // bot: auto-reply to 1-byte path hash messages
  uint8_t bot_dm = 1;          //   reply to direct messages
  uint8_t bot_chan = 1;        //   channel messages: 0 ignore, 1 DM the sender (if a contact), 2 reply in the channel (@[name])
  uint8_t touch_snd = 1;       // a sound on taps and swipes: 0 off, 1 click, 2 pop, 3 tick, 4 thump, 5 bubble, 6 chirp, 7 type, 8 the theme's
  uint8_t sig_interval = 1;    // signal tester: SIG_INTERVALS index (15 s)
  uint8_t sos_chan = 0xFF;     // SOS: channel index, 0xFF #emergency (SOS_CHAN_EMERGENCY)
  uint8_t mesh_time = 1;       // set the clock from mesh adverts while it isn't known
  uint8_t night_dnd = 0;       // do not disturb during the night hours (no alert chime / wake)
  uint8_t clock_face = 0;      // 0 digital, 1 analog, 2 big, 3 info
  uint16_t hidden_pages = 0;   // bit per home page (HomeScreen's order) not shown, pages 0-15 (pageHidden); the clock always is
  uint8_t power_save = 1;      // let the chip sleep while the screen is off (Settings > Sleep)
  uint8_t adv_nearby = 0;      // auto advert, zero hop: ADV_NEARBY_HOURS index (0 off)
  uint8_t adv_mesh = 0;        // auto advert, flood: ADV_MESH_HOURS index (0 off)
  uint8_t adv_page_mesh = 0;   // the Advert page's long press: 0 nearby, 1 whole mesh (flood)
  uint8_t usb_app = 0;         // the app protocol over USB too (SF32UsbInterface): PC apps, observer
  uint8_t rotation = 0;        // 0 normal, 1 upside down, 2 auto (by how it's held), 3 turned right, 4 left
  uint8_t glass = 0;           // theme style: 0 normal, 1 glass
  uint8_t glass_theme = 0;     // THEMES[] index used by the glass style (`theme`: the normal style's)
  uint8_t glass_bg = 0;        // glass background: 0 aurora, 1 dunes, 2 gradient, 3 none, 4 petals, 5 arcane
  uint8_t batt_colors = 0;     // battery icon and % in red / yellow / green by charge
  uint8_t batt_icon = 1;       // battery icon beside the %: 0 = the % only
  uint8_t batt_graph = 3;      // Battery page graph: BATT_GRAPH_HOURS index (48 h)
  uint8_t batt_warn = 3;       // low battery alert: BATT_WARN_LEVELS index (20 %)
  uint8_t chg_limit = 0;       // charge to: CHG_LIMITS index (100 %)
  uint8_t bot_max = 2;         // bot: BOT_MAX_DAY index (20 replies a day)
  uint8_t bot_repeat = 1;      //   BOT_REPEAT_H index (once a day per sender)
  uint8_t bot_gap = 0;         //   BOT_GAP_MIN index (1 min)
  uint8_t tap_wake = 0;        // taps wake the dark screen (touch keeps scanning: ~60% more drain)
  uint8_t low_power = 0;       // low power mode: 0 off, 1 on (by hand), 2 on (auto, at the battery level below)
  uint8_t lp_auto = 0;         // low power mode on by itself at LP_AUTO_LEVELS[] % (0: never)
  uint8_t glass_light = 1;     // Glass: a glint of light that follows the board's tilt (motion sensor, screen on)
  uint8_t pet_sound = 1;       // the pet chirps when petted / played with (Settings > Games)
  uint8_t resend = 0;          // channel messages with no repeat heard: RESEND_TRIES index (0 off)
  uint8_t sos_press = 1;       // a triple press of button A (the T-Deck's trackball) starts a Mesh SOS (Settings > Safety)
  uint8_t resume_idx = 3;      // Settings > Display > Resume: RESUME_SECS index (5 min)
  uint8_t wall_on = 0;         // Settings > Display > Wallpaper: the picture (glass_bg) behind the UI, either style
  uint8_t wall_match = 1;      //   Match theme: picking Sakura / Magic picks Petals / Arcane
  // (byte 59: padding. The 60 bytes above are the file until 2026-12-26: see SF32_UI_PREFS_MAGIC)
  uint16_t hidden_pages_hi = 0;  // hidden_pages for pages 16-31
  uint8_t starlit_seen = 0;      // the Starlit's tutorial was shown (0 in every file before it: shown once)
  uint8_t tour_due = 0;          // Vesper's tutorial still to show: set only on a new board (uiPrefsNewBoard)
};
// the settings file's older version (SFUK) is read by size: these must stay where they were
static_assert(offsetof(SF32UIPrefs, pet_sound) == 53 && offsetof(SF32UIPrefs, resend) == 54 && offsetof(SF32UIPrefs, resume_idx) == 56 && offsetof(SF32UIPrefs, wall_match) == 58 && offsetof(SF32UIPrefs, hidden_pages_hi) == 60 && offsetof(SF32UIPrefs, starlit_seen) == 62 && offsetof(SF32UIPrefs, tour_due) == 63 && sizeof(SF32UIPrefs) == 64, "SF32UIPrefs layout (older files: 56, 60 bytes)");


// the file's versions (each added settings; read by its size, see uiPrefsLoad)
constexpr uint32_t SF32_UI_PREFS_MAGIC_V1 = 0x53465531;  // "SFU1": up to the theme
constexpr uint32_t SF32_UI_PREFS_MAGIC_V2 = 0x53465532;  // "SFU2": + alerts, sound, bt_off
constexpr uint32_t SF32_UI_PREFS_MAGIC_V3 = 0x53465533;  // "SFU3": + lift_wake, flip_quiet
constexpr uint32_t SF32_UI_PREFS_MAGIC_V4 = 0x53465534;  // "SFU4": + steps_on
constexpr uint32_t SF32_UI_PREFS_MAGIC_V5 = 0x53465535;  // "SFU5": + night dim
constexpr uint32_t SF32_UI_PREFS_MAGIC_V6 = 0x53465536;  // "SFU6": + aod
constexpr uint32_t SF32_UI_PREFS_MAGIC_V7 = 0x53465537;  // "SFU7": + bot
constexpr uint32_t SF32_UI_PREFS_MAGIC_V8 = 0x53465538;  // "SFU8": + touch sound, signal tester, SOS channel
constexpr uint32_t SF32_UI_PREFS_MAGIC_V9 = 0x53465539;  // "SFU9": + mesh time
constexpr uint32_t SF32_UI_PREFS_MAGIC_V10 = 0x5346553A;  // "SFU:": + night do not disturb
constexpr uint32_t SF32_UI_PREFS_MAGIC_V11 = 0x5346553B;  // "SFU;": + clock face, hidden pages
constexpr uint32_t SF32_UI_PREFS_MAGIC_V12 = 0x5346553C;  // "SFU<": + power saving (sleep)
constexpr uint32_t SF32_UI_PREFS_MAGIC_V13 = 0x5346553D;  // "SFU=": + auto adverts
constexpr uint32_t SF32_UI_PREFS_MAGIC_V14 = 0x5346553E;  // "SFU>": + Advert page long press: nearby / mesh
constexpr uint32_t SF32_UI_PREFS_MAGIC_V15 = 0x5346553F;  // "SFU?": + USB app
constexpr uint32_t SF32_UI_PREFS_MAGIC_V16 = 0x53465540;  // "SFU@": + rotation
constexpr uint32_t SF32_UI_PREFS_MAGIC_V17 = 0x53465541;  // "SFUA": + glass style and its colour
constexpr uint32_t SF32_UI_PREFS_MAGIC_V18 = 0x53465542;  // "SFUB": + glass background
constexpr uint32_t SF32_UI_PREFS_MAGIC_V19 = 0x53465543;  // "SFUC": + battery colors
constexpr uint32_t SF32_UI_PREFS_MAGIC_V20 = 0x53465544;  // "SFUD": + battery icon on/off
constexpr uint32_t SF32_UI_PREFS_MAGIC_V21 = 0x53465545;  // "SFUE": + battery graph span, low alert, charge limit
constexpr uint32_t SF32_UI_PREFS_MAGIC_V22 = 0x53465546;  // "SFUF": SOS to #emergency by default (0xFF)
constexpr uint32_t SF32_UI_PREFS_MAGIC_V23 = 0x53465547;  // "SFUG": + bot limits (daily max, repeat, gap)
constexpr uint32_t SF32_UI_PREFS_MAGIC_V24 = 0x53465548;  // "SFUH": + tap to wake
constexpr uint32_t SF32_UI_PREFS_MAGIC_V25 = 0x53465549;  // "SFUI": + low power mode (on, auto level)
constexpr uint32_t SF32_UI_PREFS_MAGIC_V26 = 0x5346554A;  // "SFUJ": + Glass tilt light
constexpr uint32_t SF32_UI_PREFS_MAGIC_V27 = 0x5346554B;  // "SFUK": + pet sounds; the Games page before Power (its hide bit moved)
constexpr uint32_t SF32_UI_PREFS_MAGIC_V28 = 0x5346554C;  // "SFUL": + resend
constexpr uint32_t SF32_UI_PREFS_MAGIC_V29 = 0x5346554D;  // "SFUM": + the T-Deck's keyboard light (in what was padding: the same size)
// A new version: add the one it replaces to every "older file" check in UiPrefs.cpp (p.magic != ...) too.
// (Missed for V28 when V29 came in: V28 files were taken as ancient and several settings reset,
// fixed with V30.)
constexpr uint32_t SF32_UI_PREFS_MAGIC_V30 = 0x5346554E;  // "SFUN": that byte now: triple press = SOS (on; the keyboard light's value dropped)
constexpr uint32_t SF32_UI_PREFS_MAGIC = 0x5346554F;  // "SFUO": + screen resume (Settings > Display > Resume), wallpaper on / match theme
// "SFUO" has two sizes: 60 bytes, and 64 since 2026-12-26 (+ hidden_pages_hi). The same magic on
// purpose: the firmware before reads the first 60 bytes of either and keeps every setting when an
// update rolls back (a new magic it doesn't know would give it the defaults). So the size says
// whether the last 4 are there. Do the same for a setting that only adds bytes at the end; a new
// version is for bytes that change meaning.
constexpr int SF32_UI_PREFS_SIZE_60 = 60;

// Home pages hidden (Settings > Pages): room for this many (also PageOrder, ui_home.inc)
constexpr int UI_PAGES_MAX = 32;
inline bool pageHidden(const SF32UIPrefs& ui, int page) {
  if (page < 0 || page >= UI_PAGES_MAX) return false;
  return ((page < 16 ? ui.hidden_pages : ui.hidden_pages_hi) >> (page % 16)) & 1;
}
inline void togglePageHidden(SF32UIPrefs& ui, int page) {
  if (page < 0 || page >= UI_PAGES_MAX) return;
  uint16_t& bits = page < 16 ? ui.hidden_pages : ui.hidden_pages_hi;
  bits ^= (uint16_t)(1u << (page % 16));
}


// A board Vesper never ran on: its own first look (theme, for both styles), fewer pages (`hide`:
// a bit per page; Settings > Pages shows them) and the tutorial. Apart from the defaults above on purpose: older
// files fall back on those, and a board in use must look as it did after an update.
void uiPrefsNewBoard(SF32UIPrefs& ui, int theme, uint32_t hide);

// Settings > Display > Brightness: 0-3 one of the steps; 10-100 a percentage (the quick settings
// slider, since 2026-12-03: the same byte, so no new prefs format)
constexpr uint8_t BRIGHTNESS_STEPS[] = {25, 50, 80, 100};
constexpr int BRIGHTNESS_MIN_PCT = 10;
inline int brightnessPct(uint8_t v) { return v < sizeof(BRIGHTNESS_STEPS) ? BRIGHTNESS_STEPS[v] : v; }
// Settings > Display > Screen off after
constexpr uint16_t TIMEOUT_SECS[] = {15, 30, 60, 300, 0};  // 0 = on while on USB power (else 60 s)
// Settings > Display > Resume: woken this soon after the screen went off, it's where it was; later,
// the clock. 0: always the clock; RESUME_ALWAYS: always where it was. (Until 2026-12-10 fixed:
// 10 s on the SF32, 5 min on the T-Deck; the user chose 5 min on both, with the setting.)
constexpr uint16_t RESUME_ALWAYS = 0xFFFF;
constexpr uint16_t RESUME_SECS[] = {0, 10, 60, 300, 900, RESUME_ALWAYS};
constexpr size_t NUM_RESUME = sizeof(RESUME_SECS) / sizeof(RESUME_SECS[0]);

// the counts that come from the screens and the board
struct UiPrefsLimits {
  int themes;         // the colour themes
  int resend;         // Settings > Messages > Resend's choices
  int batt_graph;     // the Battery page's graph spans
  int sig_intervals;  // the signal tester's intervals
  int channels;       // the most channels (MAX_GROUP_CHANNELS)
};

// Reading the file: p as read (its defaults past what was read), n the bytes read (0: none).
// In two parts, as it always was: the board applies its battery and style settings between them
// (they see the settings as they are at that point).
void uiPrefsLoad(SF32UIPrefs& ui, const SF32UIPrefs& p, int n, const UiPrefsLimits& lim);
void uiPrefsFinish(SF32UIPrefs& ui, const SF32UIPrefs& p, int n, const UiPrefsLimits& lim);

}  // namespace vesper
