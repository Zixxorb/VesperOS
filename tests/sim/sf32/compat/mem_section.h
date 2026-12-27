// PC simulator: the SF32's memory placement macros (PSRAM), which mean nothing here. Each of its big
// buffers gets a guard in front that --san watches: its own guards are 32 bytes, behind each variable,
// and these buffers' alignment leaves a gap after that, so writing just before one went unseen.
#pragma once
#define ALIGN(n) __attribute__((aligned(n)))
#define L2_NON_RET_BSS_SECT_BEGIN(sec)
#define L2_NON_RET_BSS_SECT_END
#define L2_RET_BSS_SECT_BEGIN(sec)
#define L2_RET_BSS_SECT_END
#define L2_RET_BSS_SECT(sec)
#if defined(__SANITIZE_ADDRESS__) && defined(__cplusplus)
#include <sanitizer/asan_interface.h>
struct alignas(64) SimGuard {
  char room[4096];
  SimGuard() { __asan_poison_memory_region(room, sizeof(room) + 64); }  // (and up to the buffer: its own 32, and the gap)
};
#define SIM_GUARD2(line) sim_guard_##line
#define SIM_GUARD1(line) SIM_GUARD2(line)
#define L2_NON_RET_BSS_SECT(sec, decl) static SimGuard SIM_GUARD1(__LINE__); decl
#else
#define L2_NON_RET_BSS_SECT(sec, decl) decl
#endif
