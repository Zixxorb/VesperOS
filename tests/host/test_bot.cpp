// src/vesper/Bot: which messages get the 2-byte reminder, its limits (it never replies more often
// than Settings > Bot allows), the reply waiting to go, and what's kept and logged.
#include "check.h"
#include "Bot.h"

using namespace vesper;

static uint8_t g_contact_key[BOT_KEY_SIZE];
static char g_contact_name[32] = "Ann";
static int g_by_name_calls = 0;
static char g_by_name_asked[40];
static bool byName(const char* name, uint8_t key[BOT_KEY_SIZE]) {
  g_by_name_calls++;
  snprintf(g_by_name_asked, sizeof(g_by_name_asked), "%s", name);
  if (strcmp(name, g_contact_name) != 0) return false;
  memcpy(key, g_contact_key, BOT_KEY_SIZE);
  return true;
}

static SF32UIPrefs prefs(uint8_t dm, uint8_t chan, uint8_t mx, uint8_t rep, uint8_t gap) {
  SF32UIPrefs p;
  p.bot_on = 1;
  p.bot_dm = dm;
  p.bot_chan = chan;
  p.bot_max = mx;
  p.bot_repeat = rep;
  p.bot_gap = gap;
  return p;
}

static uint8_t g_key[BOT_KEY_SIZE];
static const uint8_t* keyOf(int i) {
  memset(g_key, 0, sizeof(g_key));
  g_key[0] = (uint8_t)(0x40 + i);
  g_key[31] = (uint8_t)i;
  return g_key;
}

// a DM from sender i (flood, 1-byte hashes)
static bool dm(Bot& b, int i, const char* text, uint32_t now, const SF32UIPrefs& ui) {
  char name[16];
  snprintf(name, sizeof(name), "Node %d", i);
  return b.check(true, 1, keyOf(i), name, NULL, text, now, ui, byName);
}
static bool chan(Bot& b, const char* text, uint32_t now, const SF32UIPrefs& ui, const char* chan_name = "Public") {
  return b.check(true, 1, NULL, NULL, chan_name, text, now, ui, byName);
}
// the reply goes when due (ok: it went)
static bool sendWhenDue(Bot& b, uint32_t now, bool ok = true) {
  char line[48];
  if (!b.due(now + BOT_REPLY_DELAY_MS, true)) return false;
  b.sent(ok, now + BOT_REPLY_DELAY_MS, line, sizeof(line));
  return true;
}

TEST(bot_constants) {
  CHECK_EQ(BOT_DAY_MS, 86400000u);
  CHECK_EQ(BOT_REPLY_DELAY_MS, 3000u);
  CHECK_EQ(BOT_KEY_SIZE, 32);
  CHECK_EQ(BOT_SEEN, 16);
  const uint8_t mx[] = {5, 10, 20, 50}, rep[] = {12, 24, 168}, gap[] = {1, 5, 15};
  CHECK_EQ(sizeof(BOT_MAX_DAY), 4u);
  CHECK_EQ(sizeof(BOT_REPEAT_H), 3u);
  CHECK_EQ(sizeof(BOT_GAP_MIN), 3u);
  CHECK(memcmp(BOT_MAX_DAY, mx, 4) == 0);
  CHECK(memcmp(BOT_REPEAT_H, rep, 3) == 0);
  CHECK(memcmp(BOT_GAP_MIN, gap, 3) == 0);
  // what goes out, exactly
  CHECK_STR(BOT_DM_TEXT, "Auto-reply: your node sends 1-byte path hashes. Please switch to 2-byte (path hash mode in your settings; update firmware if it isn't there).");
  CHECK_STR(BOT_CHAN_TEXT, "auto-reply: you're on 1-byte path hashes, please switch to 2-byte.");
  char t[161];
  Bot::channelText(t, sizeof(t), "Ann");
  CHECK_STR(t, "@[Ann] auto-reply: you're on 1-byte path hashes, please switch to 2-byte.");
  Bot::channelText(t, 12, "Ann");
  CHECK_STR(t, "@[Ann] auto");
  // the defaults: 20 a day, once a day per sender, a minute apart; off; DMs on; channels by DM
  SF32UIPrefs p;
  CHECK_EQ(p.bot_on, 0);
  CHECK_EQ(BOT_MAX_DAY[p.bot_max], 20);
  CHECK_EQ(BOT_REPEAT_H[p.bot_repeat], 24);
  CHECK_EQ(BOT_GAP_MIN[p.bot_gap], 1);
  // a fresh bot
  Bot b;
  CHECK(!b.reply().pending);
  CHECK_EQ(b.count(), 0);
  CHECK_STR(b.lastName(), "");
  CHECK_EQ(b.lastHeard(), -2);
  CHECK(!b.logPending());
  CHECK_EQ(b.dayStart(), 0u);
}

