// src/vesper/VesperCli: the Vesper app's commands. The settings' list is the protocol (pinned
// here), and the replies are what the app reads: these are the replies the code gave before the
// move (2026-12-19), for a test board.
#include "check.h"
#include "VesperCli.h"

#include <stdio.h>

// a board with every setting but "sleep", values 0..: for the golden replies
struct TestHost : public vesper::VesperCliHost {
  int values[vesper::VS_COUNT] = {};
  char texts[3][40] = {"Vesper-1", "", "#test"};
  char names[4][24] = {"Spammer", "", "Bot X", ""};
  bool keys[4] = {false, false, true, false};
  int nnames = 3;
  char words[4][24] = {"crypto", "win big", "", ""};
  int nwords = 2;
  const char* err = nullptr;
  char log[512] = "";
  void note(const char* s) { strncat(log, s, sizeof(log) - strlen(log) - 1); strncat(log, ";", sizeof(log) - strlen(log) - 1); }
  int ti(int id) const { return id == vesper::VS_NODE_NAME ? 0 : id == vesper::VS_BT_NAME ? 1 : 2; }
  bool shown(int id) const override { return id != vesper::VS_SLEEP; }
  int count(int id) const override {
    using namespace vesper;
    switch (id) {
      case VS_BRIGHTNESS: return 100;
      case VS_VOLUME: return 4;
      case VS_COLOR: return 9;
      case VS_NODE_NAME: return 31;
      case VS_SPAM_NAMES: return 50;
      case VS_SPAM_WORDS: return 30;
      case VS_NIGHT_FROM: return 24;
      case VS_NIGHT_LEVEL: return 5;
      default: return 2;
    }
  }
  void optLabel(int id, int k, char* out) const override {
    if (id == vesper::VS_NIGHT_FROM) { sprintf(out, "%d:00 hours of the night", k); return; }
    if (id == vesper::VS_NIGHT_LEVEL) {  // (39, 39, 39, 28, 5 long: "0|" and the first four make exactly 150)
      static const int LEN[] = {39, 39, 39, 28, 5};
      memset(out, 'a' + k, LEN[k]);
      out[LEN[k]] = 0;
      return;
    }
    sprintf(out, k ? "Option %d" : "Off", k);
  }
  int get(int id) const override {
    using namespace vesper;
    if (id == VS_SPAM_NAMES) return nnames;
    if (id == VS_SPAM_WORDS) return nwords;
    if (id == VS_NODE_NAME || id == VS_BT_NAME || id == VS_REGION) return (int)strlen(texts[ti(id)]);
    return values[id];
  }
  const char* text(int id) const override { return texts[ti(id)]; }
  void set(int id, int v) override { char b[32]; sprintf(b, "set %d %d", id, v); note(b); values[id] = v; }
  const char* setText(int id, const char* s, bool* changed) override {
    char b[64]; snprintf(b, sizeof b, "text %d [%s]", id, s); note(b);
    if (err) return err;
    if (strstr(s, "Bad")) return "Not allowed: [ ] \\ : , ? *";
    snprintf(texts[ti(id)], 40, "%s", s);
    *changed = true;
    return nullptr;
  }
  const char* listItem(int id, int k, bool* by_key) const override {
    if (id == vesper::VS_SPAM_NAMES) { *by_key = keys[k]; return names[k]; }
    *by_key = true;  // (only the names are shown by key, whatever the board says of the words)
    return words[k];
  }
  const char* listAdd(int id, const char* s) override {
    char b[64]; snprintf(b, sizeof b, "add %d [%s]", id, s); note(b);
    if (err) return err;
    if (id == vesper::VS_SPAM_NAMES) snprintf(names[nnames++], 24, "%s", s); else snprintf(words[nwords++], 24, "%s", s);
    return nullptr;
  }
  void listDel(int id, int k) override { char b[32]; sprintf(b, "del %d %d", id, k); note(b); if (id == vesper::VS_SPAM_NAMES) nnames--; else nwords--; }
  void changed() override { note("changed"); }
};

