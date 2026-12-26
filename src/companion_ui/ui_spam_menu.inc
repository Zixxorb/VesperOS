// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// The spam filter's menus (its rules and matching: ui_spam.inc, included early: the message
// handlers use it).

// ---- Settings > Spam filter: the menus ----
static_assert(SPAM_BLOCKS <= ROWS_SPAM_NAMES.room && SPAM_WORDS <= ROWS_SPAM_WORDS.room, "more spam rules than menu codes");

void UITask::buildSpamMenu(MenuScreen& m, uint8_t kind) {
  char v[16];
  if (kind == MENU_SPAM) {
    m.begin("Spam filter");
    m.addSwitch("Filter", ACT_SPAM_TOGGLE, spam_filter.on());
    m.add("Repeats", ACT_SPAM_REPEATS, spam_filter.repeats() ? "Hide" : "Show");  // the same text again on a channel
    snprintf(v, sizeof(v), "%d", spam_filter.blockCount());
    m.add("Blocked", ACT_SPAM_BLOCKS, v);  // senders
#ifndef VESPER_TDECK
    if (spam_filter.wordCount())  // (typed on the T-Deck: the SF32 has no keyboard)
#endif
    {
      snprintf(v, sizeof(v), "%d", spam_filter.wordCount());
      m.add("Words", ACT_SPAM_WORDS, v);
    }
    snprintf(v, sizeof(v), "%lu", (unsigned long)spam_filter.total());
    m.add("Hidden", ACT_SPAM_HIDDEN, v);  // since start; the last 20 listed
  } else if (kind == MENU_SPAM_BLOCKS) {
    m.begin("Blocked");
#ifdef VESPER_TDECK
    if (spam_filter.blockCount() < SPAM_BLOCKS) m.add("Add name", ACT_SPAM_ADD_NAME);  // '*': any characters
#endif
    for (int i = 0; i < spam_filter.blockCount(); i++) {
      const SpamFilter::Block& b = spam_filter.block(i);
      m.add(b.name[0] ? b.name : "?", ROWS_SPAM_NAMES.row(i), b.is_key ? "key" : "");  // (key: a DM sender, by key)
    }
    if (spam_filter.blockCount() == 0) m.add("None yet", ACT_INFO);
  } else {
    m.begin("Words");
#ifdef VESPER_TDECK
    if (spam_filter.wordCount() < SPAM_WORDS) m.add("Add word", ACT_SPAM_ADD_WORD);
#endif
    for (int i = 0; i < spam_filter.wordCount(); i++) m.add(spam_filter.word(i), ROWS_SPAM_WORDS.row(i));
    if (spam_filter.wordCount() == 0) m.add("None yet", ACT_INFO);
  }
  m.add("Back", ACT_MENU_BACK);
}

// a list row: a second tap within 3 s removes it
bool UITask::spamAction(MenuAct act) {
  if (ROWS_SPAM_NAMES.has(act) || ROWS_SPAM_WORDS.has(act)) {
    bool names = ROWS_SPAM_NAMES.has(act);
    int i = names ? ROWS_SPAM_NAMES.index(act) : ROWS_SPAM_WORDS.index(act);
    if (_confirm_act == act && millis() - _confirm_at < 3000) {
      _confirm_act = ACT_NONE;
      if (names) { spam_filter.unblock(i); showAlert("Unblocked", 1000); }
      else { spam_filter.removeWord(i); showAlert("Removed", 1000); }
    } else {
      _confirm_act = act;
      _confirm_at = millis();
      showAlert(names ? "Tap again to unblock" : "Tap again to remove", 2500);
    }
    openMenu(_menu_kind);
    return true;
  }
  switch (act) {
    case ACT_SPAM_TOGGLE: spam_filter.setOn(!spam_filter.on()); openMenu(MENU_SPAM); return true;
    case ACT_SPAM_REPEATS: spam_filter.setRepeats(!spam_filter.repeats()); openMenu(MENU_SPAM); return true;
    case ACT_SPAM_BLOCKS: openMenu(MENU_SPAM_BLOCKS); return true;
    case ACT_SPAM_WORDS: openMenu(MENU_SPAM_WORDS); return true;
    case ACT_SPAM_HIDDEN: openHidden(); return true;
#ifdef VESPER_TDECK
    case ACT_SPAM_ADD_NAME: openText(TEXT_SPAM_NAME, "Block", "a sender's name (* = anything)", SPAM_LEN - 1); return true;
    case ACT_SPAM_ADD_WORD: openText(TEXT_SPAM_WORD, "Hide", "a word or phrase", SPAM_LEN - 1); return true;
#endif
    default: break;
  }
  return false;
}

#ifdef VESPER_TDECK
void UITask::spamTyped(uint8_t purpose, const char* s) {  // Add name / Add word (textDone)
  while (*s == ' ') s++;
  if (!*s) return;
  const char* err = spamAdd(purpose == TEXT_SPAM_NAME, s);  // (the app's too: ui_vesper_cli.inc)
  if (err) { showAlert(err, 1500); return; }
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
