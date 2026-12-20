// tests/host: an in-memory board for MessageStore and MessageWaits (test_message_store.cpp,
// test_message_waits.cpp). Its filesystem works as LittleFS does here ("r" and "r+" need the file,
// "a" and "w" make it, "a" writes at the end, "w" empties it), logs every call and counts the opens
// (each one costs 15-45 ms on the boards: the store must not add any).
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "MessageStore.h"
#include "MessageWaits.h"

namespace msgtest {

struct MemHost : vesper::MessageStoreHost {
  std::map<std::string, std::vector<uint8_t>> files;
  std::set<std::string> dirs;
  std::string cur;
  int mode = 0;  // 1 r, 2 r+, 3 w, 4 a
  size_t pos = 0;
  bool is_open = false;
  int opens = 0, allocs = 0, writes = 0, reads = 0, two_open = 0;
  int fail_open = -1;   // the nth open from now fails (0: the next)
  int short_read = -1;  // the nth read from now gets half
  int short_write = -1;  // the nth write from now writes half (a full disk)
  int fail_alloc = 0;   // this many allocations fail
  uint32_t clock = 1000;
  std::string log;
  std::vector<void*> mem;

  ~MemHost() { for (void* p : mem) free(p); }
  bool exists(const char* p) override { log += std::string("exists ") + p + "\n"; return files.count(p) || dirs.count(p); }
  void mkdir(const char* p) override { log += std::string("mkdir ") + p + "\n"; dirs.insert(p); }
  void remove(const char* p) override { log += std::string("remove ") + p + "\n"; files.erase(p); }
  bool open(const char* p, const char* m) override {
    clock += 20;
    opens++;
    log += std::string("open ") + p + " " + m + "\n";
    if (fail_open >= 0 && fail_open-- == 0) return false;
    std::string path = p;
    int md = !strcmp(m, "r") ? 1 : !strcmp(m, "r+") ? 2 : !strcmp(m, "w") ? 3 : !strcmp(m, "a") ? 4 : 0;
    if (md == 0) return false;
    if ((md == 1 || md == 2) && !files.count(path)) return false;
    if (is_open) two_open++;
    if (md == 3) files[path].clear();
    if (md == 4) files[path];
    cur = path;
    mode = md;
    pos = 0;
    is_open = true;
    return true;
  }
  size_t size() override { return files[cur].size(); }
  bool seek(uint32_t p) override { log += "seek " + std::to_string(p) + "\n"; pos = p; return true; }
  size_t read(void* into, size_t len) override {
    reads++;
    std::vector<uint8_t>& v = files[cur];
    size_t k = (mode == 1 || mode == 2) && pos < v.size() ? (v.size() - pos < len ? v.size() - pos : len) : 0;
    if (short_read >= 0 && short_read-- == 0) k /= 2;
    if (k) memcpy(into, v.data() + pos, k);
    pos += k;
    return k;
  }
  size_t write(const void* from, size_t len) override {
    clock += 3;
    writes++;
    log += "write " + std::to_string(len) + "\n";
    std::vector<uint8_t>& v = files[cur];
    if (mode == 1) return 0;
    if (short_write >= 0 && short_write-- == 0) len /= 2;
    size_t at = mode == 4 ? v.size() : pos;
    if (at + len > v.size()) v.resize(at + len, 0);
    memcpy(v.data() + at, from, len);
    pos = at + len;
    return len;
  }
  void close() override { log += "close\n"; is_open = false; }
  void* alloc(size_t n) override {
    allocs++;
    log += "alloc " + std::to_string(n) + "\n";
    if (fail_alloc > 0) { fail_alloc--; return nullptr; }
    void* p = malloc(n);
    memset(p, 0xA5, n);
    mem.push_back(p);
    return p;
  }
  uint32_t nowMs() override { return clock; }

  int records(const std::string& p) { return files.count(p) ? (int)(files[p].size() / sizeof(vesper::ConvRec)) : -1; }
  vesper::ConvRec rec(const std::string& p, int i) {
    vesper::ConvRec r;
    memcpy(&r, files[p].data() + (size_t)i * sizeof(r), sizeof(r));
    return r;
  }
};

inline void key6(uint8_t* k, uint8_t a) { for (int i = 0; i < 6; i++) k[i] = (uint8_t)(a + i); }

inline vesper::ConvRec textRec(uint32_t ts, const char* text, uint8_t out = 0, const char* sender = "") {
  vesper::ConvRec r = {};
  r.ts = ts;
  r.out = out;
  snprintf(r.sender, sizeof(r.sender), "%s", sender);
  snprintf(r.text, sizeof(r.text), "%s", text);
  return r;
}

}  // namespace msgtest
