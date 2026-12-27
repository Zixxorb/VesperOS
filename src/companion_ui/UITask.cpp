// T-Display-SF32 copy of MeshCore's companion ui-new (examples/companion_radio/ui-new).
//
// This file keeps MeshCore's own structure (splash, message view, begin(), loop(), the
// event handlers); changes for this board are marked "SF32". The board's additions live
// in ui_*.inc next to it, #included below in dependency order (one translation unit, as
// before the split):
//   ui_theme.inc         the "MeshCore" theme: colours, cards, header, labels, page dots
//   ui_widgets.inc       on-screen buttons, daylight-saving rules
//   ui_menu.inc          menu actions, drag scrolling, MenuScreen
//   ui_battery.inc       battery history (Battery page)
//   ui_signal.inc        signal tester (Signal page)
//   ui_meshtime.inc      time from the mesh while the clock is unknown
//   ui_activity.inc      mesh activity: packets per hour, channel use (Activity page)
//   ui_sun.inc           sunrise / sunset (Sun and Info clock faces)
//   ui_adverts.inc       adverts: nearby / mesh, now or on a schedule
//   ui_nodes.inc         My Nodes: starred contacts, last heard, battery on request
//   ui_home.inc          HomeScreen: clock, status, battery, heard, radio, bluetooth,
//                        advert, bot, discover, signal and power pages
//   ui_screens.inc       themes, About, Logs, Time zone, always-on display, Night mode hours
//   ui_radio_editor.inc  radio settings editor
//   ui_qr.inc            share contact (QR code)
//   ui_scan.inc          band scan: noise across 902-928 MHz
//   ui_sos.inc           Mesh SOS
//   ui_prefs.inc         UI settings file (/sf32_ui), time zone offset, screen resume
//   ui_navigation.inc    opening/closing menus, menu actions, touch routing
//   ui_power.inc         battery warnings, burn-in care, motion, night dim, always-on
//                        display, the back gesture
//   ui_bot.inc           Bot: auto-reply to messages sent with 1-byte path hashes
//
// Features: clock page (default), MeshCore theme on full-panel square layout, swipe
// gestures (down: power menu, up: page menu, right: back), Settings (brightness, timeout,
// always-on, night dim, theme, clock & time zone, motion, alerts, sound, Bluetooth, logs,
// power), Bot page (auto-reply), radio editor, About, battery warnings, burn-in care, message chimes.
#include "VesperConsole.h"  // (console text: paused on the T-Deck while a PC app is linked)
#include "UITask.h"
#include "SF32Display.h"
#include "SF32TouchInput.h"
#include "SF32Sound.h"
#include "SF32Motion.h"
#include "SF32UsbInterface.h"
#ifdef VESPER_TDECK
#include "TDeckBLE.h"
#include "TDeckKeys.h"
#endif
#include <helpers/MultiSerialInterface.h>
extern MultiSerialInterface interface_manager;  // companion main.cpp
#include <helpers/rp2040/SerialBLEInterface.h>  // SF32SerialBLEInterface (compat/)

extern SerialBLEInterface bluetooth_interface;
extern "C" void sf32_button_wake_arm(void);  // SF32Board.cpp  // MeshCore's companion main.cpp
#include <helpers/TxtDataHelpers.h>
#include <MyMesh.h>
#include "target.h"
// node discovery's control packets (MyMesh.h had these up to MeshCore 1.18)
#ifndef CTL_TYPE_NODE_DISCOVER_REQ
  #define CTL_TYPE_NODE_DISCOVER_REQ      0x80
  #define CTL_TYPE_NODE_DISCOVER_RESP     0x90
#endif
#include <time.h>
extern volatile bool sf32_ui_animating;
extern volatile uint8_t sf32_ui_wait_ms;
extern "C" volatile uint32_t sf32_radio_tx, sf32_radio_rx;  // SF32Board.cpp: battery counters  // main.cpp: shorter main-loop sleep while set
extern volatile uint8_t sf32_loop_sleep_ms;  // main.cpp: main-loop sleep
extern volatile uint16_t sf32_loop_event_ms;  // main.cpp: screen off, on battery: wait for events up to this
#ifdef SF32_LOOP_AB
extern "C" bool sf32_ab_test_stretch(void);  // SF32Board.cpp: battery test, the event-wait stretches
#endif
#ifdef ENABLE_WIFI_INTERFACE
  #include <WiFi.h>
#endif

#ifndef AUTO_OFF_MILLIS
  #define AUTO_OFF_MILLIS     15000   // 15 seconds
#endif
#ifdef SF32_SPLASH_TEST
#define BOOT_SCREEN_MILLIS   120000  // test builds: long enough for a screenshot
#else
#define BOOT_SCREEN_MILLIS   3000   // 3 seconds
#endif

#ifdef PIN_STATUS_LED
#define LED_ON_MILLIS     20
#define LED_ON_MSG_MILLIS 200
#define LED_CYCLE_MILLIS  4000
#endif

#define LONG_PRESS_MILLIS   1200

// Used both for recent adverts and discovered nodes
#ifndef UI_RECENT_LIST_SIZE
  #define UI_RECENT_LIST_SIZE 4
#endif

#if UI_HAS_JOYSTICK || UI_HAS_ROTARY_INPUT
  #define PRESS_LABEL "press Enter"
#else
  #define PRESS_LABEL "long press"
#endif

#include "icons.h"

#if defined(TDECK_SHOT) && defined(VESPER_TDECK)
extern "C" volatile int sf32_glass_force;  // (TDeckRemote.cpp, debug glasstest 0/1/-1: Glass on or off without saving, -1 as set)
#endif
// the T-Deck freeze detector's flight recorder (TDeckBoard.cpp): a few moments marked, for what led up to a freeze
extern "C" void vesper_trace(const char* tag) __attribute__((weak));
#define VTRACE(t) do { if (vesper_trace) vesper_trace(t); } while (0)

// Vesper's logic apart from the screens (src/vesper/: every board, tests/host): its names used as they are
#include "../vesper/Text.h"  // utf8Trim
using namespace vesper;

#include "ui_theme.inc"  // the "MeshCore" theme: colours, cards, header, values, scrolling labels, page dots

class SplashScreen : public UIScreen {
  UITask* _task;
  unsigned long dismiss_after;
  char _version_info[12];

public:
  SplashScreen(UITask* task) : _task(task) {
    // strip off dash and commit hash by changing dash to null terminator
    // e.g: v1.2.3-abcdef -> v1.2.3
    const char *ver = FIRMWARE_VERSION;
    const char *dash = strchr(ver, '-');

    int len = dash ? dash - ver : strlen(ver);
    if (len >= sizeof(_version_info)) len = sizeof(_version_info) - 1;
    memcpy(_version_info, ver, len);
    _version_info[len] = 0;

    dismiss_after = millis() + BOOT_SCREEN_MILLIS;
  }

  int render(DisplayDriver& display) override {
    // SF32: the Vesper logo and version, then MeshCore (what it runs) and the board
    ((SF32Display&)display).drawEvening();  // (behind it: the evening the app's home screen has too)
    int y = 18 + ((SF32Display&)display).drawLogo(display.width() / 2, 18);
    display.setTextSize(1);
    display.setColor(UIColor::primary_txt);
    display.drawTextCentered(display.width() / 2, y + 9, "v" VESPER_VERSION);
    display.setColor(UIColor::secondary_txt);
    char tmp[40];
    sprintf(tmp, "MeshCore %s  -  " UI_BOARD, _version_info);
    display.drawTextCentered(display.width() / 2, y + 23, tmp);
    display.drawTextCentered(display.width() / 2, y + 35, FIRMWARE_BUILD_DATE);
    return 1000;
  }

  void poll() override {
    if (millis() >= dismiss_after) {
      _task->gotoHomeScreen();
    }
  }
};

#include "ui_widgets.inc"  // on-screen buttons and daylight-saving rules

#include "ui_menu.inc"  // menu actions, drag scrolling, MenuScreen

#include "ui_battery.inc"  // battery history (Battery page graph)
#include "ui_finds.inc"  // today's finds (Starlit page): counted from the mesh and the signal tools
#include "ui_echo.inc"  // heard repeats of what we send, and resending (Settings > Resend)
#include "ui_mute.inc"  // muted channels (Settings > Messages > Muted): no sound, wake or unread
#include "ui_spam.inc"  // spam filter (Settings > Spam filter): blocked senders, words, repeats; what was hidden
#include "ui_signal.inc"  // signal tester (Signal page)
#include "ui_meshtime.inc"  // time from the mesh (adverts) while the clock is unknown
#include "ui_activity.inc"  // mesh activity (Activity page): packets per hour, channel use
#include "ui_sun.inc"  // sunrise / sunset from the node's location (Sun and Info clock faces)
#include "ui_adverts.inc"  // send adverts now / on a schedule (Settings > Auto advert)
#include "ui_nodes.inc"  // My Nodes (Nodes page): starred contacts, battery on request
#include "ui_ping.inc"  // ping a repeater (node card): a trace out and back, SNR per link
#include "ui_pet.inc"  // the pet (Games page): its look, needs, mesh feeding, drawing
#include "ui_events.inc"  // the Starlit's random events: a roll you can see, the journal (both boards)
#include "ui_meet.inc"  // Starlits meeting: a zero-hop hello between nearby Vesper boards

#include "ui_faces.inc"  // the Magic circle and Elemental clock faces (drawn through a canvas: PC previews too)
#include "ui_home.inc"  // HomeScreen: the pages (clock, status, heard, radio, bluetooth, advert, discover, power)

// the message view's "All read" button (bottom right, logical px)
#define ALLREAD_W 48
#define ALLREAD_H 12
#define ALLREAD_X (UI_RX(124) - ALLREAD_W)
#define ALLREAD_Y 115
class MsgPreviewScreen : public UIScreen {
  UITask* _task;
  mesh::RTCClock* _rtc;

