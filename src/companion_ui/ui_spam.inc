// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Spam filter (Settings > Spam filter, both boards). A hidden message makes no sound, doesn't
// light the screen, shows no banner, isn't kept in a conversation (T-Deck), isn't counted as
// unread and gets no bot reply; it's listed under Hidden (the last 20, in RAM) instead. The phone
// still gets it: the companion protocol has no way to hold one back, and the app filters its own.
//
// What hides a message (with the filter on):
//   Blocked: a sender. A channel message carries only its sender's name (the "Name: " in front),
//            no key, so there a block is by name, and a renamed sender gets past it; '*' in a
//            blocked name matches anything ("spam*"). A direct message comes with the sender's
//            key: blocked by key, whatever it's called later.
//   Words:   a word or phrase anywhere in the text (case ignored). Typed on the T-Deck.
//   Repeats: the same text again on the same channel within 30 min, whoever sends it (what
//            catches a sender who keeps renaming). Short texts ("ok", "test") never count.
// Never hidden, whatever the rules: an SOS (text starting "SOS", or with "SOS!" in it, as Vesper's
// own and most others' are), anything on a channel named like "emergency", and anything on the
// channel Settings > SOS sends to (the caller says: `sos_chan`). A distress call must get through.
// Rules live in /vesper_spam, loaded once at start, written only when they change.

#include <ctype.h>

#define SPAM_FILE       "/vesper_spam"
#define SPAM_MAGIC      0x31505356  // "VSP1"
#define SPAM_BLOCKS     20          // (one menu row each: a menu holds 24 rows, with Add and Back)
#define SPAM_WORDS      16
#define SPAM_LEN        32          // (a node name's full length)
#define SPAM_HIDDEN     20
#define SPAM_RECENT     32
#define SPAM_REPEAT_MIN 12          // texts shorter than this never count as repeats
#define SPAM_REPEAT_S   1800

enum SpamWhy : uint8_t { SPAM_NO, SPAM_BLOCKED, SPAM_WORD, SPAM_REPEAT };

static bool spamContains(const char* text, const char* word);
static bool spamIsSos(const char* text) {
  while (*text == ' ') text++;
  return strncasecmp(text, "SOS", 3) == 0 || spamContains(text, "SOS!");
}

static bool spamLowerEq(char a, char b) { return tolower((unsigned char)a) == tolower((unsigned char)b); }

// a blocked name against a sender's name: case ignored, '*' matches any run of characters
static bool spamNameMatch(const char* pat, const char* s) {
  if (*pat == 0) return *s == 0;
  if (*pat == '*') {
    while (*pat == '*') pat++;
    if (*pat == 0) return true;
    for (; *s; s++) if (spamNameMatch(pat, s)) return true;
    return false;
  }
  return *s && spamLowerEq(*pat, *s) && spamNameMatch(pat + 1, s + 1);
}

static bool spamContains(const char* text, const char* word) {
  int n = strlen(word);
  if (n == 0) return false;
  for (; *text; text++) {
    int i = 0;
    while (i < n && text[i] && spamLowerEq(text[i], word[i])) i++;
    if (i == n) return true;
  }
  return false;
}

class SpamFilter {
public:
  struct Block { uint8_t is_key, key[6], pad; char name[SPAM_LEN]; };  // is_key: a DM sender by key (name: what it was called)
  struct Hidden { uint32_t when; uint8_t why; bool chan; char from[SPAM_LEN]; char where[SPAM_LEN]; char text[100]; };

private:
  struct Data {
    uint32_t magic;
    uint8_t on, repeats, n_blocks, n_words;
    Block blocks[SPAM_BLOCKS];
    char words[SPAM_WORDS][SPAM_LEN];
  } _d;
  struct Recent { uint32_t hash, when; uint8_t chan[4]; } _recent[SPAM_RECENT];
  Hidden* _hidden = NULL;  // (allocated with the first one: most boards never hide anything)
  int _hn = 0, _hhead = 0;
  uint32_t _total = 0;     // hidden since start

