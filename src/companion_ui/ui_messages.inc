// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// The message history, both boards. The T-Deck also messages without the phone, on the keyboard;
// the SF32 only shows it (no keyboard, and it's never a reply device: the phone replies), opened
// by a swipe right on the clock. Every sending part below is VESPER_TDECK only.
//
// Conversations (a contact's DMs, or a channel) are kept in /vm/: a file each, of fixed-size
// records (the newest CONV_KEEP), so a sent message's status changes in place, and an index.
// What's kept is what this board received, what the T-Deck sent, and what the phone app sent
// through the board (its Bluetooth link watched: below).
// Sending: a DM waits for its ack (the expected ack of every attempt is kept: a late one for an
// earlier attempt still counts), tried again as the phone app does (the same timestamp, the
// attempt number up; the last one flooded, the path reset); a channel message shows the repeats
// heard (ui_echo.inc). The screens: Messages (a list, menu MENU_MESSAGES), New message (a
// channel or a contact, MENU_MSG_NEW) and a conversation (ConversationScreen: keys type, Enter
// sends, Backspace deletes, then goes back; the trackball scrolls).
#ifndef VESPER_TDECK
#include "mem_section.h"              // (the SF32's PSRAM sections: msgAlloc below)
#include "SF32SerialBLEInterface.h"   // sf32WatchPhone
#endif

#define MSG_DIR       "/vm"
#define CONV_MAX      40      // conversations kept (the least recent goes)
#define CONV_KEEP     100     // messages kept per conversation
#define CONV_TRIM_AT  120     // the file is trimmed back to CONV_KEEP past this
#define CONV_TEXT     161     // MeshCore's MAX_TEXT_LEN + 1
#define MSG_RETRIES   3       // DM attempts in all (the last one flooded)

enum : uint8_t { MS_IN = 0, MS_SENDING, MS_SENT, MS_DELIVERED, MS_NO_REPLY, MS_FAILED };

struct ConvRec {               // one message, as stored (fixed size: updated in place)
  uint32_t ts;                 // when (this T-Deck's clock)
  uint8_t out;                 // 1: sent from here; 2: sent by the phone app (through this T-Deck)
  uint8_t status;              // MS_*
  uint8_t heard;               // a channel message of ours: repeats heard
  uint8_t attempt;             // a DM of ours: the last attempt sent
  char sender[24];             // a channel message's writer (theirs); "" otherwise
  char text[CONV_TEXT];
  uint8_t _pad[3];
};

struct Conv {
  uint8_t used, chan;
  uint8_t key[6];              // DM: the contact's public key prefix; channel: of its secret's hash
  char title[32];
  uint32_t last_ts;
  uint16_t count;              // records in its file
  uint8_t unread;
  uint8_t _pad;
  char last[40];               // the newest message's start (the list)
};

// PSRAM: the T-Deck's allocator; the SF32's, a fixed block (it only light-sleeps: PSRAM keeps it),
// handed out once and never given back (each user below takes its buffer once and keeps it)
#ifdef VESPER_TDECK
static void* msgAlloc(size_t n) { return ps_malloc(n); }
#else
// (the retained section: kept through low-power modes. Not the screen's non-retained one, whose
// pictures a sleep can cost, SF32Display.cpp's glass_check: the index and the cache are written
// back to the flash, so they must not change underneath)
#define MSG_ARENA (256 * 1024)  // (~220 KB used: the index, the cache, a trim's buffer, a screen's lines)
L2_RET_BSS_SECT_BEGIN(vm_store)
ALIGN(8) static uint8_t s_msg_arena[MSG_ARENA] L2_RET_BSS_SECT(vm_store);
L2_RET_BSS_SECT_END
static size_t s_msg_arena_used = 0;
static void* msgAlloc(size_t n) {
  n = (n + 7) & ~(size_t)7;
  if (s_msg_arena_used + n > MSG_ARENA) return nullptr;
  void* p = s_msg_arena + s_msg_arena_used;
  s_msg_arena_used += n;
  return p;
}
#endif

static Conv* s_convs = nullptr;           // CONV_MAX, PSRAM
static bool s_convs_dirty = false;
static unsigned long s_convs_saved_at = 0;

static void convPath(const Conv& c, char* out, size_t n) {
  snprintf(out, n, MSG_DIR "/%c%02x%02x%02x%02x%02x%02x", c.chan ? 'c' : 'd', c.key[0], c.key[1], c.key[2], c.key[3], c.key[4], c.key[5]);
}

static void convsLoad() {
  if (s_convs) return;
  s_convs = (Conv*)msgAlloc(sizeof(Conv) * CONV_MAX);
  if (!s_convs) return;
  memset(s_convs, 0, sizeof(Conv) * CONV_MAX);
  if (!InternalFS.exists(MSG_DIR)) InternalFS.mkdir(MSG_DIR);
  File f = InternalFS.open(MSG_DIR "/index", "r");
  if (f) {
    if (f.size() == sizeof(Conv) * CONV_MAX) f.read((uint8_t*)s_convs, sizeof(Conv) * CONV_MAX);
    f.close();
  }
}

static void convsSave() {
  if (!s_convs) return;
  File f = InternalFS.open(MSG_DIR "/index", "w");
  if (f) { f.write((const uint8_t*)s_convs, sizeof(Conv) * CONV_MAX); f.close(); }
  s_convs_dirty = false;
  s_convs_saved_at = millis();
}

static void chanKey(const ChannelDetails& cd, uint8_t key[6]) {  // (a hash: the secret itself never in a file name)
  uint8_t h[6];
  mesh::Utils::sha256(h, 6, cd.channel.secret, sizeof(cd.channel.secret));
  memcpy(key, h, 6);
}

// ---- the newest messages of each conversation, in PSRAM ----
// Every LittleFS open on this partition takes 15-45 ms (measured 2026-11-30): a conversation's
// first frame paid it, and an ack or a repeat count reopened the file each time. The newest
// CONV_CACHE records of a conversation are kept here once read, and kept current by the store's
// writes, so opening a conversation again and updating a message's status don't touch the file.
#define CONV_CACHE 20
struct ConvCache { bool loaded; uint16_t first; uint8_t n; ConvRec r[CONV_CACHE]; };
static ConvCache* s_cache = nullptr;  // CONV_MAX of them (~160 KB of PSRAM, made on first use)

static ConvCache* convCache(int ci) {
  if (!s_cache) {
    s_cache = (ConvCache*)msgAlloc(sizeof(ConvCache) * CONV_MAX);
    if (!s_cache) return nullptr;
    for (int i = 0; i < CONV_MAX; i++) s_cache[i].loaded = false;
  }
  return ci >= 0 && ci < CONV_MAX ? &s_cache[ci] : nullptr;
}
static void convCacheDrop(int ci) { ConvCache* k = convCache(ci); if (k) k->loaded = false; }

