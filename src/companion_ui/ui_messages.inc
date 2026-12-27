// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// The message history, both boards. The T-Deck also messages without the phone, on the keyboard;
// the SF32 only shows it (no keyboard, and it's never a reply device: the phone replies), opened
// by a swipe right on the clock. Every sending part below is VESPER_TDECK only.
//
// Conversations (a contact's DMs, or a channel) are kept in /vm/: a file each, of fixed-size
// records (the newest CONV_KEEP), so a sent message's status changes in place, and an index.
// What's kept is what this board received, what the T-Deck sent, and what the phone app sent
// through the board (its Bluetooth link watched: below).
// The store (the files' format, the index, the cache, trimming) and the messages coming and going
// (a DM waiting for its ack, tried again as the phone app does; a channel message's repeats; the
// phone's sends watched) are Vesper's logic (src/vesper/MessageStore and MessageWaits, with their
// tests); here, the board's side: the files (InternalFS), the memory they're read into, the sends,
// the contacts and channels, the repeats heard (ui_echo.inc), the clock, and the screens: Messages
// (a list, menu MENU_MESSAGES), New message (a channel or a contact, MENU_MSG_NEW) and a
// conversation (ConversationScreen: keys type, Enter sends, Backspace deletes, then goes back;
// the trackball scrolls).
#ifndef VESPER_TDECK
#include "mem_section.h"              // (the SF32's PSRAM sections: msgAlloc below)
#include "SF32SerialBLEInterface.h"   // sf32WatchPhone
#endif
#include "../vesper/MessageStore.h"
#include "../vesper/MessageWaits.h"

static_assert(CONV_TEXT == MAX_TEXT_LEN + 1 && MSG_TEXT_MAX == MAX_TEXT_LEN, "a message's text: MeshCore's longest");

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

// the store's side here: InternalFS (one file open at a time), the memory above, the clock
class MsgFiles : public MessageStoreHost {
  File _f;

public:
  bool exists(const char* path) override { return InternalFS.exists(path); }
  void mkdir(const char* path) override { InternalFS.mkdir(path); }
  void remove(const char* path) override { InternalFS.remove(path); }
  bool open(const char* path, const char* mode) override { _f = InternalFS.open(path, mode); return (bool)_f; }
  size_t size() override { return _f.size(); }
  bool seek(uint32_t pos) override { return _f.seek(pos); }
  size_t read(void* into, size_t len) override { return _f.read((uint8_t*)into, len); }
  size_t write(const void* from, size_t len) override { return _f.write((const uint8_t*)from, len); }
  void close() override { _f.close(); }
  void* alloc(size_t n) override { return msgAlloc(n); }
  uint32_t nowMs() override { return millis(); }
};
static MsgFiles msg_files;
static MessageStore msg_store(&msg_files);  // the conversations (/vm/)

static void chanKey(const ChannelDetails& cd, uint8_t key[6]) {  // (a hash: the secret itself never in a file name)
  uint8_t h[6];
  mesh::Utils::sha256(h, 6, cd.channel.secret, sizeof(cd.channel.secret));
  memcpy(key, h, 6);
}

// ---- DMs waiting for their ack, our channel message's repeats, the phone's sends: MessageWaits ----
#define ECHO_TAG_MSG 2  // ui_echo.inc: our channel messages' result

static ContactInfo* convContact(int ci) { return the_mesh.lookupContactByPubKey(msg_store.convs()[ci].key, 6); }
static bool convChannel(int ci, ChannelDetails& out) {
  for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
    if (!the_mesh.getChannel(i, out) || !out.name[0]) continue;
    uint8_t k[6];
    chanKey(out, k);
    if (memcmp(k, msg_store.convs()[ci].key, 6) == 0) return true;
  }
  return false;
}

#ifdef VESPER_TDECK  // (sending: the T-Deck only)
// the most text one message can carry here (a channel's carries "name: " before it)
static int convMaxText(int ci) {
  if (ci < 0 || !msg_store.convs()[ci].chan) return MAX_TEXT_LEN;
  int n = MAX_TEXT_LEN - (int)strlen(the_mesh.getNodeName()) - 2;
  return n > 10 ? n : 10;
}

