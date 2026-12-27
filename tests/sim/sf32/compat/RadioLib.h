// PC simulator: the names SF32SX1262Radio.h needs of the C RadioLib port. There's no radio chip:
// SF32SX1262Radio.cpp here stands in for the driver.
#pragma once
#include <stdint.h>
#define RADIOLIB_ERR_NONE 0
typedef struct { int none; } Module_t;
typedef struct { struct { uint32_t frequency_hz; } config; } SX1262_t;
