# Flashing Vesper on a LilyGo T-Deck / T-Deck Plus

`tdeck-full.bin` is the whole firmware in one file, written at address **0x0**. It ends well
before the data partition (identity, contacts, channels, settings), so writing it never touches
your data. Built for the 915 MHz T-Deck (US preset: 910.525 MHz, 62.5 kHz, SF7, CR5; change it in
the MeshCore app). Tested on a T-Deck Plus; the plain T-Deck is the same board without the GPS.

## First install: read this first

Vesper keeps its data on LittleFS, in the partition stock MeshCore uses.

- **Coming from another firmware (Meshtastic, LilyGo's factory firmware, ...), or starting
  fresh:** erase the flash first (below). Otherwise Vesper may find another firmware's files
  there and stop at a "Storage problem" screen rather than risk them: it never formats data it
  didn't write.
- **Coming from stock MeshCore and keeping your node (its identity and contacts):** don't erase.
  On the first start Vesper moves MeshCore's files over to LittleFS (a minute; it waits for USB
  power and the screen stays dark meanwhile). Keep it plugged in until the clock shows.
- **Updating Vesper:** don't erase. Just write `tdeck-full.bin` (or `firmware.bin` over Wi-Fi,
  below).

Erasing makes a new node: a new identity, no contacts or channels.

## In the browser (Chrome or Edge, nothing to install)

1. Open Espressif's web flasher: <https://espressif.github.io/esptool-js/>
2. Plug the T-Deck into USB, switch it on, and click **Connect**. Pick the port (on Windows
   "USB JTAG/serial debug unit").
3. First install only: click **Erase Flash** and wait for it to finish.
4. Under **Program**: Flash Address **0x0**, choose `tdeck-full.bin`, click **Program**.
5. When it's done, press the T-Deck's reset button (or switch it off and on).

## From a terminal (esptool)

```
pip install esptool
esptool --chip esp32s3 erase-flash                        # first install only
esptool --chip esp32s3 write-flash 0x0 tdeck-full.bin
```

(Older esptool versions spell them `esptool.py`, `erase_flash`, `write_flash`.)

## If it won't connect

Put it in download mode by hand (LilyGo's steps): USB connected, power switch **on**, press and
**hold the centre of the trackball**, press the **reset** button on the left side, then let go of
the trackball and connect again. After flashing, press reset to start it.

## Updating over Wi-Fi

With Vesper already on it: Settings > Wi-Fi > Remote access on, then from a PC on the same
network, `tdeck/wremote.py ADDRESS KEY ota firmware.bin` (with `firmware.elf` beside it). It saves
a backup of the data first and keeps the old firmware until the new one is complete and checked.

## Then

Pair the MeshCore phone app over Bluetooth (the PIN is on the T-Deck's screen). The T-Deck works
on its own too: Messages, channels and DMs from the keyboard, the GPS page on a T-Deck Plus.
See `tdeck/README.md` in the repository for everything else.
