// src/vesper/SpamFilter: what the spam filter hides, what it never hides (an SOS, an emergency
// channel, the SOS channel), its lists, the hidden list, and the saved rules' byte format.
#include "check.h"

#include <ctype.h>
#include "SpamFilter.h"

#include <stdlib.h>

using namespace vesper;

// the saved rules, in memory: a board's file
static uint8_t g_file[sizeof(SpamFilter::Data)];
static size_t g_file_len = 0;  // 0: no file
static int g_writes = 0;
static bool fileRead(void* into, size_t len) {
  memcpy(into, g_file, g_file_len < len ? g_file_len : len);
  return g_file_len >= len;
}
static void fileWrite(const void* from, size_t len) {
  CHECK_EQ(len, sizeof(g_file));
  memcpy(g_file, from, len);
  g_file_len = len;
  g_writes++;
}
static void noFile() {
  memset(g_file, 0, sizeof(g_file));
  g_file_len = 0;
  g_writes = 0;
}
static void fresh(SpamFilter& f) {  // no rules saved; the filter on
  noFile();
  f.begin(fileRead, fileWrite);
  f.setOn(true);
}

static const uint8_t CHAN_A[4] = {1, 2, 3, 4}, CHAN_B[4] = {1, 2, 3, 5};
static const uint8_t KEY_1[6] = {0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6}, KEY_2[6] = {0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF7};

// a channel message as it arrives: "<sender>: <message>", split as the board splits it
static SpamWhy onChannel(SpamFilter& f, const uint8_t* chan4, const char* chan_name, const char* text, uint32_t now, bool sos_chan = false) {
  char who[SPAM_LEN];
  const char* body = spamSplitSender(text, who, sizeof(who));
  return f.checkChannel(chan4, chan_name, who, body, now, sos_chan);
}

TEST(spam_filter_sos_never_hidden) {
  SpamFilter f;
  fresh(f);
  CHECK(f.blockName("*"));  // every sender blocked
  CHECK(f.addWord("help"));
  CHECK(f.repeats());
  uint32_t t = 1000;
  // what the rules hide, on an ordinary channel
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: please help", t), SPAM_BLOCKED);
  CHECK_EQ(f.total(), 1);
  // an SOS gets through: at the start (any case, spaces before it), or "SOS!" anywhere
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: SOS need help at the trailhead", t), SPAM_NO);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: sos need help", t), SPAM_NO);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob:   Sos need help", t), SPAM_NO);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: car off the road, SOS! help", t), SPAM_NO);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: car off the road, sos! help", t), SPAM_NO);
  // ... again and again (never a repeat)
  for (int i = 0; i < 5; i++) CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: SOS need help at the trailhead", t + i), SPAM_NO);
  // ... with no sender in front
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "SOS need help", t), SPAM_NO);
  // a channel named like "emergency" (any case): nothing on it hidden
  CHECK_EQ(onChannel(f, CHAN_B, "#emergency", "Bob: please help", t), SPAM_NO);
  CHECK_EQ(onChannel(f, CHAN_B, "County EMERGENCY net", "Bob: please help", t), SPAM_NO);
  CHECK_EQ(onChannel(f, CHAN_B, "Emergency", "Bob: please help", t), SPAM_NO);
  // the channel Settings > SOS sends to: nothing on it hidden
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: please help", t, true), SPAM_NO);
  // none of those counted or listed as hidden
  CHECK_EQ(f.total(), 1);
  CHECK_EQ(f.hiddenCount(), 1);
  // not an SOS: "SOS" later in the text without the '!'
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: help, is SOS working", t), SPAM_BLOCKED);
}

TEST(spam_filter_sos_never_hidden_direct) {
  SpamFilter f;
  fresh(f);
  CHECK(f.blockKey(KEY_1, "Bob"));
  CHECK(f.blockName("*"));
  CHECK(f.addWord("help"));
  uint32_t t = 1000;
  CHECK_EQ(f.checkDirect(KEY_1, "Bob", "please help", t), SPAM_BLOCKED);
  CHECK_EQ(f.checkDirect(KEY_1, "Bob", "SOS need help", t), SPAM_NO);
  CHECK_EQ(f.checkDirect(KEY_1, "Bob", "  sos need help", t), SPAM_NO);
  CHECK_EQ(f.checkDirect(KEY_1, "Bob", "stuck, Sos! help", t), SPAM_NO);
  CHECK_EQ(f.checkDirect(KEY_2, "Ann", "SOS need help", t), SPAM_NO);
  CHECK_EQ(f.total(), 1);
}

