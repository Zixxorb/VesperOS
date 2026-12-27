# src/vesper: Vesper's logic, apart from the screens

What Vesper does, as opposed to how it's drawn: rules, decisions, schedules and settings that
don't need a screen. It's being moved here out of the companion's screen UI
(`src/companion_ui/`, one big `UITask`) a feature at a time, so that:

- a board without a screen (a T1000-E, say) can run the same features, set from the Vesper app;
- the logic can be checked on a PC: `tests/host/run.sh` (g++, run on every push by GitHub).

Rules for code here:

- No screen, no `UITask`, no board headers: plain C++ and the C library. What a feature needs from
  the board (the clock, the mesh, a sound) comes in as arguments, or later through a small
  interface each board fills in.
- The settings file (`/sf32_ui`, `SF32UIPrefs`) and the Vesper app's commands
  (`ui_vesper_cli.inc`) keep their exact formats: moving code here changes neither.
- Each file gets its tests in `tests/host/`.
- `tests/fuzz/run.sh` (by hand, a development tool: minutes) feeds the parts that read outside bytes
  (radio packets, the phone app's frames and commands, saved files) made-up input under
  AddressSanitizer and UndefinedBehaviorSanitizer, 32-bit as on the boards.

Every board's build picks up `src/vesper/*.cpp`: the SF32's `lib/SConscript` (the companion),
`tdeck/platformio.ini` (`build_src_filter`) and `tdeck-pm/src/CMakeLists.txt` (listed by name:
add new files there).

| File | What |
|------|------|
| `TimeRules` | daylight saving, time zone offsets, hours of the day (the night hours) |
| `Alerts` | when a new message alerts and an event sound plays (Alerts setting, face down, do not disturb, low power) |
| `AdvertSchedule` | when the scheduled adverts are due (Settings > Auto advert; the board sends them) |
| `SpamFilter` | what the spam filter hides (blocked senders, words, repeats) and never hides (an SOS, emergency channels, the SOS channel); its saved rules' format (the board reads and writes the file) |
| `Sounds` | the sound choices' file (/sf32_snd: 8 bytes) and their checks against what the board's sound engine has; changes that make an event sound once they've held (the phone 12 s, USB 1.5 s) (the board keeps the file, the engine and what's played) |
| `MuteList` | muted channels (Settings > Messages > Muted) and their saved list's format (the board reads and writes the file, and says which channels it has) |
| `MeshTime` | the clock from contacts' adverts while it isn't known (3 agreeing, set behind; the board sets the clock) |
| `SunMoon` | sunrise, sunset, the moon's place and phase (the board gives the location and the local date) |
| `Activity` | packets per hour for 24 hours, how busy the channel is (the board gives the radio's totals) |
| `TodayFinds` | today's finds (the Starlit page's line) and their saved record's format (the board reads and writes the file, and gives the local day) |
| `UiPrefs` | the UI settings (SF32UIPrefs) and their file's format (/sf32_ui, 64 bytes; 60 until 2026-12-26, which firmware from before still reads): every older version (31) read as it was, then each setting checked; the brightness, screen-off and resume choices (the board keeps the file, applies the settings, turns off those it lacks) |
| `Usage` | the battery-use estimate: the counting, the reset after a charge, the list's order and shares (each board's currents and its state each pass stay: board; the list: screen) |
| `VesperCli` | the Vesper app's commands ("vesper ..." on MeshCore's CLI): the settings' list (its order is the protocol), the commands, their replies and checks, typed text's trimming (the board answers for each setting through VesperCliHost: whether it has it, its options, value and change) |
| `Battery` | the charge from the voltage (the plain curve, each board's own), the charge shown (each board's charging estimate), the charge limits, the battery history and its saved file's format (the board reads the voltage, the charger, the temperature and the clock) |
| `BatteryWatch` | the low battery alerts (when, which, shown when the screen is next on) and low power mode on by itself; their settings' levels (the board shows the alert, plays the sound, wakes the screen) |
| `HeardRepeats` | heard repeats of the channel messages this board sends (the bot's, ours: each queued message its own count, in order), and when one is sent again (Settings > Resend; the board decodes the packets and sends) |
| `TracePing` | pinging a repeater or room server: when a ping may start, the trace's path out and back, its result (the board finds the route and sends) |
| `SignalTest` | the signal tester and finder (Signal page): when a ping is due, the ping's bytes, the rounds, the history, the lock, warmer / colder, each round's beep, the 30 min auto stop (the board sends the pings, reads the radio, names the repeaters, plays the beeps; the graph: screen) |
| `NodeBatteries` | My Nodes' batteries (Nodes page, a node's card): the 5 s gap between requests, when one is "no reply", the "Check batteries" queue, the readings kept and what an answer says (Cayenne LPP) (the board sends the requests, finds the starred contacts, passes the replies on) |
| `Pet` | the pet (the Starlit): its needs over time, the daily caps (from local midnight), what the mesh and taps do to it, its mood and the device's line, its look as data (kind, colours, parts, from its key), its saved file's format (the board reads and writes the file, gives the clock, the radio's packet count and the key; the drawing stays: screen) |
| `PathHashSizes` | each node's path-hash size as heard, the bot's nudges, and their saved list's format (the board reads and writes the file) |
| `StarlitMeeting` | Starlits meeting: the hello's format on the air, when a hello or an answer may go (a minute, 20 s), checking one heard, the visit, the rewards once an hour per friend (the board sends, zero-hop, and does the pet's side) |
| `BoardInfo` | what a board says about itself over Wi-Fi (its id in update packages, name, build, version, program slot), so the app needs no list of boards (the board fills it in) |
| `Recovery` | when a board that keeps crashing stops at its recovery screen (three in a row, per firmware), and whether the firmware in the other program slot is a Vesper that's safe to start, and which (the board keeps the count, reads the slot, draws the screen) |
| `RandomEvents` | the Starlit's random events: earning a roll, the free roll every 12 h, what a roll comes up, the phases' timing, the rewards, the journal and its saved format (the board draws it all, reads and writes the file, gives the random numbers) |
| `Bot` | the bot (its page, Settings > Bot): which messages get the 2-byte reminder (floods with 1-byte path hashes, not auto-replies, never in an emergency: an emergency channel, the SOS channel, an SOS or a message that says "emergency"), its limits (the gap, the daily max, once per sender in the Repeat time, 16 senders remembered), the reply waiting to go and its text, what's counted and logged (the board finds the contacts, sends when it's due, follows the channel reply's repeats, plays the sound, writes the log) |
| `MessageStore` | the message history's files (/vm/: a file per conversation of fixed 196-byte records, the newest 100 kept, trimmed when past 120; the index /vm/index, 40 conversations, the least recent given up and its file removed, never the one on screen), each conversation's record count read from its file the first time it's used after boot (the file is the truth: a restart before the index was saved), the cache of each conversation's newest 20, the order (newest first), unread counts, the bytes used, when the index is saved (30 s after a change, at once while the screen's dark) (the board keeps the files (InternalFS, through MessageStoreHost: one file open at a time), gives the memory and the clock; the screens stay) |
| `MessageWaits` | messages coming and going: a received one kept; our DMs waiting for their ack (6 at once, the one due soonest given up; tried again as the phone app does, the last attempt flooded, then "no reply"); a channel message's repeats noted; the phone's frames read (its DMs and channel messages sent through the board are kept and watched, never sent again by the board) (the board finds the contacts and channels, sends, follows the repeats and gives the clock, through MessageWaitsHost) |
| `Mentions` | "@[name]" (as the app writes it) shown as "@name": banners, previews, conversations |
| `Text` | text cut to fit never ends partway through a UTF-8 character (names kept, sent and listed; the history's titles and previews; the hidden list) |

## What moves, what stays (the finish line)

Every `src/companion_ui/ui_*.inc`, with its verdict. **Moves**: its rules, decisions, schedules,
counters and saved-file formats come here, with tests; drawing, menus and the board's side (files,
sends, sounds, the radio) stay. The refactor is done when every "moves" row is ticked.

| `ui_*.inc` | Verdict |
|------------|---------|
| `widgets` | moved: `TimeRules`, `Mentions` (the buttons stay: screen) |
| `power` | battery warnings, low power mode's thresholds moved: `BatteryWatch` (`Alerts` moved; burn-in care, night dim, always-on display, the back gesture stay: screen) |
| `adverts` | moved: `AdvertSchedule` (sending stays: board) |
| `spam` | moved: `SpamFilter` (the file stays: board; `spam_menu`: screen) |
| `mute` | moved: `MuteList` (the file and the board's channels stay: board) |
| `meshtime` | moved: `MeshTime` (setting the clock stays: board) |
| `sun` | moved: `SunMoon` (the node's location and the test location stay: board) |
| `activity` | moved: `Activity` (the radio's totals stay: board; the graph: screen) |
| `finds` | moved: `TodayFinds` (the file and the local day stay: board) |
| `battery` | moved: `Battery` (the file, the clock and the readings stay: board; the graph: screen) |
| `usage` | moved: `Usage` (each board's currents and state: board; the menu: screen) |
| `echo` | moved: `HeardRepeats` (decoding the radio's packets and resending stay: board) |
| `nodes` | moved: `NodeBatteries` (the requests and the starred contacts stay: board) |
| `signal` | moved: `SignalTest` (the pings, the radio's readings and the beeps stay: board; the graph: screen) |
| `ping` | moved: `TracePing` (the route's source, the trace's tag and sending stay: board) |
| `meet` | moved: `StarlitMeeting` (sending, who we are, the pet's side stay: board) |
| `pet` | moved: `Pet`, `PathHashSizes` (its look's rules too; the drawing, the Friends page and the files stay: board, screen) |
| `events` | moved: `RandomEvents` (the file, the RNG, the pet's side stay: board; the drawing and what a tap hits: screen) |
| `sounds` | moved: `Sounds` (the file, the engine and playing stay: board) |
| `prefs` | moved: `UiPrefs` (the file, applying the settings, the time zone and resume: board; the labels: screen) |
| `vesper_cli` | moved: `VesperCli` (which settings the board has, their options, values and changes, the text setters and the CLI hook: board) |
| `messages` | moved: `MessageStore`, `MessageWaits` (the files (InternalFS), the memory, sending, the contacts, the channels' keys, the repeats heard, the clock and watching the phone's link stay: board; the T-Deck's typing and the screens: screen) |
| `bot` | moved: `Bot` (the packet, the contacts, the channel, sending, the repeats, the sound and the log stay: board; the page: screen) |
| `sos` | stays: left alone by rule (#emergency) |
| `gps`, `wifi`, `sdcard`, `tidy`, `storage`, `regions` | stay: the board's hardware and files, MeshCore's regions |
| `theme` | its battery part moved: `Battery` (the curves, the charge shown); its settings tables move with their features; the rest stays: screen |
| `faces`, `home`, `menu`, `navigation`, `screens`, `quick`, `radio_editor`, `qr`, `scan`, `lora`, `spam_menu` | stay: screen |