  struct MsgEntry {
    uint32_t timestamp;
    char origin[62];
    char msg[UI_MSG_PREVIEW_SIZE];
    bool chan;  // SF32: a channel message (origin: the channel; msg: "sender: text")
  };
  #define MAX_UNREAD_MSGS   32
  int num_unread;
  int head = MAX_UNREAD_MSGS - 1; // index of latest unread message
  MsgEntry unread[MAX_UNREAD_MSGS];

public:
  MsgPreviewScreen(UITask* task, mesh::RTCClock* rtc) : _task(task), _rtc(rtc) { num_unread = 0; }
  int unreadCount() const { return num_unread; }  // SF32
  // the message shown: its sender (a channel message: the name before ": "); Hide sender
  bool currentSender(char* out, int n, bool* chan) {
    if (num_unread == 0) return false;
    const MsgEntry& e = unread[head];
    *chan = e.chan;
    if (e.chan) {
      const char* sep = strstr(e.msg, ": ");
      if (!sep || sep == e.msg || sep - e.msg >= n) return false;
      memcpy(out, e.msg, sep - e.msg);
      out[sep - e.msg] = 0;
      return true;
    }
    const char* o = e.origin;  // "(D) Name:" -> "Name"
    if (*o == '(') { const char* q = strchr(o, ')'); if (q) o = q + (q[1] == ' ' ? 2 : 1); }
    snprintf(out, n, "%s", o);
    int l = strlen(out);
    if (l && out[l - 1] == ':') out[--l] = 0;
    return l > 0;
  }
  void clearUnread() { num_unread = 0; }           // SF32
  // the unread ones from one conversation taken out (read in its conversation view: both boards)
  void clearFrom(const char* name, bool chan) {
    // in place, oldest first: the ones kept close up from the oldest's slot, the newest kept
    // becomes the head (a copy of all 32 was 4.6 KB of the loop's 8 KB stack)
    int base = (head + MAX_UNREAD_MSGS - (num_unread > 0 ? num_unread - 1 : 0)) % MAX_UNREAD_MSGS;
    int n = 0;
    for (int k = 0; k < num_unread; k++) {
      MsgEntry& e = unread[(base + k) % MAX_UNREAD_MSGS];
      char nm[sizeof(e.origin)];
      originName(e, nm, sizeof(nm));
      if (e.chan == chan && strcmp(nm, name) == 0) continue;
      if (n != k) unread[(base + n) % MAX_UNREAD_MSGS] = e;
      n++;
    }
    if (n) head = (base + n - 1) % MAX_UNREAD_MSGS;
    num_unread = n;
  }
  static void originName(const MsgEntry& e, char* out, int n) {  // "(D) Name:" -> "Name"
    const char* o = e.origin;
    if (*o == '(') { const char* q = strchr(o, ')'); if (q) o = q + (q[1] == ' ' ? 2 : 1); }
    snprintf(out, n, "%s", o);
    int l = strlen(out);
    if (l && out[l - 1] == ':') out[l - 1] = 0;
  }
#ifdef VESPER_TDECK
  // the shown message's conversation (Enter: reply)
  int shownConv() const {
    if (num_unread <= 0) return -1;
    char nm[sizeof(unread[0].origin)];
    originName(unread[head], nm, sizeof(nm));
    return _task->msgConvForPreview(nm, unread[head].chan);
  }
#endif
  // SF32: the newest message, for the banner: who sent it, where (a channel's name, or "" for
  // a direct message) and the text (a channel message's "sender: " taken off)
  void latest(char* from, int from_len, char* where, int where_len, char* text, int text_len) const {
    const MsgEntry* p = &unread[head];
    const char* o = p->origin;
    if (*o == '(') { const char* q = strchr(o, ')'); if (q) o = q + (q[1] == ' ' ? 2 : 1); }
    char name[sizeof(p->origin)];
    snprintf(name, sizeof(name), "%s", o);
    int n = strlen(name);
    if (n && name[n - 1] == ':') name[n - 1] = 0;
    const char* body = p->msg;
    const char* sep = p->chan ? strstr(body, ": ") : NULL;
    if (p->chan && sep && sep > body && sep - body < from_len) {
      snprintf(from, from_len, "%.*s", (int)(sep - body), body);
      body = sep + 2;
    } else {
      snprintf(from, from_len, "%s", p->chan ? "" : name);
    }
    snprintf(where, where_len, "%s", p->chan ? name : "");
    snprintf(text, text_len, "%s", body);
  }

  void addPreview(uint8_t path_count, const char* from_name, const char* msg, bool chan = false) {
    head = (head + 1) % MAX_UNREAD_MSGS;
    if (num_unread < MAX_UNREAD_MSGS) num_unread++;

    auto p = &unread[head];
    p->timestamp = _rtc->getCurrentTime();
    if (path_count == 0xFF) {
      snprintf(p->origin, sizeof(p->origin), "(D) %s:", from_name);
    } else {
      snprintf(p->origin, sizeof(p->origin), "(%d) %s:", (int) path_count, from_name);
    }
    plainMentions(p->msg, sizeof(p->msg), msg);  // ("@[name]" as "@name")
    p->chan = chan;
  }

  int render(DisplayDriver& display) override {
    // SF32: themed message view
    char tmp[48];  // (the hint line "+N  tap: next  hold: all read" is ~31: 24 overflowed)
    themeHeader(display, "Message", _task->getBattMilliVolts());
    auto p = &unread[head];

    themeCard(display, 4, 27, UI_W - 8, 86);
    char origin[sizeof(p->origin)];
    display.translateUTF8ToBlocks(origin, p->origin, sizeof(origin));
    formatAge(tmp, _rtc->getCurrentTime() - p->timestamp);
    display.setTextSize(1);
    int tw = display.getTextWidth(tmp);
    display.setColor(THEME_ACCENT);
    display.drawTextEllipsized(9, 31, UI_W - 18 - tw - 4, origin);
    display.setColor(UIColor::secondary_txt);
    display.drawTextRightAlign(UI_RX(119), 31, tmp);

    display.setColor(UIColor::primary_txt);
    char msg[sizeof(p->msg)];
    display.translateUTF8ToBlocks(msg, p->msg, sizeof(msg));
    SF32Display& sd = (SF32Display&)display;
    sd.setCursor(9, 44);  // (measured from here too)
    sd.setTextSize(SF32Display::TEXT_MID);  // as big as fits: a long one goes back to the small size
    if (sd.wrapHeight(msg, UI_W - 18) > 67) sd.setTextSize(1);
    const bool more = sd.wrapHeight(msg, UI_W - 18) > 63;  // (7 small lines: only the longest, all in capitals)
    sd.pushClip(4, 27, UI_W - 8, more ? 80 : 85);
    sd.printWordWrap(msg, UI_W - 18);
    sd.popClip();
    display.setTextSize(1);
    if (more) display.drawTextRightAlign(UI_RX(119), 104, "...");

    display.setTextSize(1);
    display.setColor(UIColor::secondary_txt);
    if (allReadShown()) {  // more than one: "+N  tap: next" and a button to mark them all read
#ifdef VESPER_TDECK
      sprintf(tmp, "+%d  Enter: reply", num_unread - 1);
#else
      sprintf(tmp, "+%d  tap: next", num_unread - 1);
#endif
      display.drawTextEllipsized(9, 117, ALLREAD_X - 13, tmp);
      SF32Display& d = (SF32Display&)display;
      d.setColor(THEME_ACCENT);
      d.fillRounded(ALLREAD_X, ALLREAD_Y, ALLREAD_W, ALLREAD_H, ALLREAD_H / 2.0f);
      d.setColor(themeOnAccent());  // (readable on every theme's accent)
      d.drawTextCentered(ALLREAD_X + ALLREAD_W / 2, ALLREAD_Y + 2, "All read");
    } else {
#ifdef VESPER_TDECK
      strcpy(tmp, "Enter: reply   tap: done");
#else
      strcpy(tmp, "tap: done");
#endif
      display.drawTextCentered(display.width() / 2, 117, tmp);
    }
    return _rtc->getCurrentTime() - p->timestamp < 60 ? 1000 : 30000;  // "Ns" ages tick, "Nm" don't
  }

  // the "All read" button (bottom right), shown while more than one is unread (Wear OS: an
  // action is never a hold only; holding still does it)
  bool allReadShown() const { return num_unread > 1; }
  bool allReadHit(int x, int y) const {
    return allReadShown() && x >= ALLREAD_X - 4 && x < ALLREAD_X + ALLREAD_W + 4 && y >= ALLREAD_Y - 6;
  }

  bool handleInput(char c) override {
    if (c == KEY_NEXT || c == KEY_RIGHT) {
      head = (head + MAX_UNREAD_MSGS - 1) % MAX_UNREAD_MSGS;
      if (num_unread > 0) num_unread--;  // SF32: may already be 0 (the phone downloaded them)
      if (num_unread == 0) {
        _task->gotoHomeScreen();
      }
      return true;
    }
#ifdef VESPER_TDECK
    if (c == KEY_ENTER) {  // reply: the message's conversation, ready to type (read there)
      int ci = shownConv();
      if (ci >= 0) { _task->openConversation(ci, true); return true; }
    }
#endif
    if (c == KEY_ENTER) {
      num_unread = 0;  // clear unread queue
      _task->gotoHomeScreen();
      return true;
    }
    return false;
  }
};

static UITask* s_finds_ui = nullptr;  // SF32: for findsToday()

void UITask::begin(DisplayDriver* display, SensorManager* sensors, NodePrefs* node_prefs, MultiSerialInterface* serial,
                   BaseChatMesh* mesh, uint32_t ble_pin, const char* ver, const char* build_date) {
  _display = display;
  _sensors = sensors;
  _interfaceManager = serial;
  _auto_off = millis() + autoOffMillis();

#if defined(PIN_USER_BTN)
  user_btn.begin();
  #ifdef PIN_USER_BTN_B
  user_btn_b.begin();
  user_btn_c.begin();
  #endif
  sf32_button_wake_arm();  // SF32: after its pinMode (which turns the pin's interrupt off)
#endif
#if defined(PIN_USER_BTN_ANA)
  analog_btn.begin();
#endif

  _node_prefs = node_prefs;

  if (_display != NULL) {
    _display->turnOn();
  }

#ifdef PIN_BUZZER
  buzzer.begin();
  buzzer.quiet(_node_prefs->buzzer_quiet);
  buzzer.startup();
#endif

#ifdef PIN_VIBRATION
  vibration.begin();
#endif

  ui_started_at = millis();
  _alert_expiry = 0;

  splash = new SplashScreen(this);
  home = new HomeScreen(this, &rtc_clock, sensors, node_prefs);
  msg_preview = new MsgPreviewScreen(this, &rtc_clock);
  menu = new MenuScreen(this);  // SF32
  createEditors();
  if (_display != NULL) loadUIPrefs();  // SF32: brightness, timeout, clock format
  loadSoundPrefs();                     // SF32: sound theme and chimes (ui_sounds.inc)
  _auto_off = millis() + autoOffMillis();  // SF32: again, now with the saved timeout (the first one used the 15 s default)
  // SF32: the app protocol over USB as well as Bluetooth (Settings > USB app)
  interface_manager.addInterface(InterfaceType::USB, &usb_app_interface);
  if (_ui_prefs.usb_app) usb_app_interface.enable(); else usb_app_interface.disable();
  applyMotion();  // SF32: accelerometer only if used (and not in low power mode)
  bluetooth_interface.setSlowAdvertising(lowPower());  // (before it starts: the first start uses it)
  bluetooth_interface.setSlowLink(lowPower());
  radio_driver.setLowPowerGain(lowPower());
  applyRotation();
  motion.begin();                       // SF32: BHI260AP (background)
  InternalFS.remove("/sf32_steps");     // SF32: left over from the removed step counter
  batt_history.begin();                 // SF32
  radio_driver.raw_tap = echoRawTap;    // SF32: heard repeats / resend
  channel_mutes.begin();                // SF32: muted channels
  spam_filter.begin(spamRead, spamWrite);  // Settings > Spam filter (ui_spam.inc)
  faceMotionLoad();                     // Clock > Motion (ui_faces.inc)
  hash_sizes.begin();                   // SF32: read now, not first from a mesh hook with the screen off
  today_finds.begin(findsRead, findsWrite, findsToday);
  s_finds_ui = this;
  vesperCliBegin();                     // the Vesper app's commands (ui_vesper_cli.inc)
  setCurrScreen(splash);
}

// SF32: the local day number for today's finds (uptime days while the time isn't known)
static uint32_t findsToday() {
  uint32_t utc = rtc_clock.getCurrentTime();
  if (s_finds_ui && utc >= 1735689600UL && rtc_clock.timeKnown()) return (uint32_t)(utc + s_finds_ui->localOffsetSecs(utc)) / 86400;
  return 0x80000000u | (uint32_t)(millis() / 86400000UL);
}

#include "ui_screens.inc"  // Settings screens: themes, About, Logs, Time zone, always-on display, Night mode hours

#include "ui_radio_editor.inc"  // the radio settings editor (overview, value screens, review)

