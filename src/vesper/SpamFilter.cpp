// The spam filter: see SpamFilter.h.
#include "SpamFilter.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "Text.h"

namespace vesper {

static bool lowerEq(char a, char b) { return tolower((unsigned char)a) == tolower((unsigned char)b); }

bool spamIsSos(const char* text) {
  while (*text == ' ') text++;
  return strncasecmp(text, "SOS", 3) == 0 || spamContains(text, "SOS!");
}

// '*': any run of letters (none too); the rest: that letter, any case. One pass along the name,
// going back only to the last '*' (2026-12-20: it tried every split at every '*' in turn, so a
// rule like "*a*a*a*a*a*a*a*a*a*a*a*a*b" took seconds per message for a name of a's; the same
// answers, always: tests/host compares the two on millions of names and rules)
bool spamNameMatch(const char* pat, const char* s) {
  const char* star = NULL;  // the rule after the last '*' seen
  const char* from = NULL;  // where in the name that '*' now ends
  while (*s) {
    if (*pat == '*') {
      while (*pat == '*') pat++;
      if (*pat == 0) return true;
      star = pat;
      from = s;
    } else if (*pat && lowerEq(*pat, *s)) {
      pat++;
      s++;
    } else if (star) {  // the last '*' takes one more letter
      pat = star;
      s = ++from;
    } else {
      return false;
    }
  }
  while (*pat == '*') pat++;
  return *pat == 0;
}

bool spamContains(const char* text, const char* word) {
  int n = strlen(word);
  if (n == 0) return false;
  for (; *text; text++) {
    int i = 0;
    while (i < n && text[i] && lowerEq(text[i], word[i])) i++;
    if (i == n) return true;
  }
  return false;
}

const char* spamWhyText(uint8_t why) {
  return why == SPAM_BLOCKED ? "blocked sender" : why == SPAM_WORD ? "a filtered word" : why == SPAM_REPEAT ? "a repeat" : "";
}

const char* spamSplitSender(const char* text, char* who, size_t who_size) {
  if (who_size) who[0] = 0;
  const char* sep = strstr(text, ": ");
  if (sep && sep > text && (size_t)(sep - text) < who_size) {
    memcpy(who, text, sep - text);
    who[sep - text] = 0;
    return sep + 2;
  }
  return text;
}

static uint32_t textHash(const char* s) {  // FNV-1a, case and spaces at the ends ignored
  while (*s == ' ') s++;
  int n = strlen(s);
  while (n > 0 && s[n - 1] == ' ') n--;
  uint32_t h = 2166136261u;
  for (int i = 0; i < n; i++) { h ^= (uint8_t)tolower((unsigned char)s[i]); h *= 16777619u; }
  return h;
}

SpamFilter::~SpamFilter() { free(_hidden); }

void SpamFilter::begin(ReadFn read, WriteFn write) {
  _write = write;
  memset(&_d, 0, sizeof(_d));
  memset(_recent, 0, sizeof(_recent));
  if (!read || !read(&_d, sizeof(_d)) || _d.magic != SPAM_MAGIC || _d.n_blocks > SPAM_BLOCKS || _d.n_words > SPAM_WORDS) {
    memset(&_d, 0, sizeof(_d));
    _d.repeats = 1;  // (with the filter on: repeats hidden unless turned off)
  }
  _d.magic = SPAM_MAGIC;
  for (int i = 0; i < _d.n_blocks; i++) _d.blocks[i].name[SPAM_LEN - 1] = 0;
  for (int i = 0; i < _d.n_words; i++) _d.words[i][SPAM_LEN - 1] = 0;
}

void SpamFilter::save() {
  if (_write) _write(&_d, sizeof(_d));
}

const SpamFilter::Hidden* SpamFilter::hidden(int k) const {
  if (!_hidden || k < 0 || k >= _hn) return nullptr;
  return &_hidden[(_hhead - k + SPAM_HIDDEN) % SPAM_HIDDEN];
}

bool SpamFilter::repeat(const uint8_t* chan4, const char* body, uint32_t now) {
  if ((int)strlen(body) < SPAM_REPEAT_MIN) return false;
  uint32_t h = textHash(body);
  int oldest = 0;
  for (int i = 0; i < SPAM_RECENT; i++) {
    Recent& r = _recent[i];
    if (r.hash == h && memcmp(r.chan, chan4, 4) == 0 && r.when && now - r.when < SPAM_REPEAT_S) {
      r.when = now;  // (still going: the window starts again)
      return true;
    }
    if (r.when < _recent[oldest].when) oldest = i;
  }
  _recent[oldest] = {h, now ? now : 1, {chan4[0], chan4[1], chan4[2], chan4[3]}};
  return false;
}

void SpamFilter::keep(SpamWhy why, bool chan, const char* from, const char* where, const char* text, uint32_t now) {
  _total++;
  if (!_hidden) _hidden = (Hidden*)calloc(SPAM_HIDDEN, sizeof(Hidden));
  if (!_hidden) return;
  _hhead = (_hhead + 1) % SPAM_HIDDEN;
  if (_hn < SPAM_HIDDEN) _hn++;
  Hidden& h = _hidden[_hhead];
  h.when = now;
  h.why = why;
  h.chan = chan;
  snprintf(h.from, sizeof(h.from), "%s", from ? from : "");
  snprintf(h.where, sizeof(h.where), "%s", where ? where : "");
  snprintf(h.text, sizeof(h.text), "%s", text ? text : "");
  utf8Trim(h.from);  // (cut to fit: never half a character)
  utf8Trim(h.where);
  utf8Trim(h.text);
}

SpamWhy SpamFilter::checkChannel(const uint8_t* chan4, const char* chan_name, const char* who, const char* body, uint32_t now, bool sos_chan) {
  if (!_d.on || sos_chan || spamIsSos(body) || (chan_name && spamContains(chan_name, "emergency"))) return SPAM_NO;
  SpamWhy why = SPAM_NO;
  for (int i = 0; i < _d.n_blocks && !why; i++)
    if (!_d.blocks[i].is_key && who && who[0] && spamNameMatch(_d.blocks[i].name, who)) why = SPAM_BLOCKED;
  for (int i = 0; i < _d.n_words && !why; i++) if (spamContains(body, _d.words[i])) why = SPAM_WORD;
  // (a hidden text is remembered as well: the same again from a sender not blocked is a repeat)
  if (_d.repeats && repeat(chan4, body, now) && !why) why = SPAM_REPEAT;
  if (why) keep(why, true, who, chan_name, body, now);
  return why;
}

SpamWhy SpamFilter::checkDirect(const uint8_t* key, const char* name, const char* text, uint32_t now) {
  if (!_d.on || spamIsSos(text)) return SPAM_NO;
  SpamWhy why = SPAM_NO;
  for (int i = 0; i < _d.n_blocks && !why; i++) {
    const Block& b = _d.blocks[i];
    if (b.is_key ? memcmp(b.key, key, 6) == 0 : spamNameMatch(b.name, name)) why = SPAM_BLOCKED;
  }
  for (int i = 0; i < _d.n_words && !why; i++) if (spamContains(text, _d.words[i])) why = SPAM_WORD;
  if (why) keep(why, false, name, "", text, now);
  return why;
}

bool SpamFilter::blockName(const char* name) {
  for (int i = 0; i < _d.n_blocks; i++) if (!_d.blocks[i].is_key && strcasecmp(_d.blocks[i].name, name) == 0) return true;
  if (_d.n_blocks >= SPAM_BLOCKS || !name[0]) return false;
  Block& b = _d.blocks[_d.n_blocks++];
  memset(&b, 0, sizeof(b));
  snprintf(b.name, sizeof(b.name), "%s", name);
  save();
  return true;
}

bool SpamFilter::blockKey(const uint8_t* key, const char* name) {
  for (int i = 0; i < _d.n_blocks; i++) if (_d.blocks[i].is_key && memcmp(_d.blocks[i].key, key, 6) == 0) return true;
  if (_d.n_blocks >= SPAM_BLOCKS) return false;
  Block& b = _d.blocks[_d.n_blocks++];
  memset(&b, 0, sizeof(b));
  b.is_key = 1;
  memcpy(b.key, key, 6);
  snprintf(b.name, sizeof(b.name), "%s", name);
  save();
  return true;
}

void SpamFilter::unblock(int i) {
  if (i < 0 || i >= _d.n_blocks) return;
  memmove(&_d.blocks[i], &_d.blocks[i + 1], (_d.n_blocks - i - 1) * sizeof(Block));
  _d.n_blocks--;
  save();
}

bool SpamFilter::addWord(const char* w) {
  while (*w == ' ') w++;
  if (!*w) return false;
  for (int i = 0; i < _d.n_words; i++) if (strcasecmp(_d.words[i], w) == 0) return true;
  if (_d.n_words >= SPAM_WORDS) return false;
  snprintf(_d.words[_d.n_words++], SPAM_LEN, "%s", w);
  save();
  return true;
}

void SpamFilter::removeWord(int i) {
  if (i < 0 || i >= _d.n_words) return;
  memmove(_d.words[i], _d.words[i + 1], (_d.n_words - i - 1) * SPAM_LEN);
  _d.n_words--;
  save();
}

}  // namespace vesper
