#include "Bot.h"

#include "SpamFilter.h"
#include "Text.h"  // spamIsSos, spamContains (the same rules as its "never hidden")

#include <stdio.h>
#include <string.h>

namespace vesper {

namespace {
// MeshCore's StrHelper::strncpy: up to n - 1 characters, always ended (the rest left as it was)
void copyName(char* dest, const char* src, size_t n) {
  char* start = dest;
  while (n > 1 && *src) {
    *dest++ = *src++;
    n--;
  }
  *dest = 0;
  if (*src) utf8Trim(start);  // (cut: never half a character; 2026-12-20)
}
}  // namespace

uint32_t Bot::key(const uint8_t* data, int len) {  // FNV-1a
  uint32_t h = 2166136261u;
  for (int i = 0; i < len; i++) h = (h ^ data[i]) * 16777619u;
  return h ? h : 1;
}

bool Bot::looksAutomatic(const char* text) {  // "Auto-reply" / "auto-reply", anywhere (2026-12-20: every
  // place it appears, not only the first "uto-reply": "Pluto-reply. Auto-reply: ..." was missed)
  for (const char* p = strstr(text, "uto-reply"); p != NULL; p = strstr(p + 1, "uto-reply"))
    if (p > text && (p[-1] == 'A' || p[-1] == 'a')) return true;
  return false;
}

bool Bot::check(bool flood, int hash_size, const uint8_t* from_key, const char* from_name,
                const char* chan_name, const char* text, uint32_t now, const SF32UIPrefs& ui,
                ContactByNameFn by_name, bool sos_chan) {
  if (!flood) return false;
  if (hash_size != 1) return false;
  // never in an emergency: not in a channel named for them or the one Settings > SOS sends to, and
  // not to an SOS or anything that says "emergency", anywhere (2026-12-20: someone on 1-byte hashes
  // may have switched for the reach; no bots in #emergency)
  if (sos_chan || (chan_name && spamContains(chan_name, "emergency"))) return false;
  const char* said = text;  // (a channel's: after "<sender>: ")
  if (!from_key) { const char* sep = strstr(text, ": "); if (sep) said = sep + 2; }
  if (spamIsSos(said) || spamContains(text, "emergency")) return false;
  if (_reply.pending) return false;  // one at a time
  if (_last_sent && now - _last_sent < BOT_GAP_MIN[ui.bot_gap % 3] * 60000u) return false;
  if (_day_start && now - _day_start >= BOT_DAY_MS) _day_start = 0;  // a new day
  if (_day_start && _day_n >= BOT_MAX_DAY[ui.bot_max % 4]) return false;  // today's replies used up

  BotReply r = {};
  const char* body = text;
  if (from_key) {
    if (!ui.bot_dm) return false;
    memcpy(r.pub_key, from_key, BOT_KEY_SIZE);
    copyName(r.name, from_name, sizeof(r.name));
  } else {
    if (ui.bot_chan == 0 || chan_name == NULL) return false;
    // channel text is "<sender>: <message>"
    const char* sep = strstr(text, ": ");
    if (sep == NULL || sep == text || sep - text >= (int)sizeof(r.name)) return false;
    memcpy(r.name, text, sep - text);
    r.name[sep - text] = 0;
    // it's quoted back in "@[name]": no brackets or control characters in it
    for (char* p = r.name; *p; p++) if (*p == '[' || *p == ']' || (unsigned char)*p < 0x20) *p = '_';
    body = sep + 2;
    if (ui.bot_chan == 1) {  // DM: only to a known contact with exactly that name
      if (!by_name(r.name, r.pub_key)) return false;
    } else {
      r.in_channel = true;
      copyName(r.chan_name, chan_name, sizeof(r.chan_name));
    }
  }
  if (looksAutomatic(body)) return false;

  // once per Repeat time per sender (by public key, or by name for channel replies)
  uint32_t k = r.in_channel ? key((const uint8_t*)r.name, strlen(r.name)) : key(r.pub_key, BOT_KEY_SIZE);
  int slot = 0;
  for (int i = 0; i < BOT_SEEN; i++) {
    if (_seen[i].key == k) {
      if (now - _seen[i].at < BOT_REPEAT_H[ui.bot_repeat % 3] * 3600000u) return false;
      slot = i;
      break;
    }
    if (_seen[i].key == 0 || _seen[i].at < _seen[slot].at) slot = i;  // free or oldest
  }
  _seen[slot].key = k;
  _seen[slot].at = now;

  r.pending = true;
  r.due = now + BOT_REPLY_DELAY_MS;
  _reply = r;
  return true;
}

bool Bot::due(uint32_t now, bool on) {
  if (!_reply.pending || (int32_t)(now - _reply.due) < 0) return false;
  _reply.pending = false;
  return on;  // turned off (or low power mode) while waiting: not sent
}

void Bot::channelText(char* out, size_t n, const char* name) {
  snprintf(out, n, "@[%s] %s", name, BOT_CHAN_TEXT);
}

bool Bot::sent(bool ok, uint32_t now, char* line, size_t n) {
  _last_sent = now;
  if (!_day_start) { _day_start = now | 1; _day_n = 0; }
  _day_n++;
  if (ok) {
    _count++;
    copyName(_last, _reply.name, sizeof(_last));
  }
  if (ok && _reply.in_channel) {  // logged once it's known whether a repeater passed it on
    _last_heard = -1;
    _log_pending = true;
    copyName(_log_chan, _reply.chan_name, sizeof(_log_chan));
    return false;
  }
  if (ok) _last_heard = -2;
  snprintf(line, n, "Bot %s %s%s", ok ? "replied:" : "failed:", _reply.name, ok ? " (DM)" : "");
  return true;
}

void Bot::logLine(char* out, size_t n, const char* head, const char* name, const char* chan) {
  int room = 47 - (int)strlen(head) - 4 - (int)strlen(chan);
  if (room < 6) room = 6;
  int len = strlen(name);
  if (len > room) {
    len = room;
    while (len > 0 && ((unsigned char)name[len] & 0xC0) == 0x80) len--;  // a UTF-8 continuation byte
    while (len > 0 && name[len - 1] == ' ') len--;
  }
  snprintf(out, n, "%s%.*s in %s", head, len, name, chan);
}

// ("heard 2x": repeaters passed it on; "not heard": none in range heard it, or we missed them)
Bot::Echo Bot::echoResult(bool have, uint8_t heard, uint8_t tries, uint32_t now, char* line, size_t n) {
  if (!have) {
    if (now - _last_sent < 120000u) return LISTENING;  // still listening
    _log_pending = false;  // never followed (it didn't go out, or something else went first)
    _last_heard = -2;
    logLine(line, n, "Bot replied: ", _last, _log_chan);
    return NOT_FOLLOWED;
  }
  _log_pending = false;
  _last_heard = heard;
  char head[32];
  if (heard) snprintf(head, sizeof(head), "Bot (heard %ux): ", heard);
  else if (tries) snprintf(head, sizeof(head), "Bot (not heard, resent %ux): ", tries);
  else snprintf(head, sizeof(head), "Bot (not heard): ");
  logLine(line, n, head, _last, _log_chan);
  return HEARD;
}

}  // namespace vesper
