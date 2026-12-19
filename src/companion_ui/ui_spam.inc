// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Spam filter (Settings > Spam filter, both boards): the rules and what they hide are Vesper's logic
// (src/vesper/SpamFilter, with its tests); here, the board's side: the file they're saved in
// (/vesper_spam, read once at start, written only when they change) and the filter itself.
// Its menus and Hide sender: ui_spam_menu.inc; the app's spam_names / spam_words: ui_vesper_cli.inc.

#include "../vesper/SpamFilter.h"

#define SPAM_FILE "/vesper_spam"

static bool spamRead(void* into, size_t len) {
  File f = InternalFS.open(SPAM_FILE, "r");
  if (!f) return false;
  bool ok = f.read((uint8_t*)into, len) == (int)len;
  f.close();
  return ok;
}
static void spamWrite(const void* from, size_t len) {
  File f = InternalFS.open(SPAM_FILE, "w", true);
  if (f) { f.write((const uint8_t*)from, len); f.close(); }
}

static SpamFilter spam_filter;  // (begin(): UITask::begin)