// a conversation's index, made if need be (the least recent one goes when full); -1: none
static int convFind(bool chan, const uint8_t key[6], const char* title, bool create) {
  convsLoad();
  if (!s_convs) return -1;
  for (int i = 0; i < CONV_MAX; i++)
    if (s_convs[i].used && s_convs[i].chan == chan && memcmp(s_convs[i].key, key, 6) == 0) {
      if (title && title[0] && strcmp(s_convs[i].title, title) != 0) {
        snprintf(s_convs[i].title, sizeof(s_convs[i].title), "%s", title);
        s_convs_dirty = true;
      }
      return i;
    }
  if (!create) return -1;
  int slot = -1;
  for (int i = 0; i < CONV_MAX && slot < 0; i++) if (!s_convs[i].used) slot = i;
  if (slot < 0) {  // full: the least recent goes
    slot = 0;
    for (int i = 1; i < CONV_MAX; i++) if (s_convs[i].last_ts < s_convs[slot].last_ts) slot = i;
    char p[24];
    convPath(s_convs[slot], p, sizeof(p));
    InternalFS.remove(p);
  }
  convCacheDrop(slot);
  Conv& c = s_convs[slot];
  memset(&c, 0, sizeof(c));
  c.used = 1;
  c.chan = chan;
  memcpy(c.key, key, 6);
  snprintf(c.title, sizeof(c.title), "%s", title ? title : "");
  s_convs_dirty = true;
  return slot;
}

// the newest CONV_CACHE records into the cache (once per conversation); false: no file / no memory
static void convPath(const Conv& c, char* out, size_t n);
static ConvCache* convLoadCache(int ci) {
  ConvCache* k = convCache(ci);
  if (!k) return nullptr;
  if (k->loaded) return k;
  const Conv& c = s_convs[ci];
  k->first = c.count > CONV_CACHE ? c.count - CONV_CACHE : 0;
  k->n = 0;
  if (c.count > 0) {
    char p[24];
    convPath(c, p, sizeof(p));
    File f = InternalFS.open(p, "r");
    if (!f) return nullptr;
    f.seek((size_t)k->first * sizeof(ConvRec));
    k->n = f.read((uint8_t*)k->r, sizeof(ConvRec) * (c.count - k->first)) / sizeof(ConvRec);
    f.close();
  }
  k->loaded = true;
  return k;
}

static bool convRead(int ci, int recno, ConvRec& r) {
  ConvCache* k = convCache(ci);
  if (k && k->loaded && recno >= k->first && recno < k->first + k->n) { r = k->r[recno - k->first]; return true; }
  char p[24];
  convPath(s_convs[ci], p, sizeof(p));
  File f = InternalFS.open(p, "r");
  if (!f) return false;
  bool ok = f.seek((size_t)recno * sizeof(ConvRec)) && f.read((uint8_t*)&r, sizeof(r)) == sizeof(r);
  f.close();
  return ok;
}

static void convWrite(int ci, int recno, const ConvRec& r) {
  ConvCache* k = convCache(ci);
  if (k && k->loaded && recno >= k->first && recno < k->first + k->n) k->r[recno - k->first] = r;
  char p[24];
  convPath(s_convs[ci], p, sizeof(p));
  File f = InternalFS.open(p, "r+");
  if (!f) return;
  if (f.seek((size_t)recno * sizeof(ConvRec))) f.write((const uint8_t*)&r, sizeof(r));
  f.close();
}

static void convNoteLast(Conv& c, const ConvRec& r) {
  c.last_ts = r.ts;
  char t[sizeof(c.last)];
  plainMentions(t, sizeof(t), r.text);  // ("@[name]" as "@name")
  if (r.sender[0]) snprintf(c.last, sizeof(c.last), "%s: %s", r.sender, t);
  else snprintf(c.last, sizeof(c.last), "%s%s", r.out ? "You: " : "", t);
  s_convs_dirty = true;
}

// appends; the record's number (or -1). Past CONV_TRIM_AT the oldest go (numbers then shift:
// convTrimmed tells the callers holding one)
static int s_trim_shift_ci = -1, s_trim_shift_n = 0;
static int convAppend(int ci, const ConvRec& r) {
  Conv& c = s_convs[ci];
  char p[24];
  convPath(c, p, sizeof(p));
  File f = InternalFS.open(p, "a");
  if (!f) return -1;
  f.write((const uint8_t*)&r, sizeof(r));
  f.close();
  int recno = c.count++;
  convNoteLast(c, r);
  if (ConvCache* k = convCache(ci)) {
    if (k->loaded && recno == k->first + k->n) {  // (the next one: kept, the oldest out when full)
      if (k->n == CONV_CACHE) { memmove(k->r, k->r + 1, sizeof(ConvRec) * (CONV_CACHE - 1)); k->first++; k->n--; }
      k->r[k->n++] = r;
    } else if (k->loaded) {
      k->loaded = false;  // (out of step: read again when needed)
    }
  }
  if (c.count > CONV_TRIM_AT) {  // keep the newest CONV_KEEP
    int drop = c.count - CONV_KEEP;
    static ConvRec* keep = nullptr;  // (taken once, kept)
    if (!keep) keep = (ConvRec*)msgAlloc(sizeof(ConvRec) * CONV_KEEP);
    if (keep) {
      File in = InternalFS.open(p, "r");
      bool ok = in && in.seek((size_t)drop * sizeof(ConvRec)) && in.read((uint8_t*)keep, sizeof(ConvRec) * CONV_KEEP) == sizeof(ConvRec) * CONV_KEEP;
      if (in) in.close();
      if (ok) {
        File out = InternalFS.open(p, "w");
        if (out) { out.write((const uint8_t*)keep, sizeof(ConvRec) * CONV_KEEP); out.close(); }
        c.count = CONV_KEEP;
        recno -= drop;
        convCacheDrop(ci);  // (the numbers moved)
        s_trim_shift_ci = ci;
        s_trim_shift_n = drop;
      }
    }
  }
  return recno;
}

// ---- DMs waiting for their ack ----
struct PendingDM {
  bool used;
  int8_t ci;
  int16_t recno;
  uint32_t ts;
  uint8_t attempt;
  bool phone;                  // sent by the phone app: it does its own retries (here: only watched)
  uint32_t acks[4];            // every attempt's (by attempt, the phone's beyond 3 wrapping)
  unsigned long due;           // the current attempt's timeout
};
static PendingDM s_pending[6] = {};
static int s_echo_ci = -1, s_echo_recno = -1;  // the channel message whose repeats are being counted

static void pendingShift(int ci, int drop) {  // a trim moved the records down
  for (auto& p : s_pending) if (p.used && p.ci == ci) { p.recno -= drop; if (p.recno < 0) p.used = false; }
  if (s_echo_ci == ci) { s_echo_recno -= drop; if (s_echo_recno < 0) s_echo_ci = -1; }
}

#define ECHO_TAG_MSG 2  // ui_echo.inc: our channel messages' result

static ContactInfo* convContact(int ci) { return the_mesh.lookupContactByPubKey(s_convs[ci].key, 6); }
static bool convChannel(int ci, ChannelDetails& out) {
  for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
    if (!the_mesh.getChannel(i, out) || !out.name[0]) continue;
    uint8_t k[6];
    chanKey(out, k);
    if (memcmp(k, s_convs[ci].key, 6) == 0) return true;
  }
  return false;
}

#ifdef VESPER_TDECK  // (sending: the T-Deck only)
// the most text one message can carry here (a channel's carries "name: " before it)
static int convMaxText(int ci) {
  if (ci < 0 || !s_convs[ci].chan) return MAX_TEXT_LEN;
  int n = MAX_TEXT_LEN - (int)strlen(the_mesh.getNodeName()) - 2;
  return n > 10 ? n : 10;
}