// sends attempt `attempt` of a DM; false if it didn't go
static bool dmAttempt(ContactInfo& c, PendingDM& p, const char* text) {
  uint32_t expected_ack = 0, est_timeout = 0;
  if (MessageWaits::flooded(p.attempt) && c.out_path_len != OUT_PATH_UNKNOWN) the_mesh.resetPathTo(c);  // the last: flooded
  int r = the_mesh.sendMessage(c, p.ts, p.attempt, text, expected_ack, est_timeout);
  if (r == MSG_SEND_FAILED) return false;
  MessageWaits::attemptSent(p, expected_ack, est_timeout, millis());  // (its ack, its timeout)
  return true;
}
#endif

// the waits' side here: the sends (the T-Deck's), the contacts and channels, the repeats, the clock
class MsgWaitsHost : public MessageWaitsHost {
#ifdef VESPER_TDECK
  ContactInfo* _c = nullptr;  // (dmContact's: dmSend sends to it)
#endif
  ChannelDetails _cd;         // (channel's: its name)

public:
  uint32_t nowMs() override { return millis(); }
#ifdef VESPER_TDECK
  bool dmContact(int ci) override { _c = convContact(ci); return _c != nullptr; }
  bool dmSend(PendingDM& p, const char* text) override { return dmAttempt(*_c, p, text); }
#else
  bool dmContact(int) override { return false; }  // (the SF32 never sends)
  bool dmSend(PendingDM&, const char*) override { return false; }
#endif
  const char* contactName(const uint8_t* key6) override {
    ContactInfo* c = the_mesh.lookupContactByPubKey(key6, 6);
    return c ? c->name : nullptr;
  }
  const char* channel(uint8_t idx, uint8_t key[6]) override {
    if (!the_mesh.getChannel(idx, _cd) || !_cd.name[0]) return nullptr;
    chanKey(_cd, key);
    return _cd.name;
  }
  void echoFollow() override { echo_tracker.tagNext(ECHO_TAG_MSG); }  // the repeats heard (ui_echo.inc)
  void echoCancel() override { echo_tracker.untag(ECHO_TAG_MSG); }
  bool echoResult(uint8_t& heard) override { uint8_t tries; return echo_tracker.takeResult(ECHO_TAG_MSG, heard, tries); }
};
static MsgWaitsHost msg_waits_host;
static MessageWaits msg_waits(&msg_store, &msg_waits_host);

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
  uint8_t _key[6] = {};        // the conversation opened (its contact's or channel's key): same()
  bool _chan = false;
#endif
  int _scroll = 0;             // lines up from the newest
  // the history, wrapped into lines (rebuilt when it changes)
  struct Line { char text[56]; uint8_t kind, pre; char who[24]; };  // who: a channel message's writer (a tap: their card)  // kind: 0 theirs, 1 a channel writer's first line (pre: the name's length), 2 ours, 3 a status, 4 a time
  Line* _lines = nullptr;
  int _nlines = 0;
  bool _dirty = true;
  static const int MAX_LINES = 600, SHOWN_FIRST = CONV_CACHE, SHOWN_MAX = 60;  // lines kept; messages read for them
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
    // (added unsigned: a sender's wrong clock may be past 2038, where a 32-bit time_t ends)
    time_t lt = (time_t)(ts + _task->localOffsetSecs(ts));
    long day = (long)(lt / 86400), today = (long)((time_t)(now + _task->localOffsetSecs(now)) / 86400);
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
    const Conv* cv = msg_store.convs();
    if (_ci < 0 || !cv || !cv[_ci].used) return;
    if (!_lines) _lines = (Line*)msgAlloc(sizeof(Line) * MAX_LINES);
    if (!_lines) return;
    const Conv& c = cv[_ci];
    ConvRec* recs;
    int nrec;
    ConvCache* k = _shown <= CONV_CACHE ? msg_store.loadCache(_ci) : nullptr;
    if (k) {  // the newest: from memory (no file opened once it's been read)
      recs = k->r;
      nrec = k->n;
    } else {  // older ones too (scrolled up): the file
      if (!_recs) _recs = (ConvRec*)msgAlloc(sizeof(ConvRec) * SHOWN_MAX);
      if (!_recs) return;
      nrec = msg_store.readNewest(_ci, _shown, _recs);
      if (nrec < 0) return;
      recs = _recs;
    }
    d.setTextSize(SF32Display::TEXT_MID);  // (the statuses and times: size 1, shorter)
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
  static const int LINE_H = 13, LIST_TOP = 26;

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
    msg_store.hold(ci);  // (never given up for a newcomer while it's here)
