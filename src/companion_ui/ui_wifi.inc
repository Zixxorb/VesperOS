// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// T-Deck only (VESPER_TDECK): Settings > Wi-Fi, and typing on the keyboard.
// Wi-Fi sets the clock from the internet (src/tdeck/TDeckWifi.cpp): saved networks (up to 5,
// the strongest in range is used), Clock from Wi-Fi (on: after start-up while the clock isn't
// known, then daily), Sync now. Adding a network: it scans, you pick one and type its password.
#ifdef VESPER_TDECK
#include "TDeckWifi.h"
#include "TDeckKeys.h"
#include "TDeckNetRemote.h"

// A line of text typed on the keyboard: Enter (or a trackball press) is done, Backspace deletes
// (on an empty field: cancel), swipe right cancels.
class TextEntryScreen : public UIScreen {
  UITask* _task;
  char _title[20], _prompt[40], _buf[65];
  uint8_t _max = 64, _purpose = 0;
  bool _masked = false;              // a password: dots, the last character shown for a moment
  unsigned long _typed_at = 0;
public:
  TextEntryScreen(UITask* task) : _task(task) {}
  void begin(uint8_t purpose, const char* title, const char* prompt, uint8_t max, const char* start = "", bool masked = false) {
    _purpose = purpose;
    _masked = masked;
    snprintf(_title, sizeof(_title), "%s", title);
    snprintf(_prompt, sizeof(_prompt), "%s", prompt);
    _max = max < sizeof(_buf) - 1 ? max : sizeof(_buf) - 1;
    snprintf(_buf, _max + 1, "%s", start);
  }
  uint8_t purpose() const { return _purpose; }
  const char* text() const { return _buf; }

  // a character from the keyboard (TDeckKeys: '\b', '\r' or printable)
  void onChar(char c) {
    size_t n = strlen(_buf);
    if (c == '\r') { _task->textDone(true); return; }
    if (c == '\b') {
      if (n) _buf[n - 1] = 0;
      else _task->textDone(false);
      return;
    }
    if (n < _max) { _buf[n] = c; _buf[n + 1] = 0; _typed_at = millis(); }
  }

  int render(DisplayDriver& display) override {
    SF32Display& d = (SF32Display&)display;
    themeHeader(display, _title, _task->getBattMilliVolts());
    d.setTextSize(1);
    d.setColor(UIColor::secondary_txt);
    d.drawTextCentered(UI_CX, 28, _prompt);
    themeCard(display, 4, 40, UI_W - 8, 44);
    // the text, wrapped (with a cursor that blinks)
    char shown[sizeof(_buf) + 2];
    snprintf(shown, sizeof(shown), "%s%s", _buf, (millis() / 500) % 2 ? "_" : " ");
    if (_masked) {  // a password: '*' for each character, the one just typed shown for a second
      size_t n = strlen(_buf);
      bool last = n && millis() - _typed_at < 1000;
      for (size_t i = 0; i < n; i++) if (i + 1 < n || !last) shown[i] = '*';
    }
    d.setColor(UIColor::primary_txt);
    int y = 44, start = 0, len = strlen(shown);
    while (start < len && y < 80) {
      int end = len;
      char line[sizeof(shown)];
      for (;;) {  // as much as fits in the card
        memcpy(line, shown + start, end - start);
        line[end - start] = 0;
        if (d.getTextWidth(line) <= UI_W - 16 || end - start <= 1) break;
        end--;
      }
      d.setCursor(8, y);
      d.print(line);
      start = end;
      y += 11;
    }
    d.setColor(UIColor::secondary_txt);
    d.drawTextCentered(UI_CX, 92, "Enter: done   Bksp: delete");
    d.drawTextCentered(UI_CX, 104, "swipe right: cancel");
    return 250;
  }

  bool handleInput(char c) override {
    if (c == KEY_ENTER) { _task->textDone(true); return true; }  // (the trackball press)
    return false;
  }
};

