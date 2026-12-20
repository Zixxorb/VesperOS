// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// The Vesper app's commands: Vesper's own settings read and changed from a phone (app/ in the repo).
//
// They ride on MeshCore's CLI (CMD_RUN_CLI_COMMAND from the app, or typed on the USB console),
// which hands commands to the board's hook (SF32Board / TDeckBoard::handleCommand): so no new
// MeshCore command codes, and the official app keeps working as it does. Only a local CLI
// (sender_timestamp 0: the app or USB) gets them, never a remote admin over the mesh. Replies fit
// MeshCore's 166-byte reply buffer (kept under 150).
//
//   vesper info           api=1 ver=<Vesper> board=<board> n=<settings>
//   vesper key <i>        <i>|<key>|<group>|<label>|<type>|<value>|<count>
//                         type b: on / off (value 0/1); e: one of <count> options (value: its index,
//                         in the order the options are listed); p: percent, <count> is "min-max"
//   vesper opt <i> <from> <from>|<label>;<label>;...  (as many as fit; ask again from the next one)
//   vesper get <key>      <value>
//   vesper set <key> <v>  ok <value>   (or "err ...")
// Text and lists (2026-12-10: typing for a board with no keyboard, the SF32; any board answers):
//                         type t: text; <value> is its length, <count> its most bytes. "get" gives
//                         the text, "set <key> <text>" takes the rest of the line (empty allowed
//                         where it means the default), "ok <text>" back.
//                         type l: a list; <value> is how many, <count> the most.
//   vesper item <i> <k>   <k>|<text>   (item k of list setting i)
//   vesper add <key> <t>  ok <how many>
//   vesper del <key> <k>  ok <how many>
// (An app from before these skips types it doesn't know.) Text goes through the same checks as the
// T-Deck's keyboard (nodeNameSet etc. below).
//
// Each change goes through what the board's own menu does for it (apply, save); the app sees the
// new value in the reply. Left out on purpose: Bluetooth (it would cut the app's own link), SOS,
// the bot (it sends), PC link, the time zone (MeshCore's prefs: later).

enum VSetId : uint8_t {
  VS_RESEND, VS_ADV_NEARBY, VS_ADV_MESH, VS_ADV_HOLD, VS_REGION,
  VS_BT_NAME,
  VS_ALERTS, VS_SPAM_NAMES, VS_SPAM_WORDS,
  VS_VOLUME, VS_SND_THEME, VS_SND_DIRECT, VS_SND_CHANNEL, VS_SND_EVENTS, VS_TAPS,
  VS_BRIGHTNESS, VS_TIMEOUT, VS_RESUME, VS_AOD, VS_TAP_WAKE, VS_ROTATION, VS_COLOR, VS_STYLE, VS_WALLPAPER, VS_BACKDROP, VS_WALL_MATCH, VS_TILT_LIGHT, VS_LIFT_WAKE, VS_FLIP_QUIET,
  VS_FACE, VS_FORMAT, VS_DST, VS_MESH_TIME,
  VS_NIGHT_DIM, VS_NIGHT_FROM, VS_NIGHT_UNTIL, VS_NIGHT_LEVEL, VS_NIGHT_DND, VS_LOW_POWER, VS_LP_AUTO,
  VS_BATT_SHOW, VS_BATT_GRAPH, VS_BATT_WARN, VS_CHG_LIMIT, VS_BATT_COLORS, VS_SLEEP,
  VS_PET_SOUND,
  VS_NODE_NAME,
  VS_COUNT
};

