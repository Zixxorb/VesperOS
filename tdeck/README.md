# Vesper on the LilyGo T-Deck

The same companion firmware as the SF32 (src/companion_ui), on the LilyGo T-Deck and T-Deck Plus
(ESP32-S3, SX1262, 320x240 screen, keyboard, trackball; the Plus adds a GPS). Work in progress: see the main
[README](../README.md) for the UI itself. Only what's different on the T-Deck is here.

## Building and flashing

```
./build.sh            # PlatformIO (normal firmware: tdeck_companion)
./build.sh -e tdeck_repeater      # MeshCore's repeater (or tdeck_room_server): ENV=tdeck_repeater ./flash.sh
./flash.sh            # saves the data partition first (what changed since the last copy: ~40 s), then flashes
```

`ENV=tdeck_debug ./flash.sh` flashes the debug firmware (USB screenshots and remote control
through `remote.py`); `flash.sh` refuses a normal build that contains the debug tools.

## Controls

- **Trackball**: roll to move (menus: up/down), press = button A. Powered off: hold it 1 s to
  start.
- **Quick settings**: swipe down on a page (or roll the trackball down there): a brightness slider
  (drag it; the trackball: left / right), tiles
  (tap: on / off, hold: their page) for the light, Bluetooth, sound, Quiet, low power, Wi-Fi clock
  and GPS; Screen off, Power (reboot / off), SOS (hold; from the keys, Enter twice). The trackball
  moves a ring over them. Swipe up or Backspace closes it.
- **Bluetooth**: Settings > Connections > Bluetooth (on / off, Pair phone, Forget phones). A new phone
  can pair only while Pair phone's 2-minute window is open (or in the first 5 minutes after
  start-up while no phone is paired, as on the SF32); outside it the Bluetooth stack holds a
  random PIN nobody is shown, so even the right PIN fails. Phones already paired reconnect as
  always (their stored keys: no PIN).
- **Phone sync**: the frames to the phone go out from a task of their own, 20 ms apart (MeshCore
  sends one per pass of its main loop, 60 ms apart): a full contacts download of 338 contacts
  takes ~8 s (was ~20 s; 34 s with MeshCore's timing). Measured with the official app,
  2026-12-05: every contact arrived at 30, 20 and 15 ms.
- **Keyboard**: Backspace = back; twice quickly = the Home clock. In a text field (Wi-Fi names and passwords) the keys type:
  Enter is done, Backspace deletes (on an empty field: cancel), swipe right cancels.
- **Touch**: as on the SF32.

## Messages (a page, after Status)

Messaging without the phone, on the keyboard. The **Messages** page shows the four latest
conversations (unread counts in colour); tap one to open it; press the trackball, or tap the "+N more" line, for all of them.
Swipe up there for **New message** (a channel, a favourite (*) or a recently heard contact) and
**All conversations**. (Hidden in Settings > Display > Pages, it's still in every page's swipe-up menu.) In a conversation the keys type straight into the line at the bottom, **Enter** sends,
**Backspace** deletes (on an empty line: back to the list), the trackball scrolls back through
the history. From a new-message banner or the message view, **Enter** replies.

- The time shows between messages: before the first on screen and wherever 15 minutes or a day
  passed ("2:14 PM", "Yesterday 2:14 PM", "Mon 2:14 PM", "Nov 28 2:14 PM"). Mentions show as
  "@name" (the app sends "@[name]"); a channel writer's name is in the accent colour.
- A contact's card (Nodes page, tap a node) has **Message** beside Battery: its conversation.
  In a conversation, tap a sender's message (a channel), or the title or their message (a DM),
  for their card; Back returns to the conversation. Someone heard on a channel who isn't in your
  contacts: "Not in your contacts".
- Waking the screen within 5 minutes carries on where it was (a conversation with something typed
  in it: always); later, the Clock. Settings > Display > Resume changes the time (both boards).
- A DM shows *sent*, then *delivered* when the other node's ack comes back; without one it's
  tried again as the phone app does (up to 3 times, the last flooded), then *no reply*.
- A channel message shows *sent*, then *heard Nx* when repeaters are heard passing it on.
- The newest 20 messages of each conversation are kept in memory (read while the screen is dark),
  so a conversation opens at once; scrolling up past them reads older ones from storage.
- The history (the newest 100 per conversation, 40 conversations) is kept on the T-Deck, not in
  the SD card's backups. It holds what this T-Deck received and sent, and what the phone app
  sent through it (marked "(phone)", with its delivery too): the T-Deck watches the app's
  commands go by on the Bluetooth link. Not from before 2026-11-30, nor what the app sends while
  connected to another node.
- The other way can't be done: the app's link has no way to tell it "this node sent a message",
  only "a message came in", so messages sent from the T-Deck aren't in the app's history.

## Regions (Settings > Radio > Region)

MeshCore's regions (flood scopes): repeaters set up for regions pass on a flood only when it's
marked for a region they allow. **In use** is the node's default region (the one the phone app's
"default scope" sets too); every message, SOS, bot reply, node request and advert sent from here
uses it (the app can also set a temporary one for its session, not shown here). **None** sends
unscoped. **Find nearby** asks the repeaters within direct range which regions they allow (one
discovery, then a question to each; nothing is sent until it's tapped) and lists the names to
pick from; **Add by name** types one in. Public regions only: a private ("$") region's key can't
be worked out from its name. The same page is on the SF32 (without typing).

## GPS (T-Deck Plus)

The Plus's GPS is a u-blox MIA-M10Q (GPS, Galileo, BeiDou, GLONASS). Its page (the last one;
not shown on a T-Deck without one) shows the fix, the satellites used and heard (received, not just expected), the strongest signal, the position and
altitude, and when it last set the clock. Swipe up there, or Settings > Connections > GPS:

