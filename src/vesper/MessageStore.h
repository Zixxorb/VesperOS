#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): the message history's
// store, both boards (the SF32 shows it, the T-Deck sends too). Conversations (a contact's DMs, or
// a channel) are kept in the board's /vm/: a file each, of fixed-size records (so a sent message's
// status changes in place), and an index. These structs are the files' bytes.
//
// Every LittleFS open on the boards' data partition takes 15-45 ms (measured 2026-11-30), so the
// store opens as few files as it can: the newest CONV_CACHE records of a conversation are kept in
// memory once read and kept current by the store's own writes, and nothing here opens a file the
// old screen code didn't, but one look at each conversation's file after boot (its records counted:
// check). The board does the files (MessageStoreHost: one open at a time), the
// memory (taken once and kept: the SF32's is a fixed block handed out in order) and the clock.

#include <stddef.h>
#include <stdint.h>

namespace vesper {

constexpr const char* MSG_DIR = "/vm";          // the history's folder
constexpr const char* MSG_INDEX = "/vm/index";  // its index: CONV_MAX x Conv
constexpr int CONV_MAX = 40;       // conversations kept (the least recent goes)
constexpr int CONV_KEEP = 100;     // messages kept per conversation
constexpr int CONV_TRIM_AT = 120;  // the file is trimmed back to CONV_KEEP past this
constexpr int CONV_TEXT = 161;     // MeshCore's MAX_TEXT_LEN + 1
constexpr int CONV_CACHE = 20;     // records of each conversation kept in memory (the newest)
constexpr int MSG_RETRIES = 3;     // DM attempts in all (the last one flooded)

enum : uint8_t { MS_IN = 0, MS_SENDING, MS_SENT, MS_DELIVERED, MS_NO_REPLY, MS_FAILED };

struct ConvRec {               // one message, as stored (fixed size: updated in place)
  uint32_t ts;                 // when (this board's clock)
  uint8_t out;                 // 1: sent from here; 2: sent by the phone app (through this board)
  uint8_t status;              // MS_*
  uint8_t heard;               // a channel message of ours: repeats heard
  uint8_t attempt;             // a DM of ours: the last attempt sent
  char sender[24];             // a channel message's writer (theirs); "" otherwise
  char text[CONV_TEXT];
  uint8_t _pad[3];
};

struct Conv {                  // a conversation, in the index
  uint8_t used, chan;
  uint8_t key[6];              // DM: the contact's public key prefix; channel: of its secret's hash
  char title[32];
  uint32_t last_ts;
  uint16_t count;              // records in its file
  uint8_t unread;
  uint8_t _pad;
  char last[40];               // the newest message's start (the list)
};

// a conversation's newest records, in memory (CONV_MAX of them, taken on first use: ~160 KB)
struct ConvCache { bool loaded; uint16_t first; uint8_t n; ConvRec r[CONV_CACHE]; };

static_assert(sizeof(ConvRec) == 196, "a message's record in a conversation's file");
static_assert(sizeof(Conv) == 88, "a conversation in the index (/vm/index: 40 of them, 3520 bytes)");
static_assert(sizeof(ConvCache) == 3928, "the cache's size: the SF32's fixed block is handed out in order");

// The board's side of the store
class MessageStoreHost {
public:
  virtual bool exists(const char* path) = 0;
  virtual void mkdir(const char* path) = 0;
  virtual void remove(const char* path) = 0;
  // one file open at a time: open, then size / seek / read / write, then close
  virtual bool open(const char* path, const char* mode) = 0;  // "r", "r+", "a", "w"; false: not open
  virtual size_t size() = 0;
  virtual bool seek(uint32_t pos) = 0;
  virtual size_t read(void* into, size_t len) = 0;            // the bytes read
  virtual size_t write(const void* from, size_t len) = 0;
  virtual void close() = 0;
  virtual void* alloc(size_t n) = 0;  // memory taken for good (nullptr: none)
  virtual uint32_t nowMs() = 0;       // the board's millis()
};

class MessageStore {
public:
  constexpr explicit MessageStore(MessageStoreHost* host) : _h(host) {}

  // The index: read on first use (its memory taken then); null until then, or with no memory.
  void load();
  Conv* convs() const { return _convs; }
  // Saved 30 s after a change, or when the screen goes dark, not after each change (the
  // messages are in their files already: only unread counts and the list's order wait).
  bool saveDue(uint32_t now_ms, bool dark) const;
  void save();
  void changed() { _dirty = true; }

  // a conversation's index, made if need be (the least recent goes when full, its file
  // removed); -1: none (or no memory)
  int find(bool chan, const uint8_t key[6], const char* title, bool create);
  // its newest CONV_CACHE records, from memory once read (nullptr: no file, or no memory)
  ConvCache* loadCache(int ci);
  bool read(int ci, int recno, ConvRec& r);
  void write(int ci, int recno, const ConvRec& r);
  // Appends; the record's number (or -1). Past CONV_TRIM_AT the oldest go (CONV_KEEP kept):
  // the numbers then move down, told once by takeShift (the callers holding one).
  int append(int ci, const ConvRec& r);
  bool takeShift(int& ci, int& drop);
  // the conversations given up for new ones since last asked (bit ci): a message's wait still
  // pointing there would read (and retry) the new conversation's records
  uint64_t takeEvicted() { uint64_t m = _evicted; _evicted = 0; return m; }
  // the newest `shown` records from the file, into `into` (the screen's, scrolled up past the
  // cache); how many, or -1: no file
  int readNewest(int ci, int shown, ConvRec* into);
  // one conversation's records read ahead (a pass while the screen's dark), until all were
  void preload();

  // the conversations, newest first (up to n); newest() reads the index first, order() doesn't
  int newest(int* out, int n);
  int order(int* out, int n) const;
  int findTitle(const char* title, bool chan);  // the newest with this title (-1: none)
  int32_t bytes();                 // the files and the index (from the counts: none opened)
  void countUnread(int ci);        // one more unread (up to 255)
  void markRead(int ci);
  void markAllRead();
  void dropEmpty(int ci);          // opened and left with nothing in it: not kept

  static void path(const Conv& c, char* out, size_t n);  // its file's name

  // the conversation on screen: never the one given up when all are used (-1: none). (2026-12-20:
  // a message typed there could otherwise go to whoever took its place)
  void hold(int ci) { _hold = ci; }
  int held() const { return _hold; }

  bool dirty() const { return _dirty; }
  uint32_t savedAt() const { return _saved_at; }

private:
  MessageStoreHost* _h;
  Conv* _convs = nullptr;          // CONV_MAX
  bool _dirty = false;
  uint32_t _saved_at = 0;
  ConvCache* _cache = nullptr;     // CONV_MAX
  ConvRec* _keep = nullptr;        // a trim's (CONV_KEEP: taken once, kept)
  int _shift_ci = -1, _shift_n = 0;
  uint64_t _evicted = 0;
  uint64_t _checked = 0;           // the conversations whose count was checked against their file
  int _hold = -1;
  void check(int ci);
  int _preload = 0;
  ConvCache* cacheFor(int ci);
  void cacheDrop(int ci);
  void noteLast(Conv& c, const ConvRec& r);
};

}  // namespace vesper
