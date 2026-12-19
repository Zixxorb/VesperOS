#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): the spam filter (Settings >
// Spam filter, both boards; the Vesper app's spam_names / spam_words). What it hides makes no
// sound, doesn't light the screen, shows no banner, isn't kept in a conversation, isn't counted as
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
//
// The rules are saved by the board (a file, /vesper_spam), read once at start and written only when
// they change: begin() takes the two functions that do it. Their bytes are the file's format.

#include <stddef.h>
#include <stdint.h>

namespace vesper {

constexpr uint32_t SPAM_MAGIC = 0x31505356;  // "VSP1": the saved rules' first 4 bytes
constexpr int SPAM_BLOCKS = 20;              // (one menu row each: a menu holds 24 rows, with Add and Back)
constexpr int SPAM_WORDS = 16;
constexpr int SPAM_LEN = 32;                 // (a node name's full length)
constexpr int SPAM_HIDDEN = 20;
constexpr int SPAM_RECENT = 32;
constexpr int SPAM_REPEAT_MIN = 12;          // texts shorter than this never count as repeats
constexpr uint32_t SPAM_REPEAT_S = 1800;

enum SpamWhy : uint8_t { SPAM_NO, SPAM_BLOCKED, SPAM_WORD, SPAM_REPEAT };

// an SOS: starts "SOS" (spaces before it and case ignored), or has "SOS!" in it
bool spamIsSos(const char* text);
// a word or phrase anywhere in the text, case ignored (an empty word: never)
bool spamContains(const char* text, const char* word);
// a blocked name against a sender's name: case ignored, '*' matches any run of characters
bool spamNameMatch(const char* pat, const char* s);
// why a message was hidden, as Hidden's details say it ("" for SPAM_NO)
const char* spamWhyText(uint8_t why);

// A channel message's text is "<sender>: <message>": the sender into who (left empty when there's
// no ": ", it comes first, or the name doesn't fit in who_size), and the message's start returned
// (the whole text when there's no sender).
const char* spamSplitSender(const char* text, char* who, size_t who_size);

class SpamFilter {
public:
  struct Block { uint8_t is_key, key[6], pad; char name[SPAM_LEN]; };  // is_key: a DM sender by key (name: what it was called)
  struct Hidden { uint32_t when; uint8_t why; bool chan; char from[SPAM_LEN]; char where[SPAM_LEN]; char text[100]; };

  // the saved rules: read (false: none, or fewer bytes than asked) and written (len bytes, whole)
  typedef bool (*ReadFn)(void* into, size_t len);
  typedef void (*WriteFn)(const void* from, size_t len);

  SpamFilter() {}
  ~SpamFilter();
  SpamFilter(const SpamFilter&) = delete;
  SpamFilter& operator=(const SpamFilter&) = delete;

  // the saved rules read (unreadable or not ours: the filter off, repeats hidden once it's on);
  // write: called with every change
  void begin(ReadFn read, WriteFn write);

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
  const Hidden* hidden(int k) const;  // 0: the newest (NULL: no such one)
  void clearHidden() { _hn = 0; }

  // a channel message: chan4 = the start of the channel's secret (as the mutes know it); who: its
  // sender's name ("" if none), body: the text after it; now: the clock (seconds)
  SpamWhy checkChannel(const uint8_t* chan4, const char* chan_name, const char* who, const char* body, uint32_t now, bool sos_chan = false);
  // a direct message (key: the sender's public key)
  SpamWhy checkDirect(const uint8_t* key, const char* name, const char* text, uint32_t now);

  // false: the list is full (or it's there already: then true, nothing saved)
  bool blockName(const char* name);
  bool blockKey(const uint8_t* key, const char* name);
  void unblock(int i);
  bool addWord(const char* w);
  void removeWord(int i);

  // The saved rules, byte for byte (the file a board keeps them in: don't reorder or resize).
  struct Data {
    uint32_t magic;
    uint8_t on, repeats, n_blocks, n_words;
    Block blocks[SPAM_BLOCKS];
    char words[SPAM_WORDS][SPAM_LEN];
  };

private:
  Data _d = {};
  struct Recent { uint32_t hash, when; uint8_t chan[4]; } _recent[SPAM_RECENT] = {};
  Hidden* _hidden = nullptr;  // (allocated with the first one: most boards never hide anything)
  int _hn = 0, _hhead = 0;
  uint32_t _total = 0;        // hidden since start
  WriteFn _write = nullptr;

  void save();
  bool repeat(const uint8_t* chan4, const char* body, uint32_t now);
  void keep(SpamWhy why, bool chan, const char* from, const char* where, const char* text, uint32_t now);
};

static_assert(sizeof(SpamFilter::Block) == 40, "the saved rules' format");
static_assert(sizeof(SpamFilter::Data) == 1320, "the saved rules' format: 4 + 4 + 20 x 40 + 16 x 32");

}  // namespace vesper
