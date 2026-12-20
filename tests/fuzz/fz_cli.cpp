// VesperCli: arbitrary command strings against a host modelled on ui_vesper_cli.inc (real SpamFilter)
#include "common.h"
#include "VesperCli.h"
#include "SpamFilter.h"
#include "UiPrefs.h"
using namespace vesper;
static SpamFilter* g_sf;
struct Host : VesperCliHost {
  int values[VS_COUNT] = {};
  char node[32] = "Vesper-1", ble[25] = "", region[31] = "";
  bool shown(int id) const override { return id != VS_SLEEP; }
  int count(int id) const override {
    switch (id) {
      case VS_COLOR: return 9; case VS_STYLE: return 2; case VS_BACKDROP: return 5; case VS_BRIGHTNESS: return 100;
      case VS_TIMEOUT: return 5; case VS_RESUME: return (int)NUM_RESUME; case VS_ROTATION: return 5;
      case VS_NIGHT_FROM: case VS_NIGHT_UNTIL: return 24; case VS_NIGHT_LEVEL: return 4; case VS_VOLUME: return 4;
      case VS_ALERTS: return 3; case VS_TAPS: return 9; case VS_SND_THEME: return 4; case VS_SND_DIRECT: case VS_SND_CHANNEL: return 9;
      case VS_FACE: return 4; case VS_FORMAT: return 2; case VS_DST: return 3; case VS_LP_AUTO: return 4; case VS_BATT_SHOW: return 2;
      case VS_BATT_GRAPH: return 4; case VS_BATT_WARN: return 5; case VS_CHG_LIMIT: return 4; case VS_RESEND: return 4;
      case VS_ADV_NEARBY: return 5; case VS_ADV_MESH: return 4; case VS_ADV_HOLD: return 2;
      case VS_REGION: return 29; case VS_BT_NAME: return 24; case VS_NODE_NAME: return 31;
      case VS_SPAM_NAMES: return SPAM_BLOCKS; case VS_SPAM_WORDS: return SPAM_WORDS;
      default: return 2;
    }
  }
  void optLabel(int id, int k, char* out) const override {
    ORACLE(k >= 0 && k < count(id), "optLabel k in range");
    memset(out, 'a' + (k % 26), 39); out[30 + (id + k) % 10] = 0;  // the board's: up to 39
  }
  int get(int id) const override {
    if (id == VS_SPAM_NAMES) return g_sf->blockCount();
    if (id == VS_SPAM_WORDS) return g_sf->wordCount();
    if (id == VS_NODE_NAME) return strlen(node); if (id == VS_BT_NAME) return strlen(ble); if (id == VS_REGION) return strlen(region);
    return values[id];
  }
  const char* text(int id) const override { return id == VS_NODE_NAME ? node : id == VS_BT_NAME ? ble : region; }
  void set(int id, int v) override {
    ORACLE(id >= 0 && id < VS_COUNT, "set id");
    char t = VSETTINGS[id].type;
    ORACLE(t != 't' && t != 'l', "set on a text/list");
    if (t == 'e') ORACLE(v >= 0 && v < count(id), "set e in range");
    if (t == 'b') ORACLE(v == 0 || v == 1, "set b");
    if (t == 'p') ORACLE(v >= BRIGHTNESS_MIN_PCT && v <= 100, "set p");
    values[id] = v;
  }
  const char* setText(int id, const char* s, bool* changed) override {
    *changed = false;
    char* dst = id == VS_NODE_NAME ? node : id == VS_BT_NAME ? ble : region;
    size_t cap = id == VS_NODE_NAME ? 31 : id == VS_BT_NAME ? 24 : 30;
    char* nm = (char*)malloc(cap + 1);
    bool ok = vsTrim(nm, cap, s);
    if (ok) { memcpy(dst, nm, strlen(nm) + 1); *changed = true; }
    free(nm);
    return ok ? nullptr : vsTooLong((int)cap);
  }
  const char* listItem(int id, int k, bool* by_key) const override {
    ORACLE(k >= 0 && k < get(id), "listItem k");
    if (id == VS_SPAM_NAMES) { *by_key = g_sf->block(k).is_key; return g_sf->block(k).name; }
    return g_sf->word(k);
  }
  const char* listAdd(int id, const char* s) override {
    char t[SPAM_LEN];
    if (!vsTrim(t, SPAM_LEN - 1, s)) return vsTooLong(SPAM_LEN - 1);
    if (!t[0]) return "Empty";
    bool ok = id == VS_SPAM_NAMES ? g_sf->blockName(t) : g_sf->addWord(t);
    if (!ok) return "The list is full";
    return nullptr;
  }
  void listDel(int id, int k) override { ORACLE(k >= 0 && k < get(id), "listDel k"); if (id == VS_SPAM_NAMES) g_sf->unblock(k); else g_sf->removeWord(k); }
  void changed() override {}
};
static bool rd(void*, size_t) { return false; }
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
  FuzzedDataProvider f(d, n);
  SpamFilter sf; sf.begin(rd, nullptr); g_sf = &sf;
  Host h;
  static const char* pre[] = {"info", "key ", "item ", "add spam_names ", "add spam_words ", "del spam_names ", "del spam_words ", "opt ", "get ", "set ", "set name ", "set region ", "set bt_name ", "set brightness ", ""};
  while (f.remaining_bytes()) {
    std::string cmd = pre[f.ConsumeIntegralInRange<int>(0, 14)];
    cmd += cstr(f, 200);
    Str c(cmd);
    char* reply = (char*)malloc(163);  // MeshCore's reply_buf (166) less a 3-byte prefix
    memset(reply, 0, 163);
    vesperCommand(h, c.s, reply, "v1.5.0-dev-long-version-string", "T-Deck Plus");
    ORACLE(strlen(reply) < VS_REPLY_MAX, "reply within VS_REPLY_MAX");
    free(reply);
  }
  return 0;
}
