// PC simulator, T-Display-SF32: force-included into every C++ file (build.py), as the board's build
// does (src/platform/SConscript, lib/SConscript): the platform, the real variant.h's numbers, and
// the parts of project_companion's rtconfig.h that the code asks about.
#pragma once
#include "sf32_platform.h"
#include "variant.h"
#undef DISPLAY_CLASS
#define DISPLAY_CLASS         SimDisplay  // (the real SF32Display, noting its text: common/SimDisplay.h)

#define BSP_USING_EPIC        1  // the graphics engine and the DMA: the real drawing path (sim_graphics.cpp)
#define BSP_USING_EXT_DMA     1
#define BSP_QSPI1_MEM_SIZE    8  // MB: PSRAM, then flash
#define BSP_QSPI2_MEM_SIZE    32
#define PKG_USING_BHI260AP    1  // the motion sensor
#define RT_USING_DFS_ELMFAT   1  // the microSD card
#define RT_USING_SPI_MSD      1
#define RT_USING_HEAP         1
#define RT_USING_PM           1