// sends attempt `attempt` of a DM; false if it didn't go
static bool dmAttempt(ContactInfo& c, PendingDM& p, const char* text) {
  uint32_t expected_ack = 0, est_timeout = 0;
  if (p.attempt == MSG_RETRIES - 1 && c.out_path_len != OUT_PATH_UNKNOWN) the_mesh.resetPathTo(c);  // the last: flooded
  int r = the_mesh.sendMessage(c, p.ts, p.attempt, text, expected_ack, est_timeout);
  if (r == MSG_SEND_FAILED) return false;
  p.acks[p.attempt % 4] = expected_ack;
  p.due = millis() + (est_timeout ? est_timeout : 10000) + 2000;
  return true;
}
#endif

// ---- the conversation screen ----
#ifdef VESPER_TDECK
#define HIST_BOTTOM 102  // (the typing line below)
#else
#define HIST_BOTTOM 124  // (nothing typed here: the history to the foot)
#endif
class ConversationScreen : public UIScreen {
  UITask* _task;
  int _ci = -1;
#ifdef VESPER_TDECK
  char _buf[CONV_TEXT] = "";   // what's being typed
#endif
  int _scroll = 0;             // lines up from the newest
  // the history, wrapped into lines (rebuilt when it changes)
  struct Line { char text[56]; uint8_t kind, pre; char who[24]; };  // who: a channel message's writer (a tap: their card)  // kind: 0 theirs, 1 a channel writer's first line (pre: the name's length), 2 ours, 3 a status, 4 a time
  Line* _lines = nullptr;
  int _nlines = 0;
  bool _dirty = true;
  static const int MAX_LINES = 300, SHOWN_FIRST = CONV_CACHE, SHOWN_MAX = 60;  // lines kept; messages read for them
  int _shown = SHOWN_FIRST;    // the newest 20 when it opens; scrolling past the oldest loads up to 60
  int _maxs = 0;               // (the scroll's limit, as last drawn)
  ConvRec* _recs = nullptr;    // the messages read (PSRAM: one read, not one per message)

  void wrapInto(SF32Display& d, const char* text, uint8_t kind, int width, const char* first_prefix) {
    char plain[CONV_TEXT], t[CONV_TEXT + 32], pre[40];
    plainMentions(plain, sizeof(plain), text);  // ("@[name]" as "@name")
    d.translateUTF8ToBlocks(t, plain, sizeof(t));
    if (first_prefix) { d.translateUTF8ToBlocks(pre, first_prefix, sizeof(pre)); first_prefix = pre; }  // (the name: the font's characters too)
    const char* s = t;
    bool first = true;
    while (*s && _nlines < MAX_LINES) {
      char line[56];
      int n = 0, last_space = -1;
      if (first && first_prefix) { n = snprintf(line, sizeof(line), "%s", first_prefix); }
      int start_n = n;
      const char* p = s;
      const char* cut = nullptr;
      // the width so far, a character at a time in the font's own 1/16 px advances (measuring
      // the whole line again for each character made a conversation's first frame slow: 2026-11-30)
      line[n] = 0;
      const int limit16 = (int)(width * 16 * SF32Display::SCALE);
      int w = n ? (int)(d.getTextWidth(line) * 16 * SF32Display::SCALE) : 0;
      while (*p && n < (int)sizeof(line) - 1) {
        int cw = d.advance16((unsigned char)*p);  // (the text is translated already: t above)
        if (w + cw > limit16) break;
        w += cw;
        line[n] = *p;
        if (*p == ' ') { last_space = n; cut = p; }
        n++;
        p++;
      }
      if (*p && n < (int)sizeof(line) - 1 && last_space > start_n) { n = last_space; p = cut + 1; }  // (at a space)
      line[n] = 0;
      Line& L = _lines[_nlines++];
      snprintf(L.text, sizeof(L.text), "%s", line);
      L.kind = (first && first_prefix) ? 1 : kind;
      L.pre = (first && first_prefix) ? (uint8_t)start_n : 0;
      first = false;
      s = p;
      if (n == start_n && *s) s++;  // (a character wider than the line: skip it)
    }
  }