struct VSetting { const char* key; const char* group; const char* label; char type; };
// (the app shows the groups as tabs, in the order they first appear here: Settings' groups
// and order on the board, 2026-12-10)
static const VSetting VSETTINGS[VS_COUNT] = {
  {"resend", "Radio", "Resend unheard", 'e'},
  {"adv_nearby", "Radio", "Auto advert nearby", 'e'},
  {"adv_mesh", "Radio", "Auto advert mesh", 'e'},
  {"adv_hold", "Radio", "Advert icon hold", 'e'},
  {"region", "Radio", "Region (empty: none)", 't'},
  {"bt_name", "Connections", "Bluetooth name (empty: default)", 't'},
  {"alerts", "Messages", "Message alerts", 'e'},
  {"spam_names", "Messages", "Spam filter: blocked names (* = anything)", 'l'},
  {"spam_words", "Messages", "Spam filter: hidden words", 'l'},
  {"volume", "Sound", "Volume", 'e'},
  {"sound_theme", "Sound", "Sound theme", 'e'},
  {"chime_direct", "Sound", "Direct chime", 'e'},
  {"chime_channel", "Sound", "Channel chime", 'e'},
  {"event_sounds", "Sound", "Event sounds", 'b'},
  {"taps", "Sound", "Tap sound", 'e'},
  {"brightness", "Display", "Brightness", 'p'},
  {"timeout", "Display", "Screen timeout", 'e'},
  {"resume", "Display", "Resume where it was for", 'e'},
  {"aod", "Display", "Always-on display", 'b'},
  {"tap_wake", "Display", "Tap to wake", 'b'},
  {"rotation", "Display", "Rotation", 'e'},
  {"color", "Display", "Theme color", 'e'},
  {"style", "Display", "Style", 'e'},
  {"wallpaper", "Display", "Wallpaper", 'b'},
  {"backdrop", "Display", "Wallpaper picture", 'e'},
  {"wall_match", "Display", "Wallpaper matches theme", 'b'},
  {"tilt_light", "Display", "Glass tilt light", 'b'},
  {"lift_wake", "Display", "Lift to wake", 'b'},
  {"flip_quiet", "Display", "Flip to quiet", 'b'},
  {"face", "Clock", "Clock face", 'e'},
  {"format", "Clock", "Format", 'e'},
  {"dst", "Clock", "Daylight saving", 'e'},
  {"mesh_time", "Clock", "Time from the mesh", 'b'},
  {"night_dim", "Modes", "Dim at night", 'b'},
  {"night_from", "Modes", "Night from", 'e'},
  {"night_until", "Modes", "Night until", 'e'},
  {"night_level", "Modes", "Dim to", 'e'},
  {"night_dnd", "Modes", "Do not disturb", 'b'},
  {"low_power", "Modes", "Low power mode", 'b'},
  {"lp_auto", "Modes", "Low power on at", 'e'},
  {"batt_show", "Battery", "Battery shows", 'e'},
  {"batt_graph", "Battery", "Battery graph", 'e'},
  {"batt_warn", "Battery", "Low battery alert", 'e'},
  {"chg_limit", "Battery", "Charge to", 'e'},
  {"batt_colors", "Battery", "Battery colors", 'b'},
  {"sleep", "Battery", "Sleep (screen off)", 'b'},
  {"starlit_sounds", "Extras", "Starlit sounds", 'b'},
  {"name", "System", "Node name", 't'},
};

// Some menus list their options in an order other than how they're stored: index <-> stored value
static const uint8_t VS_BACKDROP_ORDER[5] = {0, 1, 2, 4, 5};  // Aurora, Dunes, Blend, Petals, Arcane ("None": the wallpaper switch)
static const char* const VS_BACKDROP_NAMES[5] = {"Aurora", "Dunes", "Blend", "Petals", "Arcane"};
static const uint8_t VS_VOLUME_ORDER[4] = {0, 1, 3, 2};  // Off, Low, Mid, High
static const char* const VS_VOLUME_NAMES[4] = {"Off", "Low", "Mid", "High"};

bool UITask::vsShown(int id) const {  // on this board
  switch (id) {
#ifdef VESPER_TDECK  // (no AMOLED, one screen direction, no motion sensor, a fixed charger)
    case VS_AOD: case VS_ROTATION: case VS_LIFT_WAKE: case VS_FLIP_QUIET: case VS_CHG_LIMIT: return false;
#endif
    case VS_SLEEP: return board.sleepSupported();
    default: return true;
  }
}