  void save() {
    File f = InternalFS.open(SPAM_FILE, "w", true);
    if (f) { f.write((const uint8_t*)&_d, sizeof(_d)); f.close(); }
  }
  static uint32_t textHash(const char* s) {  // FNV-1a, case and spaces at the ends ignored
    while (*s == ' ') s++;
    int n = strlen(s);
    while (n > 0 && s[n - 1] == ' ') n--;
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; i++) { h ^= (uint8_t)tolower((unsigned char)s[i]); h *= 16777619u; }
    return h;
  }
  bool repeat(const uint8_t* chan4, const char* body, uint32_t now) {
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
  void keep(SpamWhy why, bool chan, const char* from, const char* where, const char* text, uint32_t now) {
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
  }

public:
  void begin() {
    memset(&_d, 0, sizeof(_d));
    memset(_recent, 0, sizeof(_recent));
    File f = InternalFS.open(SPAM_FILE, "r");
    if (!f || f.read((uint8_t*)&_d, sizeof(_d)) != (int)sizeof(_d) || _d.magic != SPAM_MAGIC ||
        _d.n_blocks > SPAM_BLOCKS || _d.n_words > SPAM_WORDS) {
      memset(&_d, 0, sizeof(_d));
      _d.repeats = 1;  // (with the filter on: repeats hidden unless turned off)
    }
    if (f) f.close();
    _d.magic = SPAM_MAGIC;
    for (int i = 0; i < _d.n_blocks; i++) _d.blocks[i].name[SPAM_LEN - 1] = 0;
    for (int i = 0; i < _d.n_words; i++) _d.words[i][SPAM_LEN - 1] = 0;
  }

  bool on() const { return _d.on; }
  bool repeats() const { return _d.repeats; }
  void setOn(bool v) { _d.on = v; save(); }
  void setRepeats(bool v) { _d.repeats = v; save(); }
  int blockCount() const { return _d.n_blocks; }
  const Block& block(int i) const { return _d.blocks[i]; }
  int wordCount() const { return _d.n_words; }
  const char* word(int i) const { return _d.words[i]; }
  uint32_t total() const { return _total; }
  int hiddenCount() const { return _hn; }
  const Hidden* hidden(int k) const {  // 0: the newest
    if (!_hidden || k < 0 || k >= _hn) return NULL;
    return &_hidden[(_hhead - k + SPAM_HIDDEN) % SPAM_HIDDEN];
  }
  void clearHidden() { _hn = 0; }

  // a channel message: chan4 = the start of the channel's secret (as the mutes know it)
  SpamWhy checkChannel(const uint8_t* chan4, const char* chan_name, const char* who, const char* body, uint32_t now, bool sos_chan = false) {
    if (!_d.on || sos_chan || spamIsSos(body) || (chan_name && spamContains(chan_name, "emergency"))) return SPAM_NO;
    SpamWhy why = SPAM_NO;
    for (int i = 0; i < _d.n_blocks && !why; i++)
      if (!_d.blocks[i].is_key && who && who[0] && spamNameMatch(_d.blocks[i].name, who)) why = SPAM_BLOCKED;
    for (int i = 0; i < _d.n_words && !why; i++) if (spamContains(body, _d.words[i])) why = SPAM_WORD;
    if (_d.repeats && repeat(chan4, body, now) && !why) why = SPAM_REPEAT;
    if (why) keep(why, true, who, chan_name, body, now);
    return why;
  }
  // a direct message (key: the sender's public key)
  SpamWhy checkDirect(const uint8_t* key, const char* name, const char* text, uint32_t now) {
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

  // false: the list is full (or it's there already: then true)
  bool blockName(const char* name) {
    for (int i = 0; i < _d.n_blocks; i++) if (!_d.blocks[i].is_key && strcasecmp(_d.blocks[i].name, name) == 0) return true;
    if (_d.n_blocks >= SPAM_BLOCKS || !name[0]) return false;
    Block& b = _d.blocks[_d.n_blocks++];
    memset(&b, 0, sizeof(b));
    snprintf(b.name, sizeof(b.name), "%s", name);
    save();
    return true;
  }
  bool blockKey(const uint8_t* key, const char* name) {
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
  void unblock(int i) {
    if (i < 0 || i >= _d.n_blocks) return;
    memmove(&_d.blocks[i], &_d.blocks[i + 1], (_d.n_blocks - i - 1) * sizeof(Block));
    _d.n_blocks--;
    save();
  }
  bool addWord(const char* w) {
    while (*w == ' ') w++;
    if (!*w) return false;
    for (int i = 0; i < _d.n_words; i++) if (strcasecmp(_d.words[i], w) == 0) return true;
    if (_d.n_words >= SPAM_WORDS) return false;
    snprintf(_d.words[_d.n_words++], SPAM_LEN, "%s", w);
    save();
    return true;
  }
  void removeWord(int i) {
    if (i < 0 || i >= _d.n_words) return;
    memmove(_d.words[i], _d.words[i + 1], (_d.n_words - i - 1) * SPAM_LEN);
    _d.n_words--;
    save();
  }
};
static SpamFilter spam_filter;

static const char* spamWhyText(uint8_t why) {
  return why == SPAM_BLOCKED ? "blocked sender" : why == SPAM_WORD ? "a filtered word" : why == SPAM_REPEAT ? "a repeat" : "";
}

