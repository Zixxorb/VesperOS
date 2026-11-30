# To do

Open work, roughly in order. (Done items go to the commit log, not here.)

## SF32

- **Flash the fixes since 1.4.0:** the battery estimate (restarted or flashed while plugged in, it
  starts from the last saved % instead of a low voltage guess: seen 22 % for a ~58 % cell), and
  Bluetooth (its page out of the rotation: Settings > Mesh > Bluetooth; Pair phone shows the PIN
  on the Status page; phone and USB sounds logged).

## T-Deck

- **Wi-Fi remote on the debug build.** Normal firmware: backup and `ota` pass (2026-11-30, after
  the internal-RAM fix). The debug build, remote access switched on over USB ~10 s after a restart:
  the connection is accepted, but nothing the T-Deck sends arrives, and the main loop sticks in
  the command (WATCH log: "remote: command"). Not yet known whether it's the debug build or the
  early switch-on (before the 20 s clock sync).
- **0 % on USB with no history.** A new node (or a factory reset) on USB shows 0 %: the T-Deck
  can't read its cell on USB and has no saved reading to start from. Show no % until one is
  known (unplugged once), instead of a misleading 0.
- **Decide: triple-press SOS on the trackball.** Three presses start a Mesh SOS (5 s countdown,
  then 6 sends over 30 min to the SOS channel, with the location), screen off too, no setting to
  turn it off; and the multi-press wait delays every single press by 280 ms. Options: a setting,
  a longer gesture, or none on the T-Deck.
- **Decide: coding rate CR 8.** The Radio page shows CR 8 (the saved setting); the US preset is
  CR 5: each packet ~40-60 % longer on air. Intended?
- **"Storage problem" on the screen.** It's only printed to USB serial (the screen isn't up yet):
  a T-Deck installed over another firmware without erasing just stays dark.
- **Enforce the pairing window on the T-Deck** (as the SF32 does), not only show it.
- **Logs:** the event log keeps 20 lines (a remote session's "connected" lines push out the rest);
  the SD events.log is flushed every 10 min, so a restart, crash or OTA loses the last minutes.
- **Battery on USB:** "100 %" / "charged" is an estimate this hardware can't confirm; and the
  chip temperature beside it reads like the battery's.
- **Phone dropped during a Wi-Fi remote session** (one sighting, 8 s after connecting): Wi-Fi and
  Bluetooth share the radio. Watch it a few minutes with both on.
- **UI from the review:** message times; "@[name]" mentions shown raw; a Message action on a
  contact's card; after Back a list's selection can be off-screen; waking returns to the Clock;
  Send SOS right under Low power in the Power menu; a stray glyph after some node names.
- **Process:** local builds aren't reproducible unless SOURCE_DATE_EPOCH is set (flash.sh,
  build.sh); no host tests (safePath, the battery curve, the message store); two trees synced
  by rsync.
- **Battery A/B run** (optional). The `tdeck_power_ab` firmware while unplugged, to measure what
  the power savings give.
- **GPS: a fix by a window.** The driver, sleep and page are tested indoors (no fix there): the
  clock from GPS and the shown position still need a real fix.
- **Maps.** Undecided; the GPS is the groundwork.
