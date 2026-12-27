// The keyboard and trackball (src/tdeck/TDeckKeys.h): the script presses them (sim_commands.cpp).
#include "TDeckKeys.h"
#include <Arduino.h>
#include <helpers/ui/UIScreen.h>
#include <deque>

static std::deque<char> s_keys, s_chars;
static bool s_text = false, s_key_press = false;

void tdeckKeysBegin() {}
char tdeckTakeKey() {
  if (s_keys.empty()) return 0;
  char k = s_keys.front();
  s_keys.pop_front();
  return k;
}
void tdeckBackDone() {}
bool tdeckKeysPending() { return false; }
void tdeckKeysActive(bool) {}
void tdeckKeysText(bool on) { if (on != s_text) { s_text = on; s_chars.clear(); } }
char tdeckTakeChar() {
  if (s_chars.empty()) return 0;
  char c = s_chars.front();
  s_chars.pop_front();
  return c;
}
bool tdeckTakeKeyPress() { bool p = s_key_press; s_key_press = false; return p; }
void tdeckKeysInject(char k) { if (k) s_keys.push_back(k); }
void tdeckKeysInjectChar(char c) { if (s_text && c) s_chars.push_back(c); }

// The script's: a keyboard key as the real driver gives it. While a text field is open Enter and
// Backspace are its characters; otherwise they open and go back.
bool simType(const char* text) {
  if (!s_text) return false;  // (no text field: the script is somewhere else than it thinks)
  for (; *text; text++) if (*text >= 32 && *text < 127) s_chars.push_back(*text);
  s_key_press = true;
  tdeckKeysInject(TDECK_KEY_ACTIVITY);
  return true;
}
bool simKey(const char* name) {
  const bool enter = !strcmp(name, "enter"), back = !strcmp(name, "back");
  if (s_text && (enter || back)) {
    s_key_press = true;
    s_chars.push_back(enter ? '\r' : '\b');
    tdeckKeysInject(TDECK_KEY_ACTIVITY);
    return true;
  }
  static const struct { const char* name; char key; bool keyboard; } KEYS[] = {
    {"enter", KEY_ENTER, true}, {"back", KEY_CANCEL, true}, {"home", TDECK_KEY_HOME, true},
    {"click", KEY_ENTER, false},  // the trackball: it still navigates while typing
    {"next", KEY_NEXT, false}, {"prev", KEY_PREV, false}, {"up", KEY_UP, false}, {"down", KEY_DOWN, false}};
  for (const auto& k : KEYS) {
    if (strcmp(name, k.name) != 0) continue;
    s_key_press |= k.keyboard;
    tdeckKeysInject(k.key);
    return true;
  }
  return false;
}
