// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Today's finds (the Starlit page's bottom line): the counting is Vesper's logic
// (src/vesper/TodayFinds, with its tests); here, the board's side: the file it's kept in
// (/sf32_finds, saved with the pet at screen-off) and the local day number (findsToday).

#include "../vesper/TodayFinds.h"

#define FINDS_FILE "/sf32_finds"
static uint32_t findsToday();  // UITask.cpp: the local day number (uptime days while the time isn't known)

static int findsRead(void* into, size_t len) {
  File f = InternalFS.open(FINDS_FILE, "r");
  return f ? f.read((uint8_t*)into, len) : 0;
}
static void findsWrite(const void* from, size_t len) {
  File f = InternalFS.open(FINDS_FILE, "w", true);
  if (f) f.write((const uint8_t*)from, len);
}

static TodayFinds today_finds;  // (begin(): UITask::begin)