TEST(bot_key_and_automatic) {
  CHECK_EQ(Bot::key((const uint8_t*)"", 0), 2166136261u);
  CHECK_EQ(Bot::key((const uint8_t*)"a", 1), 0xE40C292Cu);
  CHECK_EQ(Bot::key((const uint8_t*)"Ann", 3), 0x77B5F6B8u);
  CHECK(Bot::looksAutomatic("Auto-reply: busy"));
  CHECK(Bot::looksAutomatic("auto-reply"));
  CHECK(Bot::looksAutomatic("hello Auto-reply there"));
  CHECK(Bot::looksAutomatic("AAuto-reply"));
  CHECK(!Bot::looksAutomatic("uto-reply at the start"));  // (nothing before it)
  CHECK(!Bot::looksAutomatic("xuto-reply"));
  CHECK(!Bot::looksAutomatic("AUTO-REPLY"));
  CHECK(!Bot::looksAutomatic("hi"));
  CHECK(!Bot::looksAutomatic(""));
  // every "uto-reply" looked at (2026-12-20: only the first was)
  CHECK(Bot::looksAutomatic("xuto-reply and Auto-reply"));
  CHECK(Bot::looksAutomatic("OtherBot: Pluto-reply. Auto-reply: busy"));
  CHECK(Bot::looksAutomatic("uto-reply auto-reply"));
  CHECK(!Bot::looksAutomatic("Pluto-reply, xuto-reply, uto-reply"));
}

// never in an emergency (2026-12-20): no reply in a channel named for them or the SOS channel,
// none to an SOS or anything that says "emergency", in a channel or a DM
TEST(bot_never_in_emergencies) {
  memset(g_contact_key, 0x77, sizeof(g_contact_key));
  for (uint8_t mode = 1; mode <= 2; mode++) {  // (a DM to the sender; in the channel)
    SF32UIPrefs ui = prefs(1, mode, 3, 0, 0);
    const char* chans[] = {"#emergency", "Emergency", "#EMERGENCY-north", "county emergency net"};
    for (const char* c : chans) { Bot b; CHECK(!chan(b, "Ann: hi there", 1000, ui, c)); CHECK(!b.reply().pending); }
    const char* texts[] = {"Ann: SOS need help", "Ann: sos", "Ann:   Sos at the trailhead", "Ann: car off the road, SOS! help",
                           "Ann: this is an emergency", "Ann: EMERGENCY", "Ann: emergency services on the way", "Ann: SOS"};
    for (const char* t : texts) { Bot b; CHECK(!chan(b, t, 1000, ui, "Public")); CHECK(!b.reply().pending); }
    {  // the channel Settings > SOS sends to, whatever its name
      Bot b;
      CHECK(!b.check(true, 1, NULL, NULL, "#hiking", "Ann: hi there", 1000, ui, byName, true));
      CHECK(chan(b, "Ann: hi there", 1000, ui, "#hiking"));
    }
    {  // a sender named "Emergency...": also left alone (it says so)
      Bot b;
      CHECK(!chan(b, "EmergencyMgmt: hi", 1000, ui, "Public"));
    }
    {  // not an SOS: "sos" inside a word later, or "so s..."
      Bot b;
      CHECK(chan(b, "Ann: so sorry about that", 1000, ui, "Public"));
      Bot c;
      CHECK(chan(c, "Ann: lasso SOSA", 1000, ui, "Public"));
    }
  }
  SF32UIPrefs ui = prefs(1, 2, 3, 0, 0);
  const char* dms[] = {"SOS need help", "  sos", "help SOS! now", "emergency", "is this an Emergency?"};
  for (const char* t : dms) { Bot b; CHECK(!dm(b, 1, t, 1000, ui)); CHECK(!b.reply().pending); }
  Bot b;
  CHECK(dm(b, 1, "hello", 1000, ui));
  // nothing counted or remembered for the ones left alone: the next ordinary one still gets its reply
  Bot c;
  CHECK(!dm(c, 1, "SOS", 1000, ui));
  CHECK(dm(c, 1, "hi", 1001, ui));
}

