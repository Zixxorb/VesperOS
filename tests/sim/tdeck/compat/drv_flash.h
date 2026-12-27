// PC simulator: src/arduino/FS.cpp's flash partition. There's none: the board's files are a folder
// (common/sim_files.cpp). The size is the T-Deck's data partition's.
#pragma once
#define FS_REGION_START_ADDR 0
#define FS_REGION_SIZE       0x360000
static inline int register_mtd_device(unsigned long, unsigned long, char*) { return 0; }