TEST(spam_filter_sos_text) {
  CHECK(spamIsSos("SOS"));
  CHECK(spamIsSos("sos at the lake"));
  CHECK(spamIsSos("   SoS"));
  CHECK(spamIsSos("lost, SOS! north ridge"));
  CHECK(spamIsSos("lost, sOs!"));
  CHECK(!spamIsSos(""));
  CHECK(!spamIsSos("so s"));
  CHECK(!spamIsSos("is SOS on"));
  CHECK(!spamIsSos("\tSOS"));  // (spaces only)
}

TEST(spam_filter_off) {
  SpamFilter f;
  noFile();
  f.begin(fileRead, fileWrite);
  CHECK(!f.on());       // a new board: off
  CHECK(f.repeats());   // ... repeats hidden once it's on
  CHECK_EQ(g_writes, 0);  // (nothing saved until something changes)
  CHECK(f.blockName("Bob"));
  CHECK(f.addWord("spam"));
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: hello there everyone", 10), SPAM_NO);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Ann: buy spam today", 10), SPAM_NO);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Ann: hello there everyone", 10), SPAM_NO);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Ann: hello there everyone", 11), SPAM_NO);
  CHECK_EQ(f.checkDirect(KEY_1, "Bob", "hi", 10), SPAM_NO);
  CHECK_EQ(f.total(), 0);
  f.setOn(true);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: hello", 20), SPAM_BLOCKED);
}

TEST(spam_filter_names) {
  CHECK(spamNameMatch("spam*", "SpamBot"));
  CHECK(spamNameMatch("spam*", "spam"));
  CHECK(!spamNameMatch("spam*", "nospam"));
  CHECK(spamNameMatch("*bot", "SpamBot"));
  CHECK(spamNameMatch("*bot", "BOT"));
  CHECK(!spamNameMatch("*bot", "bots"));
  CHECK(spamNameMatch("a*b*c", "aXXbYc"));
  CHECK(spamNameMatch("a*b*c", "abc"));
  CHECK(!spamNameMatch("a*b*c", "acb"));
  CHECK(spamNameMatch("**x", "x"));
  CHECK(spamNameMatch("*", ""));
  CHECK(spamNameMatch("Bob", "bOB"));
  CHECK(!spamNameMatch("Bob", "Bobby"));
  CHECK(!spamNameMatch("Bob", "Bo"));
  CHECK(!spamNameMatch("", "Bob"));
  CHECK(spamNameMatch("", ""));
  CHECK(spamNameMatch("*a", "aaa"));
  CHECK(spamNameMatch("a*a", "aa"));
  CHECK(!spamNameMatch("a*a", "a"));
  CHECK(spamNameMatch("*ab*", "xaab"));
  CHECK(spamNameMatch("b*", "B"));
}

// the matcher before 2026-12-20 (it tried every split at every '*'): the new one must agree
static bool oldNameMatch(const char* pat, const char* s) {
  if (*pat == 0) return *s == 0;
  if (*pat == '*') {
    while (*pat == '*') pat++;
    if (*pat == 0) return true;
    for (; *s; s++) if (oldNameMatch(pat, s)) return true;
    return false;
  }
  return *s && tolower((unsigned char)*pat) == tolower((unsigned char)*s) && oldNameMatch(pat + 1, s + 1);
}

TEST(spam_filter_names_same_answers) {
  uint32_t x = 12345;
  auto rnd = [&x]() { x = x * 1103515245u + 12345u; return (x >> 16) & 0x7FFF; };
  const char letters[] = "aAbB*x*";  // (few letters: many near misses)
  int agree = 0, matched = 0;
  for (int t = 0; t < 400000; t++) {
    char pat[12], name[16];
    int pn = rnd() % 11, nn = rnd() % 15;
    for (int i = 0; i < pn; i++) pat[i] = letters[rnd() % 7];
    pat[pn] = 0;
    for (int i = 0; i < nn; i++) name[i] = letters[rnd() % 6];  // (a name can hold a '*' too)
    name[nn] = 0;
    bool o = oldNameMatch(pat, name), n = spamNameMatch(pat, name);
    if (o == n) agree++;
    else if (agree >= 0) { CHECK_EQ((int)n, (int)o); CHECK_STR(pat, "(agrees)"); CHECK_STR(name, "(agrees)"); agree = -1000000000; }
    if (o) matched++;
  }
  CHECK_EQ(agree, 400000);
  CHECK(matched > 20000);  // (both answers well covered)
  // a rule that took seconds before: at once now, the same answer
  char name[32];
  memset(name, 'a', 31);
  name[31] = 0;
  CHECK(!spamNameMatch("*a*a*a*a*a*a*a*a*a*a*a*a*a*a*b", name));
  CHECK(spamNameMatch("*a*a*a*a*a*a*a*a*a*a*a*a*a*a*a", name));
  name[30] = 'b';
  CHECK(spamNameMatch("*a*a*a*a*a*a*a*a*a*a*a*a*a*a*b", name));
}