int UITask::vsCount(int id) const {  // options (e), or the most (p)
  switch (id) {
    case VS_COLOR: return NUM_THEMES;
    case VS_STYLE: return 2;
    case VS_BACKDROP: return 5;
    case VS_BRIGHTNESS: return 100;
    case VS_TIMEOUT: return sizeof(TIMEOUT_SECS) / sizeof(TIMEOUT_SECS[0]);
    case VS_RESUME: return NUM_RESUME;
    case VS_ROTATION: return 5;
    case VS_NIGHT_FROM: case VS_NIGHT_UNTIL: return 24;
    case VS_NIGHT_LEVEL: return NUM_NIGHT_LEVELS;
    case VS_VOLUME: return 4;
    case VS_ALERTS: return 3;
    case VS_TAPS: return 9;
    case VS_SND_THEME: return SF32Sound::THEMES;
    case VS_SND_DIRECT: case VS_SND_CHANNEL: return SF32Sound::CHIMES + 1;
    case VS_FACE: return NUM_CLOCK_FACES;
    case VS_FORMAT: return 2;
    case VS_DST: return DST_RULES;
    case VS_LP_AUTO: return NUM_LP_AUTO;
    case VS_BATT_SHOW: return 2;
    case VS_BATT_GRAPH: return NUM_BATT_GRAPH;
    case VS_BATT_WARN: return NUM_BATT_WARN;
    case VS_CHG_LIMIT: return NUM_CHG_LIMITS;
    case VS_RESEND: return NUM_RESEND;
    case VS_ADV_NEARBY: return NUM_ADV_NEARBY;
    case VS_ADV_MESH: return NUM_ADV_MESH;
    case VS_ADV_HOLD: return 2;
    case VS_REGION: return REGION_NAME_LEN - 1;  // text: its most bytes
    case VS_BT_NAME: return BLE_NAME_MAX;
    case VS_NODE_NAME: return sizeof(_node_prefs->node_name) - 1;
    case VS_SPAM_NAMES: return SPAM_BLOCKS;  // lists: their most
    case VS_SPAM_WORDS: return SPAM_WORDS;
    default: return 2;  // on / off
  }
}

void UITask::vsOptLabel(int id, int k, char* out) const {  // option k's name, as the board's menus show it
  static const char* const ROT_NAMES[] = {"Normal", "Flipped", "Auto", "Right", "Left"};
  static const char* const TAP_NAMES[] = {"Off", "Click", "Pop", "Tick", "Thump", "Bubble", "Chirp", "Type", "Theme"};
  static const char* const ALERT_NAMES[] = {"All", "Direct", "Off"};
  static const char* const RESEND_NAMES[] = {"Off", "1x", "2x", "3x"};
  int pct;
  switch (id) {
    case VS_COLOR: strcpy(out, THEMES[k].name); break;
    case VS_STYLE: strcpy(out, k ? "Glass" : "Normal"); break;
    case VS_BACKDROP: strcpy(out, VS_BACKDROP_NAMES[k]); break;
    case VS_TIMEOUT: timeoutLabel(out, k); if (char* nl = strchr(out, '\n')) *nl = ' '; break;
    case VS_RESUME: resumeLabel(out, k); break;
    case VS_ROTATION: strcpy(out, ROT_NAMES[k]); break;
    case VS_NIGHT_FROM: case VS_NIGHT_UNTIL: fmtHour(out, k, _ui_prefs.clock24); break;
    case VS_NIGHT_LEVEL: sprintf(out, "%d%%", NIGHT_LEVELS[k]); break;
    case VS_VOLUME: strcpy(out, VS_VOLUME_NAMES[k]); break;
    case VS_ALERTS: strcpy(out, ALERT_NAMES[k]); break;
    case VS_TAPS: strcpy(out, TAP_NAMES[k]); break;
    case VS_SND_THEME: strcpy(out, SF32Sound::themeName(k)); break;
    case VS_SND_DIRECT: case VS_SND_CHANNEL: strcpy(out, SF32Sound::chimeName(k)); break;
    case VS_FACE: strcpy(out, CLOCK_FACE_NAMES[k]); break;
    case VS_FORMAT: strcpy(out, k ? "24 h" : "12 h"); break;
    case VS_DST: strcpy(out, DST_NAMES[k]); break;
    case VS_LP_AUTO: pct = LP_AUTO_LEVELS[k]; if (pct) sprintf(out, "%d%%", pct); else strcpy(out, "Never"); break;
    case VS_BATT_SHOW: strcpy(out, k ? "% only" : "Icon + %"); break;
    case VS_BATT_GRAPH: sprintf(out, "%d h", BATT_GRAPH_HOURS[k]); break;
    case VS_BATT_WARN: pct = BATT_WARN_LEVELS[k]; if (pct) sprintf(out, "%d%%", pct); else strcpy(out, "Off"); break;
    case VS_CHG_LIMIT: sprintf(out, "%d%%", CHG_LIMITS[k]); break;
    case VS_RESEND: strcpy(out, RESEND_NAMES[k]); break;
    case VS_ADV_NEARBY: advHoursLabel(out, ADV_NEARBY_HOURS[k]); break;
    case VS_ADV_MESH: advHoursLabel(out, ADV_MESH_HOURS[k]); break;
    case VS_ADV_HOLD: strcpy(out, k ? "Mesh" : "Nearby"); break;
    default: strcpy(out, k ? "On" : "Off"); break;
  }
  // the app splits lists on ';' and fields on '|': never in a name
  for (char* c = out; *c; c++) if (*c == ';' || *c == '|') *c = ' ';
}

