Vesper (VesperOS): MeshCore (v1.18, unmodified) firmware for the LilyGo T-Display-SF32 and, new in
this release, the LilyGo T-Deck / T-Deck Plus. Built by CI from this tag.

**New in 1.4.0: the T-Deck**
The same companion UI as the SF32, on the T-Deck's 320x240 screen, with its keyboard, trackball
and touch:
- **Messages without the phone**: a Messages page with your conversations; type on the keyboard
  to channels and contacts. DMs show *delivered* (retried like the app does), channel messages
  show *heard Nx*. Messages you send from the phone app through the T-Deck appear there too.
- **GPS** (T-Deck Plus): a GPS page (fix, satellites heard, position), the clock set from it,
  your live position in adverts if you choose (off by default), SOS messages with a fresh fix.
  Off, the module sleeps.
- **Wi-Fi**: the clock and time zone from the internet; remote access from a PC on the same
  network (off by default, a new key each time, encrypted), with backups and firmware updates.
- **Sound** through its speaker (the SF32's sound themes), key clicks.
- **Battery %** from this T-Deck's own measured discharge curve; powers off cleanly at empty.

**Also new on both boards**
- microSD card: logs and daily backups of the node's data (Settings > SD card).
- New Discover and Signal icons; clearer Bot page wording; menus keep their scroll position
  when a row changes; the Nodes page says how many more starred contacts there are.

**Files**
- `companion.zip`, `repeater.zip`, `room_server.zip`: the SF32 firmwares. `sf32-flash.py` flashes
  them (Python 3 and pyserial): run `python3 sf32-flash.py` and pick one, or pass a zip.
- `tdeck.zip`: the T-Deck companion, for a web flasher (Chrome/Edge, over WebSerial) or esptool;
  **read `FLASHING-TDECK.md` inside first**:
  - `tdeck-full.bin` at **0x0**: a first install (it also clears the phone's Bluetooth pairing:
    pair again);
  - `tdeck-update.bin` at **0xE000**: an update, keeping your data and the pairing.
- `SHA256SUMS.txt`: checksums of the files above.

**Before you flash**
- SF32: keep the red battery switch on **I**: on **O** the board runs only on USB. The node
  identity and settings live on the board's flash and survive reflashing.
- T-Deck: a first install over another firmware needs the flash erased (a new node); coming from
  stock MeshCore keeps your node. Updating Vesper: `tdeck-update.bin` (not `tdeck-full.bin`, which
  clears the Bluetooth pairing). See `FLASHING-TDECK.md`. (Corrected 2026-11-30: the first
  version of this release's guide said `tdeck-full.bin` kept everything.)
- Flashing a real board has been tested on Linux only. On Windows and macOS, automated
  checks cover everything except the flash itself for the SF32 flasher (Windows may need the
  CH343 USB driver for the SF32). The T-Deck was tested on a T-Deck Plus.
- 915 MHz boards, US preset (910.525 MHz, 62.5 kHz, SF7, CR5) by default. Change it in the
  phone app (companion) or at config.meshcore.io (repeater, room server).
- Repeater and room server ship with MeshCore's default admin password (`password`; the
  room server's guest password is `hello`). Change them after flashing.

**Battery** (SF32 companion): about 28-30 hours on the 480 mAh battery with the screen mostly
off; about a day with regular use. The touch controller sleeps while the screen is off (button A
wakes it; Settings > Display > Tap to wake brings tap-to-wake back at a higher drain), and the
audio chip powers down.

See the [README](https://github.com/Zixxorb/VesperOS#readme) for features, menus and building from
source, and `tdeck/README.md` for the T-Deck.