#include "ui_qr.inc"  // share contact as a QR code
#include "ui_scan.inc"  // band scan (Radio page)
#include "ui_sdcard.inc"  // microSD card: logs, daily backups (Settings > SD card)
#include "ui_update.inc"  // T-Deck: a firmware update from the Vesper app over Bluetooth (TDeckUpdate.cpp)
#include "ui_messages.inc"  // T-Deck: messaging on the keyboard (conversations, sending)
#include "ui_gps.inc"  // T-Deck Plus: the GPS's page and menu
#include "ui_storage.inc"  // About > Storage, About > Device (both boards)
#include "ui_wifi.inc"  // T-Deck: Settings > Wi-Fi (the clock from the internet), typing
#include "ui_regions.inc"  // Settings > Radio > Region: MeshCore's flood scopes (both boards)
#include "ui_spam_menu.inc"  // Settings > Spam filter: its menus, Hide sender (the rules: ui_spam.inc)
#include "ui_tidy.inc"  // T-Deck: the data partition tidied (old contact files)
#include "ui_lora.inc"  // LoRa networks (Radio page): which LoRa networks are on the air
#include "ui_sos.inc"  // Mesh SOS: countdown, send to a channel, repeat

#include "ui_prefs.inc"  // time zone offset, screen resume, the UI settings file (/sf32_ui)
#include "ui_quick.inc"  // quick settings: the swipe-down panel (both boards)

#include "ui_tutorial.inc"  // the Starlit's tutorial: the first time on its page, and from its settings
#include "ui_tour.inc"  // the tutorial for Vesper itself: on a new board, and from About
#include "ui_sounds.inc"  // sound theme, message chime choices, event sounds (Settings > Sound)
#include "ui_usage.inc"  // battery use since unplugged (Settings > Battery > Usage): an estimate per part

#include "ui_navigation.inc"  // opening/closing menus, menu actions, touch routing (taps, swipes, drags)

#include "ui_power.inc"  // battery warnings, burn-in care, motion, night dim, always-on display, back gesture

#include "ui_bot.inc"  // Bot: auto-reply to messages sent with 1-byte path hashes

#include "ui_vesper_cli.inc"  // the Vesper app: settings read and changed over MeshCore's CLI


// SF32: a new message that alerts shows a small banner at the top for a few seconds (sender
// and the start of the text) over whatever is on screen; the full text is in the message
// view, from the envelope on the clock or "Read messages" in the page menu. No typing or
// replying on the device: that's the phone's job.
void UITask::showNewMessage(bool direct) {
  // alert: chime + light the screen briefly (also while a phone is connected): by the Alerts
  // setting, never face down or in the night hours with do not disturb (still unread):
  // src/vesper/Alerts
  bool alert = messageAlerts(_ui_prefs.alerts, direct, quietNow());
#ifdef SF32_LINK_AB
  alert = false;  // battery test: messages leave the screen dark, so the stretches stay comparable
#endif
  if (_aod) {
    if (!alert) { _next_refresh = 0; return; }  // quiet: the envelope on the AOD updates
    exitAOD();
  }
  if (alert) {
    sound.chime(direct ? SF32Sound::CHIME_DIRECT : SF32Sound::CHIME_CHANNEL, (SF32Sound::Volume)_ui_prefs.sound);
    if (_display && !_display->isOn()) {
      _display->turnOn();
      _auto_off = millis() + 6000;  // brief: 6 s, unless touched
    }
  }
  if (alert) {
    ((MsgPreviewScreen*)msg_preview)->latest(_banner_from, sizeof(_banner_from), _banner_where, sizeof(_banner_where), _banner_text, sizeof(_banner_text));
    if (!popupUp(_banner_expiry)) { _banner_start = millis(); _banner_first = true; }
    _banner_expiry = millis() + 6000;
  }
  _next_refresh = 0;  // the envelope count (and the banner)
}

// SF32: Starlits meeting (ui_meet.inc): a raw packet heard directly
void UITask::onRawDataRecv(mesh::Packet* pkt) {
  const char* met = starlit_meet.onRaw(pkt->payload, pkt->payload_len, (int)radio_driver.getLastRSSI(), !lowPower());
  if (met) { board.logEvent(met); eventSound(SF32Sound::CHIME_VISIT); _next_refresh = 0; }
}
void UITask::starlit_meet_hello() { starlit_meet.hello(); }

// SF32
int UITask::getUnreadCount() const {
  return msg_preview ? ((MsgPreviewScreen *) msg_preview)->unreadCount() : 0;
}

bool UITask::showMessages() {
  if (getUnreadCount() == 0) return false;
  setCurrScreen(msg_preview);
  return true;
}

// a swipe right on the clock (the first page): the messages, coming in from the left, as a
// Galaxy watch's notifications: the conversations, both boards (unread ones marked "N new"; on the
// SF32 only to read: the user's choice, 2026-12-10)
void UITask::messagesFromClock() {
  SF32Display* d = (SF32Display*)_display;
  _menu_return = NULL;
  openMessages();  // (Back: the clock again)
  d->setTransition(SF32Display::TRANSITION_RIGHT);
  touch_input.click(2);
}

void UITask::showAlert(const char* text, int duration_millis) {
  snprintf(_alert, sizeof(_alert), "%s", text);
#ifdef SF32_REMOTE_TOUCH
  duration_millis *= 12;  // debug builds: long enough to screenshot
#endif
  if (!popupUp(_alert_expiry)) { _alert_start = millis(); _alert_first = true; }  // already up: just the new text
  _alert_expiry = millis() + duration_millis;
}

// How far a popup is in (0..1): eased in after it starts, out before it ends.
static float popupEase(unsigned long start, unsigned long expiry, int in_ms, int out_ms, bool* moving) {
  unsigned long now = millis();
  long el = (long)(now - start), left = (long)(expiry - now);
  float e = 1;
  *moving = false;
  if (el < in_ms) {
    float t = el < 0 ? 0 : (float)el / in_ms;
    e = 1 - (1 - t) * (1 - t) * (1 - t);
    *moving = true;
  }
  if (left < out_ms) {
    float t = left < 0 ? 0 : (float)left / out_ms;
    t = t * t;
    if (t < e) e = t;
    *moving = true;
  }
  return e;
}

void UITask::notify(UIEventType t) {
#if defined(PIN_BUZZER)
switch(t){
  case UIEventType::contactMessage:
    // gemini's pick
    buzzer.play("MsgRcv3:d=4,o=6,b=200:32e,32g,32b,16c7");
    break;
  case UIEventType::channelMessage:
    buzzer.play("kerplop:d=16,o=6,b=120:32g#,32c#");
    break;
  case UIEventType::ack:
    buzzer.play("ack:d=32,o=8,b=120:c");
    break;
  case UIEventType::roomMessage:
  case UIEventType::newContactMessage:
  case UIEventType::none:
  default:
    break;
}
#endif

#ifdef PIN_VIBRATION
  // Trigger vibration for all UI events except none
  if (t != UIEventType::none) {
    vibration.trigger();
  }
#endif
}

void UITask::onMessageRecv(mesh::Packet *pkt, const ContactInfo &from, uint8_t txt_type, uint32_t sender_timestamp, const char* text) {
  // we only want to show text messages on display, not cli data
  if (!(txt_type == TXT_TYPE_PLAIN || txt_type == TXT_TYPE_SIGNED_PLAIN)) return;

  // Settings > Spam filter: hidden (listed there; no sound, banner, conversation or bot reply)
  if (spam_filter.checkDirect(from.id.pub_key, from.name, text, rtc_clock.getCurrentTime())) return;

  // hops, as the preview shows them (path_len's top bits are the path-hash size: on a 2-byte-hash
  // mesh a 2-hop message showed "(66)"; MeshCore 1.19's fix to its UI, which ours came from)
  uint8_t path_count = pkt->isRouteFlood() ? pkt->getPathHashCount() : 0xFF;
  bool was_on = _display != NULL && _display->isOn();  // SF32: (a wake for this message stays brief)
  // kept in its conversation (both boards); if that's on screen it shows there (no banner, not unread)
  if (msgStoreIn(false, from.id.pub_key, from.name, NULL, text, true)) {
    if (tapSnd()) sound.chime(SF32Sound::CHIME_POP, tapVolume());
    _next_refresh = 0;
    botCheck(pkt, &from, NULL, text);
    return;
  }
  ((MsgPreviewScreen *) msg_preview)->addPreview(path_count, from.name, text);
  showNewMessage(true);  // SF32: direct
  botCheck(pkt, &from, NULL, text);  // SF32
  if (pkt->isRouteFlood()) {  // SF32: a flood message carries its sender's hash size too, and how far it came
    if (hash_sizes.note(from.id.pub_key, pkt->path_len)) today_finds.upgraded(from.name);
    today_finds.hops(pkt->getPathHashCount(), from.name);
  }

  // SF32: whether the screen wakes is showNewMessage()'s decision (alerts setting, do not
  // disturb, face down; then only briefly). Stock ui-new turned it on here too whenever no
  // phone was connected: at night and face down, for the whole timeout.
  if (_display != NULL && _display->isOn()) {
    if (was_on) _auto_off = millis() + autoOffMillis();  // already in use: keep it on
    _next_refresh = 100;  // trigger refresh
  }

  if (!hasConnection()) {
    notify(UIEventType::contactMessage);
  }
}

void UITask::onChannelMessageRecv(mesh::Packet *pkt, ChannelDetails& channel_details, const char* text) {
  ChannelDetails sos;  // Settings > SOS's channel (0xFF: #emergency, caught by its name): never hidden, no bot
  bool sos_chan = _ui_prefs.sos_chan != 0xFF && the_mesh.getChannel(_ui_prefs.sos_chan, sos) &&
                  memcmp(sos.channel.secret, channel_details.channel.secret, 16) == 0;
  {  // Settings > Spam filter: hidden (listed there; no sound, banner, conversation or bot reply)
    char who[SPAM_LEN];
    const char* body = spamSplitSender(text, who, sizeof(who));  // "<sender>: <message>"
    if (spam_filter.checkChannel(channel_details.channel.secret, channel_details.name, who, body, rtc_clock.getCurrentTime(), sos_chan)) return;
  }
  // hops, as the preview shows them (path_len's top bits are the path-hash size: on a 2-byte-hash
  // mesh a 2-hop message showed "(66)"; MeshCore 1.19's fix to its UI, which ours came from)
  uint8_t path_count = pkt->isRouteFlood() ? pkt->getPathHashCount() : 0xFF;
  // SF32: a muted channel (Settings > Messages > Muted): no sound, no wake, no banner, not unread
  bool muted = channel_mutes.muted(channel_details.channel);
  bool was_on = _display != NULL && _display->isOn();  // (a wake for this message stays brief)
  {  // kept in its conversation (both boards; a muted channel too, not counted unread); on screen: shown there
    char who[24] = "";
    const char* body = text;
    const char* sep = strstr(text, ": ");
    if (sep && sep > text && sep - text < (int)sizeof(who)) { memcpy(who, text, sep - text); who[sep - text] = 0; body = sep + 2; }
    uint8_t key[6];
    chanKey(channel_details, key);
    if (msgStoreIn(true, key, channel_details.name, who, body, !muted)) muted = true;  // (seen: no banner)
  }
  if (!muted) {
    ((MsgPreviewScreen *) msg_preview)->addPreview(path_count, channel_details.name, text, true);
    showNewMessage(false);  // SF32: channel
  }
  botCheck(pkt, NULL, &channel_details, text, sos_chan);  // SF32
  if (pkt->isRouteFlood()) {  // SF32: a channel message carries its sender's hash size: if the name is a contact's, note it
    const char* sep = strstr(text, ": ");
    char name[32];
    if (sep && sep > text && sep - text < (int)sizeof(name)) {
      memcpy(name, text, sep - text);
      name[sep - text] = 0;
      ContactInfo* c = the_mesh.searchContactsByPrefix(name);
      if (c && strcmp(c->name, name) == 0 && hash_sizes.note(c->id.pub_key, pkt->path_len)) today_finds.upgraded(c->name);
    }
  }

  if (muted) return;  // (the phone still gets it)

  // SF32: whether the screen wakes is showNewMessage()'s decision (alerts setting, do not
  // disturb, face down; then only briefly). Stock ui-new turned it on here too whenever no
  // phone was connected: at night and face down, for the whole timeout.
  if (_display != NULL && _display->isOn()) {
    if (was_on) _auto_off = millis() + autoOffMillis();  // already in use: keep it on
    _next_refresh = 100;  // trigger refresh
  }

  if (!hasConnection()) {
    notify(UIEventType::channelMessage);
  }
}