  // a time between messages: before the first shown, and where 15 minutes or a day passed
  // ("2:14 PM", "Yesterday 2:14 PM", "Mon 2:14 PM", "Nov 28 2:14 PM"); none while the clock's unknown
  static bool tsKnown(uint32_t ts) { return ts >= 1735689600UL; }
  void timeLine(uint32_t ts) {
    if (_nlines >= MAX_LINES) return;
    uint32_t now = rtc_clock.getCurrentTime();
    time_t lt = (time_t)ts + _task->localOffsetSecs(ts);
    long day = (long)(lt / 86400), today = (long)(((time_t)now + _task->localOffsetSecs(now)) / 86400);
    struct tm tm;
    gmtime_r(&lt, &tm);
    char hm[12];
    if (_task->uiPrefs().clock24) snprintf(hm, sizeof(hm), "%d:%02d", tm.tm_hour, tm.tm_min);
    else snprintf(hm, sizeof(hm), "%d:%02d %s", tm.tm_hour % 12 ? tm.tm_hour % 12 : 12, tm.tm_min, tm.tm_hour < 12 ? "AM" : "PM");
    static const char* const DAYS[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char* const MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    Line& L = _lines[_nlines++];
    L.kind = 4;
    L.pre = 0;
    L.who[0] = 0;
    if (!tsKnown(now) || day == today || day > today) snprintf(L.text, sizeof(L.text), "%s", hm);
    else if (day == today - 1) snprintf(L.text, sizeof(L.text), "Yesterday %s", hm);
    else if (day > today - 7) snprintf(L.text, sizeof(L.text), "%s %s", DAYS[tm.tm_wday], hm);
    else snprintf(L.text, sizeof(L.text), "%s %d %s", MONTHS[tm.tm_mon], tm.tm_mday, hm);
  }

  SF32Display* _d = nullptr;  // (set when drawn: the font to measure with)
  void rebuildKeepPlace(int lines_before) {
    if (!_d) return;
    rebuild(*_d);
    _scroll += _nlines - lines_before + 2;  // (the same lines on screen, then one step older)
  }
  void rebuild(SF32Display& d) {
#ifdef TDECK_SHOT
    unsigned long t0 = millis();
    struct Done { unsigned long t0; ~Done() { VCON_PRINTF("CONVTIME rebuild %lu ms\n", millis() - t0); } } done{t0};
#endif
    _dirty = false;
    _nlines = 0;
    if (_ci < 0 || !s_convs || !s_convs[_ci].used) return;
    if (!_lines) _lines = (Line*)msgAlloc(sizeof(Line) * MAX_LINES);
    if (!_lines) return;
    const Conv& c = s_convs[_ci];
    ConvRec* recs;
    int nrec;
    ConvCache* k = _shown <= CONV_CACHE ? convLoadCache(_ci) : nullptr;
    if (k) {  // the newest: from memory (no file opened once it's been read)
      recs = k->r;
      nrec = k->n;
    } else {  // older ones too (scrolled up): the file
      if (!_recs) _recs = (ConvRec*)msgAlloc(sizeof(ConvRec) * SHOWN_MAX);
      if (!_recs) return;
      int from = c.count > _shown ? c.count - _shown : 0;
      char p[24];
      convPath(c, p, sizeof(p));
      File f = InternalFS.open(p, "r");
      if (!f) return;
      f.seek((size_t)from * sizeof(ConvRec));
      nrec = f.read((uint8_t*)_recs, sizeof(ConvRec) * (c.count - from)) / (int)sizeof(ConvRec);
      f.close();
      recs = _recs;
    }
    d.setTextSize(1);
    const int W = UI_W - 16;
    uint32_t prev_ts = 0;
    for (int i = 0; i < nrec; i++) {
      ConvRec r = recs[i];  // (a copy: the cache stays as stored)
      r.text[CONV_TEXT - 1] = 0;
      r.sender[sizeof(r.sender) - 1] = 0;
      if (tsKnown(r.ts)) {
        int32_t off = _task->localOffsetSecs(r.ts);
        bool new_day = prev_ts && ((long)((r.ts + off) / 86400) != (long)((prev_ts + off) / 86400));
        if (!prev_ts || r.ts >= prev_ts + 15 * 60 || new_day) timeLine(r.ts);
        prev_ts = r.ts;
      }
      int from_line = _nlines;
      if (r.out) {
        wrapInto(d, r.text, 2, W - 16, NULL);
        static const char* const ST[] = {"", "sending...", "sent", "delivered", "no reply", "not sent"};
        char st[24];
        if (c.chan && r.status == MS_SENT && r.heard) snprintf(st, sizeof(st), "heard %dx", r.heard);
        else snprintf(st, sizeof(st), "%s", ST[r.status < 6 ? r.status : 0]);
        if (r.out == 2 && st[0]) strncat(st, " (phone)", sizeof(st) - strlen(st) - 1);  // (sent from the app)
        if (st[0] && _nlines < MAX_LINES) { Line& L = _lines[_nlines++]; snprintf(L.text, sizeof(L.text), "%s", st); L.kind = 3; }
      } else if (r.sender[0]) {
        char pre[28];
        snprintf(pre, sizeof(pre), "%s: ", r.sender);
        wrapInto(d, r.text, 0, W, pre);
      } else {
        wrapInto(d, r.text, 0, W, NULL);
      }
      for (int k = from_line; k < _nlines; k++) snprintf(_lines[k].who, sizeof(_lines[k].who), "%s", r.out ? "" : r.sender);
    }
  }
  int _drawn_first = 0, _drawn_y0 = 0, _drawn_end = 0;  // the lines on screen (render): taps
  static const int LINE_H = 11, LIST_TOP = 26;

public:
  ConversationScreen(UITask* task) : _task(task) {}
  void open(int ci) {
    if (ci != _ci) {
      _scroll = 0;
#ifdef VESPER_TDECK
      _buf[0] = 0;
#endif
    }
    _ci = ci; _shown = SHOWN_FIRST; _dirty = true;
  }
  int conv() const { return _ci; }
  void changed() { _dirty = true; }
#ifdef VESPER_TDECK
  const char* text() const { return _buf; }
  void clearText() { _buf[0] = 0; }

  void onChar(char c) {
    size_t n = strlen(_buf);
    if (c == '\r') { _task->msgSend(); return; }
    if (c == '\b') {
      if (n) _buf[n - 1] = 0;
      else _task->msgLeaveConv();  // (empty: back)
      return;
    }
    if ((int)n < convMaxText(_ci) && n < sizeof(_buf) - 1) { _buf[n] = c; _buf[n + 1] = 0; _scroll = 0; }
  }
#endif

  int render(DisplayDriver& display) override {
    SF32Display& d = (SF32Display&)display;
    if (_ci < 0 || !s_convs || !s_convs[_ci].used) { themeHeader(display, "Messages", _task->getBattMilliVolts()); return 1000; }
    const Conv& c = s_convs[_ci];
    char title[36];
    snprintf(title, sizeof(title), "%s%s", c.chan && c.title[0] != '#' ? "#" : "", c.title);  // (hashtag channels have theirs)
    themeHeader(display, title, _task->getBattMilliVolts());
    _d = &d;
    if (_dirty) rebuild(d);
#ifdef TDECK_SHOT
    extern unsigned long g_conv_open_at;
#endif
    // the history: the newest at the bottom, above the typing line (the SF32: no typing line, to the foot)
    const int TOP = 26, BOTTOM = HIST_BOTTOM, LH = 11;
    int rows = (BOTTOM - TOP) / LH;
    int maxs = _nlines > rows ? _nlines - rows : 0;
    if (_scroll > maxs) _scroll = maxs;
    _maxs = maxs;
    d.setTextSize(1);
    int first = _nlines - rows - _scroll;
    if (first < 0) first = 0;
    int y = BOTTOM - LH * (_nlines - first - _scroll < rows ? _nlines - first - _scroll : rows);
    _drawn_first = first;
    _drawn_y0 = y;
    _drawn_end = _nlines - _scroll;
    for (int i = first; i < _nlines - _scroll && y < BOTTOM; i++, y += LH) {
      const Line& L = _lines[i];
      if (L.kind == 2) { d.setColor(THEME_ACCENT); d.drawTextRightAlign(UI_RX(122), y, L.text); }
      else if (L.kind == 3) { d.setColor(UIColor::secondary_txt); d.drawTextRightAlign(UI_RX(122), y, L.text); }
      else if (L.kind == 4) { d.setColor(UIColor::secondary_txt); d.drawTextCentered(UI_CX, y, L.text); }
      else if (L.kind == 1 && L.pre) {  // a channel writer: the name in the accent, what they wrote as theirs
        char name[56];
        memcpy(name, L.text, L.pre);
        name[L.pre] = 0;
        d.setColor(THEME_ACCENT);
        d.setCursor(6, y);
        d.print(name);
        d.setColor(UIColor::primary_txt);
        d.setCursor(6 + d.getTextWidth(name), y);
        d.print(L.text + L.pre);
      }
      else { d.setColor(UIColor::primary_txt); d.setCursor(6, y); d.print(L.text); }
    }
    if (_nlines == 0) { d.setColor(UIColor::secondary_txt); d.drawTextCentered(UI_CX, 56, "No messages yet"); }
    if (_scroll > 0) { d.setColor(UIColor::secondary_txt); d.drawTextRightAlign(UI_RX(122), TOP, "^ older"); }
#ifdef VESPER_TDECK
    // the typing line (the end of the text, if it's longer than the card)
    themeCard(display, 4, 104, UI_W - 8, 21);
    int left = convMaxText(_ci) - (int)strlen(_buf);
    char tail[CONV_TEXT + 2];
    snprintf(tail, sizeof(tail), "%s%s", _buf, (millis() / 500) % 2 ? "_" : " ");
    const char* s = tail;
    char rem[8] = "";
    if (left < 40) snprintf(rem, sizeof(rem), "%d", left);
    int room = UI_W - 18 - (rem[0] ? d.getTextWidth(rem) + 4 : 0);
    while (*s && d.getTextWidth(s) > room) s++;
    if (!_buf[0]) { d.setColor(UIColor::secondary_txt); d.setCursor(8, 109); d.print(c.chan ? "type to the channel..." : "type a message..."); }
    else { d.setColor(UIColor::primary_txt); d.setCursor(8, 109); d.print(s); }
    if (rem[0]) { d.setColor(left < 10 ? UIColor::warning_txt : UIColor::secondary_txt); d.drawTextRightAlign(UI_RX(120), 109, rem); }
#endif
#ifdef TDECK_SHOT
    if (g_conv_open_at) { VCON_PRINTF("CONVTIME drawn %lu ms after the tap\n", millis() - g_conv_open_at); g_conv_open_at = 0; }
#endif
    return 500;
  }

  // a tap: on a writer's message (a channel), their message or the title (a DM): their card.
  // Not a contact (heard on a channel, never advertised to us): a note.
  void handleTap(int x, int y) {
    if (_ci < 0 || !s_convs || !s_convs[_ci].used) return;
    const Conv& c = s_convs[_ci];
    const Line* L = nullptr;
    if (y >= _drawn_y0 && y < HIST_BOTTOM) {
      int i = _drawn_first + (y - _drawn_y0) / LINE_H;
      if (i >= 0 && i < _drawn_end && i < _nlines) L = &_lines[i];
    }
    ContactInfo* who = nullptr;
    if (L && L->who[0]) {  // a channel writer: their contact, by name
      ContactsIterator it = the_mesh.startContactsIterator();
      ContactInfo ci;
      while (it.hasNext(&the_mesh, ci)) {
        if (strcmp(ci.name, L->who) == 0) { who = the_mesh.lookupContactByPubKey(ci.id.pub_key, PUB_KEY_SIZE); break; }
      }
      if (!who) { _task->showAlert("Not in your contacts", 1200); return; }
    } else if (!c.chan && (y < LIST_TOP - 2 || (L && (L->kind == 0 || L->kind == 1)))) {
      who = convContact(_ci);
      if (!who) { _task->showAlert("Not in your contacts", 1200); return; }
    }
    if (who) _task->openNodeCardFrom(*who, this);
  }

  bool handleInput(char c) override {
#ifdef VESPER_TDECK
    if (c == KEY_ENTER) { if (_buf[0]) _task->msgSend(); return true; }       // (the trackball press)
#endif
    if (c == KEY_PREV || c == KEY_UP) {  // older (past the oldest loaded: up to 60 more read)
      if (_scroll >= _maxs && _ci >= 0 && s_convs && _shown < SHOWN_MAX && s_convs[_ci].count > _shown) {
        int before = _nlines;
        _shown = SHOWN_MAX;
        _dirty = true;
        rebuildKeepPlace(before);
        return true;
      }
      _scroll += 2;
      return true;
    }
    if (c == KEY_NEXT || c == KEY_DOWN) { _scroll = _scroll > 2 ? _scroll - 2 : 0; return true; }
    return false;
  }
};

// ---- UITask: the parts it calls ----
static void convDropEmpty(UIScreen* conv_screen) {  // a conversation opened and left with nothing in it: not kept
  if (!conv_screen || !s_convs) return;
  int ci = ((ConversationScreen*)conv_screen)->conv();
  if (ci >= 0 && s_convs[ci].used && s_convs[ci].count == 0) { s_convs[ci].used = 0; s_convs_dirty = true; }
}

void UITask::openMessages() {
  convsLoad();
  convDropEmpty(conv_screen);
  bool from_conv = curr == conv_screen;
  UIScreen* ret = _menu_return;  // where Messages was first opened from (Home, a page)
  ((SF32Display*)_display)->setTransition(from_conv ? SF32Display::TRANSITION_RIGHT : SF32Display::TRANSITION_LEFT);
  openMenu(MENU_MESSAGES);
  // back from a conversation: Messages' own Back goes where Messages came from, not into the
  // conversation again (openMenu took the conversation as its return screen: a loop)
  if (from_conv) _menu_return = (ret && ret != conv_screen) ? ret : home;
}

void UITask::msgLeaveConv() {
  if (!_conv_from_home) { openMessages(); return; }
  convDropEmpty(conv_screen);
  gotoHomeScreen();  // (the page it was opened from: Messages, or the one under a message's view)
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_RIGHT);
}

