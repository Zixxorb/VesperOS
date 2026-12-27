// src/vesper/UiPrefs: the UI settings file (/sf32_ui): each older version read as it was, then
// each setting checked.
#include "check.h"

#include <initializer_list>
#include "UiPrefs.h"

#include "BatteryWatch.h"
#include "TimeRules.h"

using namespace vesper;

static const UiPrefsLimits LIM = {9, 4, 4, 4, 40};

// read a file of these bytes as the board does: the defaults past what was read
static void readFile(SF32UIPrefs& ui, const uint8_t* bytes, int len, SF32UIPrefs* mid = nullptr) {
  SF32UIPrefs p;
  memcpy(&p, bytes, len);
  uiPrefsLoad(ui, p, len, LIM);
  if (mid) *mid = ui;
  uiPrefsFinish(ui, p, len, LIM);
}
static int fileOf(uint8_t* out, uint32_t magic, const SF32UIPrefs& from, int len) {
  memcpy(out, &from, sizeof(from));
  memcpy(out, &magic, 4);
  return len;
}

TEST(ui_prefs_layout) {
  CHECK_EQ((int)sizeof(SF32UIPrefs), 64);  // (60 until 2026-12-26: the firmware before reads the first 60)
  CHECK_EQ((int)offsetof(SF32UIPrefs, hidden_pages), 30);  // (byte 29: padding)
  CHECK_EQ((int)offsetof(SF32UIPrefs, pet_sound), 53);
  CHECK_EQ((int)offsetof(SF32UIPrefs, sos_press), 55);
  CHECK_EQ((int)offsetof(SF32UIPrefs, wall_match), 58);
  CHECK_EQ((int)offsetof(SF32UIPrefs, hidden_pages_hi), 60);
  CHECK_EQ(SF32_UI_PREFS_MAGIC, 0x5346554Fu);  // "SFUO"
  CHECK_EQ(SF32_UI_PREFS_MAGIC_V1, 0x53465531u);
  CHECK_EQ(SF32_UI_PREFS_MAGIC_V30, 0x5346554Eu);
  SF32UIPrefs d;
  CHECK_EQ(d.brightness_idx, 2);
  CHECK_EQ(d.sos_chan, 0xFF);  // #emergency
  CHECK_EQ(d.resume_idx, 3);   // 5 min
  CHECK_EQ(RESUME_SECS[d.resume_idx], 300);
  CHECK_EQ(brightnessPct(1), 50);
  CHECK_EQ(brightnessPct(45), 45);
  CHECK_EQ((int)NUM_RESUME, 6);
}

TEST(ui_prefs_current) {
  // the current file: kept as it is
  SF32UIPrefs s;
  s.theme = 4;
  s.clock24 = 1;
  s.hidden_pages = 0x1234;
  s.sos_chan = 2;
  s.wall_on = 1;
  s.glass = 1;
  s.glass_bg = 4;
  s.batt_warn = 1;
  s.low_power = 2;
  s.lp_auto = 3;
  uint8_t f[sizeof(SF32UIPrefs)];
  int n = fileOf(f, SF32_UI_PREFS_MAGIC, s, 60);
  SF32UIPrefs ui;
  readFile(ui, f, n);
  CHECK_EQ(ui.theme, 4);
  CHECK_EQ(ui.clock24, 1);
  CHECK_EQ(ui.hidden_pages, 0x1234);
  CHECK_EQ(ui.sos_chan, 2);
  CHECK_EQ(ui.wall_on, 1);
  CHECK_EQ(ui.glass_bg, 4);
  CHECK_EQ(ui.batt_warn, 1);
  CHECK_EQ(ui.low_power, 2);
  CHECK_EQ(ui.lp_auto, 3);
  // no file: the defaults
  SF32UIPrefs none;
  readFile(none, f, 0);
  SF32UIPrefs defaults;
  CHECK(memcmp(&none.brightness_idx, &defaults.brightness_idx, 25) == 0);
  // one byte short, or not ours: nothing read (the defaults)
  SF32UIPrefs shrt;
  readFile(shrt, f, 59);
  CHECK_EQ(shrt.theme, 0);
  f[3] ^= 0x80;  // (not "SFU.")
  SF32UIPrefs bad;
  readFile(bad, f, 60);
  CHECK_EQ(bad.theme, 0);
}

// a file as the firmware before the second hidden-pages field wrote it (2026-12-10 .. 12-26): 60
// bytes, "SFUO". Every byte of it comes back
TEST(ui_prefs_60_bytes) {
  uint8_t f[60];
  for (int i = 0; i < 60; i++) f[i] = 1;  // (1: in range for every setting)
  const uint32_t magic = 0x5346554F;
  memcpy(f, &magic, 4);
  f[4] = 45;                // brightness: a percentage
  f[30] = 0x34;             // hidden_pages: all 16 bits
  f[31] = 0xD2;
  SF32UIPrefs ui;
  readFile(ui, f, 60);
  uint8_t b[60];
  memcpy(b, &ui, 60);
  for (int i = 0; i < 59; i++) CHECK_EQ(b[i], f[i]);  // (59: padding)
  CHECK_EQ(ui.hidden_pages, 0xD234);
}

