// The board's parts and the CLI's "noise" commands are the real src/platform/target.cpp; here only
// what src/main.cpp and the build's sf32_build_date.c would add.
#include "target.h"
#include "../../../src/platform/target.cpp"

volatile bool sf32_ui_animating = false;
volatile uint8_t sf32_ui_wait_ms = 1;
volatile uint8_t sf32_loop_sleep_ms = 4;
volatile uint16_t sf32_loop_event_ms = 0;
extern "C" { extern const char sf32_build_date[]; const char sf32_build_date[] = "1 Jan 2026"; }  // (fixed: the same pictures any day)