TEST(bot_which_messages) {
  SF32UIPrefs ui = prefs(1, 2, 2, 1, 0);
  memset(g_contact_key, 0x77, sizeof(g_contact_key));
  {  // only floods with 1-byte hashes
    Bot b;
    CHECK(!b.check(false, 1, keyOf(1), "Ann", NULL, "hi", 1000, ui, byName));
    CHECK(!b.check(true, 2, keyOf(1), "Ann", NULL, "hi", 1000, ui, byName));
    CHECK(!b.check(true, 3, keyOf(1), "Ann", NULL, "hi", 1000, ui, byName));
    CHECK(!b.check(true, 0, keyOf(1), "Ann", NULL, "hi", 1000, ui, byName));
    CHECK(!b.reply().pending);
    CHECK(b.check(true, 1, keyOf(1), "Ann", NULL, "hi", 1000, ui, byName));
    const BotReply& r = b.reply();
    CHECK(r.pending);
    CHECK(!r.in_channel);
    CHECK_EQ(r.due, 4000u);
    CHECK(memcmp(r.pub_key, keyOf(1), BOT_KEY_SIZE) == 0);
    CHECK_STR(r.name, "Ann");
    // one at a time
    CHECK(!b.check(true, 1, keyOf(2), "Bob", NULL, "hi", 1001, ui, byName));
  }
  {  // DMs: only with To DMs on; a long name cut to 31
    Bot b;
    SF32UIPrefs off = prefs(0, 2, 2, 1, 0);
    CHECK(!b.check(true, 1, keyOf(1), "Ann", NULL, "hi", 1000, off, byName));
    CHECK(b.check(true, 1, keyOf(1), "A name that is longer than thirty-one", NULL, "hi", 1000, ui, byName));
    CHECK_STR(b.reply().name, "A name that is longer than thir");
    // an auto-reply isn't answered
    Bot c;
    CHECK(!c.check(true, 1, keyOf(1), "Ann", NULL, "Auto-reply: away", 1000, ui, byName));
    CHECK(!c.reply().pending);
  }
  {  // channels: off, no channel, no "name: ", a name too long
    Bot b;
    SF32UIPrefs off = prefs(1, 0, 2, 1, 0);
    CHECK(!chan(b, "Ann: hi", 1000, off));
    CHECK(!chan(b, "Ann: hi", 1000, ui, NULL));
    CHECK(!chan(b, "Ann hi", 1000, ui));
    CHECK(!chan(b, ": hi", 1000, ui));
    CHECK(!chan(b, "Ann:hi", 1000, ui));
    char t[80];
    snprintf(t, sizeof(t), "%s: hi", "A name of exactly thirty-two ch.");  // 32: too long
    CHECK_EQ(strlen("A name of exactly thirty-two ch."), 32u);
    CHECK(!chan(b, t, 1000, ui));
    snprintf(t, sizeof(t), "%s: hi", "A name of exactly thirty-one ch");  // 31: fits
    CHECK(chan(b, t, 1000, ui));
    CHECK_STR(b.reply().name, "A name of exactly thirty-one ch");
    CHECK(b.reply().in_channel);
    CHECK_STR(b.reply().chan_name, "Public");
    // (the first ": " ends the name; the body is after it)
    Bot c;
    CHECK(!chan(c, "Ann: Bob: Auto-reply", 1000, ui));
    Bot d;  // (only the body is checked, not the sender's name)
    CHECK(chan(d, "Auto-reply Bot: hi", 1000, ui));
    CHECK_STR(d.reply().name, "Auto-reply Bot");
    CHECK(chan(c, "Ann: see: you", 1000, ui));
    CHECK_STR(c.reply().name, "Ann");
  }
  {  // the name as quoted back: no brackets or control characters; a long channel name cut to 23
    Bot b;
    CHECK(chan(b, "A[n]n\x01x\x1F\x7F: hi", 1000, ui, "A channel name that is very long"));
    CHECK_STR(b.reply().name, "A_n_n_x_\x7F");  // (0x7F isn't below 0x20: kept)
    CHECK_STR(b.reply().chan_name, "A channel name that is ");
    char t[161];
    Bot::channelText(t, sizeof(t), b.reply().name);
    CHECK(strncmp(t, "@[A_n_n_x_\x7F] ", 13) == 0);
  }
  {  // channel replies by DM: only to a contact named exactly so (asked with the quoted-back name)
    SF32UIPrefs bydm = prefs(1, 1, 2, 1, 0);
    Bot b;
    g_by_name_calls = 0;
    CHECK(!chan(b, "Annie: hi", 1000, bydm));
    CHECK_EQ(g_by_name_calls, 1);
    CHECK_STR(g_by_name_asked, "Annie");
    CHECK(chan(b, "Ann: hi", 1000, bydm));
    CHECK(!b.reply().in_channel);
    CHECK(memcmp(b.reply().pub_key, g_contact_key, BOT_KEY_SIZE) == 0);
    CHECK_STR(b.reply().chan_name, "");
    // an auto-reply: the contact is looked up first, then it's refused
    Bot c;
    g_by_name_calls = 0;
    CHECK(!chan(c, "Ann: auto-reply", 1000, bydm));
    CHECK_EQ(g_by_name_calls, 1);
    // channel replies in the channel never ask
    Bot d;
    g_by_name_calls = 0;
    CHECK(chan(d, "Ann: hi", 1000, ui));
    CHECK_EQ(g_by_name_calls, 0);
  }
  {  // a DM wins over a channel given with it
    Bot b;
    CHECK(b.check(true, 1, keyOf(3), "Cy", "Public", "hi", 1000, ui, byName));
    CHECK(!b.reply().in_channel);
    CHECK_STR(b.reply().name, "Cy");
  }
}

