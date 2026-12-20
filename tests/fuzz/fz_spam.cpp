#include "common.h"
#include "SpamFilter.h"
using namespace vesper;
static std::vector<uint8_t> g_file;
static bool rd(void* into, size_t len) { if (g_file.size() < len) return false; memcpy(into, g_file.data(), len); return true; }
static void wr(const void*, size_t) {}
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
  FuzzedDataProvider f(d, n);
  SpamFilter::Data dd; memset(&dd, 0, sizeof dd);
  // compact rules: on, repeats, then blocks and words from strings
  dd.magic = SPAM_MAGIC; dd.on = 1; dd.repeats = f.ConsumeBool();
  int nb = f.ConsumeIntegralInRange<int>(0, SPAM_BLOCKS), nw = f.ConsumeIntegralInRange<int>(0, SPAM_WORDS);
  for (int i = 0; i < nb; i++) { dd.blocks[i].is_key = f.ConsumeBool(); dd.blocks[i].key[0] = f.ConsumeIntegral<uint8_t>(); std::string s = f.ConsumeRandomLengthString(40); memcpy(dd.blocks[i].name, s.data(), s.size() < 32 ? s.size() : 32); }
  for (int i = 0; i < nw; i++) { std::string s = f.ConsumeRandomLengthString(40); memcpy(dd.words[i], s.data(), s.size() < 32 ? s.size() : 32); }
  dd.n_blocks = nb; dd.n_words = nw;
  g_file.assign((uint8_t*)&dd, (uint8_t*)&dd + sizeof dd);
  SpamFilter sf; sf.begin(rd, wr);
  uint32_t now = f.ConsumeIntegral<uint32_t>();
  while (f.remaining_bytes()) {
    Str text(cstr(f, 170)), name(cstr(f, 40)), chname(cstr(f, 32));
    uint8_t key[32]; memset(key, f.ConsumeIntegral<uint8_t>(), 32);
    int op = f.ConsumeIntegralInRange<int>(0, 3);
    if (op == 0) {  // a channel message, as UITask::onChannelMessageRecv does it
      char who[SPAM_LEN]; const char* body = spamSplitSender(text.s, who, sizeof who);
      ORACLE(strlen(who) < SPAM_LEN, "who");
      SpamWhy w = sf.checkChannel(key, chname.s, who, body, now, false);
      if (spamIsSos(body)) ORACLE(w == SPAM_NO, "SOS hidden");
    } else if (op == 1) {
      SpamWhy w = sf.checkDirect(key, name.s, text.s, now);
      if (spamIsSos(text.s)) ORACLE(w == SPAM_NO, "SOS hidden (DM)");
    } else if (op == 2) { sf.blockName(name.s); sf.addWord(text.s); sf.blockKey(key, name.s); }
    else { sf.unblock(f.ConsumeIntegralInRange<int>(-1, 21)); sf.removeWord(f.ConsumeIntegralInRange<int>(-1, 17)); }
    for (int k = 0; k < sf.hiddenCount(); k++) { const SpamFilter::Hidden* h = sf.hidden(k); ORACLE(h && strlen(h->text) < 100 && strlen(h->from) < 32 && strlen(h->where) < 32, "hidden strings"); }
    now += f.ConsumeIntegral<uint16_t>();
  }
  return 0;
}
