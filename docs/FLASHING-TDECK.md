# Flashing Vesper on a LilyGo T-Deck / T-Deck Plus

Two images:

- **`tdeck-full.bin`**, written at **0x0**: a first install. It ends well before the data partition
  (identity, contacts, channels, settings), but it also blanks the Bluetooth pairing: the phone
  has to pair again (delete the T-Deck in the phone's Bluetooth settings first).
- **`tdeck-update.bin`**, written at **0xE000**: an update of a T-Deck already running Vesper.
  Data and pairing both kept.

Built for the 915 MHz T-Deck (US preset: 910.525 MHz, 62.5 kHz, SF7, CR5; change it in
the MeshCore app). Tested on a T-Deck Plus; the plain T-Deck is the same board without the GPS.

Since 1.6.0 the chip sleeps while the screen is off, on battery (Settings > Battery > Sleep turns
that off). Coming from 1.5.0 or earlier: `tdeck-update.bin` as usual, your data stays.

## First install: read this first

Vesper keeps its data on LittleFS, in the partition stock MeshCore uses.

- **Coming from another firmware (Meshtastic, LilyGo's factory firmware, ...), or starting
  fresh:** erase the flash first (below). Otherwise Vesper may find another firmware's files
  there and stop before starting rather than risk them (it never formats data it didn't write):
  the screen stays dark, and only the USB serial says why ("STORAGE STOPPED"). Erase and flash
  again.
- **Coming from stock MeshCore and keeping your node (its identity and contacts):** don't erase.
  On the first start Vesper moves MeshCore's files over to LittleFS (a minute; it waits for USB
  power and the screen stays dark meanwhile). Keep it plugged in until the clock shows.
- **Updating Vesper:** don't erase. Write `tdeck-update.bin` at 0xE000 (or `firmware.bin` over
  Wi-Fi, below).

Erasing makes a new node: a new identity, no contacts or channels.

## Repeater and room server

`tdeck-repeater.zip` and `tdeck-room_server.zip` hold the same files for MeshCore's repeater and
room server: flash them the same way. They share the companion's identity and keep its data
(contacts, channels, settings), so you can switch back to the companion with its
`tdeck-update.bin`. Change the admin password ("password") after flashing: see the README's
[Repeater and room server](../README.md#repeater-and-room-server).

## In the browser (Chrome or Edge, nothing to install)

1. Open Espressif's web flasher: <https://espressif.github.io/esptool-js/>
2. Plug the T-Deck into USB, switch it on, and click **Connect**. Pick the port (on Windows
   "USB JTAG/serial debug unit").
3. First install only: click **Erase Flash** and wait for it to finish.
4. Under **Program**: first install: Flash Address **0x0**, `tdeck-full.bin`; update: Flash
   Address **0xE000**, `tdeck-update.bin`. Click **Program**.
5. When it's done, press the T-Deck's reset button (or switch it off and on).

## From a terminal (esptool)

```
pip install esptool
esptool --chip esp32s3 erase-flash                        # first install:
esptool --chip esp32s3 write-flash 0x0 tdeck-full.bin
esptool --chip esp32s3 write-flash 0xe000 tdeck-update.bin   # an update
```

(Older esptool versions spell them `esptool.py`, `erase_flash`, `write_flash`.)

## If it won't connect

Put it in download mode by hand (LilyGo's steps): USB connected, power switch **on**, press and
**hold the centre of the trackball**, press the **reset** button on the left side, then let go of
the trackball and connect again. After flashing, press reset to start it.

## If it keeps crashing

After three crashes in a row Vesper (from 1.6.0) stops at a text screen: roll the trackball to
choose, press to pick. **Start normally**, or **go back** to the version before, if one is kept
(after an update over Wi-Fi or Bluetooth). Your node, contacts and messages stay. If neither helps,
flash it over USB as above.

## Updating over Wi-Fi

With Vesper already on it: Settings > Connections > Wi-Fi > Remote access on, then from a PC on the same
network, `tdeck/wremote.py ADDRESS KEY ota firmware.bin` (with `firmware.elf` beside it). It saves
a backup of the data first and keeps the old firmware until the new one is complete and checked.

## Then

Pair the MeshCore phone app over Bluetooth: Settings > Connections > Bluetooth > Pair phone shows the
PIN (random at each restart, unless a fixed one is set in the app). On the T-Deck a phone can
pair whenever it has the PIN (the SF32 only within the 2 minutes after Pair phone). The T-Deck
works on its own too: Messages, channels and DMs from the keyboard, the GPS page on a T-Deck Plus.
See `tdeck/README.md` in the repository for everything else.
