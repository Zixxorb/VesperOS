# Review, 2026-11-30

Two reviews of the code and of the T-Deck itself (the firmware as running, its data and logs):
one from this repository's working session, one from a separate model (its evidence, including
data-partition images, stays in `board-logs/`, which is never committed). Combined here, with what
was done about each. Open items are in [TODO.md](TODO.md).

## Fixed the same day

- **Stack buffer overflow in the message view, both boards.** The hint line ("+N  tap: next  hold:
  all read", ~31 bytes; on the T-Deck "Enter: reply   tap: done", 25) went into a 24-byte buffer.
  Harmless in the shipped builds only by luck of the stack layout. Now 48 bytes.
- **`-w` in the T-Deck build hid every compiler warning**, the overflow among them. Removed; our
  sources (and MeshCore's, compiled with them) build with `-Wall`. The other format-overflow
  warnings were on bounded values; those writes are length-checked now. What's left: truncation
  warnings (length-checked writes) and unused variables.
- **Page carousel, new that morning:** with the Bluetooth page retired, the page order has 15
  pages but the swipe and dot loops still counted 16: the Clock was in the ring twice (16 dots,
  swiping right from the Clock did nothing), and the order file was read again on every call.
- **`tdeck-full.bin` blanks the Bluetooth pairing** (the merged image fills NVS at 0x9000 with
  0xFF): the guide said an update with it kept everything. Releases now also have
  `tdeck-update.bin` (written at 0xE000: boot_app0 and the program), which keeps the pairing
  (checked on the T-Deck: NVS intact after writing it). The guide says which is which.
- **The guide promised a "Storage problem" screen**; it's printed to USB serial only. The guide
  now says the screen stays dark (showing it on screen: TODO).
- **The docs overstated the T-Deck's pairing security**: the SF32 refuses pairing outside the
  2-minute window, the T-Deck accepts a pairing whenever the PIN is right. The docs say so now
  (enforcing it: TODO).
- **Low internal RAM is now logged** (T-Deck, once per start, under 16 KB at the lowest): Wi-Fi drops
  packets when it runs short, which is what broke Wi-Fi backups earlier that day.
- **Stale note**: tdeck/README.md said the factory reset was untested; it was tested that day (and a
  first install on an erased T-Deck).

## Open (see TODO.md)

**Decided:** triple-press SOS: a setting now (Settings > Mesh > "3 presses: SOS", on by default);
the coding rate: ChattaMesh's settings, with CR 8 (which they allow for weak signal) on these
nodes: there are few repeaters in reach in town. The CR 8 the review saw was right.
Every trackball press still waits 280 ms for a possible second one.

**Released but never exercised on hardware (1.4.0):** DMs showing *delivered* and their retries;
the clock and position from a GPS fix; the power-off at an empty battery and the battery % since
the measured-curve change (the T-Deck has been on USB since).

**Security:** the private key is unencrypted on flash (no flash encryption or secure boot): anyone
with the USB cable can read it, as for most hobby nodes. Copies of it accumulate on the PC
(`board-logs/`: daily pre-flash images, full backups). Wi-Fi passwords are stored in plain text.
The Wi-Fi remote's crypto is sound (X25519, HMAC challenge, ChaCha20-Poly1305); its `ota` runs
whatever it's sent, so "never hands out the identity" holds for honest clients: fine while the key
holder is the owner.

**Reliability:** one cooperative loop runs the radio, UI, Wi-Fi, SD card, GPS and storage; any block
pauses the mesh (seen: 39 s formatting on a factory reset, ~0.5 s per Wi-Fi connection, up to 3 s
per stuck remote write; 37 `delay()` calls). The T-Deck's internal RAM is ~30 KB free with Wi-Fi up
and a phone connected: `the_mesh` alone is ~97 KB of it, and can't move to PSRAM without patching
MeshCore or the framework. The event log keeps 20 lines; the SD log loses up to 10 minutes on a
restart. The debug build's Wi-Fi remote stalls where the normal build's doesn't.

**Architecture:** the shared UI is one 13k-line unit (34 `.inc` files into UITask.cpp), `UITask` has
~200 members, 70 `#ifdef VESPER_TDECK`; the T-Deck reuses SF32 names and include-path and macro
redirections (SerialBLEInterface, SPIFFS). The settings' hidden-pages field has no bits left.
Features lean on MeshCore internals that an upgrade could change quietly: `savePrefs()` copying
the advert location (GPS adverts), "the next frame written is the reply" (phone history), the
SPIFFS cast in its factory reset. No host tests, even for pure functions (safePath, the battery
curve, the message store).

**UI (from the live tour):** lists show 4 rows on 320x240 (the SF32's layout scaled up); no times on
messages; "@[name]" mentions shown raw; no Message action on a contact's card; after Back a list's
selection can be off-screen; waking returns to the Clock; Send SOS sits right under Low power.

## Good

MeshCore is unmodified, pinned, and the local copy matches the pin byte for byte; the running
firmware matched the commit it was built from. No crash dumps, no crash or watchdog restarts in
any saved log. `flash.sh` refuses bad images and saves the data first. The storage migration
refuses to act on doubt and was verified; the factory reset, a first install and a full backup and
restore were all tested on the hardware. safePath canonicalises before checking. The GPS parser is
bounds-safe. Commit messages and docs are thorough.