struct CliCase {
  const char* cmd;
  const char* reply;
  const char* log;  // what the board was asked to do
};
static const CliCase CLI_CASES[] = {
  {"info", "api=1 ver=1.5.0 board=Test n=48", ""},
  {"info ", "err vesper: info, key, opt, get, set, item, add, del", ""},
  {"key 0", "0|resend|Radio|Resend unheard|e|0|2", ""},
  {"key 15", "15|brightness|Display|Brightness|p|0|10-100", ""},
  {"key 45", "45|sleep|-", ""},
  {"key 47", "47|name|System|Node name|t|8|31", ""},
  {"key 48", "err no such setting", ""},
  {"key -1", "err no such setting", ""},
  {"key x", "err vesper: info, key, opt, get, set, item, add, del", ""},
  {"opt 9 0", "0|Off;Option 1;Option 2;Option 3", ""},
  {"opt 34 0", "0|0:00 hours of the night;1:00 hours of the night;2:00 hours of the night;3:00 hours of the night;4:00 hours of the night;5:00 hours of the night", ""},
  {"opt 34 5", "5|5:00 hours of the night;6:00 hours of the night;7:00 hours of the night;8:00 hours of the night;9:00 hours of the night;10:00 hours of the night", ""},
  {"opt 36 0", "0|aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa;bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb;ccccccccccccccccccccccccccccccccccccccc", ""},
  {"opt 36 1", "1|bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb;ccccccccccccccccccccccccccccccccccccccc;dddddddddddddddddddddddddddd;eeeee", ""},
  {"opt 35 0", "0|Off;Option 1", ""},
  {"opt 35 5", "5|", ""},
  {"opt 35 -1", "-1|;Off;Option 1", ""},
  {"opt 13 0", "err no options", ""},
  {"opt 47 0", "err no options", ""},
  {"opt 99 0", "err no options", ""},
  {"get volume", "0", ""},
  {"get name", "Vesper-1", ""},
  {"get region", "#test", ""},
  {"get sleep", "err no such setting", ""},
  {"get nope", "err no such setting", ""},
  {"get ", "err no such setting", ""},
  {"set volume 2", "ok 2", "set 9 2;changed;"},
  {"set volume 4", "err 0-3", ""},
  {"set volume -1", "err 0-3", ""},
  {"set volume x", "err not a number", ""},
  {"set volume 1 ", "err not a number", ""},
  {"set volume", "err set <key> <value>", ""},
  {"set event_sounds 1", "ok 1", "set 13 1;changed;"},
  {"set event_sounds 2", "err 0-1", ""},
  {"set brightness 10", "ok 10", "set 15 10;changed;"},
  {"set brightness 9", "err 10-100", ""},
  {"set brightness 100", "ok 100", "set 15 100;changed;"},
  {"set brightness 101", "err 10-100", ""},
  {"set color 8", "ok 8", "set 21 8;changed;"},
  {"set sleep 1", "err no such setting", ""},
  {"set name  New name  ", "ok  New name  ", "text 47 [ New name  ];changed;"},
  {"set name", "ok ", "text 47 [];changed;"},
  {"set bt_name ", "ok ", "text 5 [];changed;"},
  {"set region #club", "ok #club", "text 4 [#club];changed;"},
  {"set name Bad:name", "err Not allowed: [ ] \\ : , ? *", "text 47 [Bad:name];"},
  {"set bt_name Bad", "err Not allowed: [ ] \\ : , ? *", "text 5 [Bad];"},
  {"set spam_names x", "err a list: add, del", ""},
  {"item 7 0", "0|Spammer", ""},
  {"item 7 1", "1|?", ""},
  {"item 7 2", "2|Bot X (key)", ""},
  {"item 7 3", "err no such item", ""},
  {"item 8 1", "1|win big", ""},
  {"item 9 0", "err not a list", ""},
  {"item 7 -1", "err no such item", ""},
  {"add spam_names Junk Bot", "ok 4", "add 7 [Junk Bot];changed;"},
  {"add spam_words free money", "err The list is full", "add 8 [free money];"},
  {"add volume 1", "err not a list", ""},
  {"add spam_words", "err vesper: info, key, opt, get, set, item, add, del", ""},
  {"del spam_names 1", "ok 3", "del 7 1;changed;"},
  {"del spam_words 0", "ok 1", "del 8 0;changed;"},
  {"del spam_words 9", "err no such item", ""},
  {"del spam_names 2", "ok 2", "del 7 2;changed;"},
  {"del spam_names 2", "err no such item", ""},
  {"del spam_names 1x", "err no such item", ""},
  {"del spam_names -1", "err no such item", ""},
  {"del spam_words x", "err no such item", ""},
  {"del spam_names", "err vesper: info, key, opt, get, set, item, add, del", ""},
  {"nonsense", "err vesper: info, key, opt, get, set, item, add, del", ""},
  {"", "err vesper: info, key, opt, get, set, item, add, del", ""},
  {"keys 3", "err vesper: info, key, opt, get, set, item, add, del", ""},
};

