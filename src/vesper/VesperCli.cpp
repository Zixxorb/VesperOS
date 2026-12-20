#include "VesperCli.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "UiPrefs.h"  // BRIGHTNESS_MIN_PCT

namespace vesper {

bool vsTrim(char* out, size_t max, const char* s) {
  while (*s == ' ') s++;
  size_t n = strlen(s);
  while (n > 0 && s[n - 1] == ' ') n--;
  if (n > max) return false;
  memcpy(out, s, n);
  out[n] = 0;
  return true;
}
static char s_vs_err[32];
const char* vsTooLong(int max) { snprintf(s_vs_err, sizeof(s_vs_err), "Too long (%d bytes at most)", max); return s_vs_err; }

static int vsFind(const char* key, size_t len) {
  for (int i = 0; i < VS_COUNT; i++)
    if (strlen(VSETTINGS[i].key) == len && strncmp(VSETTINGS[i].key, key, len) == 0) return i;
  return -1;
}

bool vesperCommand(VesperCliHost& host, const char* cmd, char* reply, const char* version, const char* board) {
  if (strcmp(cmd, "info") == 0) {
    // n: how many to ask "key" for (one not on this board answers "<i>|<key>|-")
    snprintf(reply, VS_REPLY_MAX, "api=1 ver=%s board=%s n=%d", version, board, VS_COUNT);
    return true;
  }
  int i, from;
  const char* sp;
  if (sscanf(cmd, "key %d", &i) == 1) {
    if (i < 0 || i >= VS_COUNT) { strcpy(reply, "err no such setting"); return true; }
    const VSetting& s = VSETTINGS[i];
    if (!host.shown(i)) { snprintf(reply, VS_REPLY_MAX, "%d|%s|-", i, s.key); return true; }  // not on this board
    char cnt[12];
    if (s.type == 'p') snprintf(cnt, sizeof(cnt), "%d-%d", BRIGHTNESS_MIN_PCT, host.count(i));
    else snprintf(cnt, sizeof(cnt), "%d", host.count(i));
    snprintf(reply, VS_REPLY_MAX, "%d|%s|%s|%s|%c|%d|%s", i, s.key, s.group, s.label, s.type, host.get(i), cnt);
    return true;
  }
  if (sscanf(cmd, "item %d %d", &i, &from) == 2) {  // a list's item: "<k>|<text>"
    if (i < 0 || i >= VS_COUNT || VSETTINGS[i].type != 'l' || !host.shown(i)) { strcpy(reply, "err not a list"); return true; }
    if (from < 0 || from >= host.get(i)) { strcpy(reply, "err no such item"); return true; }
    bool by_key = false;
    const char* raw = host.listItem(i, from, &by_key);
    const char* t = "?";
    if (i == VS_SPAM_NAMES) t = raw[0] ? raw : "?";
    if (i == VS_SPAM_WORDS) t = raw;
    int n = snprintf(reply, VS_REPLY_MAX, "%d|%s", from, t);
    if (i == VS_SPAM_NAMES && by_key && n < VS_REPLY_MAX - 7) strcat(reply, " (key)");  // (a direct-message sender, by key)
    return true;
  }
  if ((strncmp(cmd, "add ", 4) == 0 || strncmp(cmd, "del ", 4) == 0) && (sp = strchr(cmd + 4, ' ')) != NULL) {
    int id = vsFind(cmd + 4, sp - (cmd + 4));
    if (id < 0 || VSETTINGS[id].type != 'l' || !host.shown(id)) { strcpy(reply, "err not a list"); return true; }
    if (cmd[0] == 'a') {
      const char* err = host.listAdd(id, sp + 1);
      if (err) { snprintf(reply, VS_REPLY_MAX, "err %s", err); return true; }
    } else {
      char* end;
      long k = strtol(sp + 1, &end, 10);
      if (end == sp + 1 || *end || k < 0 || k >= host.get(id)) { strcpy(reply, "err no such item"); return true; }
      host.listDel(id, (int)k);
    }
    host.changed();
    sprintf(reply, "ok %d", host.get(id));
    return true;
  }
  if (sscanf(cmd, "opt %d %d", &i, &from) == 2) {
    if (i < 0 || i >= VS_COUNT || VSETTINGS[i].type != 'e') { strcpy(reply, "err no options"); return true; }
    int n = host.count(i), len = snprintf(reply, VS_REPLY_MAX, "%d|", from);
    for (int k = from < 0 ? 0 : from; k < n; k++) {
      char lab[40];
      host.optLabel(i, k, lab);
      int need = strlen(lab) + (k > from ? 1 : 0);
      if (len + need >= VS_REPLY_MAX) break;  // the rest: asked for again from here
      len += snprintf(reply + len, VS_REPLY_MAX - len, "%s%s", k > from ? ";" : "", lab);
    }
    return true;
  }
  if (strncmp(cmd, "get ", 4) == 0) {
    int id = vsFind(cmd + 4, strlen(cmd + 4));
    if (id < 0 || !host.shown(id)) { strcpy(reply, "err no such setting"); return true; }
    if (VSETTINGS[id].type == 't') snprintf(reply, VS_REPLY_MAX, "%s", host.text(id));
    else sprintf(reply, "%d", host.get(id));
    return true;
  }
  if (strncmp(cmd, "set ", 4) == 0) {
    sp = strchr(cmd + 4, ' ');
    int id = vsFind(cmd + 4, sp ? (size_t)(sp - (cmd + 4)) : strlen(cmd + 4));
    if (id < 0 || !host.shown(id)) { strcpy(reply, "err no such setting"); return true; }
    if (VSETTINGS[id].type == 't') {  // the rest of the line, spaces and all ("set <key>" alone: empty,
      const char* val = sp ? sp + 1 : "";  // in case a trailing space was trimmed on the way)
      bool changed = false;
      const char* err = host.setText(id, val, &changed);
      if (err) { snprintf(reply, VS_REPLY_MAX, "err %s", err); return true; }
      host.changed();
      snprintf(reply, VS_REPLY_MAX, "ok %s", host.text(id));
      return true;
    }
    if (VSETTINGS[id].type == 'l') { strcpy(reply, "err a list: add, del"); return true; }
    if (!sp) { strcpy(reply, "err set <key> <value>"); return true; }
    char* end;
    long v = strtol(sp + 1, &end, 10);
    if (end == sp + 1 || *end) { strcpy(reply, "err not a number"); return true; }
    char t = VSETTINGS[id].type;
    long lo = t == 'p' ? BRIGHTNESS_MIN_PCT : 0, hi = t == 'p' ? host.count(id) : t == 'b' ? 1 : host.count(id) - 1;
    if (v < lo || v > hi) { snprintf(reply, VS_REPLY_MAX, "err %ld-%ld", lo, hi); return true; }
    host.set(id, (int)v);
    host.changed();
    sprintf(reply, "ok %d", host.get(id));
    return true;
  }
  strcpy(reply, "err vesper: info, key, opt, get, set, item, add, del");
  return true;
}

}  // namespace vesper
