// src/vesper/Sounds: the sound choices' file, and changes that count once they've held.
#include "check.h"

#include <initializer_list>
#include "Sounds.h"

using namespace vesper;

static uint8_t g_file[16];
static int g_len = -1;  // (-1: no file)
static int fileRead(void* into, size_t len) {
  if (g_len < 0) return 0;
  int n = g_len < (int)len ? g_len : (int)len;
  memcpy(into, g_file, n);
  return n;
}
static void fileWrite(const void* from, size_t len) {
  memcpy(g_file, from, len);
  g_len = (int)len;
}

TEST(sound_prefs_file) {
  SoundPrefs p;
  CHECK_EQ(p.theme, 0);
  CHECK_EQ(p.events, 1);
  // no file: as they were
  g_len = -1;
  p.theme = 2;
  SoundPrefsFile::load(p, fileRead, 4, 10);
  CHECK_EQ(p.theme, 2);
  // saved and read back: 8 bytes, "FSND" then the four
  SoundPrefs s;
  s.theme = 3;
  s.direct = 10;
  s.channel = 4;
  s.events = 0;
  SoundPrefsFile::save(s, fileWrite);
  CHECK_EQ(g_len, 8);
  CHECK(memcmp(g_file, "FSND", 4) == 0);
  CHECK_EQ(g_file[4], 3);
  CHECK_EQ(g_file[5], 10);
  CHECK_EQ(g_file[6], 4);
  CHECK_EQ(g_file[7], 0);
  SoundPrefs r;
  SoundPrefsFile::load(r, fileRead, 4, 10);
  CHECK_EQ(r.theme, 3);
  CHECK_EQ(r.direct, 10);  // (a chime number: up to and with the last)
  CHECK_EQ(r.channel, 4);
  CHECK_EQ(r.events, 0);
  g_file[5] = 0;
  g_file[6] = 10;
  SoundPrefsFile::load(r, fileRead, 4, 10);
  CHECK_EQ(r.direct, 0);
  CHECK_EQ(r.channel, 10);
  // past what this board has: the theme's own
  g_file[4] = 4;
  g_file[5] = 11;
  g_file[6] = 200;
  g_file[7] = 7;  // (any non-zero: on)
  SoundPrefsFile::load(r, fileRead, 4, 10);
  CHECK_EQ(r.theme, 0);
  CHECK_EQ(r.direct, 0);
  CHECK_EQ(r.channel, 0);
  CHECK_EQ(r.events, 1);
  // not ours, or short: as they were
  SoundPrefs k;
  k.theme = 1;
  g_file[0] = 'X';
  SoundPrefsFile::load(k, fileRead, 4, 10);
  CHECK_EQ(k.theme, 1);
  SoundPrefsFile::save(s, fileWrite);
  g_len = 7;
  SoundPrefsFile::load(k, fileRead, 4, 10);
  CHECK_EQ(k.theme, 1);
  // longer (more after): read as usual
  g_len = 12;
  SoundPrefsFile::load(k, fileRead, 4, 10);
  CHECK_EQ(k.theme, 3);
}

TEST(held_change) {
  HeldChange c(1500);
  CHECK_EQ(c.update(false, 1001), -1);  // the first read: where it starts, no sound
  CHECK_EQ(c.update(false, 5001), -1);
  // a change first seen on an odd millisecond: held 1.5 s first
  CHECK_EQ(c.update(true, 6001), -1);
  CHECK_EQ(c.update(true, 7001), -1);
  CHECK_EQ(c.update(true, 7501), -1);
  CHECK_EQ(c.update(true, 7503), 1);
  // straight back: held again from now
  CHECK_EQ(c.update(false, 7601), -1);
  CHECK_EQ(c.update(true, 7701), -1);
  CHECK_EQ(c.update(true, 9000), -1);  // (once)
  // back before it held: nothing, and the hold starts over
  CHECK_EQ(c.update(false, 10001), -1);
  CHECK_EQ(c.update(true, 11000), -1);
  CHECK_EQ(c.update(false, 11501), -1);
  CHECK_EQ(c.update(false, 12999), -1);
  CHECK_EQ(c.update(false, 13002), 0);
  // first seen on an even millisecond: held all the same (2026-12-20: it used to count at once,
  // so a brief phone drop chimed about half the time)
  CHECK_EQ(c.update(true, 20000), -1);
  CHECK_EQ(c.update(true, 21500), -1);
  CHECK_EQ(c.update(true, 21501), 1);
  for (uint32_t t0 : {30000u, 30001u, 0u, 1u, 0xFFFFFFFFu, 0xFFFFFFFEu}) {  // (any millisecond, even 0)
    HeldChange e(12000);
    CHECK_EQ(e.update(false, t0 - 5), -1);
    CHECK_EQ(e.update(true, t0), -1);        // (a phone gone for under 12 s: quiet)
    CHECK_EQ(e.update(true, t0 + 12000), -1);
    CHECK_EQ(e.update(false, t0 + 12000), -1);
    CHECK_EQ(e.update(true, t0 + 20000), -1);
    CHECK_EQ(e.update(true, t0 + 32000), -1);
    CHECK_EQ(e.update(true, t0 + 32001), 1);
  }
  // across the millis wrap
  HeldChange w(12000);
  CHECK_EQ(w.update(true, 0xFFFFF001u), -1);
  CHECK_EQ(w.update(false, 0xFFFFF001u), -1);
  CHECK_EQ(w.update(false, 0xFFFFF001u + 12000), -1);
  CHECK_EQ(w.update(false, 0xFFFFF001u + 12001), 0);
  // started on: the first read is where it starts
  HeldChange s(100);
  CHECK_EQ(s.update(true, 1), -1);
  CHECK_EQ(s.update(true, 1001), -1);
}