static int vsIndexOf(const uint8_t* order, int n, int stored) {
  for (int k = 0; k < n; k++) if (order[k] == stored) return k;
  return 0;
}

int UITask::vsGet(int id) const {
  const SF32UIPrefs& p = _ui_prefs;
  switch (id) {
    case VS_COLOR: return themeIndex();
    case VS_STYLE: return p.glass ? 1 : 0;
    case VS_BACKDROP: return vsIndexOf(VS_BACKDROP_ORDER, 5, p.glass_bg % 6);
    case VS_WALLPAPER: return p.wall_on;
    case VS_WALL_MATCH: return p.wall_match;
    case VS_TILT_LIGHT: return p.glass_light;
    case VS_BATT_COLORS: return p.batt_colors;
    case VS_BRIGHTNESS: return brightnessPct(p.brightness_idx);
    case VS_TIMEOUT: return p.timeout_idx;
    case VS_RESUME: return p.resume_idx;
    case VS_AOD: return p.aod;
    case VS_TAP_WAKE: return p.tap_wake;
    case VS_ROTATION: return p.rotation % 5;
    case VS_LIFT_WAKE: return p.lift_wake;
    case VS_FLIP_QUIET: return p.flip_quiet;
    case VS_NIGHT_DIM: return p.night_on;
    case VS_NIGHT_FROM: return p.night_from % 24;
    case VS_NIGHT_UNTIL: return p.night_until % 24;
    case VS_NIGHT_LEVEL: return p.night_level % NUM_NIGHT_LEVELS;
    case VS_NIGHT_DND: return p.night_dnd;
    case VS_VOLUME: return vsIndexOf(VS_VOLUME_ORDER, 4, p.sound % 4);
    case VS_ALERTS: return p.alerts % 3;
    case VS_TAPS: return p.touch_snd % 9;
    case VS_SND_THEME: return _snd_theme;
    case VS_SND_DIRECT: return _snd_direct;
    case VS_SND_CHANNEL: return _snd_channel;
    case VS_SND_EVENTS: return _snd_events;
    case VS_PET_SOUND: return p.pet_sound;
    case VS_FACE: return p.clock_face % NUM_CLOCK_FACES;
    case VS_FORMAT: return p.clock24 ? 1 : 0;
    case VS_DST: return p.dst_rule;
    case VS_MESH_TIME: return p.mesh_time;
    case VS_LOW_POWER: return lowPower() ? 1 : 0;
    case VS_LP_AUTO: return p.lp_auto % NUM_LP_AUTO;
    case VS_SLEEP: return p.power_save;
    case VS_BATT_SHOW: return p.batt_icon ? 0 : 1;
    case VS_BATT_GRAPH: return p.batt_graph % NUM_BATT_GRAPH;
    case VS_BATT_WARN: return p.batt_warn % NUM_BATT_WARN;
    case VS_CHG_LIMIT: return p.chg_limit % NUM_CHG_LIMITS;
    case VS_RESEND: return p.resend % NUM_RESEND;
    case VS_ADV_NEARBY: return p.adv_nearby % NUM_ADV_NEARBY;
    case VS_ADV_MESH: return p.adv_mesh % NUM_ADV_MESH;
    case VS_ADV_HOLD: return p.adv_page_mesh;
    case VS_REGION: case VS_BT_NAME: case VS_NODE_NAME: { const char* t = vsText(id); return t ? strlen(t) : 0; }
    case VS_SPAM_NAMES: return spam_filter.blockCount();
    case VS_SPAM_WORDS: return spam_filter.wordCount();
  }
  return 0;
}

