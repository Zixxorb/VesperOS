# The PC simulator

Vesper's real screens on a PC, without a board: the companion UI (`src/companion_ui`), the drawing
code (`src/platform/SF32Display.cpp`), Vesper's logic (`src/vesper`) and MeshCore itself, compiled as
one Linux program. Only the hardware is made up: the panel, touch, keys, radio, battery, GPS, Wi-Fi,
Bluetooth, sound and storage. It has no window: a script taps and types, and saves the screen as PNGs.

It's for checking layouts and menus before a board gets them. It can't show how a board behaves:
speed, sleep, freezes, radio range, Bluetooth and real touch are only testable on one.

    tests/sim/sim.py --out /tmp/pics <<'EOF'
    wait 5000
    node chat Ridge_Runner
    wait 1000
    dm Ridge_Runner Anyone up at the lookout?
    wait 1500
    shot message
    EOF

Needs Linux with g++ and its 32-bit libraries (the boards are 32-bit), Python 3, and MeshCore in
`lib/MeshCore` (`./setup.sh`). The first build takes a minute or two. Work files go to
`~/.cache/vesper-sim`.

- **Commands:** `common/sim_main.cpp` (touch, time, pictures), `common/sim_air.cpp` (made-up nodes and
  their messages), the board's folder (keys, the devices' state).
- **Both boards:** `--board tdeck` (the default) or `sf32`. The SF32's graphics chip is imitated: its
  blending is close, not exact.
- **From Python:** `Sim` in `sim.py`: `tap_on("Settings")`, `texts()`, `shot()`. `press PIN` is a real
  button press; `key` goes straight to the screen, past the button's own timing.
- **`tour.py`** opens every menu by itself, saves a picture of each, and lists text that doesn't fit.
- **The phone app's link:** `app HEX` sends the board a companion frame, its answers print as `frame HEX`.
- **Time is made up:** it moves only when the script says `wait` (or the firmware waits), so the same
  script gives the same pictures.
- **Pictures are what the panel was sent,** not the frame buffer: a part the firmware forgot to
  send shows up as it would on the board. The T-Deck's colour correction isn't in them.
- **Files:** the board's storage is a folder of its own, a new empty one each run (or `--data NAME`).
  Nothing outside it can be opened or deleted, whatever the firmware's menus do, and `build.py`
  refuses to build if the firmware calls anything on the PC that isn't stood in for (files, network,
  other programs).
- **Nodes are real MeshCore packets,** encrypted by MeshCore as a node of that name would, so
  contacts and messages arrive the way they do on a board.

## Looking for mistakes

- **`checks.py`**: what a tour of the menus doesn't reach: the tutorials, Mesh SOS in all its states, long
  and odd messages, full text fields, a flat battery, wrong clocks, every theme and face, damaged files.
  `checks.py sos` does only those starting with that.
- **`fuzz.py`**: random fingers, keys, messages and hardware. A seed is always the same run; one that
  breaks leaves its commands in a file, and `--replay FILE` does them again.
- **`--san`** (for all of them) stops at the first memory mistake (AddressSanitizer), and says where.
  **`--hard`** stops at text too long for its field inside a class or a struct, which `--san` can't see,
  and starts unset variables as rubbish.
- **`ci/test-sim.sh`** runs the checks and some random input, as GitHub does on every push; `--long` adds
  the tours, for before a release.

A program that doesn't answer for a while counts as broken too: once it was a menu being redrawn for ever.
None of this finds what only a real board does: timing, sleep, interrupts, Bluetooth.