TEST(spam_filter_blocks) {
  SpamFilter f;
  fresh(f);
  CHECK(f.blockName("spam*"));
  CHECK(f.blockKey(KEY_1, "Alice"));
  uint32_t t = 100;
  // a channel: by name only
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "SpamBot: hi", t), SPAM_BLOCKED);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "nospam: hi", t), SPAM_NO);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Alice: hi", t), SPAM_NO);  // (Alice blocked by key: a channel has none)
  // a direct message: by key, whatever the name now; by name too
  CHECK_EQ(f.checkDirect(KEY_1, "Alice2", "hi", t), SPAM_BLOCKED);
  CHECK_EQ(f.checkDirect(KEY_2, "Alice", "hi", t), SPAM_NO);
  CHECK_EQ(f.checkDirect(KEY_2, "spammer", "hi", t), SPAM_BLOCKED);
  // '*' blocks everyone on a channel who has a name, and a direct message even without one
  SpamFilter g;
  fresh(g);
  CHECK(g.blockName("*"));
  CHECK_EQ(onChannel(g, CHAN_A, "#zixx", "Bob: hi", t), SPAM_BLOCKED);
  CHECK_EQ(onChannel(g, CHAN_A, "#zixx", "no sender here", t), SPAM_NO);
  CHECK_EQ(g.checkChannel(CHAN_A, "#zixx", NULL, "hi", t), SPAM_NO);
  CHECK_EQ(g.checkDirect(KEY_2, "", "hi", t), SPAM_BLOCKED);
}

TEST(spam_filter_words) {
  CHECK(spamContains("Buy CHEAP stuff", "cheap"));
  CHECK(spamContains("buy cheap stuff", "CHEAP STUFF"));
  CHECK(spamContains("x", "x"));
  CHECK(!spamContains("chea", "cheap"));
  CHECK(!spamContains("anything", ""));
  CHECK(!spamContains("", "a"));
  SpamFilter f;
  fresh(f);
  CHECK(f.addWord("free coins"));
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: get FREE COINS now", 5), SPAM_WORD);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: free coin", 6), SPAM_NO);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "free coins: hi", 7), SPAM_NO);  // (a word in the sender's name: not the text)
  CHECK_EQ(f.checkDirect(KEY_1, "Bob", "Free coins!", 8), SPAM_WORD);
}

TEST(spam_filter_repeats) {
  SpamFilter f;
  fresh(f);
  // short texts never count: under 12 characters as they arrive
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: hello world", 100), SPAM_NO);  // (11)
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: hello world", 101), SPAM_NO);
  // 12 with a space in front: counts, and the same text with case and end spaces aside
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob:  hello world", 102), SPAM_NO);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Ann: HELLO WORLD ", 103), SPAM_REPEAT);
  // per channel
  CHECK_EQ(onChannel(f, CHAN_B, "#other", "Ann: HELLO WORLD ", 104), SPAM_NO);
  // the window: 30 min since the last time it was seen
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: the same thing again", 1000), SPAM_NO);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: the same thing again", 1000 + 1799), SPAM_REPEAT);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: the same thing again", 1000 + 1799 * 2), SPAM_REPEAT);  // (started again)
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: the same thing again", 1000 + 1799 * 2 + 1800), SPAM_NO);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: the same thing again", 1000 + 1799 * 2 + 1801), SPAM_REPEAT);
  // a text hidden for another reason is remembered too: the same from a sender not blocked is a repeat
  CHECK(f.blockName("Spammer"));
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Spammer: buy cheap radios now", 9000), SPAM_BLOCKED);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Renamed: buy cheap radios now", 9010), SPAM_REPEAT);
  // direct messages: no repeats
  CHECK_EQ(f.checkDirect(KEY_1, "Bob", "the same thing again", 9020), SPAM_NO);
  CHECK_EQ(f.checkDirect(KEY_1, "Bob", "the same thing again", 9021), SPAM_NO);
  // Repeats: Show
  f.setRepeats(false);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: a third thing to say", 9100), SPAM_NO);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: a third thing to say", 9101), SPAM_NO);
}

