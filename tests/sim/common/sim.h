// The PC simulator's own core (tests/sim/README.md): time, files, the panel, touch, leaving.
#pragma once
#include <stdint.h>
#include <stddef.h>

// Time is made up: it moves only when the firmware waits (delay, a semaphore), when the script
// says so, and a hair each time it's read, so a loop waiting for millis() to pass always ends. The
// same script then gives the same pictures, however fast the PC is.
uint64_t simNowUs();
void simAdvanceUs(uint64_t us);
void simSetClock(uint32_t unix_time);  // what the board's clock says now (its "rtc")
uint32_t simClock();

// Leaves the simulator: a restart, a power off, an update. Never anything real.
[[noreturn]] void simExit(const char* why);

// The board's files live in this folder; nothing outside it can be opened, made or removed
// (sim_files.cpp: every file call of the firmware's comes through there).
void simFilesRoot(const char* dir);

// What the panel shows: the pixels it was SENT (not the frame buffer, so a part the firmware forgot
// to send shows up as it would on the board), its light and whether it's on.
struct SimPanel {
  int w, h;
  uint16_t* px;       // RGB565, as sent (the T-Deck's colour correction isn't in it)
  bool on;
  int brightness;     // percent
  uint32_t sends, rows;  // sends so far, and rows sent
};
extern SimPanel sim_panel;

// Touches, in panel pixels, through the touch chip's own path (SF32TouchInput's gestures are real)
extern int sim_pin_pressed;  // the pin of a button held down, or -1
void simTouchDown(int x, int y);
void simTouchMove(int x, int y);
void simTouchUp();

