# To do

Open work, roughly in order. (Done items go to the commit log, not here.)

## Soon: both boards

- **The logic out of the screen code (2026-12-19/20, steps 1-13: d878cc7 .. 0b8b0fa): on the T-Deck
  since 2026-12-20 (0fc9a56, then cbde38a; its screens checked), not yet on the SF32 (its USB socket
  is broken).** Which of the checks below were done isn't noted. Every feature's rules now live in
  src/vesper (tests/host: 10925 checks; each step checked old vs new side by side on the PC). What
  no PC test covers is the board code reading the real saved files, so on the first flash with it
  (the T-Deck first), check that what was saved before comes back the same: the settings (/sf32_ui:
  theme, brightness, the bot's and SOS's choices), the sounds (/sf32_snd), the spam filter (on/off,
  Blocked and Words counts), muted channels, the battery graph (/sf32_batt), today's finds, the
  Starlit (its look, needs and journal), the path-hash sizes, and the message history (the list's
  order, a long conversation opening and scrolling up, an unread count). Then that a DM from the
  T-Deck still shows Sent / Delivered, a channel message its repeats heard, and the bot's page its
  count (bot off unless testing it).

- **The menus' code tidied (2026-12-26): on the T-Deck since 2026-12-26 17:06 (tdeck_pm, over Wi-Fi),
  not on the SF32.** Checked there by screenshots: every settings menu but Safety opens with its
  rows, Back returns to its row, a page hidden and shown again, every settings file the same as
  before. Not yet: moving a page, spam names and words, a region picked, Wi-Fi's
  lists. What a menu row does is a 16-bit code now, each list with its own range (they shared one
  full byte); `openMenu` and `menuAction` are a function per menu; the hidden pages have room for 32 (the settings file is 64
  bytes, the same "SFUO": the firmware before reads its first 60 and keeps every setting).
  Compared old and new on the PC, every row and action, both boards. On the first flash, check:
  - the settings come back the same (/sf32_ui: theme, brightness, the bot's and SOS's choices),
    with the same pages hidden and the same page order
  - each settings menu has its rows, and Back returns to the row it came from
  - hiding and showing a page, moving one (Pages > Order), Reset order
  - Muted: a channel off and on again; the spam filter: a name and a word added, removed (a second
    tap); Region: one picked, None again; Wi-Fi: the saved networks, Add network's list
  A 24th page (the T-Deck has 16) needs more rows in the Pages menus first: a menu holds 24 (the
  build stops and says so).
- **The tdeck-pm power-off that didn't stay off: fixed 2026-12-26, tried on the T-Deck.** The
  freeze detector's RTC timer (counts asleep too) was left on by powerOff(): 32 s later it started
  the board again, logged as "Froze: whole chip (RTC watchdog)". Found in the logs of the unplugged
  runs: empty at 3.39 V on 12-25 05:41, then on and off about every 103 s for 3 h, down to 2.48 V.
  Power off from the menu goes the same way. tdeck-pm only (the normal build has no such timer:
  v1.5.0 isn't affected). Power off from the menu, then on again by hand: no watchdog start in the
  log. Not tried: a knock on the trackball while off. Also: a start under 3.2 V counts as empty at once.
- **The freeze, the runs since cbde38a (2026-12-20):** none in 4.5 days up without a restart
  (392516 s), two whole discharges among them: 12-21 13:50 to 12-23 03:56 (38 h, to 3 %) and 12-23
  13:43 to 12-25 05:41 (40 h, to empty), light sleep, nightly backups and Wi-Fi syncs included.
  (The 24.5 h run to 40 % pointed to ~42 h: the same pace.) The earlier freezes' cause was never
  proven.
- **Wi-Fi update cut off partway (T-Deck, 2026-12-26): fixed, on the T-Deck, not yet tried.** A client
  that went away mid-`ota` left the update open: the next one logged in, but its commands were taken
  for the image until Remote access was switched off and on. Now dropped when the client goes, and
  after 60 s with nothing coming in. To try: stop an update halfway, connect again, read the logs.
- **The next release: 1.6.0-beta.3, for the T-Deck only, on MeshCore 1.19 (v1.5.0 went out on 1.18).** Beta 2 is on
  the user's T-Deck since 2026-12-26 (a battery run to empty, its Bluetooth update done), never tagged. Its
  code and beta 3's looks are on GitHub (420e533, d4088b2: CI green, tdeck-pm built there too). Then: the
  run's logs read; VESPER_VERSION to beta.3; that on the T-Deck for 3 or 4 days; push, CI green, the notes
  read once more, the tag. The release workflow itself is only proven by that first tag. The
  SF32 joins at 1.6.0 (or the next beta) when it can be flashed. On the T-Deck, look at the longer
  version text: the start screen, About > Device and Credits. (beta.1 was only ever a file sent to the user.)
- **One T-Deck companion build (the user, 2026-12-26): tdeck-pm's, in beta.2.** `tdeck.zip` and the one
  `.vup` are it; tdeck_companion is still built for the bootloader and partition table. Settings >
  Battery > Sleep is on the T-Deck now and works there (until beta.2 the row was hidden and the
  setting ignored). To try: Sleep off, the screen dark 10 s on battery, awake in the usage list.
  Later: the scripts and the debug build on one folder; the repeater and room server moved.
- **The recovery screen (2026-12-26, src/tdeck/TDeckRecovery.cpp): opened on the T-Deck by `wremote.py ...
  recovery` (2026-12-26 19:57, beta.2), and the user says it worked.** Not tried: "Yes, go back" for real,
  and three real crashes: with USB at hand, tdeck_pm_recoverytest (crashes at 90 s, three times), then
  tdeck_pm flashed again. To look for in the log: "Recovery screen shown".
- **The backup before a Wi-Fi update skips /bl/ (saved adverts), 2026-12-26.** They were 350 of 379 files.
  Measured on the T-Deck with beta.2, from the PC over the phone's hotspot: the list 1.8 s (was 79), 29
  files copied in 8.2 s (was 3 min 50 s). The app (1.2.1) does the same: its next update will show.
- **The app's Wi-Fi link is for any board (app 1.2.0, 2026-12-26): not yet used with a board.** The
  board says what it is ("info", src/vesper/BoardInfo.h; `vesper info` has id= and wifi=1). To try:
  logs read from firmware before and after 1.6.0-beta.1 (the old one: by its greeting), the logs kept
  by app 1.1.0 still offered.
- **The Vesper app's T-Deck over Wi-Fi (app 1.1.0, 2026-12-26): reading the logs works (the phone's hotspot).**
  Logs and signed updates straight from the phone (app/README.md). An update from the app: tried against a stand-in only.
- **SF32: Region and Spam filter opened the wrong menu: fixed 2026-12-26, built, not yet on a
  board.** In Settings, Radio > Region (in v1.5.0 too) and Messages > Spam filter showed the page's
  swipe-up menu: their builders were inside a T-Deck-only `#ifdef`. On the SF32's first flash, look
  at both on its screen (their rows were never seen there); Find nearby sends: ask first.

