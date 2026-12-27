// PC simulator, T-Deck: what the hardware says. The stand-ins in this folder read it, a script
// changes it ("set NAME VALUE", the names below: sim_commands.cpp). As it starts: a healthy board
// on battery, a GPS still looking, a microSD card in, Wi-Fi off, no phone.
// Everything in it is made up; nothing comes from a real board, network or place.
#pragma once
#include <stdint.h>

struct SimWifiNet { char ssid[33]; int rssi; bool open; };

struct SimDevices {
  // power
  int batt = 3860;            // mV (about 80 %)
  bool usb = false;           // on USB power (the battery pin then reads the supply: usb_mv)
  int usb_mv = 4500;
  int temp = 31;              // the chip, deg C
  uint32_t slept_ms = 0;      // light sleep since the UI last asked, and how many times
  uint32_t sleeps = 0;
  uint32_t heap = 92 * 1024, heap_min = 71 * 1024;  // free internal memory: now, the lowest
  // GPS (T-Deck Plus)
  bool gps = true;            // there is one
  bool gps_fix = false;       // it knows where it is
  double lat = 40.0, lon = -105.3;
  float alt = 1655, hdop = 1.2f;
  int gps_type = 3;           // 2: 2D, 3: 3D
  int sats_used = 9, sats_view = 14, sats_heard = 11, sats_best = 41;  // (used: with a fix only)
  // microSD
  bool sd = true;
  uint32_t sd_total = 30436, sd_free = 29874;  // MB
  char sd_type[8] = "SDHC";
  // Wi-Fi: whether a saved network is in range, and what a scan finds
  bool wifi_near = true;
  bool wifi_pass_ok = true;
  char ip[16] = "192.168.4.20";
  char zone[48] = "America/Phoenix";  // what the zone lookup answers, and the minutes from UTC there now
  int zone_min = -420;                // (no daylight time there: right on any date the script picks)
  int nets = 4;               // of `net` below
  SimWifiNet net[8] = {{"Base Camp", -48, false}, {"Trailhead", -63, false}, {"Visitor Center", -71, true},
                       {"Ridge Cabin", -82, false}, {"Lookout", -85, false}, {"Bunkhouse", -87, false},
                       {"Ranger Station", -89, false}, {"Boat Dock", -91, true}};
  // Bluetooth, remote access
  bool phone = false;         // a paired phone is connected (while Bluetooth is on)
  bool remote_client = false; // a PC is connected to remote access (while it's on)
  char remote_key[16] = "ABCD-EFGH-JKLM";
  // radio
  int noise = -112;           // noise floor, dBm
  bool lora_nets = true;      // other LoRa networks are on the air (the LoRa networks screen)
  bool tx_fail = false;       // sends don't start
  uint32_t rx_errors = 3;     // packets heard damaged
  // a firmware update from the app: 0 none, 1 coming in, 2 installed (the UI then restarts into it)
  int update = 0, update_pct = 40;
  char update_ver[16] = "9.9.9";
};
extern SimDevices sim_dev;

// Every sound the firmware would play is only told here (sim_commands.cpp's does nothing: weak)
void simSound(const char* what);
