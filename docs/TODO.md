# To do

Open work, roughly in order. (Done items go to the commit log, not here.)

## SF32

- **Flash the battery-estimate fix** (after 1.4.0): restarted or flashed while plugged in, it
  starts from the last saved % instead of a low voltage guess (seen: 22 % for a ~58 % cell).

## T-Deck

- **Factory reset on LittleFS.** Untested since the storage move (2026-11-29). MeshCore's reset
  formats the partition as SPIFFS; the next start should see an empty SPIFFS and make a fresh
  LittleFS. Try it once with the T-Deck plugged into a PC (the data saved first).
- **Wi-Fi remote on the debug build.** Normal firmware: backup and `ota` pass (2026-11-30, after
  the internal-RAM fix). The debug build, remote access switched on over USB ~10 s after a restart:
  the connection is accepted, but nothing the T-Deck sends arrives, and the main loop sticks in
  the command (WATCH log: "remote: command"). Not yet known whether it's the debug build or the
  early switch-on (before the 20 s clock sync).
- **A first install on an erased T-Deck.** Released in 1.4.0 (tdeck.zip) and the update path
  tested, but not an erased board (it would replace this T-Deck's identity): erased flash, a
  fresh LittleFS, a new node. Worth doing on a spare board, or with the data saved first.
- **Battery A/B run** (optional). The `tdeck_power_ab` firmware while unplugged, to measure what
  the power savings give.
- **GPS: a fix by a window.** The driver, sleep and page are tested indoors (no fix there): the
  clock from GPS and the shown position still need a real fix.
- **Maps.** Undecided; the GPS is the groundwork.