enum { TEXT_WIFI_SSID = 1, TEXT_WIFI_PASS, TEXT_REGION, TEXT_SPAM_NAME, TEXT_SPAM_WORD, TEXT_BT_NAME, TEXT_NODE_NAME };

void UITask::openText(uint8_t purpose, const char* title, const char* prompt, uint8_t max, const char* start) {
  if (!text_screen) text_screen = new TextEntryScreen(this);
  ((TextEntryScreen*)text_screen)->begin(purpose, title, prompt, max, start, purpose == TEXT_WIFI_PASS);
  _auto_off = millis() + (autoOffMillis() > 60000UL ? autoOffMillis() : 60000UL);  // (a minute to start typing)
  if (curr != text_screen) _text_return_kind = (MenuKind)_menu_kind;
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_LEFT);
  setCurrScreen(text_screen);
}

// the text screen finished: ok = Enter, else cancelled
void UITask::textDone(bool ok) {
  TextEntryScreen* t = (TextEntryScreen*)text_screen;
  const char* s = t->text();
  if (ok && t->purpose() == TEXT_WIFI_SSID) {
    if (!s[0]) return;  // (a name is needed)
    snprintf(_wifi_ssid, sizeof(_wifi_ssid), "%s", s);
    openText(TEXT_WIFI_PASS, "Password", _wifi_ssid, 64);
    return;
  }
  if (ok && t->purpose() == TEXT_WIFI_PASS) {
    if (s[0] && strlen(s) < 8) { showAlert("At least 8 characters", 1500); return; }  // (WPA's minimum; empty = open)
    tdeck_wifi::add(_wifi_ssid, s);
    tdeck_wifi::scanDone();
    showAlert("Saved: trying it...", 1500);
    tdeck_wifi::syncNow();
    ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_RIGHT);
    openMenu(_text_return_kind);  // (its menu stack again), then up to Wi-Fi: Back still works
    for (int k = 0; k < 4 && _menu_kind != MENU_WIFI && _menu_depth > 0; k++) openMenu(_menu_stack[_menu_depth - 1]);
    return;
  }
  if (ok && t->purpose() == TEXT_REGION) regionTyped(s);  // Region > Add by name (ui_regions.inc)
  if (ok && (t->purpose() == TEXT_SPAM_NAME || t->purpose() == TEXT_SPAM_WORD)) spamTyped(t->purpose(), s);  // ui_spam_menu.inc
  if (ok && t->purpose() == TEXT_BT_NAME) {  // Settings > Bluetooth > Name (MeshCore 1.19's ble_name)
    if (!AdvertDataParser::isValidName(s)) { showAlert("Not allowed: [ ] \\ : , ? *", 2000); return; }  // (MeshCore's rule)
    if (strcmp(s, _node_prefs->ble_name) != 0) {
      StrHelper::strncpy(_node_prefs->ble_name, s, sizeof(_node_prefs->ble_name));
      the_mesh.savePrefs();
      showAlert(s[0] ? "Saved: used from the next start" : "Default: from the next start", 2000);
    }
  }
  if (ok && t->purpose() == TEXT_NODE_NAME) {  // About > Name: the node's name on the mesh
    char nm[sizeof(_node_prefs->node_name)];
    const char* p = s;
    while (*p == ' ') p++;  // (no spaces at either end)
    snprintf(nm, sizeof(nm), "%s", p);
    for (int k = (int)strlen(nm) - 1; k >= 0 && nm[k] == ' '; k--) nm[k] = 0;
    if (!nm[0]) { showAlert("A name is needed", 1500); return; }
    if (!AdvertDataParser::isValidName(nm)) { showAlert("Not allowed: [ ] \\ : , ? *", 2000); return; }  // (MeshCore's rule)
    if (strcmp(nm, _node_prefs->node_name) != 0) {
      StrHelper::strncpy(_node_prefs->node_name, nm, sizeof(_node_prefs->node_name));
      the_mesh.savePrefs();
      board.logEvent("Name changed", NULL);
      showAlert("Saved: sent in your next advert", 2500);  // (the Bluetooth name: from the next start)
    }
  }
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_RIGHT);
  openMenu(_text_return_kind);
}

