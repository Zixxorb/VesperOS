// PC simulator: the ESP32's heaps. All memory is the PC's; the free sizes are SimDevices.h's.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#define MALLOC_CAP_DMA      (1 << 3)
#define MALLOC_CAP_8BIT     (1 << 2)
#define MALLOC_CAP_SPIRAM   (1 << 10)
#define MALLOC_CAP_INTERNAL (1 << 11)
static inline void* heap_caps_malloc(size_t n, uint32_t) { return malloc(n); }
static inline void* heap_caps_calloc(size_t n, size_t size, uint32_t) { return calloc(n, size); }
static inline void* heap_caps_aligned_alloc(size_t align, size_t n, uint32_t) { return aligned_alloc(align, (n + align - 1) / align * align); }
static inline void heap_caps_free(void* p) { free(p); }
size_t heap_caps_get_free_size(uint32_t caps);
size_t heap_caps_get_minimum_free_size(uint32_t caps);
size_t heap_caps_get_largest_free_block(uint32_t caps);