// pages 16 and up (hidden_pages_hi): hidden one by one, saved, read back
TEST(ui_prefs_pages) {
  CHECK_EQ(UI_PAGES_MAX, 32);
  SF32UIPrefs s;
  for (int p = 0; p < UI_PAGES_MAX; p++) CHECK(!pageHidden(s, p));
  for (int p = 0; p < UI_PAGES_MAX; p++) {
    SF32UIPrefs one;
    togglePageHidden(one, p);
    for (int q = 0; q < UI_PAGES_MAX; q++) CHECK_EQ(pageHidden(one, q), q == p);
    CHECK_EQ(one.hidden_pages, p < 16 ? 1u << p : 0);  // (the first 16: where they always were)
    uint8_t f[sizeof(SF32UIPrefs)];
    SF32UIPrefs ui;
    readFile(ui, f, fileOf(f, SF32_UI_PREFS_MAGIC, one, sizeof(one)));
    for (int q = 0; q < UI_PAGES_MAX; q++) CHECK_EQ(pageHidden(ui, q), q == p);
    togglePageHidden(ui, p);  // and shown again
    CHECK_EQ(ui.hidden_pages, 0);
    CHECK_EQ(ui.hidden_pages_hi, 0);
  }
  // no such page: not hidden, nothing changed
  s.hidden_pages = s.hidden_pages_hi = 0xFFFF;
  CHECK(!pageHidden(s, -1));
  CHECK(!pageHidden(s, UI_PAGES_MAX));
  togglePageHidden(s, -1);
  togglePageHidden(s, UI_PAGES_MAX);
  CHECK_EQ(s.hidden_pages, 0xFFFF);
  CHECK_EQ(s.hidden_pages_hi, 0xFFFF);
  // the firmware before reads 60 bytes and knows "SFUO": the same settings, up to page 15
  uint8_t f[sizeof(SF32UIPrefs)];
  s.theme = 5;
  fileOf(f, SF32_UI_PREFS_MAGIC, s, sizeof(s));
  SF32UIPrefs ui;
  readFile(ui, f, 60);
  CHECK_EQ(ui.theme, 5);
  CHECK_EQ(ui.hidden_pages, 0xFFFF);
  CHECK_EQ(ui.hidden_pages_hi, 0);
  // cut short after byte 60: as 60 bytes; before it: not read
  for (int n = 57; n < (int)sizeof(SF32UIPrefs); n++) {
    SF32UIPrefs c;
    readFile(c, f, n);
    CHECK_EQ(c.theme, n >= 60 ? 5 : 0);
    CHECK_EQ(c.hidden_pages_hi, 0);
  }
  // an older version never has them, whatever is there
  for (uint32_t m = SF32_UI_PREFS_MAGIC_V1; m < SF32_UI_PREFS_MAGIC; m++) {
    SF32UIPrefs o;
    readFile(o, f, fileOf(f, m, s, sizeof(s)));
    CHECK_EQ(o.theme, 5);
    CHECK_EQ(o.hidden_pages_hi, 0);
  }
  // no file: as they were
  SF32UIPrefs kept;
  togglePageHidden(kept, 20);
  readFile(kept, f, 0);
  CHECK(pageHidden(kept, 20));
}

// the Starlit's tutorial seen (byte 62): kept by a whole file, 0 (shown once) from any file before it
TEST(ui_prefs_starlit_seen) {
  CHECK_EQ((int)offsetof(SF32UIPrefs, starlit_seen), 62);
  uint8_t f[sizeof(SF32UIPrefs)];
  for (int v = 0; v < 256; v++) {
    SF32UIPrefs s, ui;
    s.theme = 5;
    s.starlit_seen = v;
    readFile(ui, f, fileOf(f, SF32_UI_PREFS_MAGIC, s, sizeof(s)));
    CHECK_EQ(ui.starlit_seen, v ? 1 : 0);
    CHECK_EQ(ui.theme, 5);
    for (int n = 60; n < 64; n++) {  // cut short, and beta 2's 60 bytes
      SF32UIPrefs c;
      readFile(c, f, n);
      CHECK_EQ(c.starlit_seen, 0);
      CHECK_EQ(c.theme, 5);
    }
    for (uint32_t m = SF32_UI_PREFS_MAGIC_V1; m < SF32_UI_PREFS_MAGIC; m++) {
      SF32UIPrefs o;
      readFile(o, f, fileOf(f, m, s, sizeof(s)));
      CHECK_EQ(o.starlit_seen, 0);
    }
  }
  SF32UIPrefs fresh;
  uiPrefsNewBoard(fresh, 5, 0);
  CHECK_EQ(fresh.starlit_seen, 0);
}

// Vesper's tutorial due (byte 63): only on a new board, and until it's been seen; never from an older file
TEST(ui_prefs_tour_due) {
  CHECK_EQ((int)offsetof(SF32UIPrefs, tour_due), 63);
  uint8_t f[sizeof(SF32UIPrefs)];
  for (int v = 0; v < 256; v++) {
    SF32UIPrefs s, ui;
    s.starlit_seen = 1;
    s.tour_due = v;
    readFile(ui, f, fileOf(f, SF32_UI_PREFS_MAGIC, s, sizeof(s)));
    CHECK_EQ(ui.tour_due, v ? 1 : 0);
    CHECK_EQ(ui.starlit_seen, 1);
    for (int n = 60; n < 64; n++) {
      SF32UIPrefs c;
      readFile(c, f, n);
      CHECK_EQ(c.tour_due, 0);
    }
    for (uint32_t m = SF32_UI_PREFS_MAGIC_V1; m < SF32_UI_PREFS_MAGIC; m++) {
      SF32UIPrefs o;
      readFile(o, f, fileOf(f, m, s, sizeof(s)));
      CHECK_EQ(o.tour_due, 0);
    }
  }
  SF32UIPrefs d, n, back;
  CHECK_EQ(d.tour_due, 0);  // (a board in use whose file can't be read: not new)
  uiPrefsNewBoard(n, 5, 0);
  CHECK_EQ(n.tour_due, 1);
  readFile(back, f, fileOf(f, SF32_UI_PREFS_MAGIC, n, sizeof(n)));  // (switched off half way: still due)
  CHECK_EQ(back.tour_due, 1);
}

// a new board's own look: only what it sets differs from the defaults, and it comes back
TEST(ui_prefs_new_board) {
  SF32UIPrefs n, d;
  uiPrefsNewBoard(n, 5, 1u | 1u << 7 | 1u << 18);
  CHECK_EQ(n.theme, 5);
  CHECK_EQ(n.glass_theme, 5);
  CHECK(!pageHidden(n, 0));  // (the clock: never)
  for (int p = 1; p < UI_PAGES_MAX; p++) CHECK_EQ(pageHidden(n, p), p == 7 || p == 18);
  uint8_t f[sizeof(SF32UIPrefs)];
  SF32UIPrefs back;
  readFile(back, f, fileOf(f, SF32_UI_PREFS_MAGIC, n, sizeof(n)));
  CHECK_EQ(back.theme, 5);
  CHECK_EQ(back.hidden_pages, n.hidden_pages);
  CHECK_EQ(back.hidden_pages_hi, n.hidden_pages_hi);
  // the defaults older files fall back on: as they always were
  CHECK_EQ(d.theme, 0);
  CHECK_EQ(d.glass_theme, 0);
  CHECK_EQ(d.hidden_pages, 0);
  CHECK_EQ(d.hidden_pages_hi, 0);
}