const char* UITask::vsText(int id) const {  // a text setting's text
  switch (id) {
    case VS_REGION: return regionInUse();
    case VS_BT_NAME: return _node_prefs ? _node_prefs->ble_name : "";
    case VS_NODE_NAME: return _node_prefs ? _node_prefs->node_name : "";
  }
  return NULL;
}

// ---- typed text: the T-Deck's keyboard (textDone etc.) and the app, the same checks ----
// Trimmed (no spaces at either end) into out; false if longer than max bytes (the keyboard can't
// type more; the app is told rather than the text cut short)
static bool vsTrim(char* out, size_t max, const char* s) {
  while (*s == ' ') s++;
  size_t n = strlen(s);
  while (n > 0 && s[n - 1] == ' ') n--;
  if (n > max) return false;
  memcpy(out, s, n);
  out[n] = 0;
  return true;
}
static char s_vs_err[32];
static const char* vsTooLong(int max) { snprintf(s_vs_err, sizeof(s_vs_err), "Too long (%d bytes at most)", max); return s_vs_err; }

const char* UITask::nodeNameSet(const char* s, bool* changed) {  // About > Name: the node's name on the mesh
  *changed = false;
  char nm[sizeof(_node_prefs->node_name)];
  if (!vsTrim(nm, sizeof(nm) - 1, s)) return vsTooLong(sizeof(nm) - 1);
  if (!nm[0]) return "A name is needed";
  if (!AdvertDataParser::isValidName(nm)) return "Not allowed: [ ] \\ : , ? *";  // (MeshCore's rule)
  if (strcmp(nm, _node_prefs->node_name) == 0) return NULL;
  StrHelper::strncpy(_node_prefs->node_name, nm, sizeof(_node_prefs->node_name));
  the_mesh.savePrefs();
  board.logEvent("Name changed", NULL);
  *changed = true;
  return NULL;
}

const char* UITask::bleNameSet(const char* s, bool* changed) {  // Bluetooth > Name: from the next start
  *changed = false;
  char nm[BLE_NAME_MAX + 1];
  if (!vsTrim(nm, BLE_NAME_MAX, s)) return vsTooLong(BLE_NAME_MAX);
  if (!AdvertDataParser::isValidName(nm)) return "Not allowed: [ ] \\ : , ? *";
  if (strcmp(nm, _node_prefs->ble_name) == 0) return NULL;
  StrHelper::strncpy(_node_prefs->ble_name, nm, sizeof(_node_prefs->ble_name));
  the_mesh.savePrefs();
  *changed = true;
  return NULL;
}

const char* UITask::spamAdd(bool name, const char* s) {  // Spam filter > Blocked / Words: Add
  char t[SPAM_LEN];
  if (!vsTrim(t, SPAM_LEN - 1, s)) return vsTooLong(SPAM_LEN - 1);
  if (!t[0]) return "Empty";
  bool ok = name ? spam_filter.blockName(t) : spam_filter.addWord(t);
  if (!ok) return "The list is full";
  if (!spam_filter.on()) spam_filter.setOn(true);  // (a rule added: the filter on, or it does nothing)
  return NULL;
}

