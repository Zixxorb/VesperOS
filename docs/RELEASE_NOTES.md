Vesper (VesperOS): firmware for the LilyGo T-Display-SF32 and the LilyGo T-Deck / T-Deck Plus,
with MeshCore v1.18 underneath (its files unchanged; a few local changes at build time, nothing
to what goes over the air: `tools/gen_meshcore.py`). Built by CI from this tag.

**T-Deck: fixes worth updating for**
- **No more freezes while the phone app is connected.** The app asks for the storage figures every
  minute, and answering stopped the T-Deck, radio included, for about 13 seconds each time. It's
  answered at once now.
- **Twice the memory for Wi-Fi and Bluetooth** (175 KB free after start-up, was ~79 KB): MeshCore's
  contact list moved to the larger memory.
- **Safer updates:** a Wi-Fi update that crashes in its first minute goes back to the firmware
  before it by itself. Storage problems at start-up are shown on the screen instead of a dark one.
- **Pairing only when you ask:** a new phone can pair only in the 2 minutes after Pair phone (or
  in the first 5 minutes after start-up when no phone is paired), as on the SF32.
- **Smoother scrolling** (~30 fps, was ~24) and conversations that open at once.
- **Faster phone sync:** a full contact download is about 40 % quicker (323 contacts: 19-21 s,
  was 34 s).

**New on both boards**
- **Regions** (Settings > Mesh > Region): see and set the region your messages are scoped to (or
  none), and ask the repeaters near you which regions they allow (Find nearby). The T-Deck can
  also type a region's name.
- **Emoji:** 632 built in (was 127): country flags (others show their letters, "IS"), keycaps,
  and the LGBT+ ones (rainbow and transgender flags, couples, families).
- **Fewer flash writes:** contacts are saved within 5 minutes of an advert, not rewritten after
  each one (changes you make in the app are still saved within seconds).
- **Bluetooth has its own row in Settings** (it was under Mesh).
- Menus come back on the row you left after Back; mentions show as "@name"; the SF32's B and C
  buttons do what A does; the SOS triple press is a setting (Settings > Mesh).

**New on the T-Deck**
- **Messages:** the time between messages, the sender's name in colour, tap a sender for their
  contact card, a Message button on a contact's card; waking within 5 minutes carries on where you
  were (a conversation with something typed in it: always).
- **Settings > Storage:** what the T-Deck's flash holds, and removing files an earlier firmware
  left behind.
- **Coverage log** (T-Deck Plus, with a microSD card): every packet heard with the GPS position,
  for a map of where each repeater reaches.
- A 40-line event log; "--" instead of a made-up 0 % on USB before the battery's been read.

**The SF32 in this release:** its builds compile and share the code tested on the T-Deck, but
they haven't run on SF32 hardware yet (the test board's USB socket broke). If anything misbehaves
on an SF32, v1.4.0 is still on the releases page; please report it.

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
  clears the Bluetooth pairing). See `FLASHING-TDECK.md`.
- Flashing a real board has been tested on Linux only. On Windows and macOS, automated
  checks cover everything except the flash itself for the SF32 flasher (Windows may need the
  CH343 USB driver for the SF32). The T-Deck was tested on a T-Deck Plus.
- 915 MHz boards, US preset (910.525 MHz, 62.5 kHz, SF7, CR5) by default. Change it in the
  phone app (companion) or at config.meshcore.io (repeater, room server).
- Repeater and room server ship with MeshCore's default admin password (`password`; the
  room server's guest password is `hello`). Change them after flashing.

**Battery**: T-Deck Plus about 22 hours unplugged (measured once, 2026-12-02, light use). SF32 companion: about 28-30 hours on the 480 mAh battery with the screen mostly
off; about a day with regular use. The touch controller sleeps while the screen is off (button A
wakes it; Settings > Display > Tap to wake brings tap-to-wake back at a higher drain), and the
audio chip powers down.

See the [README](https://github.com/Zixxorb/VesperOS#readme) for features, menus and building from
source, and `tdeck/README.md` for the T-Deck.
