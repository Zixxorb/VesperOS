// PC simulator: the flash partition of the board's files (project_companion's ptab.h: 4 MB). There's
// none: they're a folder (common/sim_files.cpp).
#pragma once
#include <stdint.h>
#define FS_REGION_START_ADDR 0x128A0000
#define FS_REGION_SIZE       0x00400000
static inline void register_mtd_device(uint32_t, uint32_t, char*) {}
static inline int rt_flash_get_total_size(uint32_t) { return 32 << 20; }