const char* UITask::regionSet(const char* s) {  // Region: Add by name (used at once), or "" for none
  char t[REGION_NAME_LEN + 1];
  if (!vsTrim(t, REGION_NAME_LEN, s)) return vsTooLong(REGION_NAME_LEN - 1);  // (one more: a leading '#')
  if (!t[0]) {
    if (regionInUse()[0]) { regionUse(NULL); board.logEvent("Region set", "none"); }
    return NULL;
  }
  regionsLoad();
  const char* nm = t[0] == '#' ? t + 1 : t;
  if (!regionNameOk(nm)) return nm[0] == '$' ? "Private regions can't be added here" : "Not a region name";
  if (regionsAdd(nm)) regionsSave();
  regionUse(nm);
  board.logEvent("Region set", nm);
  return NULL;
}

// v already checked against the setting's range. As the board's own menu rows do, minus the
// sound previews (a phone changing a setting shouldn't make the board beep).
void UITask::vsSet(int id, int v) {
  SF32UIPrefs& p = _ui_prefs;
  switch (id) {
    case VS_COLOR: setTheme(v); break;  // (applies and saves)
    case VS_STYLE: p.glass = v; matchWallpaper(); applyStyle(); break;
    case VS_BACKDROP: p.glass_bg = VS_BACKDROP_ORDER[v]; applyStyle(); break;
    case VS_WALLPAPER: p.wall_on = v; applyStyle(); break;
    case VS_WALL_MATCH: p.wall_match = v; matchWallpaper(); applyStyle(); break;
    case VS_TILT_LIGHT: p.glass_light = v; break;
    case VS_BATT_COLORS: p.batt_colors = v; applyStyle(); break;
    case VS_BRIGHTNESS: p.brightness_idx = (uint8_t)v; applyBrightness(); break;  // (10-100: a percentage)
    case VS_TIMEOUT: p.timeout_idx = v; break;
    case VS_RESUME: p.resume_idx = v; break;
    case VS_AOD: p.aod = v; break;
    case VS_TAP_WAKE: p.tap_wake = v; touch_input.setTapWake(v); break;
    case VS_ROTATION: p.rotation = v; applyMotion(); applyRotation(); break;
    case VS_LIFT_WAKE: p.lift_wake = v; applyMotion(); break;
    case VS_FLIP_QUIET: p.flip_quiet = v; applyMotion(); break;
    case VS_NIGHT_DIM: p.night_on = v; applyBrightness(); break;
    case VS_NIGHT_FROM: p.night_from = v; applyBrightness(); break;
    case VS_NIGHT_UNTIL: p.night_until = v; applyBrightness(); break;
    case VS_NIGHT_LEVEL: p.night_level = v; applyBrightness(); break;
    case VS_NIGHT_DND: p.night_dnd = v; break;
    case VS_VOLUME: p.sound = VS_VOLUME_ORDER[v]; break;
    case VS_ALERTS: p.alerts = v; break;
    case VS_TAPS: p.touch_snd = v; break;
    case VS_SND_THEME: _snd_theme = v; saveSoundPrefs(); return;
    case VS_SND_DIRECT: _snd_direct = v; saveSoundPrefs(); return;
    case VS_SND_CHANNEL: _snd_channel = v; saveSoundPrefs(); return;
    case VS_SND_EVENTS: _snd_events = v; saveSoundPrefs(); return;
    case VS_PET_SOUND: p.pet_sound = v; break;
    case VS_FACE: p.clock_face = v; break;
    case VS_FORMAT: p.clock24 = v; break;
    case VS_DST: p.dst_rule = v; break;
    case VS_MESH_TIME: p.mesh_time = v; break;
    case VS_LOW_POWER:  // as the menu's row: turning off an automatic one keeps it off this discharge
      if (!v && lowPower()) { if (p.low_power == 2) _batt_watch.lowPowerOffByHand(); setLowPower(0); }
      else if (v && !lowPower()) setLowPower(1);
      return;  // (setLowPower saves)
    case VS_LP_AUTO: p.lp_auto = v; break;
    case VS_SLEEP: p.power_save = v; break;
    case VS_BATT_SHOW: p.batt_icon = v ? 0 : 1; applyBattery(); break;
    case VS_BATT_GRAPH: p.batt_graph = v; applyBattery(); break;
    case VS_BATT_WARN: p.batt_warn = v; _batt_watch.rearm(); applyBattery(); break;
    case VS_CHG_LIMIT: p.chg_limit = v; applyBattery(); break;
    case VS_RESEND: p.resend = v; break;
    case VS_ADV_NEARBY: p.adv_nearby = v; break;
    case VS_ADV_MESH: p.adv_mesh = v; break;
    case VS_ADV_HOLD: p.adv_page_mesh = v; break;
  }
  if (id != VS_COLOR) saveUIPrefs();
}