TEST(ui_prefs_older) {
  SF32UIPrefs s;
  s.theme = 3;
  s.sos_chan = 0;  // (the first channel: the old default, before #emergency)
  s.resume_idx = 1;
  s.sos_press = 0;
  s.resend = 2;
  s.hidden_pages = 1u << 12;  // Power hidden, before the Games page
  s.glass = 1;
  s.glass_bg = 3;  // "None"
  s.tap_wake = 1;
  s.low_power = 1;
  s.bot_max = 3;
  uint8_t f[sizeof(SF32UIPrefs)];
  // V30: all but the resume time (its default)
  SF32UIPrefs a;
  readFile(a, f, fileOf(f, SF32_UI_PREFS_MAGIC_V30, s, 56));
  CHECK_EQ(a.theme, 3);
  CHECK_EQ(a.resume_idx, 3);
  CHECK_EQ(a.sos_press, 0);
  CHECK_EQ(a.sos_chan, 0);  // (chosen then: kept)
  CHECK_EQ(a.resend, 2);
  CHECK_EQ(a.hidden_pages, 1u << 12);
  CHECK_EQ(a.wall_on, 0);  // (None: no picture)
  CHECK_EQ(a.glass_bg, 0);
  CHECK_EQ(a.wall_match, 1);
  // V29: its last byte was the keyboard light: triple press back to on
  SF32UIPrefs b;
  readFile(b, f, fileOf(f, SF32_UI_PREFS_MAGIC_V29, s, 56));
  CHECK_EQ(b.sos_press, 1);
  CHECK_EQ(b.resend, 2);
  // V26 (before pet sounds): the Games page in before Power: its hide bit moves up one
  SF32UIPrefs c;
  readFile(c, f, fileOf(f, SF32_UI_PREFS_MAGIC_V26, s, 53));
  CHECK_EQ(c.hidden_pages, 1u << 13);
  CHECK_EQ(c.resend, 0);
  CHECK_EQ(c.tap_wake, 1);
  CHECK_EQ(c.low_power, 1);
  CHECK_EQ(c.sos_chan, 0);  // (V22 on: #emergency was the default, so 0 was chosen)
  // V21: SOS to the first channel was the default: now #emergency
  SF32UIPrefs d;
  readFile(d, f, fileOf(f, SF32_UI_PREFS_MAGIC_V21, s, 46));
  CHECK_EQ(d.sos_chan, 0xFF);
  CHECK_EQ(d.tap_wake, 0);   // (its byte was padding)
  CHECK_EQ(d.low_power, 0);
  CHECK_EQ(d.bot_max, 2);    // (the bot limits: defaults)
  CHECK_EQ(d.theme, 3);
  // V17 in Glass with a picture: the wallpaper on
  SF32UIPrefs g = s;
  g.glass_bg = 4;
  SF32UIPrefs e;
  readFile(e, f, fileOf(f, SF32_UI_PREFS_MAGIC_V17, g, 40));
  CHECK_EQ(e.glass, 1);
  CHECK_EQ(e.glass_bg, 0);  // (V17 had no background byte: its default)
  CHECK_EQ(e.wall_on, 1);
  // V27 (before resend), the whole 60 bytes: resend's byte not taken
  SF32UIPrefs v27;
  readFile(v27, f, fileOf(f, SF32_UI_PREFS_MAGIC_V27, s, 60));
  CHECK_EQ(v27.resend, 0);
  CHECK_EQ(v27.pet_sound, 1);
  // before V30 byte 55 was padding (or the keyboard light): the triple press takes its default, on
  // (2026-12-20: a V27 file of 56 bytes or more used to give it that byte, usually 0: off)
  CHECK_EQ(v27.sos_press, 1);
  for (uint8_t pad : {0, 1, 2, 0xFF}) {
    SF32UIPrefs o = s;
    ((uint8_t*)&o)[55] = pad;
    SF32UIPrefs v;
    readFile(v, f, fileOf(f, SF32_UI_PREFS_MAGIC_V24, o, 60));
    CHECK_EQ(v.sos_press, 1);
    readFile(v, f, fileOf(f, SF32_UI_PREFS_MAGIC_V30, o, 60));
    CHECK_EQ(v.sos_press, pad > 1 ? 1 : pad);  // (V30 has it: kept)
  }
  // no file: the settings as they were (only the checks)
  SF32UIPrefs kept;
  kept.sos_chan = 0;
  kept.glass = 1;
  kept.glass_bg = 4;
  kept.wall_on = 0;
  kept.wall_match = 0;
  readFile(kept, f, 0);
  CHECK_EQ(kept.sos_chan, 0);
  CHECK_EQ(kept.wall_on, 0);
  CHECK_EQ(kept.wall_match, 0);
  CHECK_EQ(kept.glass_bg, 4);
  // V1: only the first five, the rest as they were
  SF32UIPrefs h;
  h.alerts = 2;
  readFile(h, f, fileOf(f, SF32_UI_PREFS_MAGIC_V1, s, 9));
  CHECK_EQ(h.theme, 3);
  CHECK_EQ(h.alerts, 2);
  CHECK_EQ(h.sos_chan, 0xFF);
}

