# To do

Open work, roughly in order. (Done items go to the commit log, not here.)

## SF32

- **Catch-up flash.** Built and committed but not yet on the device: the Discover and Signal
  icons, the Bot wording, the Nodes and menu-scroll fixes, the settings file's new version (SFUM).
  Needs the SF32 plugged in (`./flash.sh companion`, data saved first).

## T-Deck

- **Factory reset on LittleFS.** Untested since the storage move (2026-11-29). MeshCore's reset
  formats the partition as SPIFFS; the next start should see an empty SPIFFS and make a fresh
  LittleFS. Try it once with the T-Deck plugged into a PC (the data saved first).
- **Wi-Fi remote on the debug build.** Normal firmware: backup and `ota` pass (2026-11-30, after
  the internal-RAM fix). The debug build, remote access switched on over USB ~10 s after a restart:
  the connection is accepted, but nothing the T-Deck sends arrives, and the main loop sticks in
  the command (WATCH log: "remote: command"). Not yet known whether it's the debug build or the
  early switch-on (before the 20 s clock sync).
- **A release.** A build anyone can flash, with a short guide (no PlatformIO setup needed).
- **Battery A/B run** (optional). The `tdeck_power_ab` firmware while unplugged, to measure what
  the power savings give.
- **GPS: a fix by a window.** The driver, sleep and page are tested indoors (no fix there): the
  clock from GPS and the shown position still need a real fix.
- **Maps.** Undecided; the GPS is the groundwork.
