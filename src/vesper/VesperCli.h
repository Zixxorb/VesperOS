// Vesper's logic, apart from any screen: the Vesper app's commands ("vesper ..." on MeshCore's
// CLI): the settings' list (VSETTINGS: its order is the protocol), the commands and their replies.
// The board answers for each setting (whether it has it, its options, its value, a change) through
// VesperCliHost; a board with no screen (the T1000-E) answers the same way.
//
// They ride on MeshCore's CLI (CMD_RUN_CLI_COMMAND from the app, or typed on the USB console),
// which hands commands to the board's hook (SF32Board / TDeckBoard::handleCommand): so no new
// MeshCore command codes, and the official app keeps working as it does. Only a local CLI
// (sender_timestamp 0: the app or USB) gets them, never a remote admin over the mesh. Replies fit
// MeshCore's 166-byte reply buffer (kept under 150).
//
//   vesper info           api=1 ver=<Vesper> board=<board> n=<settings>, then what the board adds:
//                         ota=<build> (takes updates over Bluetooth), id=<its name in update
//                         packages>, wifi=1 (reached over Wi-Fi: TDeckNetRemote.cpp)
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
// T-Deck's keyboard (the board's nodeNameSet etc., using vsTrim below).
//
// Each change goes through what the board's own menu does for it (apply, save); the app sees the
// new value in the reply. Left out on purpose: Bluetooth (it would cut the app's own link), SOS,
// the bot (it sends), PC link, the time zone (MeshCore's prefs: later).
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace vesper {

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
constexpr VSetting VSETTINGS[VS_COUNT] = {
  {"resend", "Radio", "Resend unheard", 'e'},
  {"adv_nearby", "Radio", "Auto advert nearby", 'e'},
  {"adv_mesh", "Radio", "Auto advert mesh", 'e'},
  {"adv_hold", "Radio", "Holding the Advert icon sends", 'e'},
  {"region", "Radio", "Region (blank for none)", 't'},
  {"bt_name", "Connections", "Bluetooth name (blank for its own)", 't'},
  {"alerts", "Messages", "Message alerts", 'e'},
  {"spam_names", "Messages", "Spam filter: blocked names (* matches anything)", 'l'},
  {"spam_words", "Messages", "Spam filter: hidden words", 'l'},
  {"volume", "Sound", "Volume", 'e'},
  {"sound_theme", "Sound", "Sound theme", 'e'},
  {"chime_direct", "Sound", "Direct chime", 'e'},
  {"chime_channel", "Sound", "Channel chime", 'e'},
  {"event_sounds", "Sound", "Event sounds", 'b'},
  {"taps", "Sound", "Tap sound", 'e'},
  {"brightness", "Display", "Brightness", 'p'},
  {"timeout", "Display", "Screen timeout", 'e'},
  {"resume", "Display", "Go back to the last screen within", 'e'},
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
constexpr uint8_t VS_BACKDROP_ORDER[5] = {0, 1, 2, 4, 5};  // Aurora, Dunes, Blend, Petals, Arcane ("None": the wallpaper switch)
constexpr const char* VS_BACKDROP_NAMES[5] = {"Aurora", "Dunes", "Blend", "Petals", "Arcane"};
constexpr uint8_t VS_VOLUME_ORDER[4] = {0, 1, 3, 2};  // Off, Low, Mid, High
constexpr const char* VS_VOLUME_NAMES[4] = {"Off", "Low", "Mid", "High"};

inline int vsIndexOf(const uint8_t* order, int n, int stored) {
  for (int k = 0; k < n; k++) if (order[k] == stored) return k;
  return 0;
}

constexpr int VS_REPLY_MAX = 150;  // MeshCore's reply_buf is 166, less a 3-byte "xx|" prefix it may echo

// what the board answers for each setting
class VesperCliHost {
public:
  virtual bool shown(int id) const = 0;                     // on this board
  virtual int count(int id) const = 0;                      // options (e), the most (p, t, l)
  virtual void optLabel(int id, int k, char* out) const = 0;  // option k's name, as its menus show it
  virtual int get(int id) const = 0;                        // the value (t: its length; l: how many)
  virtual const char* text(int id) const = 0;               // a text setting's text
  virtual void set(int id, int v) = 0;                      // v in range: as its menu does
  virtual const char* setText(int id, const char* s, bool* changed) = 0;  // an error, or NULL
  virtual const char* listItem(int id, int k, bool* by_key) const = 0;    // item k of a list
  virtual const char* listAdd(int id, const char* s) = 0;   // an error, or NULL
  virtual void listDel(int id, int k) = 0;
  virtual void changed() = 0;                               // after a change from the app
};

// "vesper <cmd>": the reply in reply (VS_REPLY_MAX). Always handled (true).
bool vesperCommand(VesperCliHost& host, const char* cmd, char* reply, const char* version, const char* board);

// typed text (the T-Deck's keyboard and the app, the same checks): trimmed (no spaces at either
// end) into out; false if longer than max bytes (the keyboard can't type more; the app is told
// rather than the text cut short)
bool vsTrim(char* out, size_t max, const char* s);
const char* vsTooLong(int max);  // "Too long (<max> bytes at most)"

}  // namespace vesper