TEST(bot_due) {
  SF32UIPrefs ui = prefs(1, 2, 2, 1, 0);
  Bot b;
  CHECK(!b.due(5000, true));  // nothing waiting
  CHECK(b.check(true, 1, keyOf(1), "Ann", NULL, "hi", 1000, ui, byName));
  CHECK(!b.due(3999, true));
  CHECK(b.reply().pending);
  CHECK(b.due(4000, true));
  CHECK(!b.reply().pending);
  CHECK(!b.due(4001, true));  // taken
  // turned off while waiting: taken, not sent
  Bot c;
  CHECK(c.check(true, 1, keyOf(1), "Ann", NULL, "hi", 1000, ui, byName));
  CHECK(!c.due(4000, false));
  CHECK(!c.reply().pending);
  // across millis()' wrap
  Bot d;
  CHECK(d.check(true, 1, keyOf(1), "Ann", NULL, "hi", 0xFFFFFA00u, ui, byName));
  CHECK_EQ(d.reply().due, 0x5B8u);  // (wrapped)
  CHECK(!d.due(0xFFFFFFFFu, true));
  CHECK(!d.due(0x5B7u, true));
  CHECK(d.due(0x5B8u, true));
}

TEST(bot_sent_and_logged) {
  SF32UIPrefs ui = prefs(1, 2, 2, 1, 0);
  char line[48];
  {  // a DM that went
    Bot b;
    CHECK(b.check(true, 1, keyOf(1), "Ann", NULL, "hi", 1000, ui, byName));
    CHECK(b.due(4000, true));
    CHECK(b.sent(true, 4100, line, sizeof(line)));
    CHECK_STR(line, "Bot replied: Ann (DM)");
    CHECK_EQ(b.count(), 1);
    CHECK_STR(b.lastName(), "Ann");
    CHECK_EQ(b.lastHeard(), -2);
    CHECK_EQ(b.lastSent(), 4100u);
    CHECK_EQ(b.dayStart(), 4101u);  // (| 1: 0 means none)
    CHECK_EQ(b.dayCount(), 1);
    CHECK(!b.logPending());
  }
  {  // one that didn't: counted against the limits, not as sent
    Bot b;
    CHECK(b.check(true, 1, keyOf(1), "Ann", NULL, "hi", 1000, ui, byName));
    CHECK(b.due(4000, true));
    CHECK(b.sent(false, 4001, line, sizeof(line)));
    CHECK_STR(line, "Bot failed: Ann");
    CHECK_EQ(b.count(), 0);
    CHECK_STR(b.lastName(), "");
    CHECK_EQ(b.lastHeard(), -2);
    CHECK_EQ(b.lastSent(), 4001u);
    CHECK_EQ(b.dayStart(), 4001u);
    CHECK_EQ(b.dayCount(), 1);
    // a failed channel reply: the same line, no " (DM)"
    Bot c;
    CHECK(chan(c, "Bob: hi", 1000, ui));
    CHECK(c.due(4000, true));
    CHECK(c.sent(false, 4000, line, sizeof(line)));
    CHECK_STR(line, "Bot failed: Bob");
    CHECK(!c.logPending());
  }
  {  // a channel reply that went: logged once its repeats are known
    Bot b;
    CHECK(chan(b, "Bob: hi", 1000, ui, "Hike"));
    CHECK(b.due(4000, true));
    strcpy(line, "untouched");
    CHECK(!b.sent(true, 4000, line, sizeof(line)));
    CHECK_STR(line, "untouched");
    CHECK(b.logPending());
    CHECK_EQ(b.lastHeard(), -1);
    CHECK_STR(b.logChannel(), "Hike");
    CHECK_EQ(b.count(), 1);
    CHECK_STR(b.lastName(), "Bob");
  }
  {  // the log line fits the given room
    Bot b;
    CHECK(b.check(true, 1, keyOf(1), "A name that is longer than thirty-one", NULL, "hi", 1000, ui, byName));
    CHECK(b.due(4000, true));
    char small[20];
    CHECK(b.sent(true, 4000, small, sizeof(small)));
    CHECK_STR(small, "Bot replied: A name");
  }
}

