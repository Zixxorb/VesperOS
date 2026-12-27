// PC simulator, T-Display-SF32: what the hardware says. The stand-ins in this folder read it, a
// script changes it ("set NAME VALUE", the names below: sim_commands.cpp). As it starts: a healthy
// board on battery, held upright, a microSD card in, no phone. All of it is made up.
#pragma once
#include <stdint.h>

struct SimDevices {
  // power. The board's own code averages its last 16 battery readings, one every 2 s (6 s with the
  // screen off): a new `batt` shows in full 32 s later.
  int batt = 3860;            // mV (56 %)
  bool usb = false;
  int charge = 2;             // on USB, what the charger says: 0 not charging, 1 pre-charge, 2 charging, 3 done
  int temp = 31;              // the chip, deg C
  uint32_t heap = 148 * 1024, heap_min = 121 * 1024;  // free memory: now, the lowest
  // the motion sensor: turned 0..3 quarters (Rotation > Auto follows), 4 on its back, 5 face down;
  // tilt_x, tilt_y: a little off that, in thousandths of g (the light on Glass's panes)
  int held = 0;
  int tilt_x = 0, tilt_y = 0;
  // microSD
  bool sd = true;
  uint32_t sd_total = 30436, sd_free = 29874;  // MB
  // Bluetooth
  bool phone = false;         // a paired phone is connected (while Bluetooth is on)
  // radio
  int noise = -112;           // noise floor, dBm
  bool lora_nets = true;      // other LoRa networks are on the air (the LoRa networks screen)
  bool tx_fail = false;       // sends don't start
  uint32_t rx_errors = 3;     // packets heard damaged
};
extern SimDevices sim_dev;

// Every sound the firmware would play is only told here (does nothing: weak)
void simSound(const char* what);
