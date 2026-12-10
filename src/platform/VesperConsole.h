#pragma once
// Console text (USB serial). On the T-Deck it pauses while a PC app talks the MeshCore protocol
// over the same port (Settings > Connections > PC link, TDeckStubs.cpp): a log line landing in the
// middle of an app's frame would break it. (Debug builds' tools use the port themselves, so PC
// link is off there and these always print. The SF32 pauses its console its own way: log_pause.)
#include <Arduino.h>
#ifdef VESPER_TDECK
extern volatile bool tdeck_console_paused;
#define VCON_PRINTF(...)  do { if (!tdeck_console_paused) Serial.printf(__VA_ARGS__); } while (0)
#define VCON_PRINTLN(...) do { if (!tdeck_console_paused) Serial.println(__VA_ARGS__); } while (0)
#define VCON_PRINT(...)   do { if (!tdeck_console_paused) Serial.print(__VA_ARGS__); } while (0)
#else
#define VCON_PRINTF(...)  Serial.printf(__VA_ARGS__)
#define VCON_PRINTLN(...) Serial.println(__VA_ARGS__)
#define VCON_PRINT(...)   Serial.print(__VA_ARGS__)
#endif