// Settings > Wi-Fi and its lists
void UITask::buildWifiMenu(MenuScreen& m, int kind) {
  char tmp[40];
  if (kind == MENU_WIFI) {
    m.begin("Wi-Fi");
    tdeck_wifi::status(tmp, sizeof(tmp));
    // the last sync, in local time (also while remote access keeps Wi-Fi connected: "busy",
    // and the status's own "Clock set 08:16 UTC" lost its "UTC" to the column's width)
    if (tdeck_wifi::lastSync() && (!tdeck_wifi::busy() || strncmp(tmp, "Clock set", 9) == 0)) {
      uint32_t t = tdeck_wifi::lastSync();
      time_t lt = (time_t)((int32_t)t + localOffsetSecs(t));
      struct tm tmv;
      gmtime_r(&lt, &tmv);
      strftime(tmp, sizeof(tmp), "set %H:%M", &tmv);
    }
    m.add("Clock", ACT_INFO, tmp);
    sprintf(tmp, "%d saved", tdeck_wifi::count());
    m.add("Networks", ACT_WIFI_NETS, tmp);  // (first after the status: nothing works until one is added)
    m.addSwitch("Clock from Wi-Fi", ACT_WIFI_AUTO, tdeck_wifi::autoSync());
    m.addSwitch("Zone from Wi-Fi", ACT_WIFI_ZONE, tdeck_wifi::autoZone());  // zone + daylight saving (ip-api.com)
    m.add("Sync now", ACT_WIFI_SYNC, tdeck_wifi::busy() ? "..." : "");
    // remote access over Wi-Fi (TDeckNetRemote): off unless switched on here; while on, how to reach it
    m.addSwitch("Remote access", ACT_WIFI_REMOTE, tdeck_remote::on());
    if (tdeck_remote::on()) {
      if (tdeck_wifi::connected()) { tdeck_wifi::ip(tmp, sizeof(tmp)); m.add("Address", ACT_INFO, tmp); }
      else m.add("Address", ACT_INFO, "connecting...");
      m.add("Key", ACT_INFO, tdeck_remote::key());
      if (tdeck_remote::clientConnected()) strcpy(tmp, "PC connected");
      else sprintf(tmp, "off in %lu min", (unsigned long)tdeck_remote::minutesLeft());
      m.add("Remote", ACT_INFO, tmp);
    }
  } else if (kind == MENU_WIFI_NETS) {
    m.begin("Networks");
    for (int i = 0; i < tdeck_wifi::count(); i++)
      m.add(tdeck_wifi::ssid(i), ACT_WIFI_SAVED + i, _wifi_forget == i ? "Forget?" : "");
    if (tdeck_wifi::count() < tdeck_wifi::MAX_NETS) m.add("Add network", ACT_WIFI_ADD);
    else m.add("Full: forget one", ACT_INFO);
  } else {  // MENU_WIFI_SCAN
    m.begin("Add network");
    if (tdeck_wifi::scanning()) {
      m.add("Looking...", ACT_INFO);
    } else {
      int n = tdeck_wifi::scanCount();
      if (n > WIFI_FOUND_ROWS) n = WIFI_FOUND_ROWS;
      for (int i = 0; i < n; i++) {
        sprintf(tmp, "%s%d", tdeck_wifi::scanOpen(i) ? "open " : "", tdeck_wifi::scanRssi(i));
        m.add(tdeck_wifi::scanSsid(i), ACT_WIFI_FOUND + i, tmp);
      }
      if (n == 0) m.add("None found", ACT_WIFI_ADD, "Again");
    }
    m.add("Other (type it)", ACT_WIFI_OTHER);  // a hidden network, or one out of range now
  }
  m.add("Back", ACT_MENU_BACK);
}

