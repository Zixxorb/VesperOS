// The T-Deck's Wi-Fi: saved networks, and the clock from the internet (NTP). Wi-Fi is off
// except while it's used: a scan (adding a network), or a sync (connect to the strongest saved
// network in range, ask a time server, set the clock, off again). Automatic syncs: once after
// start-up while the clock isn't known, then once a day; not on a low battery.
// Everything runs a step at a time from the main loop (tdeck_wifi::loop()).
#pragma once
#include <stdint.h>

namespace tdeck_wifi {

const int MAX_NETS = 5;

// saved networks (/sf32_wifi; never in the SD card's backups)
int count();
const char* ssid(int i);
bool add(const char* ssid, const char* pass);  // replaces one with the same name; the oldest goes if full
void forget(int i);

bool autoSync();
void setAutoSync(bool on);
// the time zone too (on by default): after the time, one request to ip-api.com, which answers
// from the public IP address where it is ("America/New_York", the UTC offset now)
bool autoZone();
void setAutoZone(bool on);
// a zone answer not taken yet (the UI applies it: its own zone + daylight saving settings)
bool takeZone(char* name, int n, char* country, int* offset_s);

// a scan for "Add network": results stay until scanDone()
void startScan();
bool scanning();
int scanCount();  // networks found, strongest first, each name once (no hidden ones)
const char* scanSsid(int i);
int scanRssi(int i);
bool scanOpen(int i);  // no password
void scanDone();       // the list isn't needed any more (Wi-Fi off unless syncing)

void syncNow();        // a sync now (Settings > Wi-Fi > Sync now, or a network just added)
bool busy();           // scanning or syncing
// what it's doing / did, for Settings > Wi-Fi: "Off", "Connecting...", "Clock set 14:05", ...
void status(char* out, int n);
uint32_t lastSync();   // RTC time of the last good sync (0: none since start-up)

// Stay connected (remote access): connects if needed (and sets the clock on the way), stays on
// until hold(false), reconnects if the connection drops. connected(): up now; ip(): its address.
void hold(bool on);
bool connected();
void ip(char* out, int n);

// call every main loop pass; true when something shown changed (a scan finished, a sync ended)
bool loop();

}  // namespace tdeck_wifi
