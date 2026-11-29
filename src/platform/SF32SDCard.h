// The microSD card, the same calls on both boards: SF32SDCard.cpp (SF32: the SDK's SPI SD
// driver "sd0", FAT/exFAT mounted at /sd) and src/tdeck/TDeckSD.cpp (T-Deck: Arduino's SD on the
// shared SPI bus). Paths are on the card ("/vesper/events.log"). Call from the main loop only:
// the card shares its SPI bus with the radio (and on the T-Deck, the screen).
// Vesper only touches its own folder on the card (/vesper); it never formats a card.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace sdcard {

bool mount();     // try to mount (again); true if mounted now
bool mounted();
void unmount();   // (before powering off: the T-Deck cuts the card's power)
// size and free space in MB; type: "FAT32", "exFAT", ... (false: not mounted)
bool info(uint32_t* total_mb, uint32_t* free_mb, const char** type);

bool append(const char* path, const void* data, size_t n);  // created if missing
bool write(const char* path, const void* data, size_t n);   // created or replaced
long size(const char* path);                                 // -1: no such file
bool mkdir(const char* path);                                // ok if it exists
bool remove(const char* path);                               // a file
bool removeDir(const char* path);                            // a folder and its files (one level)
bool rename(const char* from, const char* to);
// the folders in path (names only, at most max, each up to 15 chars), unsorted
int listDirs(const char* path, char (*names)[16], int max);
#ifdef VESPER_TDECK
// A step of copying a data-partition file onto the card: up to cap bytes, through buf, both files
// kept open between steps (reopening and seeking for each chunk took ~400 ms a step). Bytes
// copied; 0: that file is done (or missing); -1: the card failed.
int copyStep(const char* src, const char* dst, uint8_t* buf, int cap);
#endif

}  // namespace sdcard