TEST(spam_filter_repeats_clock) {
  SpamFilter f;
  fresh(f);
  // the clock at 0 (not set yet): still remembered
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: before the clock is set", 0), SPAM_NO);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: before the clock is set", 5), SPAM_REPEAT);
  // 32 texts remembered: the oldest goes first
  SpamFilter g;
  fresh(g);
  char text[48];
  for (int i = 0; i <= SPAM_RECENT; i++) {
    snprintf(text, sizeof(text), "Bob: message number %d", i);
    CHECK_EQ(onChannel(g, CHAN_A, "#zixx", text, 100 + i), SPAM_NO);
  }
  CHECK_EQ(onChannel(g, CHAN_A, "#zixx", "Bob: message number 0", 200), SPAM_NO);  // (forgotten)
  CHECK_EQ(onChannel(g, CHAN_A, "#zixx", "Bob: message number 2", 201), SPAM_REPEAT);
}

TEST(spam_filter_hidden_list) {
  CHECK_STR(spamWhyText(SPAM_BLOCKED), "blocked sender");
  CHECK_STR(spamWhyText(SPAM_WORD), "a filtered word");
  CHECK_STR(spamWhyText(SPAM_REPEAT), "a repeat");
  CHECK_STR(spamWhyText(SPAM_NO), "");
  SpamFilter f;
  fresh(f);
  CHECK(f.hidden(0) == NULL);
  CHECK(f.blockName("Bob"));
  CHECK(f.addWord("coins"));
  char text[48];
  for (int i = 0; i < SPAM_HIDDEN + 1; i++) {
    snprintf(text, sizeof(text), "Bob: hidden %d", i);
    CHECK_EQ(onChannel(f, CHAN_A, "#zixx", text, 500 + i), SPAM_BLOCKED);
  }
  CHECK_EQ(f.hiddenCount(), SPAM_HIDDEN);
  CHECK_EQ(f.total(), SPAM_HIDDEN + 1);
  CHECK_STR(f.hidden(0)->text, "hidden 20");  // the newest first
  CHECK_STR(f.hidden(SPAM_HIDDEN - 1)->text, "hidden 1");
  CHECK(f.hidden(SPAM_HIDDEN) == NULL);
  CHECK(f.hidden(-1) == NULL);
  const SpamFilter::Hidden* h = f.hidden(0);
  CHECK_EQ(h->when, 520);
  CHECK_EQ(h->why, SPAM_BLOCKED);
  CHECK(h->chan);
  CHECK_STR(h->from, "Bob");
  CHECK_STR(h->where, "#zixx");
  CHECK_EQ(f.checkDirect(KEY_1, "Ann", "free coins", 600), SPAM_WORD);
  h = f.hidden(0);
  CHECK(!h->chan);
  CHECK_STR(h->from, "Ann");
  CHECK_STR(h->where, "");
  CHECK_STR(h->text, "free coins");
  // a long text: kept cut to fit
  char long_text[160];
  memset(long_text, 'x', sizeof(long_text));
  memcpy(long_text, "coins ", 6);
  long_text[sizeof(long_text) - 1] = 0;
  CHECK_EQ(f.checkDirect(KEY_1, "Ann", long_text, 601), SPAM_WORD);
  CHECK_EQ(strlen(f.hidden(0)->text), sizeof(h->text) - 1);
  // Clear: the list empties, the count since start stays
  f.clearHidden();
  CHECK_EQ(f.hiddenCount(), 0);
  CHECK(f.hidden(0) == NULL);
  CHECK_EQ(f.total(), SPAM_HIDDEN + 3);
  CHECK_EQ(onChannel(f, CHAN_A, "#zixx", "Bob: after clearing", 700), SPAM_BLOCKED);
  CHECK_EQ(f.hiddenCount(), 1);
  CHECK_STR(f.hidden(0)->text, "after clearing");
}

