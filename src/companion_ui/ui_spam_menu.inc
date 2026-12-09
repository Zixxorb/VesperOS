// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// The spam filter's menus (its rules and matching: ui_spam.inc, included early: the message
// handlers use it).

// ---- Settings > Spam filter: the menus ----
// Inside these menus, rows use codes the other menus' lists use elsewhere (a menu action is one
// byte and the ranges are full): ACT_ORDER_ROW + SPAMC_* for the fixed rows, ACT_CHAN_MUTE + i
// for a list's rows. spamAction() runs first, and only while one of these menus is open.
enum { SPAMC_TOGGLE, SPAMC_REPEATS, SPAMC_BLOCKS, SPAMC_WORDS, SPAMC_HIDDEN, SPAMC_ADD_NAME, SPAMC_ADD_WORD };
#define SPAMC(x) ((uint8_t)(ACT_ORDER_ROW + (x)))

static bool spamMenuKind(uint8_t k) { return k == UITask::MENU_SPAM || k == UITask::MENU_SPAM_BLOCKS || k == UITask::MENU_SPAM_WORDS; }

void UITask::buildSpamMenu(MenuScreen& m, uint8_t kind) {
  char v[16];
  if (kind == MENU_SPAM) {
    m.begin("Spam filter");
    m.add("Filter", SPAMC(SPAMC_TOGGLE), spam_filter.on() ? "On" : "Off");
    m.add("Repeats", SPAMC(SPAMC_REPEATS), spam_filter.repeats() ? "Hide" : "Show");  // the same text again on a channel
    snprintf(v, sizeof(v), "%d", spam_filter.blockCount());
    m.add("Blocked", SPAMC(SPAMC_BLOCKS), v);  // senders
#ifndef VESPER_TDECK
    if (spam_filter.wordCount())  // (typed on the T-Deck: the SF32 has no keyboard)
#endif
    {
      snprintf(v, sizeof(v), "%d", spam_filter.wordCount());
      m.add("Words", SPAMC(SPAMC_WORDS), v);
    }
    snprintf(v, sizeof(v), "%lu", (unsigned long)spam_filter.total());
    m.add("Hidden", SPAMC(SPAMC_HIDDEN), v);  // since start; the last 20 listed
  } else if (kind == MENU_SPAM_BLOCKS) {
    m.begin("Blocked");
#ifdef VESPER_TDECK
    if (spam_filter.blockCount() < SPAM_BLOCKS) m.add("Add name", SPAMC(SPAMC_ADD_NAME));  // '*': any characters
#endif
    for (int i = 0; i < spam_filter.blockCount(); i++) {
      const SpamFilter::Block& b = spam_filter.block(i);
      m.add(b.name[0] ? b.name : "?", ACT_CHAN_MUTE + i, b.is_key ? "key" : "");  // (key: a DM sender, by key)
    }
    if (spam_filter.blockCount() == 0) m.add("None yet", ACT_INFO);
  } else {
    m.begin("Words");
#ifdef VESPER_TDECK
    if (spam_filter.wordCount() < SPAM_WORDS) m.add("Add word", SPAMC(SPAMC_ADD_WORD));
#endif
    for (int i = 0; i < spam_filter.wordCount(); i++) m.add(spam_filter.word(i), ACT_CHAN_MUTE + i);
    if (spam_filter.wordCount() == 0) m.add("None yet", ACT_INFO);
  }
  m.add("Back", ACT_MENU_BACK);
}

// a list row: a second tap within 3 s removes it
bool UITask::spamAction(uint8_t act) {
  if (!spamMenuKind(_menu_kind)) return false;
  if (act >= ACT_CHAN_MUTE && act < ACT_CHAN_MUTE + 24) {
    int i = act - ACT_CHAN_MUTE;
    if (_confirm_act == act && millis() - _confirm_at < 3000) {
      _confirm_act = 0;
      if (_menu_kind == MENU_SPAM_BLOCKS) { spam_filter.unblock(i); showAlert("Unblocked", 1000); }
      else { spam_filter.removeWord(i); showAlert("Removed", 1000); }
    } else {
      _confirm_act = act;
      _confirm_at = millis();
      showAlert(_menu_kind == MENU_SPAM_BLOCKS ? "Tap again to unblock" : "Tap again to remove", 2500);
    }
    openMenu(_menu_kind);
    return true;
  }
  switch (act) {
    case SPAMC(SPAMC_TOGGLE): spam_filter.setOn(!spam_filter.on()); openMenu(MENU_SPAM); return true;
    case SPAMC(SPAMC_REPEATS): spam_filter.setRepeats(!spam_filter.repeats()); openMenu(MENU_SPAM); return true;
    case SPAMC(SPAMC_BLOCKS): openMenu(MENU_SPAM_BLOCKS); return true;
    case SPAMC(SPAMC_WORDS): openMenu(MENU_SPAM_WORDS); return true;
    case SPAMC(SPAMC_HIDDEN): openHidden(); return true;
#ifdef VESPER_TDECK
    case SPAMC(SPAMC_ADD_NAME): openText(TEXT_SPAM_NAME, "Block", "a sender's name (* = anything)", SPAM_LEN - 1); return true;
    case SPAMC(SPAMC_ADD_WORD): openText(TEXT_SPAM_WORD, "Hide", "a word or phrase", SPAM_LEN - 1); return true;
#endif
  }
  return false;
}

#ifdef VESPER_TDECK
void UITask::spamTyped(uint8_t purpose, const char* s) {  // Add name / Add word (textDone)
  while (*s == ' ') s++;
  if (!*s) return;
  bool ok = purpose == TEXT_SPAM_NAME ? spam_filter.blockName(s) : spam_filter.addWord(s);
  if (!ok) { showAlert("The list is full", 1500); return; }
  if (!spam_filter.on()) spam_filter.setOn(true);  // (a rule added: the filter on, or it does nothing)
  showAlert(purpose == TEXT_SPAM_NAME ? "Blocked" : "Added", 1000);
}
#endif

// the message view's menu: Hide sender. A channel message: its sender's name; a direct one: the
// contact's key (found by name), so a new name doesn't get past it.
void UITask::spamHideSender() {
  char name[SPAM_LEN];
  bool chan = false;
  if (!((MsgPreviewScreen*)msg_preview)->currentSender(name, sizeof(name), &chan)) { showAlert("No sender", 1000); return; }
  bool ok;
  if (chan) {
    ok = spam_filter.blockName(name);
  } else {
    ContactInfo* c = the_mesh.searchContactsByPrefix(name);
    ok = c && strcmp(c->name, name) == 0 ? spam_filter.blockKey(c->id.pub_key, c->name) : spam_filter.blockName(name);
  }
  if (!ok) { showAlert("Blocked list is full", 1500); return; }
  if (!spam_filter.on()) spam_filter.setOn(true);
  char a[48];
  snprintf(a, sizeof(a), "Hiding %s", name);
  showAlert(a, 1500);
}
