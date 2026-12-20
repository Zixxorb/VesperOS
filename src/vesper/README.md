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
| `UiPrefs` | the UI settings (SF32UIPrefs) and their file's format (/sf32_ui, 60 bytes): every older version (31) read as it was, then each setting checked; the brightness, screen-off and resume choices (the board keeps the file, applies the settings, turns off those it lacks) |
| `Usage` | the battery-use estimate: the counting, the reset after a charge, the list's order and shares (each board's currents and its state each pass stay: board; the list: screen) |
| `VesperCli` | the Vesper app's commands ("vesper ..." on MeshCore's CLI): the settings' list (its order is the protocol), the commands, their replies and checks, typed text's trimming (the board answers for each setting through VesperCliHost: whether it has it, its options, value and change) |
| `Battery` | the charge from the voltage (the plain curve, each board's own), the charge shown (each board's charging estimate), the charge limits, the battery history and its saved file's format (the board reads the voltage, the charger, the temperature and the clock) |
| `BatteryWatch` | the low battery alerts (when, which, shown when the screen is next on) and low power mode on by itself; their settings' levels (the board shows the alert, plays the sound, wakes the screen) |

## What moves, what stays (the finish line)

Every `src/companion_ui/ui_*.inc`, with its verdict. **Moves**: its rules, decisions, schedules,
counters and saved-file formats come here, with tests; drawing, menus and the board's side (files,
sends, sounds, the radio) stay. The refactor is done when every "moves" row is ticked.

| `ui_*.inc` | Verdict |
|------------|---------|
| `widgets` | moved: `TimeRules` (the buttons stay: screen) |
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
| `echo` | moves: heard repeats, when to resend (sending stays: board) |
| `nodes` | moves: My Nodes' request timing (requests stay: board) |
| `signal` | moves: the signal tester's rounds and history (pings stay: board; the graph: screen) |
| `ping` | moves: a trace's path and result (sending stays: board) |
| `meet` | moves: Starlits meeting: its message format, timing (sending stays: board) |
| `pet` | moves: the pet's needs and state (its look and drawing stay: screen) |
| `events` | moves: the random events' rolls and journal (drawing stays: screen) |
| `sounds` | moved: `Sounds` (the file, the engine and playing stay: board) |
| `prefs` | moved: `UiPrefs` (the file, applying the settings, the time zone and resume: board; the labels: screen) |
| `vesper_cli` | moved: `VesperCli` (which settings the board has, their options, values and changes, the text setters and the CLI hook: board) |
| `messages` | moves: the message history (the T-Deck's typing and screens stay) |
| `bot` | moves, last: when the bot replies (sending stays: board) |
| `sos` | stays: left alone by rule (#emergency) |
| `gps`, `wifi`, `sdcard`, `tidy`, `storage`, `regions` | stay: the board's hardware and files, MeshCore's regions |
| `theme` | its battery part moved: `Battery` (the curves, the charge shown); its settings tables move with their features; the rest stays: screen |
| `faces`, `home`, `menu`, `navigation`, `screens`, `quick`, `radio_editor`, `qr`, `scan`, `lora`, `spam_menu` | stay: screen |