// the conversations, newest first (up to n)
static int convsNewest(int* out, int n) {
  convsLoad();
  int k = 0;
  bool taken[CONV_MAX] = {};
  while (k < n && s_convs) {
    int best = -1;
    for (int i = 0; i < CONV_MAX; i++)
      if (s_convs[i].used && !taken[i] && (best < 0 || s_convs[i].last_ts > s_convs[best].last_ts)) best = i;
    if (best < 0) break;
    taken[best] = true;
    out[k++] = best;
  }
  return k;
}

#ifdef VESPER_TDECK  // (the Messages page: the T-Deck's; the SF32 opens the list from the clock)
// The Messages page: the four latest conversations (a tap opens one; the trackball, all of them)
int UITask::renderMsgPage(DisplayDriver& display) {
  SF32Display& d = (SF32Display&)display;
  themeHeader(display, "Messages", getBattMilliVolts());
  int all[CONV_MAX];
  int total = convsNewest(all, CONV_MAX);
  _page_convs = total <= 4 ? total : 3;  // (more: a line for them in the last row's place)
  d.setTextSize(1);
  if (total == 0) {
    d.setColor(UIColor::secondary_txt);
    d.drawTextCentered(UI_CX, 50, "No messages yet");
    d.drawTextCentered(UI_CX, 61, "swipe up: New message");
    d.drawTextCentered(UI_CX, 80, "a new message: Enter replies");
  }
  uint32_t now = rtc_clock.getCurrentTime();
  for (int i = 0; i < _page_convs; i++) {
    const Conv& c = s_convs[all[i]];
    _page_conv[i] = all[i];
    int y = 27 + i * 24;
    themeCard(display, 4, y, UI_W - 8, 22);
    char right[16] = "";
    if (c.unread) snprintf(right, sizeof(right), "%d new", c.unread);
    else if (c.last_ts && now >= c.last_ts) formatAge(right, now - c.last_ts);
    int rw = right[0] ? d.getTextWidth(right) + 4 : 0;
    char title[36], t[36];
    snprintf(title, sizeof(title), "%s%s", c.chan && c.title[0] != '#' ? "#" : "", c.title);
    d.translateUTF8ToBlocks(t, title, sizeof(t));
    d.setColor(c.unread ? THEME_ACCENT : UIColor::primary_txt);
    d.drawTextEllipsized(8, y + 3, UI_W - 16 - rw, t);
    d.setColor(c.unread ? THEME_ACCENT : UIColor::secondary_txt);
    if (right[0]) d.drawTextRightAlign(UI_RX(120), y + 3, right);
    char last[sizeof(c.last) + 8];
    d.translateUTF8ToBlocks(last, c.last, sizeof(last));
    d.setColor(UIColor::secondary_txt);
    d.drawTextEllipsized(8, y + 12, UI_W - 16, last);
  }
  if (total > _page_convs) {
    char more[40];
    snprintf(more, sizeof(more), "+%d more  (press: all)", total - _page_convs);
    d.setColor(UIColor::secondary_txt);
    d.drawTextCentered(UI_CX, 27 + _page_convs * 24 + 7, more);
  }
  return 30000;  // (ages; a new message redraws it sooner)
}

