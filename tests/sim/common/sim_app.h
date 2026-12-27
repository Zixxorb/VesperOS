// The phone app on the board's Bluetooth: frames of MeshCore's companion protocol, as text. The
// script's "app HEX" is one from the phone; the board's come out as "frame HEX" lines before "ok".
// So a test can put the real app's own code in front of the simulated board (tests/sim/app).
#pragma once
#include <stddef.h>
#include <stdint.h>

size_t simAppTake(uint8_t* frame);                   // the next one from the phone, or 0 (checkRecvFrame)
void simAppSend(const uint8_t* frame, size_t len);   // one for the phone (writeFrame)
bool simAppCommand(const char* cmd, const char* args);
