// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// The Vesper app's commands: Vesper's own settings read and changed from a phone (app/ in the repo).
// The commands, their replies and the settings' list are Vesper's logic (src/vesper/VesperCli,
// with its tests; the protocol is described there); here, the board's side: which settings it has,
// their options, values and changes (each through what the board's own menu does for it), and
// the hook into MeshCore's CLI. Only a local CLI (sender_timestamp 0: the app or USB) gets them,
// never a remote admin over the mesh.

#include "../vesper/VesperCli.h"

bool UITask::vsShown(int id) const {  // on this board
  switch (id) {
#ifdef VESPER_TDECK  // (no AMOLED, one screen direction, no motion sensor, a fixed charger)
    case VS_AOD: case VS_ROTATION: case VS_LIFT_WAKE: case VS_FLIP_QUIET: case VS_CHG_LIMIT: return false;
    case VS_TILT_LIGHT: return false;  // (its menu hides it too: no motion sensor; 2026-12-20)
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

// ---- typed text: the T-Deck's keyboard (textDone etc.) and the app, the same checks (vsTrim,
// vsTooLong: src/vesper/VesperCli) ----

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

// the board's answers for the app's commands
class UICliHost : public VesperCliHost {
  UITask& _ui;

public:
  explicit UICliHost(UITask& ui) : _ui(ui) {}
  bool shown(int id) const override { return _ui.vsShown(id); }
  int count(int id) const override { return _ui.vsCount(id); }
  void optLabel(int id, int k, char* out) const override { _ui.vsOptLabel(id, k, out); }
  int get(int id) const override { return _ui.vsGet(id); }
  const char* text(int id) const override { return _ui.vsText(id); }
  void set(int id, int v) override { _ui.vsSet(id, v); }
  const char* setText(int id, const char* s, bool* changed) override {
    return id == VS_NODE_NAME ? _ui.nodeNameSet(s, changed) : id == VS_BT_NAME ? _ui.bleNameSet(s, changed) : _ui.regionSet(s);
  }
  const char* listItem(int id, int k, bool* by_key) const override {
    if (id == VS_SPAM_NAMES) { *by_key = spam_filter.block(k).is_key; return spam_filter.block(k).name; }
    if (id == VS_SPAM_WORDS) return spam_filter.word(k);
    return "";
  }
  const char* listAdd(int id, const char* s) override { return _ui.spamAdd(id == VS_SPAM_NAMES, s); }
  void listDel(int id, int k) override {
    if (id == VS_SPAM_NAMES) spam_filter.unblock(k); else spam_filter.removeWord(k);
  }
  void changed() override { _ui.vsChanged(); }
};

void UITask::vsChanged() {  // after a change from the app
  _next_refresh = 0;  // redraw with the new look
  if (curr == menu) { ((MenuScreen*)menu)->keepScrollOnce(); openMenu(_menu_kind); }  // an open menu shows it
}

bool UITask::vesperCommand(const char* cmd, char* reply) {
  if (strcmp(cmd, "batt") == 0) {  // the charge as this screen shows it (MeshCore's own answer is only the voltage)
    snprintf(reply, VS_REPLY_MAX, "%d", sf32ShownPercent(getBattMilliVolts()));
    return true;
  }
  UICliHost host(*this);
  bool r = vesper::vesperCommand(host, cmd, reply, VESPER_VERSION, UI_BOARD);
#ifdef VESPER_TDECK
  // "info": the firmware update over Bluetooth too (TDeckUpdate.cpp): ota=<this build> (the app
  // offers only updates of the same build; boards without it don't say ota=), id=<the board, as
  // packages name it>, and wifi=1: it can be reached over Wi-Fi (Remote access, TDeckNetRemote.cpp)
  if (r && strcmp(cmd, "info") == 0) {
    size_t n = strlen(reply);
    snprintf(reply + n, VS_REPLY_MAX - n, " ota=%s id=%s wifi=1", tdeckUpdateVariant(), tdeckBoardInfo().id);
  }
#endif
  // batt=1: "batt" answers
  if (r && strcmp(cmd, "info") == 0) { size_t n = strlen(reply); snprintf(reply + n, VS_REPLY_MAX - n, " batt=1"); }
  return r;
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