TEST(ui_prefs_checks) {
  SF32UIPrefs s;
  s.theme = 9;           // past the themes
  s.glass_theme = 200;
  s.glass = 5;           // switches: 0 / 1
  s.batt_colors = 2;
  s.low_power = 3;
  s.lp_auto = NUM_LP_AUTO;
  s.resend = 4;
  s.batt_graph = 4;
  s.batt_warn = 9;
  s.chg_limit = 3;
  s.sos_press = 2;
  s.brightness_idx = 5;  // not a step, not a percentage
  s.timeout_idx = 5;
  s.resume_idx = 6;
  s.bot_chan = 3;
  s.touch_snd = 9;
  s.sig_interval = 4;
  s.sos_chan = 40;
  s.dst_rule = DST_RULES;
  s.rotation = 5;
  uint8_t f[sizeof(SF32UIPrefs)];
  SF32UIPrefs ui, mid;
  readFile(ui, f, fileOf(f, SF32_UI_PREFS_MAGIC, s, 60), &mid);
  CHECK_EQ(ui.theme, 0);
  CHECK_EQ(ui.glass_theme, 0);
  CHECK_EQ(ui.glass, 1);
  CHECK_EQ(ui.batt_colors, 1);
  CHECK_EQ(ui.low_power, 0);
  CHECK_EQ(ui.lp_auto, 0);
  CHECK_EQ(ui.resend, 0);
  CHECK_EQ(ui.batt_graph, 3);
  CHECK_EQ(ui.batt_warn, 3);
  CHECK_EQ(ui.chg_limit, 0);
  CHECK_EQ(ui.sos_press, 1);
  CHECK_EQ(ui.brightness_idx, 2);
  CHECK_EQ(ui.timeout_idx, 0);
  CHECK_EQ(ui.resume_idx, 3);
  CHECK_EQ(ui.bot_chan, 1);
  CHECK_EQ(ui.touch_snd, 1);
  CHECK_EQ(ui.sig_interval, 1);
  CHECK_EQ(ui.sos_chan, 0xFF);
  CHECK_EQ(ui.dst_rule, DST_OFF);
  CHECK_EQ(ui.rotation, 0);
  // what the board's style and battery see (between the two parts): the second part's not yet
  CHECK_EQ(mid.glass, 1);
  CHECK_EQ(mid.brightness_idx, 5);
  CHECK_EQ(mid.rotation, 5);
  // in range: kept
  SF32UIPrefs k;
  k.brightness_idx = 3;
  k.sos_chan = 39;
  k.rotation = 4;
  k.touch_snd = 8;
  SF32UIPrefs r;
  readFile(r, f, fileOf(f, SF32_UI_PREFS_MAGIC, k, 60));
  CHECK_EQ(r.brightness_idx, 3);
  CHECK_EQ(r.sos_chan, 39);
  CHECK_EQ(r.rotation, 4);
  CHECK_EQ(r.touch_snd, 8);
  static const int PCTS[] = {10, 55, 100};
  for (int pct : PCTS) {
    k.brightness_idx = pct;
    readFile(r, f, fileOf(f, SF32_UI_PREFS_MAGIC, k, 60));
    CHECK_EQ(r.brightness_idx, pct);
  }
  k.brightness_idx = 9;
  readFile(r, f, fileOf(f, SF32_UI_PREFS_MAGIC, k, 60));
  CHECK_EQ(r.brightness_idx, 2);
  k.brightness_idx = 101;
  readFile(r, f, fileOf(f, SF32_UI_PREFS_MAGIC, k, 60));
  CHECK_EQ(r.brightness_idx, 2);
}

