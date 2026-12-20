// MessageStore: a corrupt /vm/index + conversation files from the input, then operations
#include "common.h"
#include "fz_fakes.h"
using namespace vesper;
using fzt::MemHost;
static void keyOf(uint8_t* k, uint8_t a) { for (int i = 0; i < 6; i++) k[i] = (uint8_t)(a + i); }
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
  FuzzedDataProvider f(d, n);
  MemHost fs;
  bool consistent = f.ConsumeBool();
  int mode = f.ConsumeIntegralInRange<int>(0, 2);  // 0 none, 1 raw index bytes, 2 structured
  Conv idx[CONV_MAX]; memset(idx, 0, sizeof idx);
  if (mode == 1) {
    std::vector<uint8_t> v = f.ConsumeBytes<uint8_t>(sizeof idx);
    if (f.ConsumeBool()) v.resize(sizeof idx);
    fs.files[MSG_INDEX] = v;
    if (v.size() == sizeof idx) memcpy(idx, v.data(), sizeof idx);
  } else if (mode == 2) {
    int nconv = f.ConsumeIntegralInRange<int>(0, CONV_MAX);
    for (int i = 0; i < nconv; i++) {
      Conv& c = idx[f.ConsumeIntegralInRange<int>(0, CONV_MAX - 1)];
      c.used = f.ConsumeBool() ? 1 : f.ConsumeIntegral<uint8_t>();
      c.chan = f.ConsumeIntegralInRange<uint8_t>(0, 2);
      keyOf(c.key, f.ConsumeIntegralInRange<uint8_t>(0, 15));
      std::string t = f.ConsumeRandomLengthString(31); memcpy(c.title, t.data(), t.size());
      c.last_ts = f.ConsumeIntegral<uint32_t>();
      c.count = f.ConsumeBool() ? f.ConsumeIntegralInRange<uint16_t>(0, 130) : f.ConsumeIntegral<uint16_t>();
      c.unread = f.ConsumeIntegral<uint8_t>();
    }
    fs.files[MSG_INDEX].assign((uint8_t*)idx, (uint8_t*)idx + sizeof idx);
  }
  // conversation files
  if (consistent) {  // (a consistent index: no two pointing at one file, flags as written)
    for (int i = 0; i < CONV_MAX; i++) {
      if (idx[i].used && (idx[i].used != 1 || idx[i].chan > 1)) consistent = false;
      for (int j = 0; j < i; j++) if (idx[i].used && idx[j].used && idx[i].chan == idx[j].chan && !memcmp(idx[i].key, idx[j].key, 6)) consistent = false;
    }
  }
  for (int i = 0; i < CONV_MAX; i++) {
    if (!idx[i].used) continue;
    char p[24]; MessageStore::path(idx[i], p, sizeof p);
    if (consistent) {
      std::vector<uint8_t> v((size_t)idx[i].count * sizeof(ConvRec) <= 200 * sizeof(ConvRec) ? (size_t)idx[i].count * sizeof(ConvRec) : 0);
      for (size_t k = 0; k < v.size(); k += sizeof(ConvRec)) { ConvRec r = {}; r.ts = k; snprintf(r.text, sizeof r.text, "m%u", (unsigned)(k / sizeof(ConvRec))); memcpy(&v[k], &r, sizeof r); }
      if (v.size() == (size_t)idx[i].count * sizeof(ConvRec)) fs.files[p] = v; else consistent = false;
    } else if (f.ConsumeBool()) {
      fs.files[p] = f.ConsumeBytes<uint8_t>(f.ConsumeIntegralInRange<size_t>(0, 130 * sizeof(ConvRec)));
    }
  }
  if (!consistent) { fs.fail_open = -1; }
  MessageStore st(&fs);
  st.load();
  int ops = 0;
  while (f.remaining_bytes() && ops++ < 300) {
    int used[CONV_MAX]; int nu = st.order(used, CONV_MAX);
    int ci = nu ? used[f.ConsumeIntegralInRange<int>(0, nu - 1)] : -1;
    int op = f.ConsumeIntegralInRange<int>(0, 13);
    if (getenv("FZ_TRACE")) fprintf(stderr, "op %d ci %d (mode %d consistent %d)\n", op, ci, mode, consistent);
    switch (op) {
      case 0: { uint8_t k[6]; keyOf(k, f.ConsumeIntegralInRange<uint8_t>(0, 20)); std::string t = cstr(f, 40); st.find(f.ConsumeBool(), k, t.c_str(), f.ConsumeBool()); st.takeEvicted(); break; }
      case 1: if (ci >= 0) {
        int reps = f.ConsumeIntegralInRange<int>(1, 40);
        for (int r = 0; r < reps; r++) {
          ConvRec rec = {}; rec.ts = f.ConsumeIntegral<uint32_t>(); rec.out = f.ConsumeIntegralInRange<uint8_t>(0, 2);
          std::string s = cstr(f, 23); memcpy(rec.sender, s.data(), s.size());
          std::string t = cstr(f, 160); memcpy(rec.text, t.data(), t.size());
          int before = st.convs()[ci].count;
          int recno = st.append(ci, rec);
          int sci, drop; st.takeShift(sci, drop);
          if (recno >= 32768) { static bool once; if (!once) { once = true; fprintf(stderr, "NOTE recno %d >= 32768\n", recno); } }
          if (consistent && recno >= 0) {
            ConvRec back; ORACLE(st.read(ci, recno, back), "appended record readable");
            ORACLE(back.ts == rec.ts && strcmp(back.text, rec.text) == 0, "recno points at the appended record");
          }
          (void)before;
        }
      } break;
      case 2: if (ci >= 0) { ConvRec r; int c = st.convs()[ci].count; st.read(ci, f.ConsumeIntegralInRange<int>(0, c ? c : 1), r); } break;
      case 3: if (ci >= 0 && st.convs()[ci].count > 0) { ConvRec r = {}; int c = st.convs()[ci].count; st.write(ci, f.ConsumeIntegralInRange<int>(0, c ? c - 1 : 0), r); } break;
      case 4: if (ci >= 0) { ConvCache* k = st.loadCache(ci); if (k) ORACLE(k->n <= CONV_CACHE, "cache n"); } break;
      case 5: if (ci >= 0) { int shown = f.ConsumeIntegralInRange<int>(0, 100); ConvRec* into = (ConvRec*)malloc(sizeof(ConvRec) * (shown ? shown : 1)); int k = st.readNewest(ci, shown, into); ORACLE(k <= shown, "readNewest"); free(into); } break;
      case 6: { int o[CONV_MAX]; st.newest(o, f.ConsumeIntegralInRange<int>(0, CONV_MAX)); break; }
      case 7: { std::string t = cstr(f, 32); st.findTitle(t.c_str(), f.ConsumeBool()); break; }
      case 8: st.bytes(); break;
      case 9: if (ci >= 0) { if (f.ConsumeBool()) st.countUnread(ci); else st.markRead(ci); } else st.markAllRead(); break;
      case 10: if (ci >= 0) st.dropEmpty(ci); break;
      case 11: st.save(); break;
      case 12: st.preload(); break;
      case 13: fs.clock += f.ConsumeIntegral<uint16_t>(); break;
    }
    if (consistent && st.convs()) {
      for (int i = 0; i < CONV_MAX; i++) {
        const Conv& c = st.convs()[i];
        if (!c.used) continue;
        char p[24]; MessageStore::path(c, p, sizeof p);
        int recs = fs.records(p);
        if (recs < 0) recs = 0;
        if (recs != c.count) fprintf(stderr, "conv %d: count %d, file %d records\n", i, c.count, recs);
        ORACLE(recs == c.count, "index count drifted from the file");
      }
    }
  }
  return 0;
}