void UITask::onQueueSizeChanged(int msgcount) {
  int before = _msgcount;
  _msgcount = msgcount;
  // SF32: the phone app has downloaded the waiting messages, so they're in its chats and
  // notifications: they stop counting as unread here (the clock's envelope goes). The app
  // never tells the board when a message is actually read; downloading is the only sign.
  // A message open on screen stays until dismissed (stock ui-new jumped to the home
  // screen here, even out of Settings).
  if (msgcount == 0 && before > 0 && hasConnection()) {
    ((MsgPreviewScreen *) msg_preview)->clearUnread();
    _next_refresh = 0;
  }
}

void UITask::onDiscoveredContact(ContactInfo &contact, bool is_new, uint8_t path_len, const uint8_t* path) {
  pet.onAdvert(is_new);  // SF32: the pet grows curious (just counted; nothing while the screen is off)
  if (hash_sizes.note(contact.id.pub_key, path_len)) today_finds.upgraded(contact.name);  // SF32: its path-hash size, for its Starlit; a nudged node upgraded
  today_finds.hops(path_len & 63, contact.name);  // SF32: the farthest today (a direct advert: 0 hops)
  // SF32: time from the mesh. Only nodes already in the contacts count: brand-new
  // identities cost nothing to make, so a stranger can't outvote them.
  if (_ui_prefs.mesh_time && !is_new && !rtc_clock.timeKnown()) {
    uint32_t t = mesh_time.add(contact.id.pub_key, contact.last_advert_timestamp, millis());
    if (t) {
      rtc_clock.setFromMesh(t);
      if (rtc_clock.timeFromMesh()) {
        board.logEvent("Time set from the mesh");
        _next_refresh = 0;
      }
    }
  }
  if (!hasConnection()) {
    notify(UIEventType::newContactMessage);
  }
}

// SF32: a reply MeshCore's companion code doesn't know: maybe My Nodes' battery request
bool UITask::onUnhandledResponse(const ContactInfo &from, uint32_t tag, const uint8_t* data, uint8_t len) {
  if (regionScanAnswer(tag, data, len)) { _next_refresh = 0; return true; }  // Region > Find nearby (ui_regions.inc)
  if (!my_nodes.onResponse(from, tag, data, len)) return false;
  _next_refresh = 0;
  return true;
}

void UITask::onControlDataRecv(const mesh::Packet* packet) {
  if (regionScanDiscovered(packet)) return;  // Region > Find nearby's discovery (ui_regions.inc)
#if UI_DISCOVER_SCREEN
  if (packet->payload_len >= 14 && (packet->payload[0] & 0xF0) == CTL_TYPE_NODE_DISCOVER_RESP) {
    ((HomeScreen *) home)->handleDiscoverResponse(packet);
  }
#endif
  if (packet->payload_len >= 14 && (packet->payload[0] & 0xF0) == CTL_TYPE_NODE_DISCOVER_RESP) {
    signal_tester.onResponse(packet);  // SF32
  }
}

void UITask::userLedHandler() {
#ifdef PIN_STATUS_LED
  int cur_time = millis();
  if (cur_time > next_led_change) {
    if (led_state == 0) {
      led_state = 1;
      if (_msgcount > 0) {
        last_led_increment = LED_ON_MSG_MILLIS;
      } else {
        last_led_increment = LED_ON_MILLIS;
      }
      next_led_change = cur_time + last_led_increment;
    } else {
      led_state = 0;
      next_led_change = cur_time + LED_CYCLE_MILLIS - last_led_increment;
    }
    digitalWrite(PIN_STATUS_LED, led_state == LED_STATE_ON);
  }
#endif
}

void UITask::setCurrScreen(UIScreen* c) {
  if (curr == menu && c != menu) {  // leaving a menu for a screen: its row, for coming back
    _left_kind = _menu_kind;
    _left_sel = ((MenuScreen*)menu)->selected();
  }
  curr = c;
  _next_refresh = 100;
}

/*
  hardware-agnostic pre-shutdown activity should be done here
*/
void UITask::shutdown(bool restart){
  if (msg_store.dirty()) msg_store.save();  // the history's index: unread counts, the list's order
  batt_history.save();  // SF32
  sdShutdown();         // SF32: the card's logs written, the card let go (ui_sdcard.inc)
  pet.save();
  hash_sizes.save();
  today_finds.save();

  #ifdef PIN_BUZZER
  /* note: we have a choice here -
     we can do a blocking buzzer.loop() with non-deterministic consequences
     or we can set a flag and delay the shutdown for a couple of seconds
     while a non-blocking buzzer.loop() plays out in UITask::loop()
  */
  buzzer.shutdown();
  uint32_t buzzer_timer = millis(); // fail-safe shutdown
  while (buzzer.isPlaying() && (millis() - 2500) < buzzer_timer)
    buzzer.loop();

  #endif // PIN_BUZZER

  the_mesh.vesperFlushContacts();  // Vesper: contact refreshes not saved yet (tools/gen_meshcore.py: up to 5 min)
  if (restart) {
    _board->reboot();
  } else {
    display.forceFullRefresh();
    display.clear();
    display.endFrame();
    // Power off board including radio, display, GPS and components
    _board->powerOff();
  }
}

bool UITask::isButtonPressed() const {
#ifdef PIN_USER_BTN
  #ifdef PIN_USER_BTN_B
  if (user_btn_b.isPressed() || user_btn_c.isPressed()) return true;  // (B and C: the same as A)
  #endif
  return user_btn.isPressed();
#else
  return false;
#endif
}

#ifdef TDECK_SHOT
#ifdef VESPER_TDECK
extern "C" volatile unsigned long sf32_diff_us, sf32_diff_rows, sf32_diff_frames;  // (SF32Display.cpp: rows sent, debug FRAMED)
extern "C" volatile unsigned long sf32_prim_us[8];  // (SF32Display.cpp: 4..7 clearing, text, endFrame, rectangles: FRAMEP)
extern "C" unsigned long tdeck_prof[5];
#endif
static unsigned long s_ui_in = 0, s_ui_out = 0, s_ui_exit = 0, s_ui_entry = 0, s_ui_passes = 0, s_render_us = 0;  // (debug: FRAMET)
#endif
#ifdef TDECK_WATCH  // the freeze detector (TDeckBoard.cpp): passes counted, where the loop is
extern "C" volatile const char* g_where;
extern "C" volatile uint32_t g_loops;
#endif
#ifdef TDECK_SHOT  // debug: what holds the main loop up (a step over 300 ms, the gap between passes)
  #define STALL_T(name, call) { g_where = name; unsigned long _t = millis(); call; unsigned long _d = millis() - _t; if (_d > 50) VCON_PRINTF("STALL %s %lu ms\n", name, _d); g_where = "ui"; }
#elif defined(TDECK_WATCH)
  #define STALL_T(name, call) { g_where = name; call; g_where = "ui"; }
#else
  #define STALL_T(name, call) call
#endif
#ifdef VESPER_TDECK
// Remote "wake" (TDeckRemote over USB, TDeckNetRemote over Wi-Fi): 1 = as a key press on a dark
// screen (on, out of always-on, the timer restarted); 2 = that, then the panel set up again from
// scratch (tdeck_panel_rescue: a screen a normal wake doesn't bring back). Taken here, in the UI's
// own loop, so the screen is only ever driven from one place.
extern "C" volatile uint8_t vesper_wake_req = 0;
extern "C" void tdeck_panel_rescue(uint8_t pct);
#endif

