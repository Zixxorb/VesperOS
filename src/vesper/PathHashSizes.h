#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): which path-hash size each
// node uses (1, 2 or 3 bytes), learnt from its flood adverts and messages (and channel messages
// whose sender is a contact by name), and whether the bot nudged it: a sender writes its own
// setting into the top two bits of path_len. Known for sure when those bits say 2-3 bytes, or say
// 1 byte on an advert that came through repeaters; a direct (zero-hop) advert with them at 0 tells
// nothing. Shown on the nodes' Starlits (an aura) and cards, and as the mesh's health on the Bot
// page. Remembered in a tiny file (the board's /sf32_hsz: these bytes are its format): a count,
// then 5 bytes a node, the 64 heard most recently, the newest first.

#include <stddef.h>
#include <stdint.h>

namespace vesper {

constexpr int HSZ_MAX = 64;  // nodes remembered

class PathHashSizes {
public:
  typedef int (*ReadFn)(void* into, size_t len);  // the saved list: the bytes read (0: none)
  typedef void (*WriteFn)(const void* from, size_t len);

  // The board's file, given up front: the list is read the first time it's needed (from
  // begin() at boot, or from whichever call comes first), so nothing is lost if a mesh hook
  // comes before begin().
  constexpr PathHashSizes(ReadFn read, WriteFn write) : _read(read), _write(write) {}

  void begin() { load(); }  // at boot (not lazily from a mesh hook while the screen is off)
  // a node's path_len as heard; true if a node the bot nudged has just moved up from 1 byte
  bool note(const uint8_t* pub_key, uint8_t path_len);
  uint8_t get(const uint8_t* pub_key);  // its size (0: not known)
  void setNudged(const uint8_t* pub_key);  // the bot sent it a reminder (it sends 1-byte hashes)
  bool nudged(const uint8_t* pub_key);
  // the mesh's health, of the nodes known: on 2-3 bytes, on 1 byte, nudged by the bot
  void counts(int& multi, int& one, int& nudges);
  void save();  // (only if something changed)

  struct Entry { uint8_t key[4]; uint8_t v; };  // the start of its key; v: the size (1-3) in bits 0-1, bit 7 nudged
  struct Saved { uint8_t n; Entry e[HSZ_MAX]; };  // the file, byte for byte: n, then n entries (only those are written)
  static constexpr uint8_t SIZE = 0x03, NUDGED = 0x80;

private:
  Saved _d = {};
  bool _loaded = false, _dirty = false;
  ReadFn _read = nullptr;
  WriteFn _write = nullptr;
  int find(const uint8_t* k) const;
  int toFront(int at);
  int add(const uint8_t* k);
  void load();
};

static_assert(sizeof(PathHashSizes::Entry) == 5, "5 bytes a node in the saved list");
static_assert(sizeof(PathHashSizes::Saved) == 1 + 5 * HSZ_MAX, "the saved list's format: a count, then the entries");

}  // namespace vesper