- **GPS** on / off. Off, the module is put in its backup sleep (it has no power switch: before
  this firmware it ran all the time). On, it runs at full power: its own power-save mode was tried
  (2026-12-04) and lost the fix indoors for good. Low power mode puts it to sleep too, except during an SOS.
  The phone app's GPS switch is the same setting.
- **Adverts**: the location adverts carry, **App's** (the one set in the app; the default) or
  **GPS** (your live position). Whether adverts carry a location at all is still the app's
  "share location" setting. Turning GPS back off here puts the app's location back.
- **The clock** is set from it at every fix that's 2 s or more out.
- **SOS** messages give a GPS fix from the last 10 minutes, else the app's location.
- **Coverage log** (off by default; needs the SD card): `/vesper/coverage.csv`, a row for every
  packet heard while there's a fix (time, position, RSSI / SNR, route, type, hops, and who it was
  heard from: a flooded packet's last repeater, named from your contacts, or "sender" when it came
  straight from whoever sent it) and a position row every minute, so places where nothing was
  heard show too. Open it in any map tool that reads CSV with lat / lon (Google My Maps, QGIS).
  It only listens: nothing is sent, and the position stays on the card.

## Sound and the keyboard light

- **Sound**: the speaker plays the same sounds as the SF32 (Settings > Sound: themes, message
  chimes, events, taps). Keyboard keys play the tap sound too (not the trackball).
- **Keyboard light**: Alt+B. (A setting for it was tried, 2026-11-29: this T-Deck's keyboard
  firmware ignores the brightness command, which only LilyGo's firmware from December 2024 has.)

## Wi-Fi: the clock and time zone (Settings > Connections > Wi-Fi)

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

## Remote access over Wi-Fi (Settings > Connections > Wi-Fi > Remote access)

For reaching the T-Deck from a PC on the same network when USB isn't available (a busy or
flaky cable). Off unless switched on there, and never on after a restart. While it's on, the
menu shows its **Address**, a **Key** (new each time) and how long until it turns itself off
(1 hour unused), and an orange dot sits in the screen's top-left corner.

```
./wremote.py 192.168.1.42 ABCD-EFGH-JKLM shot screen.png      # screenshot
./wremote.py 192.168.1.42 ABCD-EFGH-JKLM wake                 # screen on (wakehard: panel set up again too)
./wremote.py 192.168.1.42 ABCD-EFGH-JKLM log                  # the event log
./wremote.py 192.168.1.42 ABCD-EFGH-JKLM ota .pio/build/tdeck_companion/firmware.bin
```