void UITask::loop() {
  char c = 0;
#ifdef VESPER_TDECK
  if (vesper_wake_req) {
    uint8_t r = vesper_wake_req;
    vesper_wake_req = 0;
    checkDisplayOn(0);
    if (r == 2) tdeck_panel_rescue(((SF32Display*)_display)->brightness());
    _next_refresh = 0;
  }
#endif
#ifdef TDECK_SHOT
  { static unsigned long last = 0; unsigned long now = millis(); if (last && now - last > 150) VCON_PRINTF("STALL between passes %lu ms\n", now - last); last = now; }
#endif
#ifdef TDECK_WATCH
  g_loops++;
  g_where = "ui";
#endif
#ifdef TDECK_SHOT
  s_ui_entry = micros();
#ifdef VESPER_TDECK
  { static int glass_seen = -1; if (sf32_glass_force != glass_seen) { glass_seen = sf32_glass_force; applyStyle(); } }
#endif
  if (s_ui_exit) s_ui_out += s_ui_entry - s_ui_exit;
  s_ui_passes++;
#endif
  regionLoop();        // Region > Find nearby's steps (ui_regions.inc)
  starlit_events.tick(_display && _display->isOn() && !lowPower());  // screen time earns the Starlit a roll (ui_events.inc)
#ifdef SF32_REMOTE_TOUCH
  if (sf32_pet_roll >= 1000) { starlit_events.forceEvent((sf32_pet_roll - 1000) / 2, sf32_pet_roll & 1); sf32_pet_roll = -1; }  // (debug: petev K [1])
  else if (sf32_pet_roll >= 0) { starlit_events.forceRoll(sf32_pet_roll); sf32_pet_roll = -1; }  // (debug: petroll N)
  if (sf32_pet_roll == -2) { starlit_events.resetJournal(); sf32_pet_roll = -1; }       // (debug: evreset)
  if (sf32_pet_roll == -3) { starlit_events.forceMimic(); sf32_pet_roll = -1; }         // (debug: evmimic)
#endif
  STALL_T("touchmenus", handleTouchMenus());  // SF32
  tourLoop();          // Vesper's tutorial, on a new board (ui_tour.inc)
  tutorialLoop();      // the Starlit's tutorial, the first time on its page (ui_tutorial.inc)
  STALL_T("powercare", powerCare());         // SF32
  botLoop();           // SF32
  if (_alert_expiry && !popupUp(_alert_expiry)) _alert_expiry = 0;     // SF32: (popupUp)
  if (_banner_expiry && !popupUp(_banner_expiry)) _banner_expiry = 0;
  usageLoop();         // battery use per part, both boards (ui_usage.inc)
  STALL_T("msgs", msgsLoop());          // the history: repeats heard, the phone's DMs' acks, saved; T-Deck: DM retries (ui_messages.inc)
  STALL_T("sd", sdLoop());            // SF32: microSD logs and backups (ui_sdcard.inc)
#ifdef VESPER_TDECK
  STALL_T("wifi", wifiLoop());          // T-Deck: Wi-Fi clock, typing (ui_wifi.inc)
  STALL_T("tidy", tidyLoop());          // T-Deck: old contact files removed, screen off (ui_tidy.inc)
  gpsLoop();           // T-Deck Plus: the GPS asleep in low power mode (ui_gps.inc)
  storageLoop();       // T-Deck: About > Storage's numbers, as they come in (ui_storage.inc)
  updateLoop();        // T-Deck: a firmware update over Bluetooth: awake, backup, restart (ui_update.inc)
#endif
#ifdef TDECK_WATCH
  g_where = "event";
#endif
  eventLoop();         // SF32: phone and charger sounds (ui_sounds.inc)
#ifdef TDECK_WATCH
  g_where = "echo";
#endif
  echo_tracker.loop(RESEND_TRIES[_ui_prefs.resend % NUM_RESEND]);  // SF32: heard repeats, resend (low power too: SOS turns it on)
  botEchoLoop();       // SF32: the bot's reply: heard repeated? (its log entry)
#ifdef SF32_REMOTE_TOUCH
  if (sf32_fake_msg) {  // debug: a pretend direct message, through the same steps as onMessageRecv
    sf32_fake_msg = 0;
    bool was_on = _display != NULL && _display->isOn();
    extern char sf32_fake_text[];  // (debug: "fakemsg HEX": its text; else the usual one)
    ((MsgPreviewScreen*)msg_preview)->addPreview(0xFF, "TestBuddy", sf32_fake_text[0] ? sf32_fake_text : "Hello! This is a test message to try the banner and the message view.");
    sf32_fake_text[0] = 0;
    showNewMessage(true);
    if (_display != NULL && _display->isOn()) {
      if (was_on) _auto_off = millis() + autoOffMillis();
      _next_refresh = 100;
    }
  }
  if (sf32_fake_meet) {  // debug: a pretend nearby Starlit (ui_meet.inc)
    MeetMsg m = {};
    memcpy(m.magic, "STL1", 4);
    m.type = MEET_TYPE_ANSWER;
    m.key[0] = 0xEE; m.key[5] = (uint8_t)sf32_fake_meet;
    m.seed = sf32_fake_meet;
    strcpy(m.name, "TestBuddy");
    const char* met = starlit_meet.onRaw((const uint8_t*)&m, sizeof(m), -48, false);
    if (met) { board.logEvent(met); eventSound(SF32Sound::CHIME_VISIT); }
    sf32_fake_meet = 0;
    _next_refresh = 0;
  }
#endif
#ifdef TDECK_WATCH
  g_where = "sos";
#endif
  sosLoop();           // SF32
  if (_qr_bright && (curr != qr_screen || _display == NULL || !_display->isOn())) {
    _qr_bright = false;  // SF32: QR code gone: back to the normal brightness
    _applied_brightness = -1;
    applyBrightness();
  }
#ifdef TDECK_WATCH
  g_where = "batt";
#endif
  if (batt_history.due()) batt_history.loop(getBattMilliVolts(), board.isExternalPowered());  // SF32
#ifdef TDECK_WATCH
  g_where = "activity";
#endif
  mesh_activity.loop(millis(), activityTotals);  // SF32: packet counts per hour (Activity page)
#ifdef TDECK_WATCH
  g_where = "advert";
#endif
  advertLoop();          // SF32: scheduled adverts (Settings > Auto advert)
  if (my_nodes.expire()) _next_refresh = 0;  // SF32: My Nodes: no reply
  if (my_nodes.tick()) _next_refresh = 0;    // SF32: My Nodes: "Check batteries", the next one
#ifdef TDECK_WATCH
  g_where = "signal";
#endif
  if (signal_tester.loop(_ui_prefs.sig_interval, (SF32Sound::Volume)_ui_prefs.sound) && curr == home) _next_refresh = 0;
  if (signal_tester.running && _display != NULL && _display->isOn() && !_aod) {
    _auto_off = millis() + autoOffMillis();  // SF32: stays on while testing (stops by itself)
  }
  if ((curr == scan_screen || curr == lora_screen) && _display != NULL && _display->isOn() && millis() - _user_at < 5UL * 60 * 1000) {
    _auto_off = millis() + autoOffMillis();  // SF32: band scan: stays on while watched (5 min after the last touch)
  }
  if (!_startup_sound_done && _display != NULL && _display->isOn()) {
    // SF32: a startup chime, the first thing the speaker plays (switching the audio on pops;
    // this way the pop is the start of the chime). At the Sound volume, or Low if only tap
    // sounds are on; none if both are off.
    _startup_sound_done = true;
    if (_ui_prefs.sound || _ui_prefs.touch_snd) sound.chime(SF32Sound::CHIME_STARTUP, tapVolume());
  }
#ifdef SF32_NOISE_TEST
  // test builds: 40 s phases from 20 s on: screen on/audio off, screen on/audio on, screen
  // off/audio off, screen off/audio on; RSSI sampled 50x/s, a line every 2 s
  static int nt_phase = -1;
  static float nt_sum = 0; static int nt_n = 0, nt_min = 0;
  static unsigned long nt_next_sample = 0, nt_next_print = 0;
  if (millis() > 20000) {
    int ph = (int)((millis() - 20000) / 20000) % 4;
    if (ph != nt_phase) {
      nt_phase = ph;
      if (ph >= 2) { if (_display->isOn()) _display->turnOff(); }
      else if (!_display->isOn()) { _display->turnOn(); _next_refresh = 0; }
      bool audio = ph == 1 || ph == 3;
      sound.keepOpen(audio, SF32Sound::VOL_LOW);
      _audio_open = audio;  // (the normal logic below leaves it alone: same state)
      _audio_open_vol = SF32Sound::VOL_LOW;
      rt_kprintf("noise: phase %d (screen %s, audio %s)\n", ph, ph < 2 ? "on" : "off", audio ? "on" : "off");
    }
    if (ph < 2) _auto_off = millis() + 60000;
    if (millis() > nt_next_sample) {
      nt_next_sample = millis() + 20;
      int r = (int)radio_driver.getCurrentRSSI();
      if (r < 0) { nt_sum += r; if (nt_n == 0 || r < nt_min) nt_min = r; nt_n++; }
    }
    if (millis() > nt_next_print) {
      nt_next_print = millis() + 2000;
      if (nt_n) rt_kprintf("noise: phase %d rssi avg %d min %d (n %d) floor %d rx %d busy %d sent %lu recv %lu err %lu\n",
                           nt_phase, (int)(nt_sum / nt_n), nt_min, nt_n, (int)radio_driver.getNoiseFloor(),
                           (int)radio_driver.isInRecvMode(), (int)radio_driver.isReceiving(),
                           (unsigned long)radio_driver.getPacketsSent(), (unsigned long)radio_driver.getPacketsRecv(),
                           (unsigned long)radio_driver.getPacketsRecvErrors());
      rt_kprintf("noise: charging %d usb %d batt %d mV ble %d connected %d\n", (int)board.isChargerActive(),
                 (int)board.isExternalPowered(), (int)board.getBattMilliVolts(), (int)isBluetoothEnabled(), (int)hasConnection());
      nt_sum = 0; nt_n = 0;
    }
  }
#else
  {  // SF32: the audio path stays open (silent) while any sound is on and the screen is in
     // use, and for 2 min after it went off (or to the always-on clock): powering the
     // amplifier and DAC up pops, so quick re-wakes don't. After that it powers down (a few
     // mA saved); the next wake or chime powers it up again (one pop). Both sounds Off: down.
    // (and for a minute after either was changed: cycling Tap sound passes Off, which
    // would power down and pop again on the next style)
    if (_audio_grace_until && (long)(millis() - _audio_grace_until) >= 0) _audio_grace_until = 0;  // (0: none)
    bool in_use = _display != NULL && _display->isOn() && !_aod;
    if (in_use) _screen_off_since = 0;
    else if (!_screen_off_since) _screen_off_since = millis() | 1;  // (0: in use)
    // the 2 min only after the user had it in hand (used within 2 min of it going dark): a
    // screen lit by a message or an alert closes the path at once (each kept the chip awake 2 min)
    bool user_recent = _user_at && (long)(_screen_off_since - _user_at) < (long)(2UL * 60 * 1000);
    bool recent = in_use || (user_recent && millis() - _screen_off_since < 2UL * 60 * 1000);
    // (low power mode: closed; a chime opens it when needed)
    bool want = (!lowPower() && (_ui_prefs.sound || _ui_prefs.touch_snd) && recent) || _audio_grace_until;
    SF32Sound::Volume v = tapVolume();
    if (want != _audio_open || (want && v != _audio_open_vol)) {
      _audio_open = want;
      _audio_open_vol = v;
      sound.keepOpen(want, v);
    }
  }
#endif
#ifdef SF32_SOUND_STRESS
  {  // test builds: a tap sound every second and a Sound volume change every 4 s
    static unsigned long next = 15000;
    static int k = 0;
    if (millis() > next) {
      next = millis() + 1000;
      if (++k % 4 == 0) menuAction(ACT_SET_SOUND);
      else if (tapStyle()) sound.tap(tapStyle(), tapVolume());
    }
  }
#endif
  if (_tap_preview_at && (sound.ready() || (long)(millis() - _tap_preview_at) >= 0)) {  // SF32: Tap sound preview
    _tap_preview_at = 0;
    if (tapStyle()) sound.tap(tapStyle(), tapVolume());
  }
  {  // SF32: power: the screen off (and no audio) for 5 s: CPU to 96 MHz (lower core
     // voltage) and a 25 ms main loop; full speed again as the screen turns on (the
     // display driver asks for it) or for audio (the sound thread does)
    bool screen_on = _display != NULL && _display->isOn();
    sound.powerSave(!screen_on);
    bool idle = !screen_on && !sound.running();
#ifdef VESPER_TDECK
    if (tdeckUpdateState() != TDU_IDLE) idle = false;  // (a firmware update coming in: full speed, no light sleep)
#endif
    if (!idle) _cpu_idle_since = 0;
    else if (!_cpu_idle_since) _cpu_idle_since = millis() | 1;
#ifdef SF32_CPU_TOGGLE_TEST
    // test builds: screen off from 20 s, the CPU alternating 96 / 240 MHz every 15 s
    if (millis() > 20000) {
      if (screen_on) _display->turnOff();
      board.setCpuLow(((millis() - 20000) / 15000) % 2 == 0);
    }
    (void)idle;
#elif defined(VESPER_TDECK)
    // T-Deck: also with the screen on while nothing's been drawn for 0.5 s (a still page): 80 MHz.
    // The next frame puts 240 back before it's drawn (SF32Display::startFrame); the panel's SPI
    // runs from the 80 MHz APB clock either way. (2026-12-04)
    extern volatile unsigned long sf32_last_frame_ms;  // SF32Display.cpp
    bool still = screen_on && !sound.running() && millis() - sf32_last_frame_ms > 500;
    if ((idle && millis() - _cpu_idle_since > 5000) || still) board.setCpuLow(true);
    else if (!idle) board.setCpuLow(false);
#ifdef VESPER_PM
    // (Settings > Battery > Sleep on, the screen off 5 s; not during the microSD backup: 2026-12-05 the board froze
    // asleep in the hour the nightly backup runs, unconfirmed as the cause, so it stays awake for it)
    board.setLightSleep(_ui_prefs.power_save && idle && millis() - _cpu_idle_since > 5000 && !s_sd_backup.on);
#endif
#else
    if (idle && millis() - _cpu_idle_since > 5000) board.setCpuLow(true);
    else if (!idle) board.setCpuLow(false);
#endif
    sf32_loop_sleep_ms = screen_on && !_aod ? 4 : 25;
    // screen dark on battery: wait for something to happen (radio, touch, button, Bluetooth,
    // lift; at most 250 ms) instead of a 25 ms nap: ~4 loop passes a second instead of ~40. The
    // default since 2026-11-21 (the SF32_LOOP_AB battery test leaned its way); that test
    // build still alternates it with the naps.
#ifdef SF32_LOOP_AB
    bool event_wait = sf32_ab_test_stretch();
#else
    bool event_wait = true;
#endif
    sf32_loop_event_ms = event_wait && !screen_on && !board.isExternalPowered() ? 250 : 0;
    // sleep (power manager): awake while the screen (always-on too) or audio is on, the
    // first minute after boot, or with Power saving off
    board.holdAwake(SF32Board::AWAKE_SCREEN, screen_on);
    { static int was = -1; if ((int)screen_on != was) { was = screen_on; VTRACE(screen_on ? "screen on" : "screen off"); } }
    sf32_radio_tx = radio_driver.getPacketsSent();  // SF32: for the battery counters (sf32_pm_stats)
    sf32_radio_rx = radio_driver.getPacketsRecv();
    board.holdAwake(SF32Board::AWAKE_AUDIO, sound.running());
    board.holdAwake(SF32Board::AWAKE_USER, !_ui_prefs.power_save);
    // and on USB power: the debug channel (flashing, screenshots) can't reach a sleeping chip,
    // and on the charger sleep saves nothing that matters. (Test builds: sleep on USB for the
    // first 8 minutes to measure it, then stay awake so the tools can reach it again.)
#ifdef SF32_PM_LOG
    board.holdAwake(SF32Board::AWAKE_USB, board.isExternalPowered() && millis() > 8UL * 60 * 1000);
#else
    board.holdAwake(SF32Board::AWAKE_USB, board.isExternalPowered());
#endif
    if (millis() > 60000) board.holdAwake(SF32Board::AWAKE_BOOT, false);
#ifdef SF32_PM_LOG
    {
      static unsigned long next_pm = 0, pm_loops = 0;
      pm_loops++;
      if (millis() > next_pm) {
        next_pm = millis() + 5000;
        uint32_t sleeps, slept = board.takeSleepStats(&sleeps);
        rt_kprintf("pm: slept %lu ms in %lu sleeps / 5 s, loops %lu, millis %lu rtc %lu, recv %lu, rssi %d, screen %d audio %d\n",
                   (unsigned long)slept, (unsigned long)sleeps, pm_loops, (unsigned long)millis(),
                   (unsigned long)rtc_clock.getCurrentTime(), (unsigned long)radio_driver.getPacketsRecv(),
                   (int)radio_driver.getCurrentRSSI(), (int)screen_on, (int)sound.running());
        rt_kprintf("pm: ble on %d, phone connected %d\n", (int)isBluetoothEnabled(), (int)hasConnection());
        pm_loops = 0;
      }
      // at 210 s (asleep by then, screen off): the alert a phone DM triggers, plus a chime:
      // waking from sleep, the display and opening audio, on the real path
      static bool alert_done = false;
      if (!alert_done && millis() > 210000 && !screen_on) {
        alert_done = true;
        uint32_t sl;
        rt_kprintf("pm: alert test (slept %lu ms in the last stretch)\n", (unsigned long)board.takeSleepStats(&sl));
        showNewMessage(true);
        sound.chime(SF32Sound::CHIME_TEST, SF32Sound::VOL_LOW);
      }
      // a zero-hop discovery ping every 30 s while the screen is off: replies prove the
      // radio sends and hears while the chip sleeps (recv climbs)
      static unsigned long next_ping = 0;
      if (!screen_on && millis() > next_ping) {
        next_ping = millis() + 30000;
        uint8_t cmd[6] = {CTL_TYPE_NODE_DISCOVER_REQ | 1, 0xFF};
        the_mesh.getRNG()->random(&cmd[2], 4);
        mesh::Packet* req = the_mesh.createControlData(cmd, sizeof(cmd));
        if (req) { the_mesh.sendZeroHop(req); rt_kprintf("pm: ping sent\n"); }
      }
    }
#endif
    // (no touch controller low-power mode: in it the CST9220 stops reporting taps, so a tap
    // can't wake the screen; tried 2026-11-01)
#ifdef SF32_CPU_TEST
    static unsigned long next_log = 0, loops = 0;
    loops++;
    if (millis() > next_log) {
      next_log = millis() + 2500;
      rt_kprintf("cpu: low %d hclk %lu MHz millis %lu rtc %lu screen %d rssi %d usb %d loops/5s %lu\n", (int)board.cpuLow(),
                 (unsigned long)board.cpuMHz(), (unsigned long)millis(),
                 (unsigned long)rtc_clock.getCurrentTime(), (int)screen_on, (int)radio_driver.getCurrentRSSI(),
                 (int)board.isExternalPowered(), loops);
      loops = 0;
    }
#endif
  }
  if (uint8_t touch = touch_input.takeClick()) {  // SF32: touch feedback
    _user_at = millis() | 1;
#ifdef SF32_SOUND_LOG
    rt_kprintf("tap: %s, touch_snd %d aod %d\n", touch == 2 ? "swipe" : "tap", _ui_prefs.touch_snd, _aod);
#endif
    // taps: the chosen style; swipes: a swish. At the Sound volume (Low if chimes are off).
    // a sideways swipe from the middle of a home page turns no page (only edge swipes do): no swish
    int sdx = touch_input.fingerX() - touch_input.fingerX0(), sdy = touch_input.fingerY() - touch_input.fingerY0();
    bool no_page = touch == 2 && curr == home && ((HomeScreen*)home)->edgeSwipesOnly() && !touch_input.edgeStart() &&
                   abs(sdx) > abs(sdy);
    // a swipe right begun away from the left edge on a screen with Back does nothing (the user's
    // edge-only back, 2026-12-10): no swish either (it sounded as if it should have gone back)
    if (touch == 2 && !_back_snd && sdx > 0 && sdx > abs(sdy) && backScreen() && !onTour() && !touch_input.backEdgeStart()) no_page = true;
    const bool back_snd = _back_snd;
    _back_snd = false;
    if (tapSnd() && !_aod && !_tap_preview_at && !no_page) {  // (a preview is coming: it's the sound)
      // a swipe that brought a menu up or put it away: a soft blip up / down; any other swipe the swish
      bool opened = _down_screen != menu && curr == menu, closed = _down_screen == menu && curr != menu;
      // (a back swipe: always the swish, whether it left the menus or not)
      if (touch == 2 && !back_snd && (opened || closed)) sound.chime(opened ? SF32Sound::CHIME_MENU_OPEN : SF32Sound::CHIME_MENU_CLOSE, tapVolume());
      else if (touch == 2) sound.chime(SF32Sound::CHIME_SWISH, tapVolume());
      else sound.tap(tapSnd(), tapVolume());
    }
  }
  if (!_bt_restored) {  // SF32: Bluetooth on/off as last set (after MeshCore enabled it)
    _bt_restored = true;
    if (_ui_prefs.bt_off) disableBluetooth();
  } else if (isBluetoothEnabled() == (bool)_ui_prefs.bt_off) {
    _ui_prefs.bt_off = !isBluetoothEnabled();  // toggled from a page, menu or the app
    saveUIPrefs();
  }
#if UI_HAS_JOYSTICK
  int ev = user_btn.check();
  if (ev == BUTTON_EVENT_CLICK) {
    c = checkDisplayOn(KEY_ENTER);
  } else if (ev == BUTTON_EVENT_LONG_PRESS) {
    c = handleLongPress(KEY_ENTER);  // REVISIT: could be mapped to different key code
  }
  ev = joystick_left.check();
  if (ev == BUTTON_EVENT_CLICK) {
    c = checkDisplayOn(KEY_LEFT);
  } else if (ev == BUTTON_EVENT_LONG_PRESS) {
    c = handleLongPress(KEY_LEFT);
  }
  ev = joystick_right.check();
  if (ev == BUTTON_EVENT_CLICK) {
    c = checkDisplayOn(KEY_RIGHT);
  } else if (ev == BUTTON_EVENT_LONG_PRESS) {
    c = handleLongPress(KEY_RIGHT);
  }
  ev = back_btn.check();
  if (ev == BUTTON_EVENT_TRIPLE_CLICK) {
    c = handleTripleClick(KEY_SELECT);
  }
#elif defined(PIN_USER_BTN)
  int ev = user_btn.check();
  #ifdef PIN_USER_BTN_B
  {  // B and C do what A does (each keeps its own presses: a double press is on one button)
    int eb = user_btn_b.check(), ec = user_btn_c.check();
    if (ev == BUTTON_EVENT_NONE) ev = eb != BUTTON_EVENT_NONE ? eb : ec;
  }
  #endif
  #ifdef UI_HAS_NAV_INPUT
  if (ev == BUTTON_EVENT_CLICK) {
    c = checkDisplayOn(KEY_ENTER);
  } else if (ev == BUTTON_EVENT_LONG_PRESS) {
    display.turnOff();
  } else if (ev == BUTTON_EVENT_DOUBLE_CLICK) {
    c = handleDoubleClick(KEY_SELECT);
  } else if (ev == BUTTON_EVENT_TRIPLE_CLICK) {
    c = handleTripleClick(KEY_SELECT);
  }
  #else
  if ((ev == BUTTON_EVENT_CLICK || ev == BUTTON_EVENT_DOUBLE_CLICK) && tourSlowPress()) {
    // (three presses tried on the tutorial's SOS step, too slowly: still there, to try again)
  } else if (ev == BUTTON_EVENT_CLICK) {
  #ifdef VESPER_TDECK
    c = checkDisplayOn(KEY_NEXT);  // (the trackball's press: the next page)
    // but on the Messages page all the conversations, as its "press: all" says (2026-12-21: it only
    // turned the page; rolling still does that)
    if (c && (onTour() || (curr == home && ((HomeScreen*)home)->currentPage() == HomeScreen::messagesPage()))) c = KEY_ENTER;  // (the tutorial: Next)
  #else
    // SF32: any button = the clock, from anywhere (Wear OS's crown); but on the SOS screen a press
    // still cancels the countdown (or leaves it, sending), as it always did
    if (curr == sos_screen) c = checkDisplayOn(KEY_NEXT);
    else if (checkDisplayOn(KEY_NEXT)) goHome();
  #endif
  } else if (ev == BUTTON_EVENT_LONG_PRESS) {
    c = handleLongPress(KEY_ENTER);
  } else if (ev == BUTTON_EVENT_DOUBLE_CLICK) {
  #ifdef VESPER_TDECK
    c = handleDoubleClick(KEY_PREV);
  #else
    if (curr == sos_screen) c = handleDoubleClick(KEY_NEXT);
    else if (handleDoubleClick(KEY_PREV)) goHome();  // SF32: a double press as well
  #endif
  } else if (ev == BUTTON_EVENT_TRIPLE_CLICK) {
    if (tourTriplePress()) {}  // (the tutorial: to try, nothing starts)
    else if (_ui_prefs.sos_press) openSos();  // SF32: triple press of button A = Mesh SOS (5 s countdown first;
    c = 0;                               // Settings > Safety > "3 presses: SOS" turns it off)
  }
  #endif  
#endif
#if defined(UI_HAS_ROTARY_INPUT)
  RotaryInputEvent rotaryEv = rotary_input.poll();
  if (rotaryEv != RotaryInputEvent::None && _display != NULL && _display->isOn()) {
    _auto_off = millis() + autoOffMillis();  // SF32: any swipe counts as activity
  }
  bool sub_screen = backScreen();
  // Vesper's tutorial: its own swipes (one from the edge there too: Back)
  if (onTour() && (rotaryEv == RotaryInputEvent::Next || rotaryEv == RotaryInputEvent::Prev)) {
    if (_display != NULL && _display->isOn()) tourSwipe(rotaryEv == RotaryInputEvent::Next, touch_input.backEdgeStart());
    rotaryEv = RotaryInputEvent::None;
  }
  // the Starlit's tutorial: a swipe left or right (not from the edge: that's back) is on or back a step
  if (tutorial_screen && curr == tutorial_screen && _display != NULL && _display->isOn()) {
    if (rotaryEv == RotaryInputEvent::Next) c = KEY_NEXT;
    else if (rotaryEv == RotaryInputEvent::Prev && !touch_input.backEdgeStart()) c = KEY_PREV;
  }
  if (rotaryEv == RotaryInputEvent::Prev && sub_screen) {
    // back: a swipe right from the left edge (backDrag follows the finger; this is a swipe too quick
    // for it to have seen). Begun anywhere else, it's the screen's own: nothing.
    if (_display != NULL && _display->isOn() && touch_input.backEdgeStart()) goBack();
    rotaryEv = RotaryInputEvent::None;
  }
  // Messages that go back to the clock (opened by a swipe right on it): a swipe left anywhere goes
  // back, the clock sliding in from the right, as Galaxy's notifications (the user, 2026-12-11).
  // The edge back swipe, Back and Backspace still work too.
  if (rotaryEv == RotaryInputEvent::Next && curr == menu && _menu_kind == MENU_MESSAGES && _menu_depth == 0 &&
      (_menu_return == home || _menu_return == NULL) && ((HomeScreen*)home)->onClockPage() && _display != NULL && _display->isOn()) {
    goBack();  // (its swish already played: the swipe's touch feedback came first, still on Messages)
    ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_LEFT);
    rotaryEv = RotaryInputEvent::None;
  }
  if (rotaryEv == RotaryInputEvent::Next && curr == msg_preview && _display != NULL && _display->isOn()) {
    c = KEY_NEXT;  // SF32: in the messages, swipe left = the next one
  }
  // SF32: on the home pages a page swipe must start near an edge (the middle is the page's own)
  if (curr == home && ((HomeScreen*)home)->edgeSwipesOnly() && !touch_input.edgeStart() && (rotaryEv == RotaryInputEvent::Next || rotaryEv == RotaryInputEvent::Prev)) rotaryEv = RotaryInputEvent::None;
  if (c == 0 && _display != NULL && _display->isOn() && !sub_screen) {  // SF32: pages only
    if (rotaryEv == RotaryInputEvent::Next) {
      c = KEY_NEXT;
    } else if (rotaryEv == RotaryInputEvent::Prev) {
      c = KEY_PREV;
    }
  }