TEST(spam_filter_lists) {
  SpamFilter f;
  fresh(f);
  int w = g_writes;
  // names: no repeats (case ignored, nothing saved), never empty, at most SPAM_BLOCKS
  CHECK(f.blockName("Bob"));
  CHECK_EQ(g_writes, w + 1);
  CHECK(f.blockName("bob"));
  CHECK_EQ(f.blockCount(), 1);
  CHECK_EQ(g_writes, w + 1);
  CHECK(!f.blockName(""));
  // a key: no repeats; beside a name block of the same name
  CHECK(f.blockKey(KEY_1, "Bob"));
  CHECK(f.blockKey(KEY_1, "Bob again"));
  CHECK_EQ(f.blockCount(), 2);
  CHECK(f.block(1).is_key);
  CHECK(memcmp(f.block(1).key, KEY_1, 6) == 0);
  CHECK_STR(f.block(1).name, "Bob");
  CHECK(!f.block(0).is_key);
  char name[40];
  for (int i = f.blockCount(); i < SPAM_BLOCKS; i++) {
    snprintf(name, sizeof(name), "sender %d", i);
    CHECK(f.blockName(name));
  }
  CHECK_EQ(f.blockCount(), SPAM_BLOCKS);
  CHECK(!f.blockName("one more"));
  CHECK(!f.blockKey(KEY_2, "one more"));
  CHECK(f.blockName("BOB"));  // (there already: fine)
  // a name longer than fits: cut
  SpamFilter g;
  fresh(g);
  char too_long[64];
  memset(too_long, 'n', sizeof(too_long));
  too_long[sizeof(too_long) - 1] = 0;
  CHECK(g.blockName(too_long));
  CHECK_EQ(strlen(g.block(0).name), SPAM_LEN - 1);
  // unblock: the rest move up
  w = g_writes;
  f.unblock(0);
  CHECK_EQ(f.blockCount(), SPAM_BLOCKS - 1);
  CHECK(f.block(0).is_key);
  CHECK_STR(f.block(1).name, "sender 2");
  CHECK_EQ(g_writes, w + 1);
  f.unblock(-1);
  f.unblock(SPAM_BLOCKS - 1);
  CHECK_EQ(f.blockCount(), SPAM_BLOCKS - 1);
  CHECK_EQ(g_writes, w + 1);
  f.unblock(SPAM_BLOCKS - 2);  // the last
  CHECK_EQ(f.blockCount(), SPAM_BLOCKS - 2);
  // words: spaces in front dropped (not behind), never empty, no repeats, at most SPAM_WORDS
  CHECK(f.addWord("  coins "));
  CHECK_STR(f.word(0), "coins ");
  CHECK(!f.addWord(""));
  CHECK(!f.addWord("   "));
  w = g_writes;
  CHECK(f.addWord("COINS "));
  CHECK_EQ(f.wordCount(), 1);
  CHECK_EQ(g_writes, w);
  char word[16];
  for (int i = 1; i < SPAM_WORDS; i++) {
    snprintf(word, sizeof(word), "word%d", i);
    CHECK(f.addWord(word));
  }
  CHECK(!f.addWord("one more"));
  CHECK_EQ(f.wordCount(), SPAM_WORDS);
  f.removeWord(0);
  CHECK_EQ(f.wordCount(), SPAM_WORDS - 1);
  CHECK_STR(f.word(0), "word1");
  CHECK_STR(f.word(SPAM_WORDS - 2), "word15");
  f.removeWord(SPAM_WORDS);
  CHECK_EQ(f.wordCount(), SPAM_WORDS - 1);
  // the switches: saved each time they're set
  w = g_writes;
  f.setOn(true);
  f.setRepeats(true);
  CHECK_EQ(g_writes, w + 2);
}

