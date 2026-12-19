#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): today's finds, what the
// radio found today (local calendar day), for the Starlit page's bottom line (and what the Signal
// page's finder and tester found). Counted in RAM from the mesh hooks; kept in a tiny file (the
// board's /sf32_finds: these bytes are its format), saved with the pet at screen-off, so a reboot
// doesn't lose the day.

#include <stddef.h>
#include <stdint.h>

namespace vesper {

constexpr uint32_t FINDS_MAGIC_V3 = 0x33444E46;  // "FND3"
constexpr uint32_t FINDS_MAGIC = 0x34444E46;     // "FND4": + Starlits met

// StrHelper::strncpy's way (MeshCore): at most buf_sz - 1 characters, always ended
void copyName(char* dest, const char* src, size_t buf_sz);

class TodayFinds {
public:
  typedef int (*ReadFn)(void* into, size_t len);  // the saved record: the bytes read (0: none)
  typedef void (*WriteFn)(const void* from, size_t len);
  // today's local day number; while the time isn't known: 0x80000000 | days since boot
  typedef uint32_t (*DayFn)();

  void begin(ReadFn read, WriteFn write, DayFn today);  // at boot (reads the saved record)

  void packets(uint32_t n);
  void advert(bool is_new);
  void hops(uint8_t h, const char* name);  // a flood packet's hop count, and who sent it if known
  // the signal tools (Signal page): the finder's strongest reply today, the tester's best link
  void finder(const char* name, int rssi);
  void link(const char* name, float db);
  void met(const char* name);       // a nearby Vesper's Starlit came to visit
  void upgraded(const char* name);  // a node the bot nudged moved up from 1-byte path hashes
  // its k-th find as a line (k from 0); false: no more
  bool line(int k, char* out, int n);
  void save();  // (only if something changed)

  struct F { uint32_t magic, day, packets; uint16_t adverts, new_nodes; uint8_t far_hops, link_set; int8_t find_rssi; uint8_t pad; int16_t link_q4, pad2;
             char far_name[24], find_name[24], link_name[24], up_name[24];
             uint8_t met_n, pad3[3]; char met_name[16]; };  // the file, byte for byte (FND3 ended at up_name)
  static const int F_V3_SIZE = 4 * 3 + 2 * 2 + 4 + 2 * 2 + 24 * 4;

private:
  F _f = {};
  bool _loaded = false, _dirty = false;
  ReadFn _read = nullptr;
  WriteFn _write = nullptr;
  DayFn _today = nullptr;
  void roll();
  void load();
};

static_assert(offsetof(TodayFinds::F, met_n) == TodayFinds::F_V3_SIZE && TodayFinds::F_V3_SIZE == 120, "FND3 records end where met_n starts");
static_assert(sizeof(TodayFinds::F) == 140, "the saved record's format");

}  // namespace vesper