#endif
#if defined(PIN_USER_BTN_ANA)
  if (millis() - _analogue_pin_read_millis > 10) {  // (unsigned: abs() of it was the same)
    int ev = analog_btn.check();
    if (ev == BUTTON_EVENT_CLICK) {
      c = checkDisplayOn(KEY_NEXT);
    } else if (ev == BUTTON_EVENT_LONG_PRESS) {
      c = handleLongPress(KEY_ENTER);
    } else if (ev == BUTTON_EVENT_DOUBLE_CLICK) {
      c = handleDoubleClick(KEY_PREV);
    } else if (ev == BUTTON_EVENT_TRIPLE_CLICK) {
      c = handleTripleClick(KEY_SELECT);
    }
    _analogue_pin_read_millis = millis();
  }
#endif
#if defined(BACKLIGHT_BTN)
  if (millis() > next_backlight_btn_check) {
    bool touch_state = digitalRead(PIN_BUTTON2);
#if defined(DISP_BACKLIGHT)
    digitalWrite(DISP_BACKLIGHT, !touch_state);
#elif defined(EXP_PIN_BACKLIGHT)
    expander.digitalWrite(EXP_PIN_BACKLIGHT, !touch_state);
#endif
    next_backlight_btn_check = millis() + 300;
  }
#endif