(`wremote.py` with no arguments lists the rest: taps, swipes, keys, typing, files, the SD
card, backup, reboot.)

- The key (12 characters, ~59 bits) never crosses the network: a challenge-response proves it,
  and the session is encrypted and authenticated (ChaCha20-Poly1305) with a key from a one-time
  X25519 exchange, so a recorded session can't be read later even if the key were worked out.
  5 wrong keys turn it off.
- It never hands out the identity (the private key) or the Wi-Fi passwords.
- **Firmware updates**: `wremote.py` first saves every data file it can read into
  `../board-logs/`, then sends the firmware. The new firmware goes into the second program slot
  and is only started once it's complete and its SHA-256 matches; a debug build is refused (by
  the PC tool and again by the T-Deck), so the debug tools never reach it over Wi-Fi.
  **Rollback:** the new firmware runs on trial for its first minute. If it crashes, hangs into a
  watchdog restart, or is switched off in that minute, the T-Deck goes back to the firmware before
  it by itself, and the event log says "Update rolled back: it crashed"; after the minute it's kept
  ("Update confirmed"). A USB flash has no trial (there's nothing to go back to).
- **If the storage check stops start-up** (a T-Deck flashed over another firmware without erasing,
  say), the screen says "Storage problem" and why; nothing is changed. Erase and flash again
  (FLASHING-TDECK.md).

## Firmware updates from the Vesper app (Bluetooth)

The [Vesper app](../app/README.md) can update the companion firmware over Bluetooth: Settings >
About > **Update firmware**, from the latest release or a `.vup` file on the phone, installed only
when you tap Install. No Wi-Fi or PC needed. (New in the firmware after 1.5.0, so the first
firmware with it goes on by USB or Wi-Fi.)

- Its own Bluetooth service beside MeshCore's, on the same pairing: only a phone paired with the
  T-Deck can send one.
- The T-Deck checks, before anything is installed: that the package is for the T-Deck's companion
  and this build (`tdeck-pm`'s, the released one, or `tdeck/`'s: it never switches builds),
  signed with Vesper's release key, undamaged (its SHA-256 as it comes in), and not a debug build.
  The new firmware goes into the second program slot, as a Wi-Fi update's does.
- While one comes in the T-Deck stays awake (no light sleep, full speed) and starts a microSD
  backup (a card in). Once it's checked, the backup is finished (3 minutes at most), the event log
  says "Firmware updated over Bluetooth", and it restarts. **Rollback** as for Wi-Fi updates
  (above): a firmware that fails in its first minute goes back to the one before by itself.
- A dropped link: tapping Install again carries on where it stopped. Nothing for 5 minutes: the
  update is dropped.
- Release packages are signed on GitHub's build (the normal firmware's, for now); `tools/vup.py`
  makes and signs them by hand, with the same refusals as `flash.sh` (docs/DEVELOPMENT.md).

## microSD card

**Optional**: nothing needs a card. Without one, the device keeps its own 20-line event log
(Settings > System > Logs), and the coverage log stays off. With one: logs and daily backups, as on the SF32 (main README, "microSD card"). The card must be FAT32
with an MBR partition table: the T-Deck reads neither exFAT nor GPT. The daily backup runs only while
the screen is off (it waits, and pauses if the screen comes on), so it never slows the screen;
with the screen set never to go off, it waits until it does.

## Storage

**Settings > System > About > Storage** shows what the 3.3 MB data partition holds (used, messages, contacts), the
RAM free, and whether there's a card; the numbers are worked out in the background (LittleFS keeps
no running total: counting takes ~4 s), so the page opens at once. **Old files** lists what an
earlier firmware left (its message store, Lua apps, crash dump and so on: ~210 KB on this T-Deck);
tap it twice to remove them. Only that fixed list is ever removed.

The phone app asks for the battery and storage every minute: MeshCore answered by walking the
whole file system twice (LittleFS keeps no running total), stopping everything ~13 s each time;
the T-Deck now answers that request itself, from a count made in the background at most every 10
minutes. The start-up tidy of old contact files lists its folder in the background too (~6 s).