bool UITask::msgPageTap(int x, int y) {
  int row = (y - 27) / 24;
  if (y < 27 || row >= _page_convs) return false;
  openConversation(_page_conv[row], true);
  return true;
}
#endif

#ifdef TDECK_SHOT
unsigned long g_conv_open_at = 0;  // debug: from the tap to the first frame (CONVTIME)
#endif
void UITask::openConversation(int ci, bool from_home) {
  if (ci < 0 || !s_convs || !s_convs[ci].used) return;
#ifdef TDECK_SHOT
  g_conv_open_at = millis();
  VCON_PRINTF("CONVTIME open (unread %d, %d records)\n", s_convs[ci].unread, s_convs[ci].count);
#endif
  _conv_from_home = from_home;
  if (!conv_screen) conv_screen = new ConversationScreen(this);
  ConversationScreen* cs = (ConversationScreen*)conv_screen;
  cs->open(ci);
  // read: here and in the unread queue (the Status page's count, the banner)
  if (s_convs[ci].unread) {
    ((MsgPreviewScreen*)msg_preview)->clearFrom(s_convs[ci].title, s_convs[ci].chan);
    s_convs[ci].unread = 0;
    s_convs_dirty = true;
  }
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_LEFT);
  setCurrScreen(conv_screen);
}

// a message for a conversation (received): stored; true if that conversation is on screen
bool UITask::msgStoreIn(bool chan, const uint8_t key[6], const char* title, const char* sender, const char* text, bool count_unread) {
  int ci = convFind(chan, key, title, true);
  if (ci < 0) return false;
  ConvRec r = {};
  r.ts = rtc_clock.getCurrentTime();
  r.status = MS_IN;
  snprintf(r.sender, sizeof(r.sender), "%s", sender ? sender : "");
  snprintf(r.text, sizeof(r.text), "%s", text);
  convAppend(ci, r);
  if (s_trim_shift_ci >= 0) { pendingShift(s_trim_shift_ci, s_trim_shift_n); s_trim_shift_ci = -1; }
  bool open = conv_screen && curr == conv_screen && ((ConversationScreen*)conv_screen)->conv() == ci && _display && _display->isOn();
  if (open || curr == home) _next_refresh = 0;  // (the conversation, or the Messages page: drawn again)
  if (open) ((ConversationScreen*)conv_screen)->changed();
  else if (count_unread && s_convs[ci].unread < 255) s_convs[ci].unread++;
  s_convs_dirty = true;
  return open;
}

#ifdef VESPER_TDECK
void UITask::msgSend() {
  ConversationScreen* cs = (ConversationScreen*)conv_screen;
  int ci = cs ? cs->conv() : -1;
  if (ci < 0 || !s_convs[ci].used || !cs->text()[0]) return;
  ConvRec r = {};
  r.ts = rtc_clock.getCurrentTimeUnique();
  r.out = 1;
  r.status = MS_SENDING;
  snprintf(r.text, sizeof(r.text), "%s", cs->text());
  bool ok = false;
  if (s_convs[ci].chan) {
    ChannelDetails cd;
    if (convChannel(ci, cd)) {
      echo_tracker.tagNext(ECHO_TAG_MSG);  // the repeats heard (ui_echo.inc)
      ok = the_mesh.sendGroupMessage(r.ts, cd.channel, the_mesh.getNodeName(), r.text, strlen(r.text));
      if (!ok) echo_tracker.tagNext(0);
    }
    r.status = ok ? MS_SENT : MS_FAILED;
    int recno = convAppend(ci, r);
    if (s_trim_shift_ci >= 0) { pendingShift(s_trim_shift_ci, s_trim_shift_n); s_trim_shift_ci = -1; }
    if (ok) { s_echo_ci = ci; s_echo_recno = recno; }
  } else {
    ContactInfo* c = convContact(ci);
    int recno = convAppend(ci, r);
    if (s_trim_shift_ci >= 0) { pendingShift(s_trim_shift_ci, s_trim_shift_n); s_trim_shift_ci = -1; }
    PendingDM* p = nullptr;
    for (auto& q : s_pending) if (!q.used) { p = &q; break; }
    if (!p) {  // (all six waiting: the oldest gives up)
      p = &s_pending[0];
      for (auto& q : s_pending) if (q.due < p->due) p = &q;
    }
    *p = {};
    p->ci = ci;
    p->recno = recno;
    p->ts = r.ts;
    if (c && recno >= 0 && dmAttempt(*c, *p, r.text)) {
      p->used = true;
      ok = true;
      r.status = MS_SENT;
    } else {
      r.status = MS_FAILED;
    }
    if (recno >= 0) convWrite(ci, recno, r);
    s_convs_dirty = true;
  }
  cs->clearText();
  cs->changed();
  if (!ok) showAlert(s_convs[ci].chan ? "Couldn't send to the channel" : "Couldn't send (contact?)", 1500);
  _next_refresh = 0;
}
#endif

// ---- what the phone app sends (the T-Deck: TDeckBLE's watched link; the SF32: its Bluetooth
// interface's frames, SF32SerialBLEInterface): into the history too ----
// A DM (CMD_SEND_TXT_MSG: [2] type attempt ts(4) key(6) text) or a channel message
// (CMD_SEND_CHANNEL_TXT_MSG: [3] type channel ts(4) text), plain text only (not a repeater's admin
// commands). The app retries a DM with the same timestamp and the attempt up: the same record. The
// reply MeshCore writes straight after (RESP_CODE_SENT: [6] flood ack(4) timeout(4)) gives the ack
// to watch for; the app does the retrying, so here it only waits (a while longer: the app's retry).
#define PHONE_GRACE_MS 30000
static UITask* s_msg_task = NULL;
static struct { bool waiting; int8_t pend; int8_t ci; int16_t recno; bool chan; } s_phone = {};
static void phoneTap(const uint8_t* f, size_t len, bool from_phone) { if (s_msg_task) s_msg_task->msgPhoneFrame(f, len, from_phone); }

static PendingDM* pendingNew() {
  for (auto& q : s_pending) if (!q.used) return &q;
  PendingDM* p = &s_pending[0];  // (all waiting: the oldest gives up)
  for (auto& q : s_pending) if (q.due < p->due) p = &q;
  return p;
}

// a message already kept with this timestamp, sent by the phone (its retry after the wait ended)
static int convFindPhoneRec(int ci, uint32_t ts) {
  ConvRec r;
  for (int i = s_convs[ci].count - 1; i >= 0 && i >= (int)s_convs[ci].count - 8; i--)
    if (convRead(ci, i, r) && r.out == 2 && r.ts == ts) return i;
  return -1;
}