// a Wi-Fi row; true if handled
bool UITask::wifiAction(uint8_t act) {
  if (act >= ACT_WIFI_SAVED && act < ACT_WIFI_SAVED + tdeck_wifi::MAX_NETS) {  // tap: "Forget?", tap again: gone
    int i = act - ACT_WIFI_SAVED;
    if (_wifi_forget == i) { tdeck_wifi::forget(i); _wifi_forget = -1; showAlert("Forgotten", 1000); }
    else _wifi_forget = i;
    openMenu(MENU_WIFI_NETS);
    return true;
  }
  if (act >= ACT_WIFI_FOUND && act < ACT_WIFI_FOUND + WIFI_FOUND_ROWS) {
    int i = act - ACT_WIFI_FOUND;
    snprintf(_wifi_ssid, sizeof(_wifi_ssid), "%s", tdeck_wifi::scanSsid(i));
    if (tdeck_wifi::scanOpen(i)) {  // no password
      tdeck_wifi::add(_wifi_ssid, "");
      tdeck_wifi::scanDone();
      showAlert("Saved: trying it...", 1500);
      tdeck_wifi::syncNow();
      for (int k = 0; k < 4 && _menu_kind != MENU_WIFI && _menu_depth > 0; k++) openMenu(_menu_stack[_menu_depth - 1]);
    } else {
      openText(TEXT_WIFI_PASS, "Password", _wifi_ssid, 64);
    }
    return true;
  }
  switch (act) {
    case ACT_WIFI_MENU: _wifi_forget = -1; openMenu(MENU_WIFI); return true;
    case ACT_WIFI_AUTO: tdeck_wifi::setAutoSync(!tdeck_wifi::autoSync()); openMenu(MENU_WIFI); return true;
    case ACT_WIFI_ZONE: tdeck_wifi::setAutoZone(!tdeck_wifi::autoZone()); openMenu(MENU_WIFI); return true;
    case ACT_WIFI_REMOTE:
      if (!tdeck_remote::on() && tdeck_wifi::count() == 0) { showAlert("Add a network first", 1500); return true; }
      tdeck_remote::setOn(!tdeck_remote::on());
      openMenu(MENU_WIFI);
      return true;
    case ACT_WIFI_SYNC: tdeck_wifi::syncNow(); openMenu(MENU_WIFI); return true;
    case ACT_WIFI_NETS: _wifi_forget = -1; openMenu(MENU_WIFI_NETS); return true;
    case ACT_WIFI_ADD: tdeck_wifi::startScan(); openMenu(MENU_WIFI_SCAN); return true;
    case ACT_WIFI_OTHER: openText(TEXT_WIFI_SSID, "Network", "its name (as written)", 32); return true;
  }
  return false;
}

// The zone the lookup found (an IANA name, its country and the UTC offset now) as this UI's
// settings: a whole-hour standard offset and a daylight saving rule (US, EU or none).
static const char* const NO_DST_US_CA[] = {  // US / Canadian zones without daylight saving
  "America/Phoenix", "America/Regina", "America/Swift_Current", "America/Creston", "America/Dawson_Creek",
  "America/Fort_Nelson", "America/Whitehorse", "America/Dawson", "Pacific/Honolulu", "America/Atikokan",
  "America/Blanc-Sablon", NULL};
static const char* const NO_DST_EUROPE[] = {  // "Europe/..." zones without the EU's daylight saving
  "Europe/Moscow", "Europe/Minsk", "Europe/Istanbul", "Europe/Kaliningrad", "Europe/Samara", "Europe/Volgograd",
  "Europe/Saratov", "Europe/Ulyanovsk", "Europe/Astrakhan", "Europe/Kirov", "Europe/Simferopol", NULL};
static bool inList(const char* const* l, const char* s) {
  for (; *l; l++) if (strcmp(*l, s) == 0) return true;
  return false;
}