TEST(spam_filter_saved_format) {
  // a file as the boards have written it since the filter was made: offsets by hand
  noFile();
  const uint8_t magic[4] = {'V', 'S', 'P', '1'};
  memcpy(g_file, magic, 4);
  g_file[4] = 1;   // on
  g_file[5] = 0;   // repeats: show
  g_file[6] = 2;   // blocks
  g_file[7] = 1;   // words
  g_file[8] = 0;   // block 0: a name
  memcpy(&g_file[8 + 8], "spam*", 6);
  g_file[48] = 1;  // block 1: a key
  memcpy(&g_file[48 + 1], KEY_1, 6);
  memcpy(&g_file[48 + 8], "Bob", 4);
  memcpy(&g_file[808], "coins", 6);
  g_file_len = sizeof(g_file);
  SpamFilter f;
  f.begin(fileRead, fileWrite);
  CHECK_EQ(g_writes, 0);
  CHECK(f.on());
  CHECK(!f.repeats());
  CHECK_EQ(f.blockCount(), 2);
  CHECK(!f.block(0).is_key);
  CHECK_STR(f.block(0).name, "spam*");
  CHECK(f.block(1).is_key);
  CHECK(memcmp(f.block(1).key, KEY_1, 6) == 0);
  CHECK_STR(f.block(1).name, "Bob");
  CHECK_EQ(f.wordCount(), 1);
  CHECK_STR(f.word(0), "coins");
  CHECK_EQ(f.checkDirect(KEY_1, "Renamed", "hi", 1), SPAM_BLOCKED);
  // what a change writes: the same layout, whole
  CHECK(f.blockKey(KEY_2, "Ann"));
  CHECK(f.addWord("radios"));
  f.setRepeats(true);
  CHECK_EQ(g_file_len, 1320);
  CHECK(memcmp(g_file, magic, 4) == 0);
  CHECK_EQ(g_file[4], 1);
  CHECK_EQ(g_file[5], 1);
  CHECK_EQ(g_file[6], 3);
  CHECK_EQ(g_file[7], 2);
  CHECK_EQ(g_file[88], 1);
  CHECK(memcmp(&g_file[88 + 1], KEY_2, 6) == 0);
  CHECK_STR((const char*)&g_file[88 + 8], "Ann");
  CHECK_STR((const char*)&g_file[808 + 32], "radios");
  // a name with no end in the file: cut at the last byte
  memset(&g_file[8 + 8], 'A', SPAM_LEN);
  SpamFilter g;
  g.begin(fileRead, fileWrite);
  CHECK_EQ(strlen(g.block(0).name), SPAM_LEN - 1);
}

TEST(spam_filter_bad_file) {
  // anything that isn't a whole file of ours: the defaults (off, repeats hidden, no rules), nothing written
  const uint8_t magic[4] = {'V', 'S', 'P', '1'};
  for (int k = 0; k < 5; k++) {
    noFile();
    memcpy(g_file, magic, 4);
    g_file[4] = 1;
    g_file[5] = 0;
    g_file[6] = 1;
    memcpy(&g_file[8 + 8], "Bob", 4);
    g_file_len = sizeof(g_file);
    if (k == 0) g_file[0] = 'X';                   // not ours
    if (k == 1) g_file[6] = SPAM_BLOCKS + 1;       // too many blocks
    if (k == 2) g_file[7] = SPAM_WORDS + 1;        // too many words
    if (k == 3) g_file_len = sizeof(g_file) - 1;   // cut short
    SpamFilter f;
    if (k == 4) f.begin(NULL, fileWrite);          // no file to read
    else f.begin(fileRead, fileWrite);
    CHECK(!f.on());
    CHECK(f.repeats());
    CHECK_EQ(f.blockCount(), 0);
    CHECK_EQ(f.wordCount(), 0);
    CHECK_EQ(g_writes, 0);
    f.setOn(true);  // the next save: ours
    CHECK(memcmp(g_file, magic, 4) == 0);
  }
  // the most of each: fine
  noFile();
  memcpy(g_file, magic, 4);
  g_file[6] = SPAM_BLOCKS;
  g_file[7] = SPAM_WORDS;
  g_file_len = sizeof(g_file);
  SpamFilter f;
  f.begin(fileRead, fileWrite);
  CHECK_EQ(f.blockCount(), SPAM_BLOCKS);
  CHECK_EQ(f.wordCount(), SPAM_WORDS);
}

TEST(spam_split_sender) {
  char who[SPAM_LEN];
  CHECK_STR(spamSplitSender("Bob: hi there", who, sizeof(who)), "hi there");
  CHECK_STR(who, "Bob");
  CHECK_STR(spamSplitSender("a: b: c", who, sizeof(who)), "b: c");
  CHECK_STR(who, "a");
  CHECK_STR(spamSplitSender("no sender", who, sizeof(who)), "no sender");
  CHECK_STR(who, "");
  CHECK_STR(spamSplitSender(": hi", who, sizeof(who)), ": hi");
  CHECK_STR(who, "");
  CHECK_STR(spamSplitSender("Bob:hi", who, sizeof(who)), "Bob:hi");
  CHECK_STR(who, "");
  // a name that fills who exactly fits; one more doesn't
  char text[80];
  memset(text, 'n', SPAM_LEN - 1);
  strcpy(&text[SPAM_LEN - 1], ": hi");
  CHECK_STR(spamSplitSender(text, who, sizeof(who)), "hi");
  CHECK_EQ(strlen(who), SPAM_LEN - 1);
  memset(text, 'n', SPAM_LEN);
  strcpy(&text[SPAM_LEN], ": hi");
  CHECK(spamSplitSender(text, who, sizeof(who)) == text);
  CHECK_STR(who, "");
}