void UITask::msgPhoneFrame(const uint8_t* f, size_t len, bool from_phone) {
  if (!from_phone) {  // the reply to the phone's command is the next frame written
    if (!s_phone.waiting) return;
    s_phone.waiting = false;
    ConvRec r;
    if (s_phone.ci < 0 || !s_convs || !convRead(s_phone.ci, s_phone.recno, r)) return;
    if (f[0] == 6 && len >= 10 && !s_phone.chan && s_phone.pend >= 0) {  // RESP_CODE_SENT: the ack to watch for
      PendingDM& p = s_pending[s_phone.pend];
      uint32_t ack, est;
      memcpy(&ack, f + 2, 4);
      memcpy(&est, f + 6, 4);
      p.acks[p.attempt % 4] = ack;
      p.due = millis() + (est ? est : 10000) + PHONE_GRACE_MS;
      p.used = true;
      if (r.status != MS_DELIVERED) r.status = MS_SENT;
    } else if (f[0] == 1) {  // RESP_CODE_ERR: it didn't go
      if (s_phone.chan) { echo_tracker.tagNext(0); if (s_echo_ci == s_phone.ci) s_echo_ci = -1; }
      else if (s_phone.pend >= 0) s_pending[s_phone.pend].used = false;
      if (r.status != MS_DELIVERED) r.status = MS_FAILED;
    } else {
      return;
    }
    convWrite(s_phone.ci, s_phone.recno, r);
    if (conv_screen && ((ConversationScreen*)conv_screen)->conv() == s_phone.ci) ((ConversationScreen*)conv_screen)->changed();
    _next_refresh = 0;
    return;
  }
  s_phone.waiting = false;
  bool dm = f[0] == 2 && len >= 14 && f[1] == 0, chan = f[0] == 3 && len >= 8 && f[1] == 0;
  if (!dm && !chan) return;
  convsLoad();
  if (!s_convs) return;
  uint32_t ts;
  memcpy(&ts, f + 3, 4);
  const uint8_t* body = f + (dm ? 13 : 7);
  int n = (int)len - (dm ? 13 : 7);
  if (n > MAX_TEXT_LEN) n = MAX_TEXT_LEN;
  if (n <= 0) return;
  ConvRec r = {};
  r.ts = ts;
  r.out = 2;
  memcpy(r.text, body, n);
  r.text[n] = 0;
  int ci;
  if (dm) {
    ContactInfo* c = the_mesh.lookupContactByPubKey(f + 7, 6);
    if (!c) return;
    uint8_t attempt = f[2];
    for (int i = 0; i < 6; i++) {  // a retry of one being watched
      PendingDM& p = s_pending[i];
      if (p.used && p.phone && p.ts == ts && memcmp(s_convs[p.ci].key, f + 7, 6) == 0) {
        p.attempt = attempt;
        s_phone = {true, (int8_t)i, p.ci, p.recno, false};
        return;
      }
    }
    ci = convFind(false, f + 7, c->name, true);
    if (ci < 0) return;
    int recno = convFindPhoneRec(ci, ts);
    r.status = MS_SENDING;
    r.attempt = attempt;
    if (recno < 0) recno = convAppend(ci, r);
    else convWrite(ci, recno, r);
    if (s_trim_shift_ci >= 0) { pendingShift(s_trim_shift_ci, s_trim_shift_n); s_trim_shift_ci = -1; }
    if (recno < 0) return;
    PendingDM* p = pendingNew();
    *p = {};
    p->ci = ci;
    p->recno = recno;
    p->ts = ts;
    p->attempt = attempt;
    p->phone = true;
    p->due = millis() + 60000;  // (until the reply says how long)
    p->used = true;
    s_phone = {true, (int8_t)(p - s_pending), (int8_t)ci, (int16_t)recno, false};
  } else {
    ChannelDetails cd;
    if (!the_mesh.getChannel(f[2], cd) || !cd.name[0]) return;
    uint8_t key[6];
    chanKey(cd, key);
    ci = convFind(true, key, cd.name, true);
    if (ci < 0) return;
    r.status = MS_SENT;
    int recno = convAppend(ci, r);
    if (s_trim_shift_ci >= 0) { pendingShift(s_trim_shift_ci, s_trim_shift_n); s_trim_shift_ci = -1; }
    if (recno < 0) return;
    echo_tracker.tagNext(ECHO_TAG_MSG);  // (MeshCore sends it right after this: its repeats counted)
    s_echo_ci = ci;
    s_echo_recno = recno;
    s_phone = {true, -1, (int8_t)ci, (int16_t)recno, true};
  }
  s_convs_dirty = true;
  if (conv_screen && curr == conv_screen && ((ConversationScreen*)conv_screen)->conv() == ci) ((ConversationScreen*)conv_screen)->changed();
  _next_refresh = 0;
}

void UITask::onACKRecv(uint32_t ack_crc) {
  for (auto& p : s_pending) {
    if (!p.used) continue;
    for (int a = 0; a < 4; a++) {
      if (p.acks[a] && p.acks[a] == ack_crc) {
        ConvRec r;
        if (convRead(p.ci, p.recno, r)) { r.status = MS_DELIVERED; r.attempt = p.attempt; convWrite(p.ci, p.recno, r); }
        p.used = false;
        if (conv_screen && ((ConversationScreen*)conv_screen)->conv() == p.ci) ((ConversationScreen*)conv_screen)->changed();
        _next_refresh = 0;
        return;
      }
    }
  }
}

// main loop: DM retries, the channel message's repeats, the index saved
void UITask::msgsLoop() {
  unsigned long now = millis();
#ifdef VESPER_TDECK
  if (!s_msg_task) { s_msg_task = this; tdeckWatchPhone(phoneTap); }  // (MeshCore's interfaces are set up by now)
#else
  if (!s_msg_task) { s_msg_task = this; sf32WatchPhone(phoneTap); }
#endif
  for (auto& p : s_pending) {
    if (!p.used || (long)(now - p.due) < 0) continue;
    ConvRec r;
    if (!convRead(p.ci, p.recno, r)) { p.used = false; continue; }
#ifdef VESPER_TDECK
    ContactInfo* c = convContact(p.ci);
    if (!p.phone && p.attempt + 1 < MSG_RETRIES && c) {
      p.attempt++;
      if (!dmAttempt(*c, p, r.text)) p.due = now + 2000;  // (couldn't go now: soon again)
      r.attempt = p.attempt;
      convWrite(p.ci, p.recno, r);
    } else
#endif
    {
      r.status = MS_NO_REPLY;
      convWrite(p.ci, p.recno, r);
      p.used = false;
      if (conv_screen && ((ConversationScreen*)conv_screen)->conv() == p.ci) ((ConversationScreen*)conv_screen)->changed();
      _next_refresh = 0;
    }
  }
  uint8_t echoes, tries;
  if (s_echo_ci >= 0 && echo_tracker.takeResult(ECHO_TAG_MSG, echoes, tries)) {
    ConvRec r;
    if (convRead(s_echo_ci, s_echo_recno, r)) { r.heard = echoes; convWrite(s_echo_ci, s_echo_recno, r); }
    if (conv_screen && ((ConversationScreen*)conv_screen)->conv() == s_echo_ci) ((ConversationScreen*)conv_screen)->changed();
    s_echo_ci = -1;
    _next_refresh = 0;
  }
  // the index (3.5 KB): saved 30 s after a change, or when the screen goes dark, not 2 s after each
  // one (the messages themselves are in their files already: only unread counts and the list's
  // order wait). Fewer flash writes.
  if (s_convs_dirty && (now - s_convs_saved_at > 30000 || (_display && !_display->isOn()))) convsSave();
  // the conversations read into memory ahead of time, one per pass while the screen is dark (a
  // file open costs ~45 ms here: never while you're using it), so even a first tap is instant
  static int preload = 0;
  if (preload < CONV_MAX && _display && !_display->isOn()) {
    convsLoad();  // (the list itself: read on first use, perhaps not yet)
    if (s_convs && s_convs[preload].used) convLoadCache(preload);
    preload++;
  }
}