void UITask::applyWifiZone() {
  char name[48], cc[4];
  int off;
  if (!tdeck_wifi::takeZone(name, sizeof(name), cc, &off)) return;
  uint8_t rule = DST_OFF;
  if ((strcmp(cc, "US") == 0 || strcmp(cc, "CA") == 0) && !inList(NO_DST_US_CA, name)) rule = DST_US;
  else if ((strncmp(name, "Europe/", 7) == 0 && !inList(NO_DST_EUROPE, name)) || strcmp(name, "Atlantic/Canary") == 0 ||
           strcmp(name, "Atlantic/Madeira") == 0 || strcmp(name, "Atlantic/Faroe") == 0) rule = DST_EU;
  char extra[64], tz[12];
  uint32_t utc = rtc_clock.getCurrentTime();
  int std_m = off / 60;  // (half-hour zones too, since MeshCore 1.19)
  if (rule != DST_OFF && dstActive(rule, std_m - 60, utc)) std_m -= 60;  // summer time now: the standard offset is an hour less
  if (std_m == tzMins(_node_prefs->tz_offset) && rule == _ui_prefs.dst_rule) return;  // (as it was)
  _node_prefs->tz_offset = std_m / 60.0f;
  the_mesh.savePrefs();
  _ui_prefs.dst_rule = rule;
  saveUIPrefs();
  tzText(tz, sizeof(tz), std_m);
  snprintf(extra, sizeof(extra), "%s: %s, DST %s", name, tz, DST_NAMES[rule]);
  board.logEvent("Time zone from Wi-Fi", extra);
  _next_refresh = 0;
}

// every loop pass: Wi-Fi's steps; typing goes to the text screen; menus showing Wi-Fi refresh
void UITask::wifiLoop() {
  bool changed = tdeck_wifi::loop();
  if (changed) applyWifiZone();
  static bool was_on = false, was_pc = false;
  static unsigned long shown_at = 0;
  tdeck_remote::loop();
  bool r_on = tdeck_remote::on(), r_pc = tdeck_remote::clientConnected();
  if (r_on != was_on || r_pc != was_pc) { changed = true; _next_refresh = 0; }  // (the dot, the rows)
  if (r_on && millis() - shown_at > 30000) { shown_at = millis(); changed = true; }  // ("off in N min")
  was_on = r_on;
  was_pc = r_pc;
  // (a conversation's typing line too; screen off: keys only wake it, nothing typed)
  bool typing = ((curr == text_screen && text_screen) || (curr == conv_screen && conv_screen)) && _display && _display->isOn();
  tdeckKeysText(typing);
  // typing (a setting, a conversation): the screen times out as any screen, each key starting
  // it again; a setting's screen gets a minute at least (a pause in a long password). Dark,
  // it comes back to the same screen, the text kept, when woken within 5 minutes.
  if (typing) {
    char c;
    while (curr == text_screen && (c = tdeckTakeChar())) {
      ((TextEntryScreen*)text_screen)->onChar(c);
      _auto_off = millis() + (autoOffMillis() > 60000UL ? autoOffMillis() : 60000UL);
      _next_refresh = 0;
    }
    while (curr == conv_screen && conv_screen && (c = tdeckTakeChar())) {
      ((ConversationScreen*)conv_screen)->onChar(c);
      _auto_off = millis() + autoOffMillis();
      _next_refresh = 0;
    }
  }
  bool wifi_menu = curr == menu && (_menu_kind == MENU_WIFI || _menu_kind == MENU_WIFI_NETS || _menu_kind == MENU_WIFI_SCAN);
  if (changed && wifi_menu) openMenu(_menu_kind);  // (a scan finished, a sync ended: rebuilt in place)
  if (wifi_menu && tdeck_wifi::busy() && _display && _display->isOn())
    _auto_off = millis() + autoOffMillis();  // watching a scan or sync: the screen stays on until it ends
  if (!wifi_menu && curr != text_screen) tdeck_wifi::scanDone();  // left the Add network list
}
#endif  // VESPER_TDECK