TEST(bot_echo_result) {
  SF32UIPrefs ui = prefs(1, 2, 2, 1, 0);
  char line[64];
  Bot b;
  CHECK(chan(b, "Bob: hi", 1000, ui, "Hike"));
  CHECK(b.due(4000, true));
  CHECK(!b.sent(true, 4000, line, sizeof(line)));
  // nothing yet: listening for 2 minutes after it went
  CHECK_EQ(b.echoResult(false, 0, 0, 4000 + 119999, line, sizeof(line)), Bot::LISTENING);
  CHECK(b.logPending());
  CHECK_EQ(b.echoResult(false, 0, 0, 4000 + 120000, line, sizeof(line)), Bot::NOT_FOLLOWED);
  CHECK_STR(line, "Bot replied: Bob in Hike");
  CHECK(!b.logPending());
  CHECK_EQ(b.lastHeard(), -2);
  // its repeats: heard, resent but not heard, not heard
  const struct { uint8_t heard, tries; const char* line; } CASES[] = {
    {2, 0, "Bot (heard 2x): Bob in Hike"},
    {1, 3, "Bot (heard 1x): Bob in Hike"},
    {0, 2, "Bot (not heard, resent 2x): Bob in Hike"},
    {0, 1, "Bot (not heard, resent 1x): Bob in Hike"},
    {0, 0, "Bot (not heard): Bob in Hike"},
  };
  for (auto& c : CASES) {
    Bot e;
    CHECK(chan(e, "Bob: hi", 1000, ui, "Hike"));
    CHECK(e.due(4000, true));
    e.sent(true, 4000, line, sizeof(line));
    CHECK_EQ(e.echoResult(true, c.heard, c.tries, 4001, line, sizeof(line)), Bot::HEARD);
    CHECK_STR(line, c.line);
    CHECK_EQ(e.lastHeard(), c.heard);
    CHECK(!e.logPending());
  }
  // across the wrap
  Bot w;
  CHECK(chan(w, "Bob: hi", 0xFFFF0000u, ui, "Hike"));
  CHECK(w.due(0xFFFF0000u + 3000, true));
  w.sent(true, 0xFFFFFFF0u, line, sizeof(line));
  CHECK_EQ(w.echoResult(false, 0, 0, 0x10u, line, sizeof(line)), Bot::LISTENING);
  CHECK_EQ(w.echoResult(false, 0, 0, 0xFFFFFFF0u + 120000, line, sizeof(line)), Bot::NOT_FOLLOWED);
}

