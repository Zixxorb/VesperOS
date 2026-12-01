# To do

Open work, roughly in order. (Done items go to the commit log, not here.)

## Soon: both boards

- **Regions: built 2026-12-01 (both boards), Settings > Mesh > Region.** Checked: every send of
  ours goes through MeshCore's scoped path (messages, SOS, bot, requests; adverts as MeshCore's
  own); the page, Add by name (T-Deck), None, the list; a typed name's key = SHA-256("#name")[:16]
  in /prefs.json, as repeaters work it out. Find nearby run live on the T-Deck (the user's OK):
  6 regions from the repeaters in range: us, us-east, us-southeast, us-tn, us-tn-cha, us-tn-east
  (nested names; a repeater passes a scoped flood only for a region on its own list). A second
  search: 1 of 1 repeater answered, "Unscoped: passed" (it passes unscoped floods too). The user:
  companions stay on None for now. Left: the SF32 after its flash. Later maybe: a per-channel region (MeshCore has none
  yet: its "TODO: have per-channel send_scope"), the region on the Radio page.
- **SF32: flash** with everything since 0e33e0b (menus after Back, mentions, the circle emoji,
  the contact-save timing).

## SF32

- **Re-check its settings** (flashed 2026-11-30 with everything to date, CR 8 set): the V28 to V29
  change earlier that day reset low power, tap to wake, bot limits, battery graph / warning /
  charge limit, pet sound and Resend to their defaults.

## T-Deck

- **Wi-Fi remote on the debug build.** Normal firmware: backup and `ota` pass (2026-11-30, after
  the internal-RAM fix). The debug build, remote access switched on over USB ~10 s after a restart:
  the connection is accepted, but nothing the T-Deck sends arrives, and the main loop sticks in
  the command (WATCH log: "remote: command"). Not yet known whether it's the debug build or the
  early switch-on (before the 20 s clock sync).
- **Done 2026-12-01:** "--" instead of 0 % on USB with no history (until unplugged once); the
  T-Deck's event log keeps 40 lines (routine events go to the card only since 2026-11-30); a rare
  event (crash, rollback, storage) goes onto the card at once, routine ones still every 10 min.
  Not tested: the "--" itself (needs a node with no battery history: a factory reset on USB).
- **Battery on USB:** "100 %" / "charged" is an estimate this hardware can't confirm; and the
  chip temperature beside it reads like the battery's.
- **Phone dropped during a Wi-Fi remote session** (one sighting, 8 s after connecting): Wi-Fi and
  Bluetooth share the radio. Watch it a few minutes with both on.
- **UI from the review: done 2026-12-01** (times between messages, "@name", sender names in the
  accent, Message on a contact's card, the list after Back, waking where it was (T-Deck: 5 min),
  Send SOS moved, coloured-circle emoji). Still open from it: 4 rows per list on the T-Deck's
  320x240 (denser lists), no keyboard shortcuts, the contact card's picture taking half the
  screen, no SNR / path detail on a message.
- **Process:** local builds aren't reproducible unless SOURCE_DATE_EPOCH is set (flash.sh,
  build.sh); no host tests (safePath, the battery curve, the message store); two trees synced
  by rsync.
- **Battery A/B run** (optional). The `tdeck_power_ab` firmware while unplugged, to measure what
  the power savings give.
- **GPS:** a fix indoors at last (2026-12-01: 4 satellites used of 8 heard, the page showing a
  position). Still to check: the clock taken from GPS (Wi-Fi set it first here) and the fix while
  moving (a drive, with the coverage log).
- **Maps.** Undecided; the GPS is the groundwork.
- **Swipe-down menu as quick settings, like a phone's** (user's request, 2026-12-01). Today it's a
  list (Flashlight, Screen off, Low power, Reboot / off, Send SOS). Instead: a brightness slider
  across the top, then tiles that toggle with one tap and show their state in colour: Flashlight,
  Bluetooth, Wi-Fi, Low power, Do not disturb, Sound, GPS (T-Deck Plus), keyboard light; Screen off
  and Reboot / off as a row at the bottom. Send SOS kept apart and deliberate (its own red row,
  hold to start, never a tile among the toggles). **SF32 first** (the user's choice,
  2026-12-01): its small square screen sets the layout (2-3 tiles a row, big enough for a finger,
  more than one screen of tiles if needed); then the T-Deck (320x240: 3-4 a row, plus GPS and the
  keyboard light).
