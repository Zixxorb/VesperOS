// The air around the simulated board: made-up nodes that send real MeshCore packets, so contacts,
// messages and signal all arrive the way they do on a board (decrypted, saved, shown). The board's
// radio (tdeck/, sf32/) takes what's in the air and gives it what it sends.
#pragma once
#include <stdint.h>

// The next packet that has arrived, or 0. The radio's recvRaw() calls it.
int simAirReceive(uint8_t* bytes, int size, float* rssi, float* snr);
bool simAirBusy();  // one is arriving now (the radio's isReceiving)
// What the board sent (the radio's startSendRaw): a node it's meant for answers.
void simAirSent(const uint8_t* bytes, int len);

// The script's commands (sim_main.cpp): "node", "dm", "chan", "advert" (sim_air.cpp's top)
bool simAirCommand(const char* cmd, char* args);
