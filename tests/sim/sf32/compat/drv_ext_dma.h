// PC simulator: the memory-to-memory DMA (sim_graphics.cpp). Addresses are 32-bit here too (-m32).
#pragma once
#include <stdint.h>
int EXT_DMA_Config(uint8_t src_inc, uint8_t dst_inc);
int EXT_DMA_TRANS_SYNC(uint32_t src, uint32_t dst, uint32_t words, uint32_t timeout_ms);