// Every version, at its size, one byte short and the whole 60, two kinds of contents and two
// starting points: the settings after each part, as hashes of what the code before the move gave
// (2026-12-19; padding bytes 29 and 59 left out).
struct PrefsCase {
  int v, len, img, pre;
  uint32_t mid, end;
};
static const PrefsCase PREFS_CASES[] = {
  {0, 8, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {0, 8, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {0, 8, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {0, 8, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {0, 9, 0, 0, 0x9F84AF9Au, 0x9F84AF9Au},
  {0, 9, 0, 1, 0x3A2DEE29u, 0x7667C056u},
  {0, 9, 1, 0, 0x6DB5C076u, 0x60D1D113u},
  {0, 9, 1, 1, 0x001CF925u, 0x94C8C397u},
  {0, 60, 0, 0, 0x9F84AF9Au, 0x9F84AF9Au},
  {0, 60, 0, 1, 0x3A2DEE29u, 0x7667C056u},
  {0, 60, 1, 0, 0x6DB5C076u, 0x60D1D113u},
  {0, 60, 1, 1, 0x001CF925u, 0x94C8C397u},
  {1, 11, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {1, 11, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {1, 11, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {1, 11, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {1, 12, 0, 0, 0xB47736A4u, 0xB47736A4u},
  {1, 12, 0, 1, 0x9CDD8CD6u, 0x60A3BAA9u},
  {1, 12, 1, 0, 0x0DD1EBC4u, 0x58B55214u},
  {1, 12, 1, 1, 0x647026B6u, 0x7D32B6B9u},
  {1, 60, 0, 0, 0xB47736A4u, 0xB47736A4u},
  {1, 60, 0, 1, 0x9CDD8CD6u, 0x60A3BAA9u},
  {1, 60, 1, 0, 0x0DD1EBC4u, 0x58B55214u},
  {1, 60, 1, 1, 0x647026B6u, 0x7D32B6B9u},
  {2, 13, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {2, 13, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {2, 13, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {2, 13, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {2, 14, 0, 0, 0x8883992Bu, 0x6C81615Eu},
  {2, 14, 0, 1, 0xAFACB48Bu, 0x93AA7CBEu},
  {2, 14, 1, 0, 0xDF3ABF1Au, 0x4CF5835Du},
  {2, 14, 1, 1, 0x7EFDE6BAu, 0xD286363Du},
  {2, 60, 0, 0, 0x9880E66Cu, 0xF83B41A3u},
  {2, 60, 0, 1, 0x9A1CCF0Cu, 0xF9D72A43u},
  {2, 60, 1, 0, 0xA622320Cu, 0x63A58C1Au},
  {2, 60, 1, 1, 0xC8E4E9ACu, 0x0CA71C7Au},
  {3, 14, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {3, 14, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {3, 14, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {3, 14, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {3, 15, 0, 0, 0x5E5CFD37u, 0x5E5CFD37u},
  {3, 15, 0, 1, 0x5E5CFD37u, 0x5E5CFD37u},
  {3, 15, 1, 0, 0xB96CDAEAu, 0x1AFB5FE0u},
  {3, 15, 1, 1, 0xB96CDAEAu, 0x1AFB5FE0u},
  {3, 60, 0, 0, 0x48C2D8F2u, 0x6281572Fu},
  {3, 60, 0, 1, 0x48C2D8F2u, 0x6281572Fu},
  {3, 60, 1, 0, 0x9BA8A80Du, 0x2FC398C2u},
  {3, 60, 1, 1, 0x9BA8A80Du, 0x2FC398C2u},
  {4, 18, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {4, 18, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {4, 18, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {4, 18, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {4, 19, 0, 0, 0x42DBB703u, 0x42DBB703u},
  {4, 19, 0, 1, 0x4AE14D2Du, 0x4AE14D2Du},
  {4, 19, 1, 0, 0x1C255961u, 0x96906D50u},
  {4, 19, 1, 1, 0x141FC337u, 0x40B6DAC2u},
  {4, 60, 0, 0, 0x7373B757u, 0x839EE186u},
  {4, 60, 0, 1, 0x4FF18251u, 0xF3C16350u},
  {4, 60, 1, 0, 0x4BCA58E1u, 0xCE141759u},
  {4, 60, 1, 1, 0x31E547E7u, 0x7DD65C57u},
  {5, 19, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {5, 19, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {5, 19, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {5, 19, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {5, 20, 0, 0, 0x32A6410Fu, 0x32A6410Fu},
  {5, 20, 0, 1, 0x32A6410Fu, 0x32A6410Fu},
  {5, 20, 1, 0, 0x99AEF0DBu, 0x82A6EE37u},
  {5, 20, 1, 1, 0x99AEF0DBu, 0x82A6EE37u},
  {5, 60, 0, 0, 0xCF239ED4u, 0x2846D52Du},
  {5, 60, 0, 1, 0xCF239ED4u, 0x2846D52Du},
  {5, 60, 1, 0, 0xE8BF245Cu, 0x3519A1FEu},
  {5, 60, 1, 1, 0xE8BF245Cu, 0x3519A1FEu},
  {6, 23, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {6, 23, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {6, 23, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {6, 23, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {6, 24, 0, 0, 0x2F25EB39u, 0xDD5072B4u},
  {6, 24, 0, 1, 0x2F25EB39u, 0xDD5072B4u},
  {6, 24, 1, 0, 0x646511F5u, 0xCFF0B44Au},
  {6, 24, 1, 1, 0x646511F5u, 0xCFF0B44Au},
  {6, 60, 0, 0, 0xD8A9DD09u, 0xDCDF2812u},
  {6, 60, 0, 1, 0xD8A9DD09u, 0xDCDF2812u},
  {6, 60, 1, 0, 0x5F81B130u, 0x0A70FA6Bu},
  {6, 60, 1, 1, 0x5F81B130u, 0x0A70FA6Bu},
  {7, 26, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {7, 26, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {7, 26, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {7, 26, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {7, 27, 0, 0, 0x67159B9Du, 0x67159B9Du},
  {7, 27, 0, 1, 0x67159B9Du, 0x67159B9Du},
  {7, 27, 1, 0, 0x21168AD1u, 0x1FA5E229u},
  {7, 27, 1, 1, 0x21168AD1u, 0x1FA5E229u},
  {7, 60, 0, 0, 0x86ECA5A8u, 0xCC2614B5u},
  {7, 60, 0, 1, 0x86ECA5A8u, 0xCC2614B5u},
  {7, 60, 1, 0, 0x9F84801Du, 0xED22831Au},
  {7, 60, 1, 1, 0x9F84801Du, 0xED22831Au},
  {8, 27, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {8, 27, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {8, 27, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {8, 27, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {8, 28, 0, 0, 0xCED43843u, 0xCED43843u},
  {8, 28, 0, 1, 0xCED43843u, 0xCED43843u},
  {8, 28, 1, 0, 0x59B910D5u, 0xF600C9D6u},
  {8, 28, 1, 1, 0x59B910D5u, 0xF600C9D6u},
  {8, 60, 0, 0, 0x9E758B7Bu, 0xAEA0B5AAu},
  {8, 60, 0, 1, 0x9E758B7Bu, 0xAEA0B5AAu},
  {8, 60, 1, 0, 0xC957A335u, 0x7BB5EFE9u},
  {8, 60, 1, 1, 0xC957A335u, 0x7BB5EFE9u},
  {9, 27, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {9, 27, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {9, 27, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {9, 27, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {9, 28, 0, 0, 0x414B1F1Eu, 0xE22F6420u},
  {9, 28, 0, 1, 0x414B1F1Eu, 0xE22F6420u},
  {9, 28, 1, 0, 0x95E453D7u, 0x3EE0C4EBu},
  {9, 28, 1, 1, 0x95E453D7u, 0x3EE0C4EBu},
  {9, 60, 0, 0, 0x2A040694u, 0xA25230BFu},
  {9, 60, 0, 1, 0x2A040694u, 0xA25230BFu},
  {9, 60, 1, 0, 0xEE061938u, 0xD756535Fu},
  {9, 60, 1, 1, 0xEE061938u, 0xD756535Fu},
  {10, 31, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {10, 31, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {10, 31, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {10, 31, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {10, 32, 0, 0, 0xDDDBA8B1u, 0xB1DEDDF4u},
  {10, 32, 0, 1, 0xDDDBA8B1u, 0xB1DEDDF4u},
  {10, 32, 1, 0, 0x1FFF3F55u, 0x3F85C69Du},
  {10, 32, 1, 1, 0x1FFF3F55u, 0x3F85C69Du},
  {10, 60, 0, 0, 0xC11BFC1Fu, 0x63C4FE30u},
  {10, 60, 0, 1, 0xC11BFC1Fu, 0x63C4FE30u},
  {10, 60, 1, 0, 0xE0DFDF4Au, 0x4A5A0CD1u},
  {10, 60, 1, 1, 0xE0DFDF4Au, 0x4A5A0CD1u},
  {11, 33, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {11, 33, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {11, 33, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {11, 33, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {11, 34, 0, 0, 0xEAAE66F1u, 0xEAAE66F1u},
  {11, 34, 0, 1, 0xEAAE66F1u, 0xEAAE66F1u},
  {11, 34, 1, 0, 0xD5D71C81u, 0x1E82B011u},
  {11, 34, 1, 1, 0xD5D71C81u, 0x1E82B011u},
  {11, 60, 0, 0, 0xB23351D2u, 0xCBF1D00Fu},
  {11, 60, 0, 1, 0xB23351D2u, 0xCBF1D00Fu},
  {11, 60, 1, 0, 0x37C841F6u, 0xF2A7D7A8u},
  {11, 60, 1, 1, 0x37C841F6u, 0xF2A7D7A8u},
  {12, 35, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {12, 35, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {12, 35, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {12, 35, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {12, 36, 0, 0, 0x75AB57D3u, 0x75AB57D3u},
  {12, 36, 0, 1, 0x75AB57D3u, 0x75AB57D3u},
  {12, 36, 1, 0, 0xA80778EAu, 0x40ABA385u},
  {12, 36, 1, 1, 0xA80778EAu, 0x40ABA385u},
  {12, 60, 0, 0, 0xE5D82FB6u, 0x3DA31BE3u},
  {12, 60, 0, 1, 0xE5D82FB6u, 0x3DA31BE3u},
  {12, 60, 1, 0, 0x3AAF308Au, 0x14D0CB1Cu},
  {12, 60, 1, 1, 0x3AAF308Au, 0x14D0CB1Cu},
  {13, 35, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {13, 35, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {13, 35, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {13, 35, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {13, 36, 0, 0, 0x352D0D4Fu, 0x87F2D5E9u},
  {13, 36, 0, 1, 0x352D0D4Fu, 0x87F2D5E9u},
  {13, 36, 1, 0, 0xEA513A31u, 0x87DBD5E1u},
  {13, 36, 1, 1, 0xEA513A31u, 0x87DBD5E1u},
  {13, 60, 0, 0, 0xC7A4399Du, 0x1E43F912u},
  {13, 60, 0, 1, 0xC7A4399Du, 0x1E43F912u},
  {13, 60, 1, 0, 0xB681CF18u, 0x5C00FD78u},
  {13, 60, 1, 1, 0xB681CF18u, 0x5C00FD78u},
  {14, 36, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {14, 36, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {14, 36, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {14, 36, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {14, 37, 0, 0, 0xA5FA68BAu, 0x2B420293u},
  {14, 37, 0, 1, 0xA5FA68BAu, 0x2B420293u},
  {14, 37, 1, 0, 0xF6F0824Fu, 0xE4A153EBu},
  {14, 37, 1, 1, 0xF6F0824Fu, 0xE4A153EBu},
  {14, 60, 0, 0, 0xFEF0D759u, 0x21F93792u},
  {14, 60, 0, 1, 0xFEF0D759u, 0x21F93792u},
  {14, 60, 1, 0, 0x7255D8ECu, 0x7F19FAE8u},
  {14, 60, 1, 1, 0x7255D8ECu, 0x7F19FAE8u},
  {15, 38, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {15, 38, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {15, 38, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {15, 38, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {15, 39, 0, 0, 0x54F9787Fu, 0x54F9787Fu},
  {15, 39, 0, 1, 0x54F9787Fu, 0x54F9787Fu},
  {15, 39, 1, 0, 0x7F7317CCu, 0xECFCDC18u},
  {15, 39, 1, 1, 0x7F7317CCu, 0xECFCDC18u},
  {15, 60, 0, 0, 0x0D95D08Du, 0xEF721F7Cu},
  {15, 60, 0, 1, 0x0D95D08Du, 0xEF721F7Cu},
  {15, 60, 1, 0, 0xA22C8E1Au, 0x5284351Bu},
  {15, 60, 1, 1, 0xA22C8E1Au, 0x5284351Bu},
  {16, 39, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {16, 39, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {16, 39, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {16, 39, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {16, 40, 0, 0, 0x41419127u, 0x34234FA0u},
  {16, 40, 0, 1, 0x41419127u, 0x34234FA0u},
  {16, 40, 1, 0, 0xC7C1EB0Cu, 0xCECA3C6Eu},
  {16, 40, 1, 1, 0xC7C1EB0Cu, 0xCECA3C6Eu},
  {16, 60, 0, 0, 0x51C6B1AFu, 0x61F1DBDEu},
  {16, 60, 0, 1, 0x51C6B1AFu, 0x61F1DBDEu},
  {16, 60, 1, 0, 0xD3673A5Eu, 0xCECA3C6Eu},
  {16, 60, 1, 1, 0xD3673A5Eu, 0xCECA3C6Eu},
  {17, 40, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {17, 40, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {17, 40, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {17, 40, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {17, 41, 0, 0, 0x13E40678u, 0xEE6C4BEDu},
  {17, 41, 0, 1, 0x13E40678u, 0xEE6C4BEDu},
  {17, 41, 1, 0, 0x141E58ABu, 0x1815C6E3u},
  {17, 41, 1, 1, 0x141E58ABu, 0x1815C6E3u},
  {17, 60, 0, 0, 0x68378FC8u, 0x4E13CDCBu},
  {17, 60, 0, 1, 0x68378FC8u, 0x4E13CDCBu},
  {17, 60, 1, 0, 0x0426FCD0u, 0x1815C6E3u},
  {17, 60, 1, 1, 0x0426FCD0u, 0x1815C6E3u},
  {18, 41, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {18, 41, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {18, 41, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {18, 41, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {18, 42, 0, 0, 0x6D7C9581u, 0x1AAD0100u},
  {18, 42, 0, 1, 0x6D7C9581u, 0x1AAD0100u},
  {18, 42, 1, 0, 0x4738E379u, 0x927853D2u},
  {18, 42, 1, 1, 0x4738E379u, 0x927853D2u},
  {18, 60, 0, 0, 0x58BFA6DEu, 0x1685B6C1u},
  {18, 60, 0, 1, 0x58BFA6DEu, 0x1685B6C1u},
  {18, 60, 1, 0, 0x8D6B102Du, 0x927853D2u},
  {18, 60, 1, 1, 0x8D6B102Du, 0x927853D2u},
  {19, 42, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {19, 42, 0, 1, 0x91028F36u, 0x54C8BD09u},
  {19, 42, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {19, 42, 1, 1, 0x91028F36u, 0x54C8BD09u},
  {19, 43, 0, 0, 0x93C90896u, 0x56CFDE39u},
  {19, 43, 0, 1, 0x93C90896u, 0x56CFDE39u},
  {19, 43, 1, 0, 0xBD3D2E8Au, 0x362C0CB4u},
  {19, 43, 1, 1, 0xBD3D2E8Au, 0x362C0CB4u},
  {19, 60, 0, 0, 0x11966F2Cu, 0x56CFDE39u},
  {19, 60, 0, 1, 0x11966F2Cu, 0x56CFDE39u},
  {19, 60, 1, 0, 0x9878AE7Bu, 0x362C0CB4u},
  {19, 60, 1, 1, 0x9878AE7Bu, 0x362C0CB4u},
  {20, 45, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {20, 45, 0, 1, 0x9884EBFDu, 0x4D466042u},
  {20, 45, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {20, 45, 1, 1, 0x9884EBFDu, 0x4D466042u},
  {20, 46, 0, 0, 0x0FCA7C45u, 0x02AC3ABEu},
  {20, 46, 0, 1, 0x0FCA7C45u, 0x02AC3ABEu},
  {20, 46, 1, 0, 0x71C3D503u, 0xE1A95409u},
  {20, 46, 1, 1, 0x71C3D503u, 0xE1A95409u},
  {20, 60, 0, 0, 0xCD5BE241u, 0x712BC340u},
  {20, 60, 0, 1, 0xCD5BE241u, 0x712BC340u},
  {20, 60, 1, 0, 0xBA30E6A1u, 0xE1A95409u},
  {20, 60, 1, 1, 0xBA30E6A1u, 0xE1A95409u},
  {21, 45, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {21, 45, 0, 1, 0xA4F4B124u, 0xC91D7EE3u},
  {21, 45, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {21, 45, 1, 1, 0xA4F4B124u, 0xC91D7EE3u},
  {21, 46, 0, 0, 0x98B5F9ECu, 0xB4655829u},
  {21, 46, 0, 1, 0x98B5F9ECu, 0xB4655829u},
  {21, 46, 1, 0, 0x609CD29Cu, 0xC173F78Eu},
  {21, 46, 1, 1, 0x609CD29Cu, 0xC173F78Eu},
  {21, 60, 0, 0, 0xED09833Cu, 0x140CDA07u},
  {21, 60, 0, 1, 0xED09833Cu, 0x140CDA07u},
  {21, 60, 1, 0, 0xF2A911BBu, 0x3F7F46B9u},
  {21, 60, 1, 1, 0xF2A911BBu, 0x3F7F46B9u},
  {22, 48, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {22, 48, 0, 1, 0xC402E345u, 0x8661C14Eu},
  {22, 48, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {22, 48, 1, 1, 0xC402E345u, 0x8661C14Eu},
  {22, 49, 0, 0, 0x49DDE8D8u, 0xCE1300E9u},
  {22, 49, 0, 1, 0x49DDE8D8u, 0xCE1300E9u},
  {22, 49, 1, 0, 0x36FAEA14u, 0x4D593C16u},
  {22, 49, 1, 1, 0x36FAEA14u, 0x4D593C16u},
  {22, 60, 0, 0, 0x5E9AD77Bu, 0xD23A4B28u},
  {22, 60, 0, 1, 0x5E9AD77Bu, 0xD23A4B28u},
  {22, 60, 1, 0, 0xB4DE03FCu, 0x4D593C16u},
  {22, 60, 1, 1, 0xB4DE03FCu, 0x4D593C16u},
  {23, 49, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {23, 49, 0, 1, 0xC402E345u, 0x8661C14Eu},
  {23, 49, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {23, 49, 1, 1, 0xC402E345u, 0x8661C14Eu},
  {23, 50, 0, 0, 0x8BA8ECB5u, 0x37F1E812u},
  {23, 50, 0, 1, 0x8BA8ECB5u, 0x37F1E812u},
  {23, 50, 1, 0, 0xE0FD5649u, 0x63DB53ABu},
  {23, 50, 1, 1, 0xE0FD5649u, 0x63DB53ABu},
  {23, 60, 0, 0, 0x0976534Bu, 0x37F1E812u},
  {23, 60, 0, 1, 0x0976534Bu, 0x37F1E812u},
  {23, 60, 1, 0, 0xB4A07D28u, 0x63DB53ABu},
  {23, 60, 1, 1, 0xB4A07D28u, 0x63DB53ABu},
  {24, 51, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {24, 51, 0, 1, 0x14BA1576u, 0xBACD92E9u},
  {24, 51, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {24, 51, 1, 1, 0x14BA1576u, 0xBACD92E9u},
  {24, 52, 0, 0, 0x055A53AFu, 0xF83C1228u},
  {24, 52, 0, 1, 0x055A53AFu, 0xF83C1228u},
  {24, 52, 1, 0, 0xA8D419B3u, 0x7B97D7A1u},
  {24, 52, 1, 1, 0xA8D419B3u, 0x7B97D7A1u},
  {24, 60, 0, 0, 0x15DF7437u, 0x260A9E66u},
  {24, 60, 0, 1, 0x15DF7437u, 0x260A9E66u},
  {24, 60, 1, 0, 0xD9FE1E0Du, 0x7B97D7A1u},
  {24, 60, 1, 1, 0xD9FE1E0Du, 0x7B97D7A1u},
  {25, 52, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {25, 52, 0, 1, 0x14BA1576u, 0xBACD92E9u},
  {25, 52, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {25, 52, 1, 1, 0x14BA1576u, 0xBACD92E9u},
  {25, 53, 0, 0, 0xF288A227u, 0xD40EFD26u},
  {25, 53, 0, 1, 0xF288A227u, 0xD40EFD26u},
  {25, 53, 1, 0, 0x9B4B1F71u, 0xE89A872Fu},
  {25, 53, 1, 1, 0x9B4B1F71u, 0xE89A872Fu},
  {25, 60, 0, 0, 0x9E3518D7u, 0x74677B48u},
  {25, 60, 0, 1, 0x9E3518D7u, 0x74677B48u},
  {25, 60, 1, 0, 0x5B05DF16u, 0xE89A872Fu},
  {25, 60, 1, 1, 0x5B05DF16u, 0xE89A872Fu},
  {26, 53, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {26, 53, 0, 1, 0x9C09B430u, 0x337DF42Fu},
  {26, 53, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {26, 53, 1, 1, 0x9C09B430u, 0x337DF42Fu},
  {26, 54, 0, 0, 0x9F179826u, 0x28FA0DDBu},
  {26, 54, 0, 1, 0x9F179826u, 0x28FA0DDBu},
  {26, 54, 1, 0, 0x909055CFu, 0x5AA12FF9u},
  {26, 54, 1, 1, 0x909055CFu, 0x5AA12FF9u},
  {26, 60, 0, 0, 0xB3D486C9u, 0x2D21581Au},
  {26, 60, 0, 1, 0xB3D486C9u, 0x2D21581Au},
  {26, 60, 1, 0, 0x177A3F83u, 0x5AA12FF9u},
  {26, 60, 1, 1, 0x177A3F83u, 0x5AA12FF9u},
  {27, 54, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {27, 54, 0, 1, 0x9C09B430u, 0x337DF42Fu},
  {27, 54, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {27, 54, 1, 1, 0x9C09B430u, 0x337DF42Fu},
  {27, 55, 0, 0, 0xBDF9BE55u, 0x560F352Au},
  {27, 55, 0, 1, 0xBDF9BE55u, 0x560F352Au},
  {27, 55, 1, 0, 0x112AEBD1u, 0xBDB78D83u},
  {27, 55, 1, 1, 0x112AEBD1u, 0xBDB78D83u},
  {27, 60, 0, 0, 0x3BC724EBu, 0x560F352Au},
  {27, 60, 0, 1, 0x3BC724EBu, 0x560F352Au},
  {27, 60, 1, 0, 0x6FB68D84u, 0xBDB78D83u},
  {27, 60, 1, 1, 0x6FB68D84u, 0xBDB78D83u},
  {28, 55, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {28, 55, 0, 1, 0x9C09B430u, 0x337DF42Fu},
  {28, 55, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {28, 55, 1, 1, 0x9C09B430u, 0x337DF42Fu},
  {28, 56, 0, 0, 0xCAF873E4u, 0xD816B56Bu},
  {28, 56, 0, 1, 0xCAF873E4u, 0xD816B56Bu},
  {28, 56, 1, 0, 0xFEE43112u, 0x8C876314u},
  {28, 56, 1, 1, 0xFEE43112u, 0x8C876314u},
  {28, 60, 0, 0, 0xB63B8541u, 0x5A0B6640u},
  {28, 60, 0, 1, 0xB63B8541u, 0x5A0B6640u},
  {28, 60, 1, 0, 0x8DF014ACu, 0x8C876314u},
  {28, 60, 1, 1, 0x8DF014ACu, 0x8C876314u},
  {29, 55, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {29, 55, 0, 1, 0x9C09B430u, 0x337DF42Fu},
  {29, 55, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {29, 55, 1, 1, 0x9C09B430u, 0x337DF42Fu},
  {29, 56, 0, 0, 0xFC0E1AE7u, 0xEC3C9602u},
  {29, 56, 0, 1, 0xFC0E1AE7u, 0xEC3C9602u},
  {29, 56, 1, 0, 0x8DFD1749u, 0x49E5F3BFu},
  {29, 56, 1, 1, 0x8DFD1749u, 0x49E5F3BFu},
  {29, 60, 0, 0, 0xB0092615u, 0xEC3C9602u},
  {29, 60, 0, 1, 0xB0092615u, 0xEC3C9602u},
  {29, 60, 1, 0, 0xBE001DDDu, 0x49E5F3BFu},
  {29, 60, 1, 1, 0xBE001DDDu, 0x49E5F3BFu},
  {30, 59, 0, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {30, 59, 0, 1, 0x9C09B430u, 0x337DF42Fu},
  {30, 59, 1, 0, 0xA36ADAE4u, 0xA36ADAE4u},
  {30, 59, 1, 1, 0x9C09B430u, 0x337DF42Fu},
  {30, 60, 0, 0, 0x53B6F415u, 0xB41F8C84u},
  {30, 60, 0, 1, 0x53B6F415u, 0xB41F8C84u},
  {30, 60, 1, 0, 0xA748FF17u, 0xCFB94371u},
  {30, 60, 1, 1, 0xA748FF17u, 0xCFB94371u},
  {30, 60, 0, 0, 0x53B6F415u, 0xB41F8C84u},
  {30, 60, 0, 1, 0x53B6F415u, 0xB41F8C84u},
  {30, 60, 1, 0, 0xA748FF17u, 0xCFB94371u},
  {30, 60, 1, 1, 0xA748FF17u, 0xCFB94371u},
};

static uint32_t fnv(const SF32UIPrefs& s) {
  uint8_t b[60];
  memcpy(b, &s, 60);
  b[29] = b[59] = 0;
  uint32_t h = 2166136261u;
  for (int i = 0; i < 60; i++) {
    h ^= b[i];
    h *= 16777619u;
  }
  return h;
}

TEST(ui_prefs_every_version) {
  for (const PrefsCase& c : PREFS_CASES) {
    uint32_t magic = c.v < 30 ? 0x53465531u + c.v : SF32_UI_PREFS_MAGIC;
    uint8_t f[sizeof(SF32UIPrefs)];
    for (int i = 0; i < c.len; i++) f[i] = c.img ? (uint8_t)(i * 37 + c.v * 11 + 5) : (uint8_t)((i * 7 + c.v) % 4);
    for (int i = 0; i < 4 && i < c.len; i++) f[i] = (magic >> (8 * i)) & 0xFF;
    SF32UIPrefs ui;
    if (c.pre)
      for (int i = 0; i < 60; i++) ((uint8_t*)&ui)[i] = (uint8_t)((i * 5 + 3) % 4);
    SF32UIPrefs mid;
    readFile(ui, f, c.len, &mid);
    CHECK_EQ(fnv(mid), c.mid);
    CHECK_EQ(fnv(ui), c.end);
  }
}