#ifdef VESPER_TDECK
    const Conv* cv = msg_store.convs();
    if (cv && ci >= 0) { memcpy(_key, cv[ci].key, 6); _chan = cv[ci].chan; }
#endif
  }
  int conv() const { return _ci; }
  void changed() { _dirty = true; }
#ifdef VESPER_TDECK
  const char* text() const { return _buf; }
  void clearText() { _buf[0] = 0; }
  // still the conversation it opened (its contact or channel): checked before a send
  bool same(const Conv& c) const { return c.used && c.chan == _chan && memcmp(c.key, _key, 6) == 0; }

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
    const Conv* cv = msg_store.convs();
    if (_ci < 0 || !cv || !cv[_ci].used) { themeHeader(display, "Messages", _task->getBattMilliVolts()); return 1000; }
    const Conv& c = cv[_ci];
    char title[36];
    snprintf(title, sizeof(title), "%s%s", c.chan && c.title[0] != '#' ? "#" : "", c.title);  // (hashtag channels have theirs)
    themeHeader(display, title, _task->getBattMilliVolts());
    _d = &d;
    if (_dirty) rebuild(d);
#ifdef TDECK_SHOT
    extern unsigned long g_conv_open_at;
#endif
    // the history: the newest at the bottom, above the typing line (the SF32: no typing line, to the foot)
    const int TOP = 26, BOTTOM = HIST_BOTTOM, LH = LINE_H;
    int rows = (BOTTOM - TOP) / LH;
    int maxs = _nlines > rows ? _nlines - rows : 0;
    if (_scroll > maxs) _scroll = maxs;
    _maxs = maxs;
    int first = _nlines - rows - _scroll;
    if (first < 0) first = 0;
    int y = BOTTOM - LH * (_nlines - first - _scroll < rows ? _nlines - first - _scroll : rows);
    _drawn_first = first;
    _drawn_y0 = y;
    _drawn_end = _nlines - _scroll;
    for (int i = first; i < _nlines - _scroll && y < BOTTOM; i++, y += LH) {
      const Line& L = _lines[i];
      const bool small = L.kind == 3 || L.kind == 4;  // a status, a time
      d.setTextSize(small ? 1 : SF32Display::TEXT_MID);
      if (L.kind == 2) { d.setColor(THEME_ACCENT); d.drawTextRightAlign(UI_RX(122), y, L.text); }
      else if (L.kind == 3) { d.setColor(UIColor::secondary_txt); d.drawTextRightAlign(UI_RX(122), y + 1, L.text); }
      else if (L.kind == 4) { d.setColor(UIColor::secondary_txt); d.drawTextCentered(UI_CX, y + 3, L.text); }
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
    d.setTextSize(1);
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
    if (_buf[0]) d.setTextSize(SF32Display::TEXT_MID);
    while (*s && d.getTextWidth(s) > room) s++;
    if (!_buf[0]) { d.setColor(UIColor::secondary_txt); d.setCursor(8, 109); d.print(c.chan ? "type to the channel..." : "type a message..."); }
    else { d.setColor(UIColor::primary_txt); d.setCursor(8, 108); d.print(s); d.setTextSize(1); }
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
    const Conv* cv = msg_store.convs();
    if (_ci < 0 || !cv || !cv[_ci].used) return;
    const Conv& c = cv[_ci];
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
      if (_scroll >= _maxs && _ci >= 0 && msg_store.convs() && _shown < SHOWN_MAX && msg_store.convs()[_ci].count > _shown) {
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
  if (conv_screen) msg_store.dropEmpty(((ConversationScreen*)conv_screen)->conv());
}

void UITask::openMessages() {
  msg_store.load();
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

#ifdef VESPER_TDECK  // (the Messages page: the T-Deck's; the SF32 opens the list from the clock)
// The Messages page: the four latest conversations (a tap opens one; the trackball, all of them)
int UITask::renderMsgPage(DisplayDriver& display) {
  SF32Display& d = (SF32Display&)display;
  themeHeader(display, "Messages", getBattMilliVolts());
  int all[CONV_MAX];
  int total = msg_store.newest(all, CONV_MAX);  // (newest first)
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
    const Conv& c = msg_store.convs()[all[i]];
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
    d.setTextSize(SF32Display::TEXT_MID);
    d.drawTextEllipsized(8, y + 1, UI_W - 16 - rw, t);
    d.setTextSize(1);
    d.setColor(c.unread ? THEME_ACCENT : UIColor::secondary_txt);
    if (right[0]) d.drawTextRightAlign(UI_RX(120), y + 3, right);
    char last[sizeof(c.last) + 8];
    d.translateUTF8ToBlocks(last, c.last, sizeof(last));
    d.setColor(UIColor::secondary_txt);
    d.drawTextEllipsized(8, y + 13, UI_W - 16, last);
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
  if (y < 27) return false;
  if (row >= _page_convs) {  // under the rows: the "+N more" line (if there is one): all of them
    int all[CONV_MAX];
    if (msg_store.newest(all, CONV_MAX) <= _page_convs) return false;
    openMessages();
    return true;
  }
  openConversation(_page_conv[row], true);
  return true;
}
#endif

#ifdef TDECK_SHOT
unsigned long g_conv_open_at = 0;  // debug: from the tap to the first frame (CONVTIME)
#endif
void UITask::openConversation(int ci, bool from_home) {
  Conv* cv = msg_store.convs();
  if (ci < 0 || !cv || !cv[ci].used) return;
#ifdef TDECK_SHOT
  g_conv_open_at = millis();
  VCON_PRINTF("CONVTIME open (unread %d, %d records)\n", cv[ci].unread, cv[ci].count);
#endif
  _conv_from_home = from_home;
  if (!conv_screen) conv_screen = new ConversationScreen(this);
  ConversationScreen* cs = (ConversationScreen*)conv_screen;
  cs->open(ci);
  // read: here and in the unread queue (the Status page's count, the banner)
  if (cv[ci].unread) {
    ((MsgPreviewScreen*)msg_preview)->clearFrom(cv[ci].title, cv[ci].chan);
    msg_store.markRead(ci);
  }
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_LEFT);
  setCurrScreen(conv_screen);
}

// a message for a conversation (received): stored; true if that conversation is on screen
bool UITask::msgStoreIn(bool chan, const uint8_t key[6], const char* title, const char* sender, const char* text, bool count_unread) {
  int ci = msg_store.find(chan, key, title, true);
  if (ci < 0) return false;
  msg_waits.received(ci, rtc_clock.getCurrentTime(), sender, text);
  bool open = conv_screen && curr == conv_screen && ((ConversationScreen*)conv_screen)->conv() == ci && _display && _display->isOn();
  if (open || curr == home) _next_refresh = 0;  // (the conversation, or the Messages page: drawn again)
  if (open) ((ConversationScreen*)conv_screen)->changed();
  else if (count_unread) msg_store.countUnread(ci);
  msg_store.changed();
  return open;
}

#ifdef VESPER_TDECK
void UITask::msgSend() {
  ConversationScreen* cs = (ConversationScreen*)conv_screen;
  int ci = cs ? cs->conv() : -1;
  if (ci < 0 || !msg_store.convs()[ci].used || !cs->text()[0]) return;
  if (!cs->same(msg_store.convs()[ci])) { showAlert("Conversation changed: not sent", 1500); return; }  // (the text kept)
  ConvRec r = MessageWaits::sending(rtc_clock.getCurrentTimeUnique(), cs->text());
  bool ok = false;
  if (msg_store.convs()[ci].chan) {
    ChannelDetails cd;
    if (convChannel(ci, cd)) {
      echo_tracker.tagNext(ECHO_TAG_MSG);  // the repeats heard (ui_echo.inc)
      ok = the_mesh.sendGroupMessage(r.ts, cd.channel, the_mesh.getNodeName(), r.text, strlen(r.text));
      if (!ok) echo_tracker.untag(ECHO_TAG_MSG);
    }
    msg_waits.channelSent(ci, r, ok);
  } else {
    ok = msg_waits.sendDirect(ci, r);  // (its first attempt: dmAttempt, through MsgWaitsHost)
  }
  cs->clearText();
  cs->changed();
  if (!ok) showAlert(msg_store.convs()[ci].chan ? "Couldn't send to the channel" : "Couldn't send (contact?)", 1500);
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
// (The frames and what's done with them: MessageWaits.)
static UITask* s_msg_task = NULL;
static void phoneTap(const uint8_t* f, size_t len, bool from_phone) { if (s_msg_task) s_msg_task->msgPhoneFrame(f, len, from_phone); }

void UITask::msgPhoneFrame(const uint8_t* f, size_t len, bool from_phone) {
  int ci = msg_waits.phoneFrame(f, len, from_phone);  // (kept, and watched; never sent again from here)
  if (ci < 0) return;
  if (conv_screen && (!from_phone || curr == conv_screen) && ((ConversationScreen*)conv_screen)->conv() == ci) ((ConversationScreen*)conv_screen)->changed();
  _next_refresh = 0;
}

void UITask::onACKRecv(uint32_t ack_crc) {
  int ci;
  if (!msg_waits.ack(ack_crc, ci)) return;
  if (conv_screen && ((ConversationScreen*)conv_screen)->conv() == ci) ((ConversationScreen*)conv_screen)->changed();
  _next_refresh = 0;
}

// main loop: DM retries, the channel message's repeats, the index saved
void UITask::msgsLoop() {
  unsigned long now = millis();
#ifdef VESPER_TDECK
  if (!s_msg_task) { s_msg_task = this; tdeckWatchPhone(phoneTap); }  // (MeshCore's interfaces are set up by now)
#else
  if (!s_msg_task) { s_msg_task = this; sf32WatchPhone(phoneTap); }
#endif
  uint64_t changed = msg_waits.loop(now);  // the conversations whose messages changed
  if (changed) {
    int shown = conv_screen ? ((ConversationScreen*)conv_screen)->conv() : -1;
    if (shown >= 0 && shown < 64 && ((changed >> shown) & 1)) ((ConversationScreen*)conv_screen)->changed();
    _next_refresh = 0;
  }
  // the index (3.5 KB): saved 30 s after a change, or when the screen goes dark, not 2 s after each
  // one (the messages themselves are in their files already: only unread counts and the list's
  // order wait). Fewer flash writes.
  if (msg_store.saveDue(now, _display && !_display->isOn())) msg_store.save();
  // the conversations read into memory ahead of time, one per pass while the screen is dark (a
  // file open costs ~45 ms here: never while you're using it), so even a first tap is instant
  if (_display && !_display->isOn()) msg_store.preload();
}

long UITask::msgStoreBytes() {  // the conversations' files and the index (from the counts: no file opened)
  return msg_store.bytes();
}

void UITask::msgsMarkAllRead() {
  msg_store.markAllRead();
}

#ifdef VESPER_TDECK
int UITask::msgConvForPreview(const char* origin_name, bool chan) {  // (the message view: reply)
  return msg_store.findTitle(origin_name, chan);
}
#endif

// Messages (the list) and New message (a channel or a contact)
void UITask::buildMsgMenu(MenuScreen& m, int kind) {
  msg_store.load();
  char v[16];
  if (kind == MENU_MESSAGES) {
    m.begin("Messages");
#ifdef VESPER_TDECK
    m.add("New message", ACT_MSG_NEW);
#endif
    _msg_rows = 0;
    int order[MSG_ROWS];
    int rows = msg_store.order(order, MSG_ROWS);  // newest first
    for (int k = 0; k < rows; k++) {
      int best = order[k];
      const Conv& c = msg_store.convs()[best];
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

bool UITask::msgAction(MenuAct act) {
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
        ci = msg_store.find(true, k, cd.name, true);
      } else {
        ContactInfo* c = the_mesh.lookupContactByPubKey(_to_key[row], 6);
        if (!c) return true;
        ci = msg_store.find(false, _to_key[row], c->name, true);
      }
      openConversation(ci);
      return true;
    }
#endif
    default: break;
  }
  return false;
}

#ifdef VESPER_TDECK
void UITask::msgOpenContact(const ContactInfo& c) {  // a contact's card > Message (back: the page under the card)
  _card_return = NULL;
  int ci = msg_store.find(false, c.id.pub_key, c.name, true);
  if (ci < 0) { showAlert("Couldn't open it", 1200); return; }
  openConversation(ci, true);
}
#endif
bool UITask::msgConvTap(int x, int y) {  // a tap in a conversation (touch routing)
  if (!conv_screen || curr != conv_screen) return false;
  ((ConversationScreen*)conv_screen)->handleTap(x, y);
  return true;
}