- **T-Deck screen speed** (measured 2026-12-01, debug build: panellog, pverify). The shared screen
  code's thin layer costs nothing measurable. A page swipe uses the panel's hardware scroll: 2
  frames' worth of pixels over 264 ms, 86 ms of it sending (fine). A list drag sends the list area
  (320x186) every frame: 32.4 ms sending + ~9.6 ms drawing = ~24 frames/s; the SPI moves 3.6 MB/s
  of the 5.0 a 40 MHz clock allows (the CPU converts a chunk, then waits for it).
  80 MHz (the next clock the S3 can make): NO. Read back from the panel's memory, a long run at
  80 MHz garbled a command and the panel's state (every read wrong, even at 20 MHz, until a
  restart). Done instead (2026-12-01): frames are sent by a task on core 0 while the UI draws the
  next one (the shared code's double buffering, as on the SF32): list drags 33.2 ms a frame (~30
  fps, was ~24); slides unchanged; the panel read back after drags, slides and a minute's soak
  matches the frame (pcompare). Cost: 3.3 KB of internal RAM (the task; normal build, measured
  from the event log: free at start 81360 -> 78092, lowest during the Wi-Fi clock sync 40888 ->
  37628; the sync worked). A 12 s continuous drag (296 moves) showed no task_wdt, stall or crash
  (2026-12-01). Still to check: the real screen watched for flicker while scrolling. Left: DMA (converting while sending: ~25 % more), which means
  driving the SPI peripheral below SPIClass on the bus the radio and microSD share: not worth it.

## Speed, memory and storage (the T-Deck first: its features are growing)

- **Internal RAM (done 2026-12-01):** MeshCore's companion object (the_mesh: 350 contacts, the
  phone's offline queue; 96.8 KB) is made in PSRAM at start-up (vesper.py builds MeshCore's
  main.cpp from a copy with that line changed; tdeck_platform.h maps the_mesh to the pointer).
  Measured (debug build): free after start-up 79 -> 175 KB; lowest during the Wi-Fi sync ~30 ->
  125 KB; largest free piece after Wi-Fi 18 -> 115 KB. Contacts, messages and the radio checked.
  Room now for Bluetooth scanning (tracker alerts) and more background tasks.

- **Faster message and contact sync with the phone app, both boards.** How long the app takes to
  pull contacts and queued messages over Bluetooth (MTU, connection interval, frames per
  connection event); measure first, then tune. **The SF32 first:** the app polls battery and
  storage every minute; on the T-Deck that cost a ~13 s stall each time (fixed 2026-11-30). The
  SF32 answers with statfs() on LittleFS, also a walk over the whole file system: measure it.
  **The likely limit, both boards (found 2026-12-01, not yet measured):** MeshCore's ESP32
  Bluetooth interface sends at most one frame per 60 ms (BLE_WRITE_MIN_INTERVAL), and the SF32's
  own interface copied it (SF32SerialBLEInterface.cpp); one frame per contact:
  ~320 contacts = 19 s at the least, before the per-message round trips. Measure a full sync
  with the phone (BLECMD timings, debug build), then try a shorter gap in TDeckBLE's
  pass-through (which already answers CMD 20), watching for dropped frames.
  **Ready (2026-12-01):** the gap is a variable on both boards (T-Deck: vesper_ble_gap_ms, MeshCore's
  file copied by gen_meshcore.py, debug `blegap N`; SF32: sf32_ble_gap_ms, mem_write32); the
  T-Deck's debug build prints BLESYNC lines (contacts / messages: how many, how long, the gap).
  At home: a full sync at 60, then at e.g. 30 and 20, compare, check nothing's missing in the app.
- **Storage: every LittleFS file open costs 15-45 ms on the T-Deck** (measured 2026-11-30:
  /sf32_ui 17 ms, /prefs.json 25 ms, /vm/index 32 ms, a conversation 45 ms). Anything that opens
  files in the UI pays it: find what (contacts save, settings, logs), batch or cache it; check
  esp_littlefs's cache / lookahead settings (precompiled in the Arduino core).
- **Storage budget** (3.4 MB partition, 536 KB used after the cleanup, 2026-11-30): the message
  store can grow to ~800 KB (40 conversations x 100 messages x 200 bytes). Done: Settings >
  Storage, the earlier firmware's files removed, fewer writes (the message index, routine events).
  Done 2026-12-01 (both boards; tools/gen_meshcore.py): contact refreshes (adverts, paths, sync
  times) saved within 5 min of the first, not 5 s after each; edits from the app keep 5 s;
  pending changes saved before Vesper's reboot / power-off / OTA restart.