#ifdef VESPER_TDECK  // the T-Deck's trackball rolling and keyboard (src/tdeck/TDeckKeys.cpp)
#ifdef TDECK_WATCH
  g_where = "ble";
#endif
  tdeck_ble.setPin(the_mesh.getBLEPin());  // (the pairing window's real PIN)
  tdeck_ble.loop();  // advertising: fast for a moment after a phone leaves, then slow; the pairing window
  // a keyboard key (typing included; not the trackball): the tap sound, as a touch has, while
  // the screen is on (a key that wakes it is silent, as a waking touch is)
  if (tdeckTakeKeyPress() && tapSnd() && !_aod && _display && _display->isOn()) sound.tap(tapSnd(), tapVolume());
  if (c == 0) {
    char k = tdeckTakeKey();
    if (k == TDECK_KEY_ACTIVITY) {  // a key that does nothing here: still the user (screen on)
      checkDisplayOn(k);
    } else if (k == KEY_CANCEL) {  // Backspace: back a screen
      if (checkDisplayOn(k) && curr != home) { if (onTour()) tourBack(true); else goBack(); }
      tdeckBackDone();  // (the second press's half second starts now)
    } else if (k == TDECK_KEY_HOME) {  // Backspace twice: the Home clock, from anywhere
      if (checkDisplayOn(k)) goHome();
    } else if ((k == KEY_UP || k == KEY_DOWN) && curr == home) {  // rolled up / down: as a swipe there
      if (checkDisplayOn(k) && !_aod) openMenu(k == KEY_UP ? MENU_PAGE : MENU_POWER);
    } else if ((k == KEY_UP || k == KEY_DOWN) && onTour()) {  // (its menus step: as a swipe)
      if (checkDisplayOn(k)) tourVertical(k == KEY_UP);
    } else if (k == KEY_UP || k == KEY_DOWN) {
      // menus move their selection; elsewhere (lists, values) up/down are previous/next
      c = checkDisplayOn(curr == menu ? k : k == KEY_UP ? KEY_PREV : KEY_NEXT);
    } else if (k) {
      c = checkDisplayOn(k);
    }
  }
#endif

  if (c != 0 && curr) {
    int page_before = curr == home ? ((HomeScreen *) home)->currentPage() : -1;
    curr->handleInput(c);
    if (curr == home && page_before >= 0 && ((HomeScreen *) home)->currentPage() != page_before) {  // SF32: slide
      bool back = (c == KEY_PREV || c == KEY_LEFT);
      ((SF32Display *) _display)->setTransition(back ? SF32Display::TRANSITION_RIGHT : SF32Display::TRANSITION_LEFT);
    }
    _auto_off = millis() + autoOffMillis();   // extend auto-off timer
    _next_refresh = 100;  // trigger refresh
  }

  userLedHandler();

#ifdef PIN_BUZZER
  if (buzzer.isPlaying())  buzzer.loop();
