# Vesper on the LilyGo T-Deck

The same companion firmware as the SF32 (src/companion_ui), on the original LilyGo T-Deck
(ESP32-S3, SX1262, 320x240 screen, keyboard, trackball). Work in progress: see the main
[README](../README.md) for the UI itself. Only what's different on the T-Deck is here.

## Building and flashing

```
./build.sh            # PlatformIO (normal firmware: tdeck_companion)
./flash.sh            # saves the data partition first (at most once a day), then flashes
```

`ENV=tdeck_debug ./flash.sh` flashes the debug firmware (USB screenshots and remote control
through `remote.py`); `flash.sh` refuses a normal build that contains the debug tools.

## Controls

- **Trackball**: roll to move (menus: up/down), press = button A. Powered off: hold it 1 s to
  start.
- **Keyboard**: Backspace = back. In a text field (Wi-Fi names and passwords) the keys type:
  Enter is done, Backspace deletes (on an empty field: cancel), swipe right cancels.
- **Touch**: as on the SF32.

## Wi-Fi: the clock and time zone (Settings > Wi-Fi)

Wi-Fi is off except for a few seconds while it's used. It sets the clock from the internet:

- **Networks**: up to 5 saved; the strongest one in range is used. **Add network** scans; pick
  one and type its password (or **Other** to type a hidden network's name). Tap a saved one
  twice to forget it.
- **Clock from Wi-Fi** (on): about 20 s after start-up, then once a day (an hour later after
  a failure while the clock isn't known). Never below 3.6 V on battery.
- **Zone from Wi-Fi** (on): after the time, one request to **ip-api.com**, which tells the
  time zone from the public IP address (so that service sees it, as any website would). It sets
  Settings > Clock's zone and daylight saving rule (US, EU or none). Half-hour zones are left
  for setting by hand.
- **Sync now**, and the time of the last sync.

Saved networks and passwords are in `/sf32_wifi` on the device; they are not in the SD card's
backups.

## microSD card

Logs and daily backups, as on the SF32 (main README, "microSD card"). The card must be FAT32
with an MBR partition table: the T-Deck reads neither exFAT nor GPT.

## Power

At 0 % (3.4 V on battery, three readings 10 s apart) it saves its data, shows "Battery empty"
and powers off; started again within a minute it needs 3.5 V. It charges while off.