TEST(bot_log_line) {
  char out[64];
  Bot::logLine(out, sizeof(out), "Bot replied: ", "Bob", "Hike");
  CHECK_STR(out, "Bot replied: Bob in Hike");
  // the event log keeps 47: the name is shortened so the channel still shows
  Bot::logLine(out, sizeof(out), "Bot replied: ", "Abcdefghijklmnopqrstuvwxyz0123", "#a-channel");
  CHECK_STR(out, "Bot replied: Abcdefghijklmnopqrst in #a-channel");
  CHECK_EQ(strlen(out), 47u);
  // (a cut name doesn't end in a space)
  Bot::logLine(out, sizeof(out), "Bot replied: ", "A very long name of thirty-one", "#a-channel");
  CHECK_STR(out, "Bot replied: A very long name of in #a-channel");
  Bot::logLine(out, sizeof(out), "Bot replied: ", "A very long name of thirty-one", "#a-channel1");
  CHECK_STR(out, "Bot replied: A very long name of in #a-channel1");
  // not mid-character: "é" is two bytes
  Bot::logLine(out, sizeof(out), "Bot (heard 2x): ", "Caf\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9", "#trail");
  CHECK_EQ(47 - 16 - 4 - 6, 21);
  CHECK_STR(out, "Bot (heard 2x): Caf\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9 in #trail");
  // (room 21: "Ca" and 11 of them is 24 bytes; byte 21 is the second of one: cut before it)
  Bot::logLine(out, sizeof(out), "Bot (heard 2x): ", "Ca\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9", "#trail");
  CHECK_STR(out, "Bot (heard 2x): Ca\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9 in #trail");
  // (21 bytes: they fit)
  Bot::logLine(out, sizeof(out), "Bot (heard 2x): ", "Caf\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9", "#trail");
  CHECK_STR(out, "Bot (heard 2x): Caf\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9 in #trail");
  // at least 6 kept, however long the channel
  Bot::logLine(out, sizeof(out), "Bot (not heard, resent 2x): ", "Abcdefghij", "#a-long-channel-name");
  CHECK_STR(out, "Bot (not heard, resent 2x): Abcdef in #a-long-channel-name");
  Bot::logLine(out, 12, "Bot replied: ", "Bob", "Hike");
  CHECK_STR(out, "Bot replied");
}

TEST(bot_limits) {
  // the gap between any two replies: each setting, at its edge
  for (int g = 0; g < 3; g++) {
    SF32UIPrefs ui = prefs(1, 2, 3, 1, (uint8_t)g);
    uint32_t gap = BOT_GAP_MIN[g] * 60000u;
    Bot b;
    CHECK(dm(b, 1, "hi", 1000, ui));
    CHECK(sendWhenDue(b, 1000));  // went at 4000
    CHECK(!dm(b, 2, "hi", 4000 + gap - 1, ui));
    CHECK(dm(b, 2, "hi", 4000 + gap, ui));
    // a failed one counts too
    Bot c;
    CHECK(dm(c, 1, "hi", 1000, ui));
    CHECK(sendWhenDue(c, 1000, false));
    CHECK(!dm(c, 2, "hi", 4000 + gap - 1, ui));
    CHECK(dm(c, 2, "hi", 4000 + gap, ui));
  }
  // out-of-range settings wrap round the tables
  {
    SF32UIPrefs ui = prefs(1, 2, 4, 3, 4);  // = 5 a day, 12 h, 5 min
    Bot b;
    CHECK(dm(b, 1, "hi", 1000, ui));
    CHECK(sendWhenDue(b, 1000));
    CHECK(!dm(b, 2, "hi", 4000 + 300000 - 1, ui));
    CHECK(dm(b, 2, "hi", 4000 + 300000, ui));
  }
  // the daily cap: each setting; the next day, more
  for (int m = 0; m < 4; m++) {
    SF32UIPrefs ui = prefs(1, 2, (uint8_t)m, 0, 0);
    Bot b;
    uint32_t t = 1000;
    int sent = 0;
    for (int i = 0; i < 60; i++) {
      if (dm(b, i, "hi", t, ui)) { sendWhenDue(b, t); sent++; }
      t += 60000 + 3000;
    }
    CHECK_EQ(sent, BOT_MAX_DAY[m]);
    CHECK_EQ(b.dayCount(), BOT_MAX_DAY[m]);
    // the 24 h run from the first reply (it went at 4000: day start 4001)
    CHECK_EQ(b.dayStart(), 4001u);
    CHECK(!dm(b, 100, "hi", 4001 + BOT_DAY_MS - 1, ui));
    CHECK(dm(b, 100, "hi", 4001 + BOT_DAY_MS, ui));
    CHECK_EQ(b.dayStart(), 0u);  // (a new day: it starts with the next reply)
    sendWhenDue(b, 4001 + BOT_DAY_MS);
    CHECK_EQ(b.dayCount(), 1);
    CHECK_EQ(b.dayStart(), (4001 + BOT_DAY_MS + 3000) | 1);
  }
  // one sender: once in the Repeat time, each setting, at its edge (by key: the name may change)
  for (int r = 0; r < 3; r++) {
    SF32UIPrefs ui = prefs(1, 2, 3, (uint8_t)r, 0);
    uint32_t rep = BOT_REPEAT_H[r] * 3600000u;
    Bot b;
    CHECK(dm(b, 1, "hi", 1000, ui));
    sendWhenDue(b, 1000);
    CHECK(!dm(b, 1, "hi", 1000 + rep - 1, ui));
    CHECK(!b.check(true, 1, keyOf(1), "Renamed", NULL, "hi", 1000 + rep - 1, ui, byName));
    CHECK(dm(b, 1, "hi", 1000 + rep, ui));
  }
  // a channel sender: by name (any channel)
  {
    SF32UIPrefs ui = prefs(1, 2, 3, 0, 0);
    Bot b;
    CHECK(chan(b, "Bob: hi", 1000, ui, "Public"));
    sendWhenDue(b, 1000);
    CHECK(!chan(b, "Bob: hi", 1000 + 12 * 3600000u - 1, ui, "Hike"));
    CHECK(chan(b, "Bob: hi", 1000 + 12 * 3600000u, ui, "Hike"));
    // each name its own sender
    Bot c;
    CHECK(chan(c, "Bob: hi", 1000, ui));
    sendWhenDue(c, 1000);
    CHECK(chan(c, "Cy: hi", 64000, ui));
    CHECK_EQ(c.seen()[14].key, Bot::key((const uint8_t*)"Cy", 2));
  }
}