TEST(vesper_cli_replies) {
  TestHost h;
  char reply[200];
  for (const CliCase& c : CLI_CASES) {
    if (strcmp(c.cmd, "add spam_words free money") == 0) h.err = "The list is full";
    if (strcmp(c.cmd, "add volume 1") == 0) h.err = nullptr;
    h.log[0] = 0;
    memset(reply, 0x55, sizeof(reply));
    CHECK(vesper::vesperCommand(h, c.cmd, reply, "1.5.0", "Test"));
    CHECK_STR(reply, c.reply);
    CHECK_STR(h.log, c.log);
  }
}

TEST(vesper_cli_table) {
  using namespace vesper;
  // the order is the protocol (the app asks "key <i>"): new settings go before VS_COUNT only
  // where the app copes; this pins it as it is
  CHECK_EQ(VS_COUNT, 48);
  CHECK_STR(VSETTINGS[VS_RESEND].key, "resend");
  CHECK_STR(VSETTINGS[VS_SPAM_NAMES].key, "spam_names");
  CHECK_STR(VSETTINGS[VS_BRIGHTNESS].key, "brightness");
  CHECK_STR(VSETTINGS[VS_SLEEP].key, "sleep");
  CHECK_STR(VSETTINGS[VS_NODE_NAME].key, "name");
  CHECK_EQ(VSETTINGS[VS_BRIGHTNESS].type, 'p');
  CHECK_EQ(VSETTINGS[VS_SPAM_WORDS].type, 'l');
  uint32_t hs = 2166136261u;
  for (int i = 0; i < VS_COUNT; i++) {
    const VSetting& s = VSETTINGS[i];
    const char* parts[3] = {s.key, s.group, s.label};
    for (const char* t : parts)
      for (const char* p = t; *p; p++) {
        hs ^= (unsigned char)*p;
        hs *= 16777619u;
      }
    hs ^= (unsigned char)s.type;
    hs *= 16777619u;
  }
  CHECK_EQ(hs, 0x941159FDu);  // (keys, groups, labels and types, in order; 2026-12-26: five labels in plainer words)
  // options listed in another order than stored
  CHECK_EQ(vsIndexOf(VS_VOLUME_ORDER, 4, 3), 2);  // Mid
  CHECK_EQ(vsIndexOf(VS_VOLUME_ORDER, 4, 2), 3);  // High
  CHECK_EQ(vsIndexOf(VS_BACKDROP_ORDER, 5, 4), 3);  // Petals
  CHECK_EQ(vsIndexOf(VS_BACKDROP_ORDER, 5, 3), 0);  // ("None": not listed)
  CHECK_STR(VS_VOLUME_NAMES[2], "Mid");
}

TEST(vesper_cli_text) {
  using namespace vesper;
  char out[12];
  CHECK(vsTrim(out, 10, "  Name  "));
  CHECK_STR(out, "Name");
  CHECK(vsTrim(out, 10, "two words "));
  CHECK_STR(out, "two words");
  CHECK(vsTrim(out, 4, "    "));
  CHECK_STR(out, "");
  CHECK(vsTrim(out, 4, "abcd"));
  CHECK(!vsTrim(out, 4, "abcde"));
  CHECK(vsTrim(out, 4, " abcd "));  // (the spaces don't count)
  CHECK_STR(vsTooLong(31), "Too long (31 bytes at most)");
}
