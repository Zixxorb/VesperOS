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