long UITask::msgStoreBytes() {  // the conversations' files and the index (from the counts: no file opened)
  convsLoad();
  if (!s_convs) return 0;
  long n = sizeof(Conv) * CONV_MAX;
  for (int i = 0; i < CONV_MAX; i++) if (s_convs[i].used) n += (long)s_convs[i].count * sizeof(ConvRec);
  return n;
}

void UITask::msgsMarkAllRead() {
  convsLoad();
  if (!s_convs) return;
  for (int i = 0; i < CONV_MAX; i++) if (s_convs[i].used && s_convs[i].unread) { s_convs[i].unread = 0; s_convs_dirty = true; }
}

#ifdef VESPER_TDECK
int UITask::msgConvForPreview(const char* origin_name, bool chan) {  // (the message view: reply)
  convsLoad();
  if (!s_convs) return -1;
  int best = -1;
  for (int i = 0; i < CONV_MAX; i++)
    if (s_convs[i].used && s_convs[i].chan == chan && strcmp(s_convs[i].title, origin_name) == 0 &&
        (best < 0 || s_convs[i].last_ts > s_convs[best].last_ts)) best = i;
  return best;
}
#endif

// Messages (the list) and New message (a channel or a contact)
void UITask::buildMsgMenu(MenuScreen& m, int kind) {
  convsLoad();
  char v[16];
  if (kind == MENU_MESSAGES) {
    m.begin("Messages");
#ifdef VESPER_TDECK
    m.add("New message", ACT_MSG_NEW);
#endif
    _msg_rows = 0;
    bool taken[CONV_MAX] = {};
    for (int k = 0; k < CONV_MAX && _msg_rows < MSG_ROWS && s_convs; k++) {  // newest first
      int best = -1;
      for (int i = 0; i < CONV_MAX; i++)
        if (s_convs[i].used && !taken[i] && (best < 0 || s_convs[i].last_ts > s_convs[best].last_ts)) best = i;
      if (best < 0) break;
      taken[best] = true;
      const Conv& c = s_convs[best];
      char label[34];
      snprintf(label, sizeof(label), "%s%s", c.chan && c.title[0] != '#' ? "#" : "", c.title);
      if (c.unread) snprintf(v, sizeof(v), "%d new", c.unread);
      else if (c.last_ts && rtc_clock.getCurrentTime() >= c.last_ts) formatAge(v, rtc_clock.getCurrentTime() - c.last_ts);
      else v[0] = 0;
      _msg_row_conv[_msg_rows++] = best;
      m.add(label, ACT_CONV_OPEN, v);
    }
    if (_msg_rows == 0) m.add("No messages yet", ACT_INFO);
    m.add("Back", ACT_MENU_BACK);
    return;
  }
#ifdef VESPER_TDECK
  // New message: the channels, then favourite contacts, then the most recently heard
  m.begin("New message");
  _to_rows = 0;
  ChannelDetails cd;
  for (int i = 0; i < MAX_GROUP_CHANNELS && _to_rows < TO_ROWS; i++) {
    if (!the_mesh.getChannel(i, cd) || !cd.name[0]) continue;
    char label[34];
    snprintf(label, sizeof(label), "%s%s", cd.name[0] == '#' ? "" : "#", cd.name);
    _to_chan[_to_rows] = i;
    _to_rows++;
    m.add(label, ACT_MSG_TO);
  }
  ContactInfo c;
  for (int pass = 0; pass < 2; pass++) {
    // pass 0: favourites; pass 1: the rest, most recently heard first (a few at a time)
    for (int k = 0; k < (pass ? MAX_CONTACTS : 1) && _to_rows < TO_ROWS; k++) {
      ContactsIterator it = the_mesh.startContactsIterator();
      ContactInfo best;
      bool found = false;
      while (it.hasNext(&the_mesh, c)) {
        if (c.type != ADV_TYPE_CHAT) continue;
        bool fav = c.flags & 1;
        if (pass == 0 && fav) {
          if (_to_rows >= TO_ROWS) break;
          _to_chan[_to_rows] = -1;
          memcpy(_to_key[_to_rows], c.id.pub_key, 6);
          _to_rows++;
          m.add(c.name, ACT_MSG_TO, "*");
          continue;
        }
        if (pass == 1 && !fav) {
          bool listed = false;
          for (int r = 0; r < _to_rows; r++) if (_to_chan[r] < 0 && memcmp(_to_key[r], c.id.pub_key, 6) == 0) listed = true;
          if (!listed && (!found || c.lastmod > best.lastmod)) { best = c; found = true; }
        }
      }
      if (pass == 1) {
        if (!found) break;
        _to_chan[_to_rows] = -1;
        memcpy(_to_key[_to_rows], best.id.pub_key, 6);
        _to_rows++;
        m.add(best.name, ACT_MSG_TO);
      }
    }
  }
  m.add("Back", ACT_MENU_BACK);
#endif
}

bool UITask::msgAction(uint8_t act) {
  MenuScreen* m = (MenuScreen*)menu;
  switch (act) {
    case ACT_MSGS: openMessages(); return true;
#ifdef VESPER_TDECK
    case ACT_MSG_NEW: openMenu(MENU_MSG_NEW); return true;
#endif
    case ACT_CONV_OPEN: {
#ifdef VESPER_TDECK
      int row = m->selected() - 1;  // ("New message" is row 0)
#else
      int row = m->selected();
#endif
      if (row >= 0 && row < _msg_rows) openConversation(_msg_row_conv[row]);
      return true;
    }
#ifdef VESPER_TDECK
    case ACT_MSG_TO: {
      int row = m->selected();
      if (row < 0 || row >= _to_rows) return true;
      int ci;
      if (_to_chan[row] >= 0) {
        ChannelDetails cd;
        if (!the_mesh.getChannel(_to_chan[row], cd)) return true;
        uint8_t k[6];
        chanKey(cd, k);
        ci = convFind(true, k, cd.name, true);
      } else {
        ContactInfo* c = the_mesh.lookupContactByPubKey(_to_key[row], 6);
        if (!c) return true;
        ci = convFind(false, _to_key[row], c->name, true);
      }
      openConversation(ci);
      return true;
    }
#endif
  }
  return false;
}

#ifdef VESPER_TDECK
void UITask::msgOpenContact(const ContactInfo& c) {  // a contact's card > Message (back: the page under the card)
  _card_return = NULL;
  int ci = convFind(false, c.id.pub_key, c.name, true);
  if (ci < 0) { showAlert("Couldn't open it", 1200); return; }
  openConversation(ci, true);
}
#endif
bool UITask::msgConvTap(int x, int y) {  // a tap in a conversation (touch routing)
  if (!conv_screen || curr != conv_screen) return false;
  ((ConversationScreen*)conv_screen)->handleTap(x, y);
  return true;
}
