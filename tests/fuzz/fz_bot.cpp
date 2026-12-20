#include "common.h"
#include "Bot.h"
using namespace vesper;
static bool byName(const char* name, uint8_t key[BOT_KEY_SIZE]) { ORACLE(strlen(name) < 32, "name"); memset(key, name[0], BOT_KEY_SIZE); return name[0] & 1; }
static bool refAuto(const char* t) {  // every occurrence
  for (const char* p = strstr(t, "uto-reply"); p; p = strstr(p + 1, "uto-reply")) if (p > t && (p[-1] == 'A' || p[-1] == 'a')) return true;
  return false;
}
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
  FuzzedDataProvider f(d, n);
  Bot bot;
  SF32UIPrefs ui;
  ui.bot_dm = f.ConsumeIntegral<uint8_t>(); ui.bot_chan = f.ConsumeIntegral<uint8_t>() % 3;
  ui.bot_max = f.ConsumeIntegral<uint8_t>(); ui.bot_repeat = f.ConsumeIntegral<uint8_t>(); ui.bot_gap = f.ConsumeIntegral<uint8_t>();
  uint32_t now = f.ConsumeIntegral<uint32_t>();
  while (f.remaining_bytes()) {
    bool dm = f.ConsumeBool();
    Str text(cstr(f, 200)), name(cstr(f, 40)), chan(cstr(f, 40));
    uint8_t key[32]; memset(key, f.ConsumeIntegral<uint8_t>(), 32);
    bool a = Bot::looksAutomatic(text.s);
    if (a != refAuto(text.s)) { static bool once; if (!once) { once = true; fprintf(stderr, "NOTE looksAutomatic differs: [%s]\n", text.s); } }
    bool got = bot.check(true, 1, dm ? key : nullptr, dm ? name.s : nullptr, f.ConsumeBool() ? chan.s : nullptr, text.s, now, ui, byName);
    if (got) {
      const BotReply& r = bot.reply();
      ORACLE(strlen(r.name) < 32 && strlen(r.chan_name) < 24, "reply strings ended");
      char out[200]; Bot::channelText(out, sizeof out, r.name);
      now += 4000;
      if (bot.due(now, true)) {
        char line[48]; bot.sent(f.ConsumeBool(), now, line, sizeof line);
        if (bot.logPending()) { char l2[48]; bot.echoResult(f.ConsumeBool(), f.ConsumeIntegral<uint8_t>(), f.ConsumeIntegral<uint8_t>(), now + f.ConsumeIntegral<uint32_t>(), l2, sizeof l2); }
      }
    }
    char ll[48]; size_t ln = f.ConsumeIntegralInRange<size_t>(1, 48);
    Str head(cstr(f, 40));
    Bot::logLine(ll, ln, head.s, name.s, chan.s);
    now += f.ConsumeIntegral<uint32_t>() % 7200000;
  }
  return 0;
}