// whatever arrives, never more replies than the limits allow (a busy channel for days; 16
// senders: as many as it remembers, so none is forgotten and each keeps its Repeat time)
TEST(bot_never_more_often) {
  for (int setting = 0; setting < 36; setting++) {
    SF32UIPrefs ui = prefs(1, 2, (uint8_t)(setting % 4), (uint8_t)(setting / 4 % 3), (uint8_t)(setting / 12));
    uint32_t gap = BOT_GAP_MIN[ui.bot_gap] * 60000u, rep = BOT_REPEAT_H[ui.bot_repeat] * 3600000u;
    int max = BOT_MAX_DAY[ui.bot_max];
    Bot b;
    uint32_t t = 0xFFF00000u + setting;  // (across millis()' wrap)
    uint32_t sent_at[400];
    int n = 0;
    uint32_t last_by[40];
    bool any_by[40] = {};
    uint32_t rnd = 12345 + setting;
    char line[48];
    for (int i = 0; i < 200000 && n < 400; i++) {
      rnd = rnd * 1103515245u + 12345u;
      t += 1 + (rnd >> 16) % 1500;
      int who = (rnd >> 8) % 16;
      char text[48];
      snprintf(text, sizeof(text), "N%d: hi", who);
      if (b.check(true, 1, NULL, NULL, "Public", text, t, ui, byName)) {
        if (any_by[who]) CHECK((uint32_t)(t - last_by[who]) >= rep);
        any_by[who] = true;
        last_by[who] = t;
      }
      if (b.due(t, true)) {
        if (n > 0) CHECK((uint32_t)(t - sent_at[n - 1]) >= gap);
        sent_at[n++] = t;
        b.sent(true, t, line, sizeof(line));
        CHECK(b.dayCount() <= max);  // (its day: 24 h from the first reply)
      }
    }
    // so in any 24 h at most two of its days' worth (the end of one, the start of the next)
    for (int i = 0; i + 2 * max < n; i++) CHECK((uint32_t)(sent_at[i + 2 * max] - sent_at[i]) >= BOT_DAY_MS);
    CHECK(n > 0);
  }
}