- **MeshCore 1.19.0 (released 2026-12-03): built 2026-12-09 (all six + CI's repeater / room server),
  not yet on a board.** `lib/MeshCore` -> `../../MeshCore-1.19.0` (a git clone at companion-v1.19.0);
  `../MeshCore-main` (1.18) kept. `../meshcore-sf32-1.18-frozen`: the tree at 5215ca7 (1.18), only
  for the first flash below (its FROZEN.md); delete it after.
  Done: gen_meshcore.py (moved files dropped and their stale copies removed; the UI task made in
  main.cpp as before; MyMesh.h anchor; 1.18's getRecentlyHeard put back); our UI on 1.19's
  constructor / begin, MeshEventListener, discover constants ours; SF32: CommonGpsPrefs.cpp,
  repeater / room server on 1.19's server UI (src/platform/server_ui); tdeck-pm's list: the same;
  SF32 radio drops packets sent without a CRC (as 1.19's RadioLibWrapper); previews' hop count
  (getPathHashCount: a 2-hop message on a 2-byte-hash mesh showed "(66)"), snprintf there;
  ui_regions.inc notes (1.19 repeaters denying "*" now really drop unscoped floods); docs.
  The user's extras: Settings > Bluetooth > Name (ble_name: typed on the T-Deck, shown on the SF32;
  used from the next start); half-hour / 45-minute time zones (tz_offset in minutes: TZ_STEPS,
  the picker steps through the offsets places use; Wi-Fi zones no longer skip them; the SF32's
  Clock menu shows "+5:30" when "UTC+5:30" won't fit). Warnings checked against a clean 1.18
  build: nothing new of ours.
  Still to do:
  1. The user's order: first flash the waiting Vesper features on 1.18 (build them in
     ../meshcore-sf32-1.18-frozen; tdeck-pm builds into ~/.cache/vesper-tdeck-pm for both trees:
     rebuild in the right tree right before flashing), test them; then 1.19 on its own.
     2026-12-10: the T-Deck's unplugged run on tdeck_pm d36687f: 98 % -> 40 % in 24.5 h, no crash
     or restart logged (board-logs/2026-12-10_1055_tdeck_after_unplugged_run). It did not go off: the
     card's battery.csv (board-logs/2026-12-10_tdeck_sd_after_run) shows it running, screen off,
     3.56 V, until at least 10:51 (uptime 103185 s), then it restarted by itself at ~10:54 on
     battery (the user saw it come on; USB in 21 s later). No reason logged, so not a crash,
     watchdog, brownout or freeze note: a power-on type reset (a power interruption?) or one the
     log skips. Done (main, 1.19): the T-Deck logs every
     start as the SF32 does ("Started. Before: power lost / normal reboot / power off (menu) /
     crash / ...", with rst / r0 / r1 / wake codes): if it happens again, tap the entry in Logs.
     Then flash and leave it unplugged again before tdeck_pm goes default. The frozen 1.18 tdeck_pm is
     on it now (flashed 2026-12-10 ~11:00; identity, contacts, channels, prefs checked the same
     after): the user tests the 1.18 features next.
     Unexplained (not blocking): on the boot after, it alerted "Battery 2%: charge soon" with the
     cell at ~3.53 V (~29 %): 2 % on the T-Deck curve is ~3.42 V, so the first reading at start-up
     sagged ~100 mV. The empty-battery check acts on one reading at the very start (3400 mV): a
     slightly deeper sag would power it off as "battery empty" at ~40 %. Fixed (main, 1.19, both
     boards): for 45 s after a start on battery the shown % is the battery history's newest, the
     low battery alerts wait, and the T-Deck's empty check doesn't count (unless the start was a
     power dip or right after an empty power-off). Untested on a board.
     Its effect seen: plugged in after that start, the shown % climbs from the bad 2-3 % at the
     charging pace (the T-Deck can't read the cell on USB): 12 % at 11:25 for a ~45 % cell. It
     corrects itself on unplugging (the voltage again).
     1.19 also brings Settings > Display > Resume (5 min by default on both boards; Off, 10 s,
     1 min, 5 min, 15 min, Always): check it keeps the screen 5 min and that an older settings
     file keeps every other setting (prefs SFUO).
     Settings > Display > Wallpaper (2026-12-10, the user's layout; untested): screenshots of
     Normal and Glass with each picture, the switch off in both (Glass: plain background as
     "None" was), Match theme (Sakura: Petals, Magic: Arcane; Style change too), scrolling a long
     menu and the conversation list in Normal with a wallpaper (no solid bands, speed OK), a
     popup, the always-on clock (plain), low power (off), and on the SF32 after a light sleep
     (the picture comes back, not garbage). The upgrade: Glass + a picture -> switch on; Glass +
     None -> off; Normal -> off. Alchemy face moving in Gentle; the Wi-Fi page now times out with
     remote access on.
  2. On the board (save data first): DM and #zixx, adverts, discovery, the phone app's contact
     sync, the desktop app over PC link, regions, prefs kept (time zone), tdeck_pm's data
     partition intact; Bluetooth > Name (typed, restart, the phone sees it; empty: back to
     MeshCore-name; the MeshCore app itself still lists and connects to a renamed node, and a
     paired phone reconnects without pairing again. Known (MeshCore issue 1769): the third-party
     MeshCore-Open app matched "MeshCore-" names (a later version searches by the service UUID);
     too long a name makes an ESP32 advertise as "ESP32": typed names capped at 20); a half-hour zone (the picker, the clock, the Clock menu on both boards).
     The SF32, when it can be flashed: packets still arrive (the receive count climbs, a #zixx
     "test" gets its reply): its new CRC-flag read is untested, and a misread would drop them all.
  Checked (2026-12-09, no change needed): 1.19 calls board.setAdcMultiplier(0) at every start: the
  SF32 takes 0 as its default 1.0, the T-Deck has none (MeshCore's no-op); TDeckRadio::recvRaw goes
  through MeshCore's, so its no-CRC drop applies there; 1.19's UTF-8 check on DM text touches none
  of ours (meet: raw packets; node battery: requests; the bot: plain text).
  3. Later, on its own: RadioLib 7.8.1 (upstream's pin; ours already has what 1.19 calls).
     TDeckRadio's light sleep leans on RadioLib internals: an unplugged run before and after.
  4. v1.6.0 ships on 1.19. (v1.5.0 was to, but went out on 1.18, 2026-12-03; the repo moved to 1.19 on
     2026-12-09. ../release-notes-1.5.0-draft.md had 1.19 items: old.)

- **Swipe down opening quick settings: fixed 2026-12-09 (shared code, both boards).** Found: a
  conversation (T-Deck; opened from the Messages page's swipe-up menu) had no up/down swipe
  handling, so a swipe down fell through ui_navigation.inc's chain to `openMenu(MENU_POWER)`,
  quick settings; the typing screen the same. Now a conversation's swipes scroll its history (down:
  older, 8 lines), typing ignores them, and only the pages and the message view open menus from
  a swipe (any other screen ignores up/down rather than opening quick settings). Still to check on
  the board.
- **Page menus reworked 2026-12-09 (the user's choices; checked by reading code and measuring
  labels against both fonts, not yet seen on a screen).** Battery and Advert pages: their settings
  rows inline (no "X menu" hop); Clock / Bot / Starlit link with "X settings"; Share QR -> Share
  contact; Nodes: Battery check; Messages page (T-Deck): Mute channels (was 5 steps deep); Radio:
  advert sends removed; Signal: Ping every; Activity page: Busy -> Airtime, "packets per hour,
  since restart"; Power page hold: Reboot / Power off again (was opening quick settings). To do
  after the tdeck-pm run: on the debug build, `wake`, then screenshot every page menu (careful
  around quick settings: SOS) and send the user one contact sheet to judge by eye.
  Gestures (2026-12-09, the user's choices after an advisor review): full-screen views (QR, Band
  scan, LoRa networks, About, Logs, Theme, zone/hour pickers, Friends, radio editor) close with a
  swipe DOWN only (up did too); Band scan / LoRa: a tap only hints, a 1 s hold clears (a tap wiped
  them); SF32 message view: mark all read needs a 1.2 s hold (was 0.7, beside tap = next). On the
  board: scripted rt swipes + shot on the debug build; open a known DM or #zixx explicitly, never
  step through conversations blind (#emergency).
  Menu order (2026-12-09, the user's choices): Settings = Screen, Sound, Power, Clock (moved up
  from Screen), Mesh, Bluetooth, Wi-Fi, GPS, Starlit, SD card, Storage, Logs, About (Back: here).
  Sound = Volume, Alerts, Muted (was "Channels"), Theme, Direct, Channel, Events, Taps. Mesh:
  Region before PC link. Wi-Fi: Networks right after the status row. Reboot menu titled
  "Reboot / off". Default page order (T-Deck Plus): GPS after Radio (a saved order keeps its place).
  Not done: rows that open a submenu look like toggles (no marker): judge on the screenshot sheet.
  Submenus simplified (2026-12-09): Night's "Dim to" only while Dim is on (Theme already hid
  Backdrop / Tilt light outside Glass); Low power's rows folded into Settings > Power (its
  2-row menu gone; the quick tile's hold opens Power); Bot: Daily max / Repeat / Gap under
  "Limits"; Region scan results: "Found: 3 of 12" and "If None: works / partly / blocked".
- **Gestures closer to Wear OS, 2026-12-10 (built, 1.19 tree only, not on a board):** SF32 buttons
  = Home (not on the SOS screen: a press still cancels the countdown); back = swipe right from the
  left fifth, following the finger (springs back short of halfway unless flicked); hold the clock
  / Clock > Face / the button's hold on the clock = a face picker; All read button in the message
  view. To try: a back swipe let go early (springs back) and past halfway (goes back), one begun
  mid-screen (nothing), in a long menu and on Quick settings' slider; the picker both ways; All
  read's tap target; Home from a deep menu, the radio editor with changes (its Save question)
  and during an SOS countdown (cancel, not Home). Galaxy layout (the user's choice): swipe up stays
  menu + Settings; pages don't wrap; swipe right on the clock = messages (SF32: unread, or "No new
  messages"; T-Deck: Messages). To try: both ends of the pages, a slow and a quick swipe right on the clock.
- **Settings regrouped, 2026-12-10 (both boards, built, not flashed; 1.19 tree only):** after
  comparing Galaxy / Pixel watches, Meshtastic (BaseUI, MUI), MeshCore UIs (stock, Ultra, Meck),
  Flipper, Garmin: eleven groups, one tap each (the user's choices): Radio (Edit radio, RX gain,
  Region, Adverts, Resend), Connections (Bluetooth, Wi-Fi, GPS, PC link), Messages (Alerts, Muted,
  Spam filter), Sound, Display (+ Theme, Pages, Motion), Clock, Modes (Night, Low power),
  Battery (+ Colors, Sleep), Safety (SOS), Extras (Bot, Starlit), System (SD card, Storage, Logs,
  Reboot / off, About). The Vesper app's tabs follow (the board's list, same groups and order).
  To try: every group opens and Back lands on its row; Edit radio from Settings > Radio returns
  there (saved and discarded); About and Logs return to System; Quick settings' holds (Quiet =
  Messages, Low power = Modes); the app's tabs. Later (not decided): the Back rows. (Switches
  and the T-Deck's name: done, below.)
- **SF32 message history, 2026-12-10 (built, not on a board; 1.19 tree only):** the T-Deck's
  conversation store (ui_messages.inc) on the SF32 too, read only: no page (the user's choice), a
  swipe right on the clock always opens the conversations (the user's choice; it said "No new
  messages" before). It keeps what arrives and what the phone sends through the board
  (SF32SerialBLEInterface's frames: sf32WatchPhone). Every send path stays T-Deck only. The store's
  memory: a fixed 256 KB block of PSRAM (msgAlloc). About > Storage gains its Messages row. To
  try: a DM and a channel message in; a reply from the phone shows as "sent (phone)" then
  "delivered"; a conversation's history scrolls with a drag; a tap on a sender opens their card;
  swipe right / Back return; after a reboot the history is still there; a light-sleep night with
  messages arriving (the index saved, nothing lost: the store is in the retained PSRAM section).
  Never tap into the #emergency conversation in that list: screenshot before each tap.
- **Typing in the Vesper app, 2026-12-10 (built, not on a board; 1.19 tree only):** text (`t`) and
  list (`l`) settings in the app's protocol: node name (System), Bluetooth name (Connections),
  region (Radio), the spam filter's blocked names and words (Messages). Checked by the same code
  as the T-Deck's keyboard (nodeNameSet, bleNameSet, spamAdd, regionSet). To try on each board: a
  name with spaces, one with a comma (refused), one too long (refused, the reason shown); a word
  added and removed; a region set and set back to empty (None); an older app build skips them.
- **T-Deck repeater and room server, 2026-12-10 (built, not flashed, so ci/publish.sh keeps them out
  of releases; 1.19 tree only):**
  `tdeck_repeater`, `tdeck_room_server` (tdeck/platformio.ini; CI packages tdeck-repeater.zip,
  tdeck-room_server.zip). To try: flash the repeater (ENV=tdeck_repeater ./flash.sh, data saved
  first); the same public key as the companion (identity shared); MeshCore's screen readable on
  the 320x240 LCD, trackball click wakes it, hold powers off and on; config.meshcore.io over
  USB; a login from the phone; then the companion back (its contacts and settings still there).
  Not in tdeck-pm (no light sleep for them yet).
- **T-Deck Battery Usage, 2026-12-10 (built, not flashed; 1.19 tree only):** Settings > Battery >
  Usage on the T-Deck too, from its own table of currents (ui_usage.inc), with GPS and Wi-Fi rows.
  The T-Deck's numbers are estimates: calibrate them with the USB power meter and the unplugged
  run's battery log (the normal build never sleeps; tdeck_pm sleeps ~87 % of dark time). To try:
  an unplugged hour, its average against the battery's fall.
- **Switches, About, node name, 2026-12-10 (both boards, built, not flashed; 1.19 tree only):**
  on / off rows that flip on a tap are drawn as switches (the knob slides); rows that open a
  submenu keep On / Off as text (the user's choice). Settings > System > About is a menu: Name
  (T-Deck: typed, checked with MeshCore's name rule; SF32: "Set it in the phone app"), Device
  (versions, board, chip, CPU, flash / PSRAM on the T-Deck, screen, radio, GPS, free RAM, up
  time), Storage (used / left; the T-Deck's old Storage menu moved here from System), Credits.
  To try: a switch flipping (the slide, both themes and Glass), long labels beside a switch,
  muted channels and Pages as switches; the name typed (empty, a bad character, too long),
  then an advert carrying it; Device's two-line values; Storage's numbers against the phone app's.
  The T-Deck's Bluetooth name ("MeshCore-" + the node's) is cut at 20 bytes now (MeshCore issue
  1769: longer, phones listed it as "ESP32"): try a long name, then a restart and a phone scan.
  The SF32's at 29 (its scan response; longer, advertising didn't start): a long name from the
  phone app, a restart, a phone scan. SF32 Device: Flash (from the flash driver) and PSRAM (8 MB,
  the build's) to check against LilyGo's spec. Switch colours: every theme, Glass on and off.
- **T-Deck navigation fixes, 2026-12-09 (built, not flashed; also in the frozen 1.18 tree):** Back
  from a conversation's Messages list looped into the conversation; a conversation kept the
  screen on forever (counted as typing); Backspace twice quickly = Home clock (the user's choice
  over a trackball hold, which chooses in menus). To try: #public > Back > Back = Home; a
  conversation left alone goes dark; Backspace twice from a deep menu.
- **T-Deck PC link: tried 2026-12-09, works** (desktop app on /dev/ttyACM0: contacts, channels, and the #zixx bot reply arrived; old messages don't, as on any MeshCore node: the phone had already collected them). Settings > Mesh > PC link (normal builds
  only: debug builds' tools use the port, so it's off and hidden there). TDeckStubs.cpp's
  SF32UsbInterface as the SF32's: connected once an app sends a frame; console text paused
  meanwhile (VesperConsole.h's VCON_PRINT*, rt_kprintf and LOG_E/W routed through it). Not
  pausable: ESP-IDF's own error logs (CONFIG_ESP_CONSOLE_SECONDARY_USB_SERIAL_JTAG, level 1:
  errors only, rare). To test after the run: meshcore-cli (or the Python library) over
  /dev/ttyACM0 with PC link on, Bluetooth app at the same time; check the console comes back on
  unplug. Note flash.sh's save uses esptool (bootloader), unaffected.
- **T-Deck battery usage (asked 2026-12-09): waiting for a USB power meter** (the user's
  parts.md, outside the repo). Then measure each state once on a full battery (screen on / off,
  asleep, GPS, Wi-Fi sync, Bluetooth, sending) and port ui_usage.inc with T-Deck draws; the same
  model can smooth the battery % between voltage readings. No guessed numbers before that.
  Also settled: no charge limit (TP4065B fixed 4.2 V, its CHRG pin only lights the LED), no
  rotation (180 only, declined), tap to wake stays (off by default; keyboard / trackball wake it).
- **Clock accuracy: T-Deck part built 2026-12-09, not yet tried.** Debug `clock` (USB and Wi-Fi
  remote) + tdeck/clockcheck.py (offset vs the PC's clock, quickest of 40 round trips; --every MIN
  for drift; `wremote.py clock`). Kept NTP's fraction (TDeckDevices.cpp: writing the same second
  is skipped). GPS: each second's burst start is timed; within 30 min of an NTP sync the
  module's sentence delay is learned (running average, /vesper_gpsdly); after that, away from
  NTP, the clock is set to RMC + delay to the microsecond when 3 seconds in a row are >= 20 ms
  out (by the smallest). To test after the run: debug build, clockcheck.py right after a Wi-Fi
  sync, then with GPS only over hours. Left: (3) the SF32 from the T-Deck's adverts (needs the
  user's pick of source; don't hardcode a key in the public repo; limit backward steps, never
  before our last advert's time), (4) sleep clock sources (measuring).
- **Clock accuracy (asked 2026-12-09; after the tdeck-pm unplugged run).** The user wants the
  clocks as close to GPS time as possible. (1) A debug `clock` command (both boards): the time to
  the millisecond, plus a PC script that times the seconds rollover against the PC's NTP clock
  (offset to ~1 ms; drift from two readings hours apart). Also log each GPS correction's size.
  (2) T-Deck: keep NTP's fraction: TDeckWifi.cpp's `rtc_clock.setCurrentTime((uint32_t)t)` after
  SNTP re-sets the clock with tv_usec = 0, dropping up to 1 s. GPS: set from RMC + the module's
  typical output delay, and correct sub-second (now only at >= 2 s out). (3) SF32: take the time
  from the user's own T-Deck's adverts (its key only, zero-hop only; ~1 s), which may also pull a
  fast clock back (phone syncs can't: setCurrentTime never moves back once synced). (4) Compare the
  sleep clock sources by measured drift: INT_RC (now) vs INT_8MD256. No GPS PPS: the L76K board's
  J2 pin 1 is PPS, but the Plus main board doesn't route it to a GPIO per LilyGo/Meshtastic pin
  lists; the user won't open the case to solder. Optional check: watch spare inputs for 1 Hz.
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

## Publishing the Vesper app (the user, 2026-12-21: "we will def want to publish it as well at some point")

- **Its own signing key: made 2026-12-26** (`~/.config/vesper/app-signing.p12`, `.pass`; the user's OK).
  app/README.md, Signing. The user's phone goes over with `tools/app_bridge.sh`'s APK, no data lost:
  rehearsed on an Android 16 emulator (1.2.1 debug key, the bridge, then an ordinary 1.2.2: files and
  permissions the same, the app opens; the new key without the bridge, and the old key after it, are
  refused). The old key keeps the "permission" right in the lineage: without it Android refuses the
  update (androidx's DYNAMIC_RECEIVER_NOT_EXPORTED_PERMISSION is redeclared). The key is in
  GitHub's secrets (VESPER_APP_KEYSTORE_B64, VESPER_APP_KEY_PASSWORD) and release.yml builds the APK
  (ci/build-app.sh) since 2026-12-26; proven only by the first tag.
- **Where: GitHub releases, with the firmware (the user, 2026-12-26)**, CI building and signing it. Later
  maybe F-Droid or Google Play (Play needs a developer account, a privacy policy and
  its data-safety form; F-Droid builds from source itself).
- **Before: done 2026-12-26 (app 1.2.3), checked against each provider's own page.** app/PRIVACY.md,
  app/RELEASE_NOTES.md (for its first release). OpenStreetMap, USGS, the terrain tiles and GitHub: fine
  with the credit fixed (it could sit behind the phone's navigation bar, named the wrong map at eye
  level, and had no licence page: now About > licences > Map data). Unused "start at boot" permission
  removed. To look at on the phone: the credit on the Map, flat, 3D and eye level.
- **Later, smaller**: a button to delete a chat (removing a contact keeps its messages); expired tiles
  asked for with If-None-Match; opening the Map asks Amazon for the ground height at every known
  repeater, even off screen (in PRIVACY.md); chats are in Android's own backup, on purpose (a new phone
  keeps them), and PRIVACY.md says so.
- **Never publish the app in a full release of its own**: GitHub would call it the latest, and the app's
  firmware check would find no firmware in it. With the firmware, or as a pre-release.
- Google plans to want developers verified for apps installed from outside its store (2027): look
  again before then.
- **Looked at as a new user would, 2026-12-26** (the real app against the simulated T-Deck, a Galaxy S25
  Ultra's size):
  - Done in 1.2.4: the "Repeaters" tab's name fits; one time for a message, in the list and the chat
    (ChatMessage.shownMs); Copy text on a long press; the app's version in both Abouts.
  - Done in 1.4.0: feet or meters, the battery in % (from beta 3), the wording, the cards' colours.
  - Done in 1.6.0 (2026-12-27): a dot in each theme's colour (lib/board_themes.dart, held to the board's THEMES by a
    test), a contact's Position opens the map on it, opening a chat no longer notifies during a build.
  - Left: a contact's page says its name twice.
- **The T-Deck's screens, the same day**: messages are the smallest text on the screen, menus the biggest: a
  text size setting for Messages. The conversation list's previews end mid-word with no "...". Labels to
  clear up: Wi-Fi > "Clock  Off" (its status), Modes > "Auto at" (low power's), Bot > "Channels  DM".
  14 pages to swipe through on a new board.
- **Bugs the simulator found, fixed 2026-12-26** (in the working copy; tried in the simulator on both boards, not
  on a board. Beta 2, on its battery run, doesn't have them: the next build is beta 3):
  - Wallpaper in the Normal style: in a menu longer than the screen, pieces of other rows showed between
    the rows (SF32Display::clearRows read past s_wall's end; since the wallpapers, not in v1.5.0).
  - The Message reader kept 77 characters of a message, with no "...": now all of it (7 lines, then "...").
    Conversations always had all of it, on both boards (the SF32: a swipe right on the clock).
  - The clock's "(mesh)" is small beside the date: on the SF32 it ran off both edges.
  - SF32 Activity page: the graph's scale was drawn over "since restart" (a shorter label).
  - The frost's grain hash no longer overflows an int.
- **The SF32's screens, the same day**: the page icons (Advert, Bot, Discover, Power) are blocky beside
  the smooth text; Starlit's hint line is too dim; "0 nodes OK, 2 on 1-byte" on the Bot page needs plain
  words; 13 pages to swipe through.
- **As an artist would see it, 2026-12-26** (ideas, nothing decided): no look of Vesper's own (the boards'
  default is MeshCore's blue on slate, the app lavender on navy with grey cards): one evening palette for
  all three, from Starlit's purple. Three drawing styles (flat cards, blocky page icons, Starlit in 3D):
  redraw the icons with Quick settings' smooth strokes. Text is either very big or very small, and
  menu rows are as big as the title: a size in between. The clock's battery is loud and crowds the
  round faces. The app's home screen has none of the character: Starlit or the evening sky there.
  **Built the same day, all three (the user liked them all; mock-ups: docs/design), for beta 3 and app 1.5.0,
  not on a board or a phone yet:** themes Night, Dusk and Afterglow on both boards; the page icons as
  smooth strokes on the SF32 too; a text size between 1 and 2 (TEXT_MID) for menu rows, conversations and
  the Message reader (a long message goes back to the small one); the clock's battery small and grey, no
  voltage (it's on the Battery page); the app's own looks (lib/look.dart, those three and Classic) and its
  home screen's evening. To see on a board: menu speed, and scrolling a long conversation (600 lines kept).
  **The rest of "its own identity", the same day (beta 3, app 1.5.0; not on a board or a phone yet):** a board Vesper
  never ran on starts in Night with 7 (SF32) or 8 (T-Deck) pages, the others in Display > Pages; one in use keeps
  everything (`vesperRanBefore`, ui_prefs.inc: tried with beta 2's files, both ways). The start screen's evening
  (`drawEvening`) and the app icon's; the clock's envelope in strokes; no dim text on Starlit, Bot, Ping or the
  start screen; the Color face's date readable at every hour; the T-Display's Radio page has room for "-112 dBm". Plainer words
  on both. The app draws the board's own Starlit, alive (lib/starlit.dart: ui_pet.inc's drawing, change them together)
  and its Settings are in two cards, the board's and the app's. The app shows the board's own % ("vesper batt"; an older Vesper: volts) and feet or meters (lib/units.dart).
- iPhone later (a Mac and an Apple developer account).

## Firmware updates over Bluetooth (2026-12-21: the T-Deck's built)

- **First update over Bluetooth: 2026-12-26, beta.2 over beta.2, the user says it worked** (the log not
  read yet: "Firmware updated over Bluetooth", "Update confirmed").
- **First test on the T-Deck** (the user's phone), the rest of it: a dropped
  link carried on, a refused package (another build), the rollback (a signed build that crashes),
  and the first connect after the firmware that adds the service (Android's kept list of the
  board's services: the app reads it again if the update service is missing).
- **The GitHub secret**: added by the user 2026-12-21 as `RELEASE_SECRET_KEY` (release.yml passes it
  to the build as `VESPER_UPDATE_KEY`). Proven only when the first release with it runs.
- **SF32**: SiFli's DFU (example/ble/peripheral_with_ota, middleware/dfu_v2): a partition table
  with DFU_FLASH_CODE (~384 KB) and a download region, and bootloader changes, all by USB once
  (when its USB-C works again). Then the same package format and the app's same screen.
- **T1000-E** (plain MeshCore now): Nordic's own DFU, when Vesper runs on it. Ask before flashing.

## SF32

- **Re-check its settings** (flashed 2026-11-30 with everything to date, CR 8 set): the V28 to V29
  change earlier that day reset low power, tap to wake, bot limits, battery graph / warning /
  charge limit, pet sound and Resend to their defaults.

## T-Deck

- **Remote input with the screen off: fixed 2026-12-09 (both boards' shared touch code).** The
  2026-12-05 "can't leave quick settings" was the screen timing out between steps: remote taps,
  swipes and drags were dropped while it was off, and `shot` sent the last frame drawn, so it looked
  stuck. Now a remote tap / swipe / finger down on a dark screen wakes it (as a real touch does, the
  touch itself not acted on), and `shot` adds " off" to its SHOT line when the screen is off
  (remote.py / wremote.py print a note). (remote.py `key back` sending 27 was right all along:
  injected keys are UI codes, and 27 is KEY_CANCEL, what Backspace maps to; 8 would do nothing.)
  Still to check on the board (debug build). (SOS sits on quick settings: don't test by pressing blind.)
  Also added 2026-12-09: a `wake` command (USB debug remote.py and the Wi-Fi remote, T-Deck):
  the screen on as a key press; `wakehard` also resets the backlight chip and sets the panel up
  from scratch (TDeckPanel.cpp tdeck_panel_rescue), for a screen a normal wake doesn't bring back.
  Taken in the UI loop (vesper_wake_req). Not yet tried on the board.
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
- **GPS power save: tried 2026-12-04, not used.** The M10's 1 Hz cyclic tracking (CFG-PM-OPERATEMODE
  2; ~4-5 mA less by u-blox's figures, not the 10-20 first guessed) lost the indoor fix after ~40 s
  and heard no satellites at all for 5 minutes; back to full power it searched again. Could be
  retried outdoors only (e.g. while the coverage log runs on the move). Debug: gpsubx CLS ID bytes.
- **GPS:** a fix indoors at last (2026-12-01: 4 satellites used of 8 heard, the page showing a
  position). Still to check: the clock taken from GPS (Wi-Fi set it first here) and the fix while
  moving (a drive, with the coverage log).
- **Maps.** Undecided; the GPS is the groundwork.
- **Quick settings: built 2026-12-03 (both boards; checked on the T-Deck).** The swipe-down panel:
  brightness steps, tiles (tap on / off, hold their page), Screen off / Power / SOS (hold). Left:
  the SF32's look (3 tiles a row, its square screen: when its USB socket is fixed); the README's
  power-menu picture (an SF32 screenshot) to retake then.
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

- **Phone sync: measured 2026-12-03 (T-Deck, the user's phone, 323 contacts, full downloads).**
  60 ms between notifications (MeshCore's): 34.3 s; 30 ms: 20.8 s and 19.0 s; 20 ms: 19.8 s; every
  contact arrived each time (the user checked the app). Below 30 ms the main loop's pace limits it
  (MeshCore hands over one contact per loop pass). **Done 2026-12-05:** frames sent by a task of
  their own, up to 6 contacts handed over a loop pass: 338 contacts in 11.6 s at 30 ms, 8.3 s at
  20 ms, 6.7 s at 15 ms, all arriving (the user checked); the T-Deck now uses 20 ms. Channels: 40 asked
  one at a time, ~3 s.
  **The SF32:** still 60 ms (sf32_ble_gap_ms); its SiFli Bluetooth stack untested at 30; its
  storage answer (statfs) not measured. Its USB socket is broken (2026-12-01): flashing waits.
- **CPU speed and file opens (done 2026-12-04, T-Deck):** a still page (no frame for 0.5 s) runs
  at 80 MHz like the screen-off state (each frame puts 240 back first; a change takes <0.2 ms).
  LittleFS is CPU-bound (~3x slower at 80 MHz: 130-150 ms an open), so every file operation of the
  main loop puts 240 back first (TDeckStorage.cpp: FastVFS in LittleFS's place). Measured (debug
  fsstats): quiet, ~1 open in 3 min; opens 22-37 ms from a still page; start-up ~1.5 s of opens,
  mostly the sf32_* settings files at ~50 ms each (merging them: ~0.5 s off start-up, later).
- **Light sleep (tdeck-pm/, experimental, 2026-12-05):** Vesper built with ESP-IDF 4.4.7 from
  source (Arduino as a component) so power management can sleep the chip between loop passes
  with the screen off. Works: ~87% asleep with the screen off; a #zixx bot reply arrived and the
  phone stayed connected over Bluetooth while asleep. USB doesn't come back after a sleep by
  itself (the PC gives up): the D+ pull-up is let go for 20 ms when sleep ends on USB. GPS: awake
  it holds sleep off (its serial port), so with the screen off it wakes for a fix every 5 min (90 s
  at most; 5 min for a cold start; no fix: gaps 5/10/20/30 min); ~72% asleep with the GPS on.
  Indoors here the GPS hears no satellites at all. Battery run 2 (2026-12-05, unplugged, partly in
  a car): 98% to 87% in ~6 h (4118 to 3938 mV; run 1 on the normal firmware reached that voltage
  in ~3 h), light sleep with the CPU powered down asleep, so not comparable with later builds.
  **It froze** between 23:09 and 00:09 at 87%: dead to the trackball and USB until the power
  switch, nothing in the event log. 2026-12-06: a test reproduced a chip that never came back
  from sleep with its CPU powered down (Arduino's sdkconfig has PM_POWER_DOWN_CPU_IN_LIGHT_SLEEP
  on; unused until PM was): the RTC watchdog's system reset didn't revive it. Now: CPU kept
  powered asleep (prime suspect, not confirmed), a freeze detector (main loop stuck 60 s: the
  watcher crashes it on purpose; the watcher stuck: the RTC watchdog, counting asleep, restarts
  the chip after 90 s, a full RTC reset 10 s later if that doesn't take; "Froze: ..., at: <where
  the loop was>" in the event log; debug `freezetest loop` / `freezetest chip`, both tested), no
  sleep during the microSD backup (it runs at midnight, inside the freeze's hour; a manual
  backup asleep didn't freeze), and USB always re-plugged when sleep ends on USB (it stayed dead
  once: the PC's setup failed halfway as the chip fell asleep). Run 3 (2026-12-06, CPU powered
  asleep): **no freeze in 16.5 h**, 98% to 61% (run 1, normal firmware: 9 h). The next unplug
  crashed at the daily Wi-Fi clock sync (2026-12-07 02:58): core dump: sys_evt in wifi_calloc,
  the heap's free list already corrupt, the main loop in Wi-Fi's start; first Wi-Fi start with
  light sleep on (earlier syncs were at boot, on USB). Now: no light sleep while Wi-Fi is on,
  switched off before it starts (tested: debug `wifisync` with sleeponusb, USB up through the
  sync, asleep after, no restart). Run 4 (2026-12-07 18:00 to 12-08 13:50, ~20 h): 99% to 52%,
  61% at ~16.5 h (as run 3), no freeze or crash; the midnight microSD backup ran on battery
  (awake, 19 s) fine. It didn't reach the daily Wi-Fi sync (due ~17:56). Run 5 (2026-12-08
  14:08 to 20:37): a Wi-Fi sync on battery, asleep (debug `wifisync 420`, delayed so it fired
  unplugged, screen off, GPS in its gap): synced at 14:14:33, no freeze or restart (6.7 h
  uptime), 58% to 42% in 6.3 h. Pin states asleep (2026-12-08, debug `pins` / `pins asleep`,
  the pads read as light sleep switches on, screen off): no pad has SLP_SEL set and this build
  doesn't isolate pads, so all keep their running setup asleep: peripheral power on (GPIO10),
  every chip select high (radio, SD, screen), radio reset high, backlight and screen DC low, I2S
  out low, UART TX high. Floating inputs (input on, no pull, nothing drives them with the mic
  idle): GPIO14, 47, 48 (mic codec), 38 (MISO, all selects high). Now tied each time sleep
  switches on: pull-downs on the mic pins, a pull-up on MISO (as SD cards want); checked with
  `pins asleep`. (The test after it: USB stayed dead after sleep on USB until a replug, the PC
  saw the replug but the serial link didn't come back: the known USB flakiness, not the pins.)
  2026-12-08, toward the default: tdeck_pm is now a normal build (debug tools in
  tdeck_pm_debug; one sdkconfig for both) with the freeze detector in it (TDECK_WATCH). Updates
  tested: normal firmware to tdeck_pm over Wi-Fi (confirmed, data unchanged); tdeck_pm_debug to
  tdeck_pm_crashtest (rolled back). Found on the way: the detector killed a Wi-Fi backup (its
  "ls" of 376 files holds the loop 70 s): frames sent/received now count as progress
  (tdeck_alive). **Next:** a day unplugged on the normal tdeck_pm build (crossing a daily sync and
  a backup); if clean, make it the default (done: the one companion build from 1.6.0-beta.2): CI (ci/build-tdeck.sh) to build tdeck-pm,
  with the normal build's bootloader and partition table in tdeck-full.bin, and its licence
  notices (ESP-IDF built from source). (2026-12-04: missing VESPER_FS_REDIRECT reformatted the data partition; restored from the
  backup; an #error guards it now.)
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

- **Spam filter: built 2026-12-09 (both boards), not yet tried on a board.** Settings > Spam filter
  (the user's pick: top level, after Sound): Filter (off by default), Repeats (Hide: the same text
  of 12+ chars again on the same channel within 30 min, whoever sends it), Blocked (names, '*'
  wildcard; DM senders by key), Words (typed on the T-Deck; the row shows on the SF32 only if
  some exist), Hidden (the Logs screen listing the last 20; tap for the whole message and why).
  Message view menu: Hide sender (blocks, and turns the filter on). Hidden = no sound / wake /
  banner / conversation / unread / bot reply; the phone still gets it. Channels carry no sender
  key: blocks there are by name only (told the user). Rules: src/vesper/SpamFilter (tests/host:
  every rule, the never-hidden cases, the /vesper_spam byte format); the file read and written in
  ui_spam.inc; menus ui_spam_menu.inc (they reuse list codes inside their own menus). Later:
  Hide sender in the T-Deck's conversation view; an on-board test with a fake channel only.
  Never hidden (added the same day): SOS texts ("SOS..." / "SOS!"), channels named like
  "emergency", and the channel Settings > SOS sends to.
- **Spam filtering (asked 2026-12-05; idea from mcfl.neocities.org/blog/01-block-spam/).** That
  post: UK public-channel spam from one person under changing names; app-side filters (MeshCore
  Open: word filters, hide duplicates, long-press "spam" that hides similar ones and learns; block
  sender) and repeater forks with regex rules (`filter add sender=...` / `text=...`, stats). For
  Vesper (both boards: what the board itself shows, sounds and wakes for; the phone app filters
  its own copy): word / name rules (case-insensitive, matched on the sender name and the text),
  hide repeated identical messages, block a sender (by key, so a name change doesn't escape: and
  by name pattern for new keys), a "Hidden" count with a way to see what was hidden, per channel
  or all. Rules set on the T-Deck (keyboard) and shown on both; maybe from the phone/Wi-Fi remote.
  Ideas only: the forks' and apps' licences not checked, no code from them.

- **Starlit random events: built 2026-12-03 (both boards; checked on the T-Deck).** A visible
  d20 every 10 min of screen time (Events: off / rare / normal / often), 10 events by rarity, a
  shiny gold variant, taps (catch a star, pop bubbles), the Journal. Also done the same day: a
  3D d20, the free roll (every 12 h by the clock), the mimic, seasons (snow / petals / motes /
  leaves). Then a polish pass (2026-12-03): sky events behind the Starlit (comet, meteor shower,
  aurora curtains, satellite, the rain cloud), glowing and bigger; snow in two depths; a patch of
  ground under what lands; shiny: a gold glow and a burst; a bigger die. And the T-Deck's full-
  screen animations ~20 fps (were ~13): the panel's send gives the shared bus to the radio every
  16 rows, so MeshCore's loop no longer waits ~31 ms a pass for it. 2026-12-04: each of those
  parts sent to a window of its own (not "carry on"), and a frame sends only the rows that changed
  (nothing when none did): the Starlit page ~130 of 240 rows, ~45 % less time on the shared bus
  (the comparison ~2.8 ms a frame; panel read back: matches). Then the T-Deck's drawing made
  cheaper (its compiler calls a software sqrtf and division, and its float unit is slow on
  dependent steps): lines visit only the pixels near them, the shaded shapes and soft glows in
  fixed point (two small tables), the glows blended in one multiply: the Starlit's drawing ~23.5
  -> ~13.5 ms a frame, events ~20 -> ~24-28 fps. (Drawing into internal RAM instead of PSRAM was
  tried: no faster.) Then (2026-12-04) the drawing files built -O2 (with -fno-gcse: GCC 8.4
  crashes otherwise), the busiest shapes in IRAM (~6 KB), and the comparison and the clearing of
  the next frame's buffer moved to core 0 with the send (clearing is PSRAM-bound, ~4.4 ms however
  it's done; esp-dsp's vector memset/memcpy no faster): the Starlit's frame on the UI's core ~21.7
  -> ~15.6 ms, aurora ~24 -> ~30 fps. Now core 0 is the limit during animations (compare + clear +
  ~17 ms of SPI for ~130 rows): sending by DMA (the CPU free while the bus sends) is what's left,
  a bigger change (the bus is shared with the radio through Arduino's SPI). Text ~1 ms a frame: not
  worth caching. The SF32's look: when the new one comes.
- **Screen sends by DMA (T-Deck): tried 2026-12-04, not kept.** Within the screen's turn on the
  bus, blocks of rows went out by GDMA while core 0 converted the next: the aurora ~31 -> ~36 fps,
  the radio's registers read right (30 000 reads during it), the screen right (read back). But the
  microSD read wrong whenever it was used while the screen animated (its start-up and sector reads:
  a card that was fine read as "5850 MB", no partition table), even with each block sent half
  duplex, the FIFOs reset and the port's settings applied after it; the card was never written
  wrong (checked: it mounts, its backups whole). Kept: the attempt as docs/experiments/panel-dma.patch;
  debug sdread / radiospi to test the bus. Next try: ESP-IDF's spi_master for the screen *and* the
  card (the bus shared by its own lock), or find what the S3's port keeps between a DMA block and
  the card's next transfer.
- **Sakura and Anime: built 2026-12-09 (both boards), not yet seen on a board.** At the end of
  THEMES (saved by index). Sakura: blossom pinks on plum. Anime: magenta on indigo with ink:
  themeInk (ui_theme.inc) outlines cards and buttons and gives cards a lighter top band (not in
  Glass). The Color grid scrolls (the user's pick): 4 rows in view, drag / trackball, the
  current one scrolled into view. Glass Backdrop "Petals" (glass_bg 4; cycle Aurora, Dunes,
  Blend, Petals, None): a still picture, previewed on the PC from the firmware's code. Also
  fixed: a swipe down on a scrolling Friends list called closeAbout.
  Theme review (2026-12-09, contrast measured on the PC): text on accent fills (Done / Apply,
  quick-settings tiles) now picks dark or light by contrast (themeOnAccent): white on Mono /
  Green / Sakura / Teal / Cyan accents was 1.1-1.9:1. Anime's accent lightened to FF70B8 (4.7:1
  on its cards). Petals made smaller and fainter, its glow softer: grey text on the frosted panes
  went from 2.0-3.3:1 to 3.8-5.3. Open (the user's call): ChattaMesh's accent on its cards is
  3.6:1: stays (the user, 2026-12-09: their mesh's colours). Rainbow's blue pages: fixed (less
  saturated around 245: at least 5:1 on every page). Post-run sheet:
  Anime in Normal style (menus, a Done screen) to see the two-tone band under row labels.
- **Magic and Alchemy: built 2026-12-09 (both boards), not yet seen on a board.** Themes at the end
  of THEMES (Magic: violet / gold / cyan; Alchemy, elemental: gold on dark stone, fire, earth).
  Faces 7 "Arcane" (a spell circle: rings, invented marks, minute points, hour point, one faint
  triangle) and 8 "Alchemy" (fire / water / earth / air triangles on a circle joined by one
  square; the circle turns once a day, the hour's element at the top and lit: 00-06 water,
  06-12 air, 12-18 fire, 18-24 earth; element colours fixed, line-work the theme's accent).
  Offered with every theme. Clock > Motion (shown with these faces; /vesper_motion): Gentle
  (slow turn, glow) / Full (counter-turning ring, sparks, a ripple each minute); ~12 fps, screen
  on only; low power uses Digital. Glass Backdrop "Arcane" (glass_bg 5): dusk glow, a faint
  circle, sparkles. Drawing shared with a PC harness (ui_faces.inc, FACE_PREVIEW) for previews.
  No religious symbols: rings, dots, arcs, single plain polygons only. Face names (the user's):
  "Arcane" (face 7) and "Alchemy" (face 8); Clock > Motion as built.
- **Two new themes (asked 2026-12-04): Sakura and Anime.** Sakura: cherry-blossom pinks on a soft
  dark background, petals in the Glass wallpaper. Anime: a bright, cel-shaded look (bold outlines,
  flat shading, a vivid accent). Original art and colours, nothing taken from a particular show.
- **A Vesper phone app (Android / iOS): started 2026-12-09, v1 = Settings (built, not yet on a
  board).** Flutter, in `app/` (see its README). The user's choices: Android first (the same code
  builds for iPhone on a Mac), one app at a time on the board's link (disconnect the MeshCore app
  first), Settings first. Board side: `src/companion_ui/ui_vesper_cli.inc`, "vesper ..." commands
  on MeshCore's CLI (CMD_RUN_CLI_COMMAND, so no new MeshCore codes; local only, never a remote
  admin); 40 settings in 6 groups (the app's tabs), each applied as the board's own menu row does.
  The T-Deck's board now passes CLI commands to its hook (it had no handleCommand).
  Needs: a flash with 1.19 (the code is on the 1.19 tree), then on the phone: pair, read, change
  a setting of each kind (switch, list, brightness), see the board follow; an open menu updates.
  Next tabs: message history, Storage, the coverage log (each its own command set, api=2).

- **A car repeater (asked 2026-12-20): a custom repeater firmware for a vehicle that's sometimes
  moving.** The problem: MeshCore remembers a route as the list of repeaters a message went through,
  so a route through the car breaks once it drives off (floods still get through; it falls back to
  flooding until a new route is learned). Directions to look at, nothing decided: repeat floods while
  moving without becoming part of learned routes (care: a route learned across the car's bridge has
  a gap once it's gone); a full repeater only once parked a while (the GPS: still for some minutes),
  lighter while driving; a smaller flood range while moving (MeshCore's regions / scopes) so a car
  crossing town doesn't flood everywhere; how often it adverts while moving. Research first.

- **Status page "Unread" vs the Messages page (found 2026-12-20, small).** Status counts the
  messages that came in since the last restart (the preview queue); Messages shows the saved
  history's "N new". After a restart Status says 0 while Messages shows 22 new. Make Status count
  from the history (the user's call how it should read).

- **Vesper's own tutorial (asked 2026-12-27): built 2026-12-27 for beta 3, tried in the simulator on both
  boards, not on a board.** ui_tour.inc: Pages, Menus, Hold, Going back, Mesh SOS, Set up (time zone, name,
  pairing with its PIN). By itself only on a board Vesper never ran on (tour_due, the settings file's last spare
  byte: the next setting needs more room); About > Tutorial on any. Nothing in it sends or opens a menu, and
  three presses start no SOS while it's up, and slower ones on its SOS step stay there (on the clock a second try would be a real one). Left alone until the screen goes off, it's still due. On the board:
  the edge swipe and the trackball under real fingers, three presses on its SOS step (safe there), pairing
  from its last step with a phone.
- **SOS screen, fixed 2026-12-27 (found by the simulator's memory check):** on the T-Deck its red bars, in the
  top and bottom rows, wrote 20 bytes before and after the frame buffer, in 1.4.0 and 1.5.0 too. Drawing is now
  kept inside the panel (CLIP_X0 / CLIP_X1, SF32Display.cpp).
- **A sweep for memory mistakes, 2026-12-27** (`tests/sim`: `checks.py`, `fuzz.py`, `tour.py --san`; both boards,
  Normal and Glass). Fixed for beta 3, not yet on a board:
  - T-Deck: the **coverage log** (Settings > Connections > GPS, off by default; since 2026-11-30, so in 1.5.0 and beta 2) wrote up
    to 512 bytes past a buffer whenever it filled before being saved: a crash or freeze waiting to happen
    (`sdFlush`, ui_sdcard.inc).
  - A finger on the glass just as the touch chip was opened: every later lift came one touch late until a restart,
    and a list left that way redrew nonstop and kept the screen on. (T-Display: possible by its driver's code.
    T-Deck: can't happen, its touch is read in the thread that opens it.)
  - Clocks past 2038 (a sender's wrong clock): sums that overflowed. Alerts are cut to fit, never past their field.
  - Looks: long names ran under the battery icon in titles and off both sides of a text field's prompt; a name
    cut inside an emoji showed a box in menus; "Low power on: saving battery" was wider than its card (T-Display);
    the T-Deck's radio editor put its values mid-card.

- **The Starlit's tutorial (asked 2026-12-20): built 2026-12-27 for beta 3, tried in the simulator on both
  boards, not on a board.** ui_tutorial.inc: four steps the first time its page stays up a moment, and from its settings
  > Tutorial: yours (from the node's key); tap, stroke and hold, on the real one; its needs and what fills
  them, the mesh's daily limit, that low moods recover; visits and Friends. Seen is a byte in the settings
  file (starlit_seen, was spare): a board that has one from before shows it once. On the board: the stroke
  and the hold under a real finger, the trackball through the steps, and that it doesn't come back.

- **More ways to make it yours (asked 2026-12-20, open: the user picks what's in).** Ideas to choose
  from: seasonal looks (winter snow, autumn leaves, spring, New Year), each a theme + wallpaper,
  chosen by hand or switching by the date; nothing religious (the user's rule for all naming and
  wording). More Starlit kinds, colours and parts (its look stays from the key, with more
  variety), or characters for the home screen / faces. Also: an accent colour picker, more clock
  faces and fonts, sound sets, icon styles, a custom start-up picture. Both boards, the same
  choices (graceful fallbacks where a screen is too small).

- **2.4 GHz scanning on the T-Deck (asked 2026-12-20): what the SF32 couldn't do.** Tried on the
  SF32 2026-11-18 and removed (66a884f): its Bluetooth controller never sends its channel report
  (the "2.4 GHz map"), and SiFli's RF test only reads a level when it hears Bluetooth test packets
  (the "2.4 GHz sweep" drew zeros). The T-Deck's ESP32-S3 has Wi-Fi, which can: a passive Wi-Fi
  scan (it listens, sends nothing) gives the networks on each channel and their signal, so a
  channel map of 1-13 (how crowded each is); promiscuous mode can count packets per channel
  for how busy the air really is; a Bluetooth scan lists nearby devices with their signal (the
  "device scanner" offered for the SF32 then). These build toward the tracker and camera alert
  ideas below. Limits: Wi-Fi on holds the T-Deck awake (no light sleep) and takes internal RAM
  (~16 KB left with it on), so these run only while their page is open; a Bluetooth scan beside
  the phone's link needs checking. Board parity: the SF32 has no Wi-Fi, so it gets the Bluetooth
  device list only (its SDK has a scan API), the Wi-Fi pages hidden.

- **Headless repeater and room server firmwares (asked 2026-12-20).** A repeater or room server
  needs almost no screen: builds with no display code at all, set up over the phone app and the
  USB CLI as MeshCore's own. For boards with no screen (the user's T1000-E: ask before flashing
  it), and as a lower-power choice on the T-Deck / SF32 (the screen never on). Builds on the logic
  split (src/vesper has no screen code). What Vesper adds without a screen: the logs, battery
  history and power care, kept; the LED / buzzer where a board has one for status. The current
  server builds: 1.19's server UI (src/platform/server_ui), tdeck_repeater / tdeck_room_server.

## Ideas (from SquachWatch-CYD, GPL-3.0: ideas only, no code: Vesper is MIT)

- **Coverage log** (T-Deck Plus): every packet heard, with the GPS position, the repeater that
  sent it and its signal, as a CSV on the SD card, for a map of where each repeater reaches.
  (Built 2026-11-30, tested with a fake fix indoors: a real drive still to do.)
- **Done 2026-12-01 (T-Deck safety):** update rollback (an update that restarts within its first
  minute goes back to the firmware before it; tested with a build that crashes at 10 s); "Storage
  problem" and the other storage-check messages on the screen; the pairing window enforced (tested by the user 2026-12-03: after forgetting the phone, 123456 refused; Pair phone then worked).
  SF32: no rollback yet (its updates are USB / UART only, so there's no second slot to go back to).
- **Tracker alerts**: an AirTag / Samsung / Tile tracker that keeps turning up near you ("following
  you"). Bluetooth scanning beside the phone link: the T-Deck's internal RAM is tight with Wi-Fi
  on; the SF32's Bluetooth stack would need checking.
- **Camera / surveillance device alerts** (feasibility unsure): Flock / ALPR cameras, body cams,
  recording glasses by their Wi-Fi network names, MAC prefixes and Bluetooth IDs. The T-Deck could
  run an occasional Wi-Fi scan (it already scans for networks) plus Bluetooth; the SF32 has no
  Wi-Fi (Bluetooth only). Battery cost, and the signature list must come from public sources
  (MAC vendor tables, DeFlock-style lists), not SquachWatch's.
- **The PC simulator of the UI**: works for both boards since 2026-12-26 (`tests/sim`, its README).
  On every push from 2026-12-27 (`ci/test-sim.sh`; not yet run by GitHub). Left: the phone app against it (tried outside the repo); Band scan and LoRa
  networks on the SF32 not tried in it.
- **Small:** the clock saved to flash every few minutes (a restart keeps a close time); a PIN lock.