static int vsFind(const char* key, size_t len) {
  for (int i = 0; i < VS_COUNT; i++)
    if (strlen(VSETTINGS[i].key) == len && strncmp(VSETTINGS[i].key, key, len) == 0) return i;
  return -1;
}

#define VS_REPLY_MAX 150  // MeshCore's reply_buf is 166, less a 3-byte "xx|" prefix it may echo

void UITask::vsChanged() {  // after a change from the app
  _next_refresh = 0;  // redraw with the new look
  if (curr == menu) { ((MenuScreen*)menu)->keepScrollOnce(); openMenu(_menu_kind); }  // an open menu shows it
}

bool UITask::vesperCommand(const char* cmd, char* reply) {
  if (strcmp(cmd, "info") == 0) {
    // n: how many to ask "key" for (one not on this board answers "<i>|<key>|-")
    snprintf(reply, VS_REPLY_MAX, "api=1 ver=%s board=%s n=%d", VESPER_VERSION, UI_BOARD, VS_COUNT);
    return true;
  }
  int i, from;
  const char* sp;
  if (sscanf(cmd, "key %d", &i) == 1) {
    if (i < 0 || i >= VS_COUNT) { strcpy(reply, "err no such setting"); return true; }
    const VSetting& s = VSETTINGS[i];
    if (!vsShown(i)) { snprintf(reply, VS_REPLY_MAX, "%d|%s|-", i, s.key); return true; }  // not on this board
    char cnt[12];
    if (s.type == 'p') snprintf(cnt, sizeof(cnt), "%d-%d", BRIGHTNESS_MIN_PCT, vsCount(i));
    else snprintf(cnt, sizeof(cnt), "%d", vsCount(i));
    snprintf(reply, VS_REPLY_MAX, "%d|%s|%s|%s|%c|%d|%s", i, s.key, s.group, s.label, s.type, vsGet(i), cnt);
    return true;
  }
  if (sscanf(cmd, "item %d %d", &i, &from) == 2) {  // a list's item: "<k>|<text>"
    if (i < 0 || i >= VS_COUNT || VSETTINGS[i].type != 'l' || !vsShown(i)) { strcpy(reply, "err not a list"); return true; }
    if (from < 0 || from >= vsGet(i)) { strcpy(reply, "err no such item"); return true; }
    const char* t = "?";
    if (i == VS_SPAM_NAMES) t = spam_filter.block(from).name[0] ? spam_filter.block(from).name : "?";
    if (i == VS_SPAM_WORDS) t = spam_filter.word(from);
    int n = snprintf(reply, VS_REPLY_MAX, "%d|%s", from, t);
    if (i == VS_SPAM_NAMES && spam_filter.block(from).is_key && n < VS_REPLY_MAX - 7) strcat(reply, " (key)");  // (a direct-message sender, by key)
    return true;
  }
  if ((strncmp(cmd, "add ", 4) == 0 || strncmp(cmd, "del ", 4) == 0) && (sp = strchr(cmd + 4, ' ')) != NULL) {
    int id = vsFind(cmd + 4, sp - (cmd + 4));
    if (id < 0 || VSETTINGS[id].type != 'l' || !vsShown(id)) { strcpy(reply, "err not a list"); return true; }
    if (cmd[0] == 'a') {
      const char* err = spamAdd(id == VS_SPAM_NAMES, sp + 1);
      if (err) { snprintf(reply, VS_REPLY_MAX, "err %s", err); return true; }
    } else {
      char* end;
      long k = strtol(sp + 1, &end, 10);
      if (end == sp + 1 || *end || k < 0 || k >= vsGet(id)) { strcpy(reply, "err no such item"); return true; }
      if (id == VS_SPAM_NAMES) spam_filter.unblock((int)k); else spam_filter.removeWord((int)k);
    }
    vsChanged();
    sprintf(reply, "ok %d", vsGet(id));
    return true;
  }
  if (sscanf(cmd, "opt %d %d", &i, &from) == 2) {
    if (i < 0 || i >= VS_COUNT || VSETTINGS[i].type != 'e') { strcpy(reply, "err no options"); return true; }
    int n = vsCount(i), len = snprintf(reply, VS_REPLY_MAX, "%d|", from);
    for (int k = from < 0 ? 0 : from; k < n; k++) {
      char lab[40];
      vsOptLabel(i, k, lab);
      int need = strlen(lab) + (k > from ? 1 : 0);
      if (len + need >= VS_REPLY_MAX) break;  // the rest: asked for again from here
      len += snprintf(reply + len, VS_REPLY_MAX - len, "%s%s", k > from ? ";" : "", lab);
    }
    return true;
  }
  if (strncmp(cmd, "get ", 4) == 0) {
    int id = vsFind(cmd + 4, strlen(cmd + 4));
    if (id < 0 || !vsShown(id)) { strcpy(reply, "err no such setting"); return true; }
    if (VSETTINGS[id].type == 't') snprintf(reply, VS_REPLY_MAX, "%s", vsText(id));
    else sprintf(reply, "%d", vsGet(id));
    return true;
  }
  if (strncmp(cmd, "set ", 4) == 0) {
    sp = strchr(cmd + 4, ' ');
    int id = vsFind(cmd + 4, sp ? (size_t)(sp - (cmd + 4)) : strlen(cmd + 4));
    if (id < 0 || !vsShown(id)) { strcpy(reply, "err no such setting"); return true; }
    if (VSETTINGS[id].type == 't') {  // the rest of the line, spaces and all ("set <key>" alone: empty,
      const char* val = sp ? sp + 1 : "";  // in case a trailing space was trimmed on the way)
      bool changed = false;
      const char* err = id == VS_NODE_NAME ? nodeNameSet(val, &changed)
                      : id == VS_BT_NAME ? bleNameSet(val, &changed) : regionSet(val);
      if (err) { snprintf(reply, VS_REPLY_MAX, "err %s", err); return true; }
      vsChanged();
      snprintf(reply, VS_REPLY_MAX, "ok %s", vsText(id));
      return true;
    }
    if (VSETTINGS[id].type == 'l') { strcpy(reply, "err a list: add, del"); return true; }
    if (!sp) { strcpy(reply, "err set <key> <value>"); return true; }
    char* end;
    long v = strtol(sp + 1, &end, 10);
    if (end == sp + 1 || *end) { strcpy(reply, "err not a number"); return true; }
    char t = VSETTINGS[id].type;
    long lo = t == 'p' ? BRIGHTNESS_MIN_PCT : 0, hi = t == 'p' ? vsCount(id) : t == 'b' ? 1 : vsCount(id) - 1;
    if (v < lo || v > hi) { snprintf(reply, VS_REPLY_MAX, "err %ld-%ld", lo, hi); return true; }
    vsSet(id, (int)v);
    vsChanged();
    sprintf(reply, "ok %d", vsGet(id));
    return true;
  }
  strcpy(reply, "err vesper: info, key, opt, get, set, item, add, del");
  return true;
}

// The board's CLI hook: "vesper ..." here, anything else on to the hook that was there before
// (the SF32's USB-console tools, target.cpp).
static UITask* s_vesper_ui = nullptr;
static bool (*s_vesper_prev_hook)(const char*, uint32_t, char*) = nullptr;
static bool vesperCliHook(const char* command, uint32_t sender_timestamp, char* reply) {
  if (s_vesper_ui && sender_timestamp == 0 && strncmp(command, "vesper", 6) == 0 && (command[6] == ' ' || !command[6])) {
    const char* c = command + 6;
    while (*c == ' ') c++;
    return s_vesper_ui->vesperCommand(c, reply);
  }
  return s_vesper_prev_hook && s_vesper_prev_hook(command, sender_timestamp, reply);
}
void UITask::vesperCliBegin() {
  s_vesper_ui = this;
  s_vesper_prev_hook = board.commandHook();
  board.setCommandHook(vesperCliHook);
}