TEST(bot_senders_kept) {
  SF32UIPrefs ui = prefs(1, 2, 3, 2, 0);  // 50 a day, 168 h, 1 min
  Bot b;
  uint32_t t = 1000;
  // 16 senders remembered; the 17th takes the oldest's place
  for (int i = 0; i < 16; i++) {
    CHECK(dm(b, i, "hi", t, ui));
    sendWhenDue(b, t);
    t += 61000 + 3000;
  }
  CHECK(!dm(b, 0, "hi", t, ui));
  CHECK(dm(b, 16, "hi", t, ui));
  sendWhenDue(b, t);
  t += 64000;
  CHECK(dm(b, 0, "hi", t, ui));  // (forgotten: replied to again)
  sendWhenDue(b, t);
  t += 64000;
  CHECK(!dm(b, 2, "hi", t, ui));  // (still remembered)
  // free places are taken from the end
  Bot c;
  CHECK(dm(c, 1, "hi", 1000, ui));
  CHECK_EQ(c.seen()[15].key, Bot::key(keyOf(1), BOT_KEY_SIZE));
  CHECK_EQ(c.seen()[15].at, 1000u);
  sendWhenDue(c, 1000);
  CHECK(dm(c, 2, "hi", 0x80000000u, ui));
  CHECK_EQ(c.seen()[14].at, 0x80000000u);
  // the oldest is the smallest time as a number (so just after millis()' wrap a new one looks
  // old), and of equal times the first found. Equal times: the clock reads the same again 2^32 ms
  // later (here at once: 5000 - 8000 is as long ago as that)
  Bot e;
  CHECK(dm(e, 1, "hi", 5000, ui));  // place 15
  sendWhenDue(e, 5000);
  CHECK(dm(e, 2, "hi", 5000, ui));  // place 14
  sendWhenDue(e, 5000);
  CHECK_EQ(e.seen()[15].at, 5000u);
  CHECK_EQ(e.seen()[14].at, 5000u);
  for (int i = 3; i < 17; i++) {  // places 13..0, later
    uint32_t at = 100000 + i * 64000;
    CHECK(dm(e, i, "hi", at, ui));
    sendWhenDue(e, at);
  }
  uint32_t at17 = 100000 + 17 * 64000;
  CHECK(dm(e, 17, "hi", at17, ui));
  CHECK_EQ(e.seen()[14].key, Bot::key(keyOf(17), BOT_KEY_SIZE));  // (the first of the two at 5000)
  CHECK_EQ(e.seen()[15].key, Bot::key(keyOf(1), BOT_KEY_SIZE));
  sendWhenDue(e, at17);
  CHECK(!dm(e, 1, "hi", at17 + 64000, ui));  // still remembered
  CHECK(dm(e, 2, "hi", at17 + 64000, ui));   // forgotten
  // just after millis()' wrap the newest sender has the smallest time, so it goes first
  Bot w;
  for (int i = 0; i < 15; i++) {  // places 15..1, before the wrap
    uint32_t at = 0xFF000000u + i * 64000;
    CHECK(dm(w, i, "hi", at, ui));
    sendWhenDue(w, at);
  }
  CHECK(dm(w, 15, "hi", 0x10, ui));  // place 0: the newest, just after the wrap
  sendWhenDue(w, 0x10);
  CHECK(dm(w, 16, "hi", 0x10 + 64000, ui));  // takes place 0 (15's)
  CHECK_EQ(w.seen()[0].key, Bot::key(keyOf(16), BOT_KEY_SIZE));
  sendWhenDue(w, 0x10 + 64000);
  CHECK(!dm(w, 0, "hi", 0x10 + 128000, ui));  // (the oldest is still remembered)
  CHECK(dm(w, 15, "hi", 0x10 + 128000, ui));  // (and 15, replied to minutes ago, gets another)
}

TEST(bot_more_cases) {
  SF32UIPrefs ui = prefs(1, 2, 3, 2, 0);
  char line[64];
  // a DM after a channel reply that was heard: its repeats aren't known (the page)
  Bot b;
  CHECK(chan(b, "Bob: hi", 1000, ui));
  CHECK(b.due(4000, true));
  b.sent(true, 4000, line, sizeof(line));
  CHECK_EQ(b.echoResult(true, 2, 0, 5000, line, sizeof(line)), Bot::HEARD);
  CHECK_EQ(b.lastHeard(), 2);
  CHECK(dm(b, 1, "hi", 70000, ui));
  CHECK(b.due(73000, true));
  CHECK(b.sent(true, 73000, line, sizeof(line)));
  CHECK_EQ(b.lastHeard(), -2);
  // a key whose FNV-1a is 0 is kept as 1 (0 marks a free place)
  const uint8_t zero[BOT_KEY_SIZE] = {0x18, 0x2D, 0x2B, 0x00, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F,
                                      0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x14};
  CHECK_EQ(Bot::key(zero, BOT_KEY_SIZE), 1u);
  Bot z;
  CHECK(z.check(true, 1, zero, "Zed", NULL, "hi", 1000, ui, byName));  // (its first: replied to)
  CHECK_EQ(z.seen()[15].key, 1u);
}