#endif

  if (curr) curr->poll();
  sf32_ui_animating = _display != NULL && _display->isOn() && (_drag_on || _back_on || (long)(_next_refresh - millis()) <= 20);  // SF32
  {  // SF32: and how long the main loop may sleep before that frame (a finger on the page: 1 ms)
    long due = (long)(_next_refresh - millis());
    sf32_ui_wait_ms = _drag_on || _back_on || due <= 1 ? 1 : (due >= 4 ? 4 : (uint8_t)due);
  }

  if (_display != NULL && _display->isOn()) {
    static unsigned long last_frame = 0;  // SF32: low power mode: at most 30 frames a second, however asked for
    bool lp_gate = lowPower() && millis() - last_frame < 33;
    if (lp_gate && (long)(_next_refresh - (last_frame + 33)) < 0) _next_refresh = last_frame + 33;  // (so the loop sleeps until then)
    if (millis() >= _next_refresh && curr && !_drag_on && !_back_on && !lp_gate) {
      unsigned long frame_start = millis();  // SF32: pace animation from the frame's start
      last_frame = frame_start;
#ifdef SF32_FRAME_LOG
      rt_tick_t f0 = rt_tick_get();
#endif
#ifdef TDECK_SHOT
      unsigned long ft0 = micros();  // (debug: FRAMET)
#endif
      ((SF32Display *) _display)->setGlassPaused(_aod);  // the always-on clock stays on black
      // left the list meanwhile, or a popup is up: a list frame sends only the list, and the
      // popup's band would replace it (stale header area, the list not sent)
      bool list_screen = curr == menu || curr == about_screen || (curr == logs_screen && !((LogScreen*)logs_screen)->inDetail());
      if (!list_screen || popupUp(_banner_expiry) || popupUp(_alert_expiry)) ((SF32Display *) _display)->cancelListFrame();
      g_status = (board.isExternalPowered() ? ST_USB : 0) | (lowPower() ? ST_LOWPOWER : 0) | (dndNow() ? ST_DND : 0) |  // SF32: the status row
                 (getUnreadCount() > 0 ? ST_MAIL : 0) | (hasConnection() ? ST_BT : 0) |
                 (_sos_state == SOS_ACTIVE || _sos_state == SOS_COUNTDOWN ? ST_SOS : 0);
      _display->startFrame();
      ((SF32Display *) _display)->setSquareLayout(true);  // SF32: all screens are full-panel
#ifdef TDECK_WATCH
  g_where = "render";
#endif
      int delay_millis = curr->render(*_display);
      if (lowPower() && delay_millis < 33) delay_millis = 33;  // SF32: low power mode: at most 30 fps
#ifdef SF32_FRAME_LOG
      rt_tick_t f1 = rt_tick_get();
#endif
#ifdef TDECK_SHOT
      unsigned long ft1 = micros();
#endif
      if (_hold_frac > 0 && curr == home) {  // SF32: the hold-to-change-face ring
        SF32Display* sd = (SF32Display*)_display;
        int lx, ly;
        SF32Display::panelToLogical(touch_input.fingerX0(), touch_input.fingerY0(), lx, ly);
        const float R = 13, PI2 = 6.2831853f;
        int n = (int)(_hold_frac * 24);
        for (int k = 0; k <= 24; k++) {
          float a = k * PI2 / 24;
          float x = lx + sinf(a) * R, y = ly - cosf(a) * R;
          sd->setColor(k <= n ? THEME_ACCENT : THEME_DIM);
          sd->drawLineAA(x, y, x, y, k <= n ? 2.6f : 1.4f);
        }
      }
      bool popup_moving = false, popup_full = false;  // an eased popup: its frames come quickly
      if (popupUp(_banner_expiry)) {  // SF32: new message banner (top): slides down, and back up
        bool moving;
        float e = popupEase(_banner_start, _banner_expiry, 240, 180, &moving);
        popup_moving |= moving;
        if (_banner_first) { popup_full = true; _banner_first = false; }
        int by = 3 - (int)((1 - e) * 38 + 0.5f);
        char from[sizeof(_banner_from)], where[sizeof(_banner_where) + 2], text[sizeof(_banner_text)];
        _display->translateUTF8ToBlocks(from, _banner_from, sizeof(from));
        if (_banner_where[0]) _display->translateUTF8ToBlocks(where, _banner_where, sizeof(where));
        else strcpy(where, "direct");
        _display->translateUTF8ToBlocks(text, _banner_text, sizeof(text));
        ((SF32Display*)_display)->setPopupFade(e);
        _display->setColor(UIColor::popup_bkg);
        _display->fillRect(4, by, UI_W - 8, 34);
        _display->setColor(THEME_ACCENT);
        _display->fillRect(4, by + 4, 2, 26);
        _display->setTextSize(1);
        // top line: who (accent), and where on the right (the channel, or "direct"); the
        // channel gets up to half the line, the sender the rest
        int ww = _display->getTextWidth(where);
        if (ww > 54) ww = 54;
        int fw = UI_W - 18 - ww - 5;
        if (from[0]) _display->drawTextEllipsized(10, by + 3, fw, from);
        _display->setColor(UIColor::secondary_txt);
        _display->drawTextEllipsized(UI_RX(120) - ww, by + 3, ww, where);
        _display->setColor(UIColor::popup_txt);
        // two lines at most (the rest is in the message view): the first broken at a word
        const char* t = text;
        int n = 0, cut = 0;
        char line[48];
        while (t[n] && n < 44) {
          int step = (unsigned char)t[n] >= 0xF8 && ((unsigned char)t[n + 1] & 0xC0) == 0x80 ? 2 : 1;  // an emoji: both bytes
          memcpy(line, t, n + step); line[n + step] = 0;
          if (_display->getTextWidth(line) > UI_W - 18) break;
          n += step;
          if (t[n] == ' ' || t[n] == 0) cut = n;
        }
        if (!t[n]) cut = n;   // all of it fits
        if (cut == 0) cut = n;  // one long word
        memcpy(line, t, cut); line[cut] = 0;
        _display->setCursor(10, by + 13);
        _display->print(line);
        t += cut;
        while (*t == ' ') t++;
        if (*t) _display->drawTextEllipsized(10, by + 23, UI_W - 18, t);
      }
      bool alert_up = popupUp(_alert_expiry);
      if (alert_up) {  // render alert popup (SF32: themed card): grows in, and shrinks away
        bool moving;
        float e = popupEase(_alert_start, _alert_expiry, 200, 150, &moving);
        popup_moving |= moving;
        if (_alert_first) { popup_full = true; _alert_first = false; }
        float scale = 0.84f + 0.16f * e;
        _display->setTextSize(1);
        const int alert_w = _display->getTextWidth(_alert), room = UI_W - 4;  // (wider for a long one, up to the screen)
        int aw = (int)(std::min(room, std::max(UI_W - 20, alert_w + 14)) * scale + 0.5f), ah = (int)(30 * scale + 0.5f);
        ((SF32Display*)_display)->setPopupFade(e);
        _display->setColor(UIColor::popup_bkg);
        _display->fillRect((UI_W - aw) / 2, 63 - ah / 2, aw, ah);
        if (e > 0.6f) {
          _display->setColor(THEME_ACCENT);
          _display->fillRect(UI_CX - 6, 63 + ah / 2 - 6, 12, 2);
          _display->setTextSize(1);
          ColorVal txt = UIColor::popup_txt;  // fades in with it
          int f = (int)((e - 0.6f) / 0.4f * 31 + 0.5f);
          _display->setColor((ColorVal)((((txt >> 11) * f / 31) << 11) | ((((txt >> 5) & 0x3F) * f / 31) << 5) | ((txt & 0x1F) * f / 31)));
          if (alert_w > room - 6) _display->drawTextEllipsized(5, 59, room - 6, _alert);
          else _display->drawTextCentered(_display->width() / 2, 59, _alert);
        }
        // will need refresh when alert is dismissed, or sooner if the screen under it animates
        // (a menu's rows gliding in, a scroll)
        unsigned long anim_next = (delay_millis <= 20 ? frame_start : millis()) + delay_millis;
        _next_refresh = (long)(anim_next - _alert_expiry) < 0 ? anim_next : _alert_expiry;
      } else {
        // SF32: animating (scrolling, gliding): the next frame starts as soon as this one's
        // time is up, counted from when it started, not after drawing it as well
        _next_refresh = (delay_millis <= 20 ? frame_start : millis()) + delay_millis;
      }
      ((SF32Display*)_display)->setPopupFade(1);
      if (popup_moving) {
        _next_refresh = millis() + 16;
        // only the popup moves: send just its band, once the frame it first appears on has gone
        // whole (the page may have just changed). The frame after the easing is a whole one too.
        bool banner_up = popupUp(_banner_expiry);
        if (!popup_full && !(banner_up && alert_up)) {
          if (banner_up) ((SF32Display*)_display)->setFlushBand(0, 42);
          else ((SF32Display*)_display)->setFlushBand(40, 48);
        }
      }
      // SF32: the banner's end needs a frame too
      if (popupUp(_banner_expiry) && (long)(_next_refresh - _banner_expiry) > 0) _next_refresh = _banner_expiry;
#ifdef VESPER_TDECK
      if (tdeck_remote::on()) {  // remote access is on: an orange dot in the corner, on every screen
        _display->setColor((ColorVal)0xFD20);
        _display->fillRect(0, 0, 4, 4);
      }
#endif
      _display->endFrame();
#ifdef TDECK_SHOT
      {  // debug: every frame's render, the rest (popups, the send), and the time from one to the next: averages every 2 s
        static unsigned long acc[3] = {0, 0, 0}, last = 0, since = 0; static int n = 0;
        unsigned long ft2 = micros();
        acc[0] += ft1 - ft0; acc[1] += ft2 - ft1; if (last) acc[2] += ft0 - last;
        s_render_us += ft2 - ft0;
        last = ft0; n++;
        if (!since) since = millis();
        if (millis() - since >= 2000) {
          if (sf32_frame_log) VCON_PRINTF("FRAMET %d render %lu rest %lu gap %lu us | a frame: ui (not drawing) %lu, outside ui %lu us, %lu passes\n", n, acc[0] / n, acc[1] / n, acc[2] / n,
                        (s_ui_in - s_render_us) / n, s_ui_out / n, s_ui_passes / n);
          s_ui_in = s_ui_out = s_render_us = s_ui_passes = 0;
#ifdef VESPER_TDECK
          if (sf32_frame_log) VCON_PRINTF("FRAMEB board %lu: touch %lu keys %lu serial %lu wait %lu us\n", tdeck_prof[4] / n, tdeck_prof[0] / n, tdeck_prof[1] / n, tdeck_prof[2] / n, tdeck_prof[3] / n);
          for (int q = 0; q < 5; q++) tdeck_prof[q] = 0;
          if (sf32_frame_log && sf32_diff_frames) VCON_PRINTF("FRAMED %lu frames compared: %lu us, %lu of 240 rows sent\n", sf32_diff_frames, sf32_diff_us / sf32_diff_frames, sf32_diff_rows / sf32_diff_frames);
          sf32_diff_us = sf32_diff_rows = sf32_diff_frames = 0;
          if (sf32_frame_log) VCON_PRINTF("FRAMEP a frame: clear %lu text %lu end %lu rects %lu us\n", sf32_prim_us[4] / n, sf32_prim_us[5] / n, sf32_prim_us[6] / n, sf32_prim_us[7] / n);
          for (int q = 4; q < 8; q++) sf32_prim_us[q] = 0;
#endif
          n = 0; since = millis(); acc[0] = acc[1] = acc[2] = 0;
        }
      }
#endif
#ifdef SF32_FRAME_LOG
      static rt_tick_t last_frame = 0;
      rt_kprintf("frame: draw %d ms, flush %d ms, since last %d ms\n", (int)(f1 - f0), (int)(rt_tick_get() - f1),
                 (int)(f0 - last_frame));
      last_frame = f0;
#endif
    }
#if AUTO_OFF_MILLIS > 0
#ifdef KEEP_DISPLAY_ON_USB
    // Opt-in: refresh the auto-off deadline while externally powered, so the
    // timer counts from the moment external power is removed. Off by default
    // because OLED panels burn in quickly; only enable for LCD targets or
    // where the display is replaceable.
    if (board.isExternalPowered()) {
      _auto_off = millis() + autoOffMillis();
    }
#endif
    if (millis() > _auto_off && !_aod) {
      if (_ui_prefs.aod && !lowPower() && !(_ui_prefs.flip_quiet && motion.faceDown()) && curr != splash) {
        enterAOD();  // SF32: always-on clock instead of a dark screen
      } else {
        _display->turnOff();
        _display_off_at = millis();  // SF32: resumeOrReset() on wake
      }
    }
#endif
  }

#ifdef PIN_VIBRATION
#ifdef TDECK_WATCH
  g_where = "vibration";
#endif
  vibration.loop();
#endif

#ifdef AUTO_SHUTDOWN_MILLIVOLTS
  if (millis() > next_batt_chck) {
    uint16_t milliVolts = getBattMilliVolts();
    if (milliVolts > 0 && milliVolts < AUTO_SHUTDOWN_MILLIVOLTS) {
      if(!board.isExternalPowered()) {
        if (_display != NULL) {
          _display->startFrame();
          _display->setTextSize(2);
          _display->setColor(UIColor::warning_txt);
          _display->drawTextCentered(_display->width() / 2, 20, "Low Battery.");
          _display->drawTextCentered(_display->width() / 2, 40, "Shutting Down!");
          _display->endFrame();
          if (_display->isEink() == false) { delay(3000); }
        }
        shutdown();
      }
    }
    next_batt_chck = millis() + 8000;
  }
#endif
#ifdef TDECK_WATCH
  g_where = "after ui (MeshCore, sensors, board)";
#endif
#ifdef TDECK_SHOT
  s_ui_exit = micros();
  s_ui_in += s_ui_exit - s_ui_entry;
#endif
}

char UITask::checkDisplayOn(char c) {
  _user_at = millis() | 1;  // SF32: a button (or a replayed tap): the user, not a message
  if (_display != NULL) {
    if (!_display->isOn()) {
      resumeOrReset();      // back where it was if off a short while (Display > Resume), else the clock
      _display->turnOn();   // turn display on and consume event
      c = 0;
    } else if (_aod) {      // SF32: always-on display: back to the full UI, consume
      exitAOD();
      c = 0;
    } else if (_dimmed) {   // SF32: the first touch on a dimmed screen only brightens it
      c = 0;
    }
    _auto_off = millis() + autoOffMillis();   // extend auto-off timer
    _next_refresh = 0;  // trigger refresh
  }
  return c;
}

char UITask::handleLongPress(char c) {
  if (millis() - ui_started_at < 8000) {   // long press in first 8 seconds since startup -> CLI/rescue
    the_mesh.enterCLIRescue();
    c = 0;   // consume event
  }
  // SF32: on a dark (or always-on, dimmed) screen a press only wakes it: a long press in a
  // pocket must not act on a page it can't see (or stop an SOS)
  return c ? checkDisplayOn(c) : 0;
}

char UITask::handleDoubleClick(char c) {
  MESH_DEBUG_PRINTLN("UITask: double-click triggered");
  return checkDisplayOn(c);  // SF32: waking with it doesn't also turn back a page
}

char UITask::handleTripleClick(char c) {
  MESH_DEBUG_PRINTLN("UITask: triple click triggered");
  checkDisplayOn(c);
  toggleBuzzer();
  c = 0;
  return c;
}

bool UITask::getGPSState() {
  if (_sensors != NULL) {
    int num = _sensors->getNumSettings();
    for (int i = 0; i < num; i++) {
      if (strcmp(_sensors->getSettingName(i), "gps") == 0) {
        return !strcmp(_sensors->getSettingValue(i), "1");
      }
    }
  }
  return false;
}

void UITask::toggleGPS() {
    if (_sensors != NULL) {
    // toggle GPS on/off
    int num = _sensors->getNumSettings();
    for (int i = 0; i < num; i++) {
      if (strcmp(_sensors->getSettingName(i), "gps") == 0) {
        if (strcmp(_sensors->getSettingValue(i), "1") == 0) {
          _sensors->setSettingValue("gps", "0");
          _node_prefs->gps_enabled = 0;
          notify(UIEventType::ack);
        } else {
          _sensors->setSettingValue("gps", "1");
          _node_prefs->gps_enabled = 1;
          notify(UIEventType::ack);
        }
        the_mesh.savePrefs();
        showAlert(_node_prefs->gps_enabled ? "GPS: Enabled" : "GPS: Disabled", 800);
        _next_refresh = 0;
        break;
      }
    }
  }
}

void UITask::toggleBuzzer() {
    // Toggle buzzer quiet mode
  #ifdef PIN_BUZZER
    if (buzzer.isQuiet()) {
      buzzer.quiet(false);
      notify(UIEventType::ack);
    } else {
      buzzer.quiet(true);
    }
    _node_prefs->buzzer_quiet = buzzer.isQuiet();
    the_mesh.savePrefs();
    showAlert(buzzer.isQuiet() ? "Buzzer: OFF" : "Buzzer: ON", 800);
    _next_refresh = 0;  // trigger refresh
  #endif
}