- **Internal RAM:** each new feature: PSRAM for its buffers (malloc over 256 bytes goes there),
  and the "Low memory" event watched. The coverage log writes to the SD card, not the flash.

## Ideas (from wadamesh, the user's old firmware: GPL-3.0, ideas only, no code)

- **Emoji: done 2026-12-01 (both boards):** 615 built in (was 127): the 127 kept as they were,
  the rest drawn from the Noto Color Emoji font (faces, hearts, hands, status, weather, tech,
  nature, food, travel, play; no religious symbols); 36 country flags as pictures, any other flag
  as its two letters ("IS"); keycaps as their digit. 2-byte codes widened to lead 0xF5-0xFF (704).
  Joined emoji: the LGBT+ ones (the user's request): the rainbow and transgender flags, couples
  and kisses (two women, two men), families (two mums, two dads), plus ⚧ 👭 👬 👫 💑 💏 and the
  single 👩 👨 🧑 (632 in all). Other joined ones still show their first part; an optional
  SD-card pack (wadamesh's idea) only if the 704 run out.
- **Nearest city from GPS** (offline, a small table): the GPS page, the coverage log.
- **Offline maps** (if maps happen): PNG tiles / PMTiles on the SD card.
- Not wanted: emoji reactions (the user uses the official MeshCore app), repeater management
  (these are companions), Lua apps, MQTT.

## Ideas (the user's)

- **Random events for the Starlit pet, both boards** (the user's request, 2026-12-01; like
  SquachWatch's "Random encounters": GPL, ideas only). Theirs: every 10 min of screen time a
  d20 is rolled on screen (so a made-up visitor is never taken for a real Starlit nearby), 6+ is a
  hit and rarer the higher, 20 (and 1 in 64) a "shiny"; about one an hour; things wander in (a
  stranger, a creature, a UFO, a giant on the horizon, a lost Wi-Fi signal to tap home, an "evil
  twin"), a 1 is a comic flop; a free roll every 12 h of running time (counted across restarts);
  a mimic that's sometimes the die itself; a journal of what turned up and how often; a setting
  OFF / RARE / NORMAL / OFTEN; seasonal looks (December snow). For the Starlit: events that fit
  it (shooting stars, comets, a passing satellite, weather), its needs and mood touched by them,
  tap to interact, the meet code's real visits kept clearly different; a journal page; the
  setting. Low power mode: no animation. (No religious themes.)

- **A Vesper phone app (Android / iOS)**, alongside the official MeshCore app: what Vesper can do
  that the app can't show (its message history, Storage, the coverage log, settings).

## Ideas (from SquachWatch-CYD, GPL-3.0: ideas only, no code: Vesper is MIT)

- **Coverage log** (T-Deck Plus): every packet heard, with the GPS position, the repeater that
  sent it and its signal, as a CSV on the SD card, for a map of where each repeater reaches.
  (Built 2026-11-30, tested with a fake fix indoors: a real drive still to do.)
- **Done 2026-12-01 (T-Deck safety):** update rollback (an update that restarts within its first
  minute goes back to the firmware before it; tested with a build that crashes at 10 s); "Storage
  problem" and the other storage-check messages on the screen; the pairing window enforced.
  SF32: no rollback yet (its updates are USB / UART only, so there's no second slot to go back to).
- **Tracker alerts**: an AirTag / Samsung / Tile tracker that keeps turning up near you ("following
  you"). Bluetooth scanning beside the phone link: the T-Deck's internal RAM is tight with Wi-Fi
  on; the SF32's Bluetooth stack would need checking.
- **Camera / surveillance device alerts** (feasibility unsure): Flock / ALPR cameras, body cams,
  recording glasses by their Wi-Fi network names, MAC prefixes and Bluetooth IDs. The T-Deck could
  run an occasional Wi-Fi scan (it already scans for networks) plus Bluetooth; the SF32 has no
  Wi-Fi (Bluetooth only). Battery cost, and the signature list must come from public sources
  (MAC vendor tables, DeFlock-style lists), not SquachWatch's.
- **A PC simulator of the UI**: the shared UI compiled on a PC with stand-ins for the hardware, to
  test screens without a board (the review's "no host tests").
- **Small:** the clock saved to flash every few minutes (a restart keeps a close time); a PIN lock.