Writes are kept down: the message list's index is saved 30 s after a change (or when the screen
goes dark), not after every message; routine events (the phone connecting, USB, a remote
session) go to the SD card's log only, so the flash's 20-line log keeps the rare ones. MeshCore
rewrites the whole contacts file (~49 KB) when contacts change: Vesper's build makes that at most
once in 5 minutes for refreshes from adverts (changes from the app: within seconds, as MeshCore
does), and saves anything pending before a reboot, power-off or update (tools/gen_meshcore.py).

The data (identity, contacts, channels, settings) is on LittleFS, like the SF32's. It was SPIFFS
until 2026-11-29: SPIFFS scanned its whole 3.4 MB partition to find a file (0.1-0.4 s each
time), which showed as pauses whenever something was saved. The first start of a firmware from
then on moved the files over once (src/tdeck/TDeckStorage.cpp: every file read, the partition
reformatted, every file written back and compared; it stops rather than start the mesh if
anything isn't right, so a new identity is never made by accident). Going back to an older
firmware needs the SPIFFS copy written back first (board-logs/, esptool at 0xC90000).
`flash.sh` still saves the partition before flashing; `unpack_data.py` reads a copy.
The move waits for USB power, with the screen still dark (the serial monitor says so).
A factory reset (from the app) formats the partition (as SPIFFS: MeshCore's code) and the
next start makes a fresh LittleFS and a new node: tested 2026-11-30, as was a first install on an
erased T-Deck.

## Speed

The screen, the radio and the microSD card share one SPI bus. Full-screen animations (the
Starlit's events) run at ~30 fps (were ~13): a frame sends only the rows that changed, in
16-row parts with the bus handed to the radio between them; comparing and clearing frames runs on
the second core with the send; the drawing is fixed point (the ESP32-S3's compiler calls a
software square root and division, and its float steps are slow) and its busiest parts sit in
internal RAM. A page that holds still runs the CPU at 80 MHz (240 for each frame, and for every
file operation: LittleFS is ~3x slower at 80). Panel DMA was tried (~36 fps) and dropped: the
microSD card read wrong data while the screen animated (docs/experiments/).

## Power

At 0 % (3.4 V on battery, three readings 10 s apart) it saves its data, shows "Battery empty"
and powers off; started again within a minute it needs 3.5 V. It charges while off.

**The battery %.** On battery it comes from the voltage, on a curve measured on this T-Deck's
own full discharge (13 h from full to 3.4 V): it tracks the running time left to within ~6 %.
(The textbook Li-ion curve said 10 % with 6 h still to go.) The voltage is averaged over a few
minutes, since the screen, sending and the speaker pull it down for a moment.

**On USB the battery can't be read**: the T-Deck's battery pin measures its supply rail, which
on USB is the USB side (~4.5 V), and the charger (TP4065B) has no status line to the chip. So
while plugged in the % is an estimate: from the last known charge, rising at the charger's pace
(500 mA, ~3.5 h from empty). Unplugged, it's the measured value again at once. USB power is
recognised from a phone charger too (a reading above 4.3 V, which no cell gives). There's no
"Charge to" setting: the charger always charges to 4.2 V.

**Battery life** (normal firmware, GPS on, 2026-12-05): 98 % to 61 % in 9 hours unplugged
(~4.1 % an hour, ~45 mV), about a day from full.

## The recovery screen

Three crashes in a row (each within 10 minutes of starting) and the T-Deck stops at a plain text
screen instead of crashing again: **Start normally**, or **go back to the version before** (the
firmware in the other program slot). It comes up before the data, the radio, Bluetooth and Wi-Fi,
and starts normally by itself after 2 minutes, so a node left on a shelf keeps trying.
(`src/tdeck/TDeckRecovery.cpp`; from 1.6.0-beta.2, `tdeck_pm` and `tdeck_companion`.)

- Going back is only offered for a whole, undamaged Vesper that keeps its data on LittleFS: an older
  one, or another firmware, would format the data partition, and the node's identity with it.
  It's on trial like any update: if it crashes in its first minute, this one comes back.
- A crash in an update's first minute isn't this screen's: the bootloader goes back by itself.
- To see it: `wremote.py ADDRESS KEY recovery`. `tdeck_pm_recoverytest` crashes 90 s after every start.
- Power dips don't count (that's the battery).

## Light sleep (`tdeck-pm/`)

The released companion since 1.6.0 (Settings > Battery > Sleep turns the sleep off). "The normal
firmware" below is `tdeck/`'s own build, released up to 1.5.0 and still what the repeater, the room
server and the bootloader come from.

The normal firmware is built on the Arduino core's ready-made ESP-IDF, which has power management
off: the chip never sleeps, it only slows to 80 MHz. `tdeck-pm/` builds the same Vesper with
ESP-IDF 4.4.7 from source (Arduino as a component) so it can **light-sleep** between passes of the
main loop while the screen is off:

- ~87 % of the time asleep with the screen off; a message reply arrived and the phone stayed
  connected over Bluetooth while asleep (the radio keeps a packet until the chip looks, and its
  DIO1 line is checked after each wake).
- Never on USB. The USB port's clock stops while asleep and the PC gives up on it, so when sleep
  ends on USB the D+ pull-up is let go for a moment: the PC sees a fresh plug-in.
- **The GPS**: awake, its serial port needs the chip awake, so with the screen off it wakes for a
  fix every 5 minutes (up to 90 s; 5 minutes when it has had no fix in 2 hours, a cold start;
  without a fix the gap grows 5, 10, 20, 30 minutes), and sleeps between. With the screen on, an
  SOS or the coverage log on, it runs all the time. ~72 % asleep with the GPS on.
- Same partitions and data as the normal firmware. Its build needs `VESPER_FS_REDIRECT`: without
  it MeshCore's `SPIFFS.begin(true)` formats the data partition (it happened once, 2026-12-04;
  restored from flash.sh's copy), so `src/tdeck/target.cpp` now refuses to build without it.
- Not while Wi-Fi is on (the daily clock sync), not during the nightly microSD backup, and the
  CPU stays powered while asleep (see below).
- **A freeze detector**: if the main loop is stuck for a minute, or the whole chip for 90 seconds
  (the chip's RTC watchdog, which counts while asleep too), it restarts and the event log says
  "Froze" and where the loop was. In every tdeck-pm build, not only debug ones. Long jobs that
  are moving (the Wi-Fi remote's file list: 70 s for 376 files) count as progress.
- Pins nothing drives with the screen off (the unused mic codec's, MISO) are pulled when sleep
  switches on, so none floats.
- `tdeck-pm/build.sh -e tdeck_pm`, `tdeck-pm/flash.sh` (saves the data first, writes the app
  only). `tdeck_pm_debug` (`ENV=tdeck_pm_debug ./flash.sh`) adds the debug tools (USB commands
  `pmlocks`, `sleeponusb N`, `freezetest loop|chip`, `wifisync [N s]`, `pins [asleep]`);
  `tdeck_pm_crashtest` crashes 10 s in (the rollback test).
- **Updates** (tested 2026-12-08): over Wi-Fi from the normal firmware to tdeck-pm, confirmed
  after its trial minute, identity, channels and settings unchanged; and from tdeck-pm to a
  crashing build, rolled back by itself ("Update rolled back: it crashed").
  Over Bluetooth from the Vesper app too (2026-12-21: built, not yet tried on the board), with
  packages of this build only (`pm`), the only ones a release has.
- **Status:** the first battery run (2026-12-05) used about half the charge per hour of the normal
  firmware for 6 hours (98 % to 87 %; the normal firmware took ~3 hours to reach the same
  voltage; the GPS found little to do, so a best case), and then **froze**. The likely cause: the
  CPU powered down while asleep (Arduino's setting), which a test showed the chip can fail to
  come back from. It now stays powered. The second run (2026-12-06): **16.5 hours to 61 %, no
  freeze** (the normal firmware: 9 hours). After it, one crash: the daily Wi-Fi clock sync
  starting while sleep was on (from its core dump); Wi-Fi now keeps the chip awake. A third run
  (2026-12-07, ~20 hours) and a Wi-Fi sync on battery while asleep (2026-12-08) both went
  through with no freeze or crash.
