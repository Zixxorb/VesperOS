// PC simulator: the SF32's memory placement macros (PSRAM), which mean nothing here.
#pragma once
#define ALIGN(n) __attribute__((aligned(n)))
#define L2_NON_RET_BSS_SECT_BEGIN(sec)
#define L2_NON_RET_BSS_SECT_END
#define L2_RET_BSS_SECT_BEGIN(sec)
#define L2_RET_BSS_SECT_END
#define L2_RET_BSS_SECT(sec)
#define L2_NON_RET_BSS_SECT(sec, decl) decl
