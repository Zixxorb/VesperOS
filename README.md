<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo-dark.svg">
  <img src="docs/images/logo-light.svg" alt="Vesper" width="486">
</picture>

**VesperOS: MeshCore firmware for the LilyGo T-Display-SF32, a pocket node with a 480x480 AMOLED touch screen, and the LilyGo T-Deck / T-Deck Plus, with a keyboard and GPS.**

Companion (phone app over Bluetooth, with its own touch UI) · Repeater · Room server

[![Release](https://img.shields.io/github/v/release/Zixxorb/VesperOS?label=Vesper&color=7c6cf0)](https://github.com/Zixxorb/VesperOS/releases/latest)
[![Build](https://img.shields.io/github/actions/workflow/status/Zixxorb/VesperOS/build.yml?branch=main&label=build)](https://github.com/Zixxorb/VesperOS/actions/workflows/build.yml)
[![Downloads](https://img.shields.io/github/downloads/Zixxorb/VesperOS/total?color=14b8a6)](https://github.com/Zixxorb/VesperOS/releases)
![MeshCore](https://img.shields.io/badge/MeshCore-v1.19-1f2937)
![Boards](https://img.shields.io/badge/boards-T--Display--SF32%20%7C%20T--Deck%20%2F%20Plus-3b82f6)
![Radio](https://img.shields.io/badge/radio-SX1262%20915%20MHz-22c55e)
![License](https://img.shields.io/badge/license-MIT-lightgrey)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-support-ff5e5b?logo=ko-fi&logoColor=white)](https://ko-fi.com/zixxorb)

<img src="docs/images/face-color.png" width="200"> <img src="docs/images/face-sun.png" width="200"> <img src="docs/images/face-info.png" width="200">

</div>

**Vesper** (VesperOS) is a custom firmware for these boards with MeshCore running underneath, so it
works with the official MeshCore apps and the rest of the mesh. MeshCore's own files are used as
they are; a few small local changes are applied when building (when contacts are saved; on the
T-Deck, where MeshCore's data sits in memory and how fast it talks to the phone: see
`tools/gen_meshcore.py`), none to what goes over the air. Both boards run the same Vesper
companion UI: the SF32's is built on LilyGo's SiFli SDK and C radio library, the T-Deck's on
PlatformIO with the Arduino core for the ESP32-S3. Vesper has its own version number (shown on
the start screen and in About), separate from the MeshCore version it runs.

The SF32 companion is a **handheld node**, not a messenger: the phone does the messaging, the
device shows what's happening on the mesh, tests links, finds repeaters and keeps time. The
T-Deck does all that too and, with its keyboard, messages on its own. The **Vesper app**
(Android) goes with them: chats, contacts, a map with line of sight, the board's settings and
firmware updates over Bluetooth.

Vesper is free and open source. If it's useful to you, you can support its development on
[Ko-fi](https://ko-fi.com/zixxorb).

## Contents

<div align="center">

| Start here | More detail |
|---|---|
| [Highlights](#highlights) | [Features in detail](#features-in-detail) |
| [Boards](#boards) | [Battery and power](#battery-and-power) |
| [Screenshots](#screenshots) | [T-Deck details](tdeck/README.md) |
| [Firmwares](#firmwares) | [Repeater and room server](#repeater-and-room-server) |
| [Flashing without building](#flashing-without-building) | [Status and to-do](#status-and-to-do) |
| [Building from source](#building-from-source) | [Development](#development) |
| [Using the companion](#using-the-companion) | [License and credits](#license-and-credits) |
| [The Vesper app](#the-vesper-app) | |

</div>

## Highlights

| Feature | What it does |
|---|---|
| **7 clock faces** | Color, Sun (sun and moon on the sky's arc), Starlit, Digital, Analog, Big, Info. Hold the clock to switch |
| **microSD card** | Logs every event, the battery each minute and the LoRa networks heard; daily backup of contacts, channels and settings (never the private key). Settings > System > SD card |
| **Signal tools** | Signal tester, repeater **finder** (warmer/colder), 902-928 MHz **band scan**, **LoRa networks** nearby (Meshtastic, MeshCore, LoRaWAN) |
| **Mesh at a glance** | Activity graph, heard nodes, **My Nodes**, one **card per node** (details, path-hash size, battery on request, ping a repeater) |
| **Battery** | 48 h history graph, time left, what used it (Usage), low-battery protection |
| **Starlits** | A little critter of your own, fed by the mesh traffic it hears: stroke it, boop it, play. It reflects the device and shows **today's finds**; meet your friends' Starlits |
| **Mesh SOS** | Triple-press A: location + battery to a channel, repeated; turns on low power mode |
| **Low power mode** | For when only the mesh matters: minimal clock, slower Bluetooth, 30 fps; by hand or at a battery level |
| **Extras** | Flashlight (white/red), share contact QR, auto adverts, mesh time, rotation |
| **PC link** | MeshCore app protocol over the USB cable too: PC tools and a raw-packet **observer** |
| **Themes** | Normal or frosted Glass style, 10 colours (including ChattaMesh) plus Rainbow, night mode, always-on display, status icons |
| **Vesper app** | Android: chats, contacts (repeater and room logins), a map with line of sight and 3D terrain, the board's settings, firmware updates over Bluetooth (T-Deck) |
| **T-Deck** | Messages on the keyboard (channels and DMs, delivery shown, history kept), GPS page, coverage log and live position in adverts (Plus), clock and time zone from Wi-Fi, remote access and updates over Wi-Fi, firmware updates from the Vesper app over Bluetooth (signed releases; both with rollback), fast phone sync |

## Boards

| | **T-Display-SF32** | **T-Deck / T-Deck Plus** |
|---|---|---|
| Chip | SiFli SF32LB52 | ESP32-S3 |
| Screen | 480x480 AMOLED, touch | 320x240 LCD, touch |
| Input | Touch, buttons, motion sensor | Touch, keyboard, trackball |
| Radio | SX1262, 915 MHz | SX1262, 915 MHz |
| GPS | No | Plus only (u-blox M10) |
| Wi-Fi | No | Yes (clock, time zone, remote access, updates) |
| Firmwares | Companion, repeater, room server | Companion, repeater, room server |
| Messaging on the device | Reads the history (replies from the phone) | Yes, on the keyboard |
| microSD | Built in, not yet tried with a card | Yes (FAT32, MBR) |
| Flashing | `sf32-flash.py` (below) | Web flasher or esptool: [FLASHING-TDECK.md](docs/FLASHING-TDECK.md) |

Everything in [Using the companion](#using-the-companion) and [Features in detail](#features-in-detail)
is on both, unless it says otherwise; the T-Deck's own controls and features (keyboard, trackball,
messages, GPS, Wi-Fi, storage, power) are in **[tdeck/README.md](tdeck/README.md)**.

## Screenshots

### T-Display-SF32

<table>
<tr>
<td align="center"><img src="docs/images/face-color.png" width="180"><br><sub>Color face</sub></td>
<td align="center"><img src="docs/images/face-sun.png" width="180"><br><sub>Sun face</sub></td>
<td align="center"><img src="docs/images/face-analog.png" width="180"><br><sub>Analog face</sub></td>
<td align="center"><img src="docs/images/face-big.png" width="180"><br><sub>Big face</sub></td>
</tr>
<tr>
<td align="center"><img src="docs/images/battery.png" width="180"><br><sub>Battery history</sub></td>
<td align="center"><img src="docs/images/radio.png" width="180"><br><sub>Radio</sub></td>
<td align="center"><img src="docs/images/bandscan.png" width="180"><br><sub>Band scan</sub></td>
<td align="center"><img src="docs/images/nodes.png" width="180"><br><sub>My Nodes</sub></td>
</tr>
<tr>
<td align="center"><img src="docs/images/face-info.png" width="180"><br><sub>Info face</sub></td>
<td align="center"><img src="docs/images/settings.png" width="180"><br><sub>Settings</sub></td>
<td align="center"><img src="docs/images/display.png" width="180"><br><sub>Display settings</sub></td>
<td align="center"><img src="docs/images/powermenu.png" width="180"><br><sub>Power menu (v1.5; swipe down is quick settings now)</sub></td>
</tr>
<tr>
<td align="center"><img src="docs/images/starlit.png" width="180"><br><sub>Your Starlit</sub></td>
<td align="center"><img src="docs/images/starlit-petted.png" width="180"><br><sub>Stroked</sub></td>
<td align="center"><img src="docs/images/starlit-friend.png" width="180"><br><sub>Meeting a friend's</sub></td>
<td align="center"><img src="docs/images/boot.png" width="180"><br><sub>Boot screen</sub></td>
</tr>
<tr>
<td align="center"><img src="docs/images/node-card.png" width="180"><br><sub>A node's card</sub></td>
<td align="center"><img src="docs/images/ping.png" width="180"><br><sub>Ping a repeater</sub></td>
<td></td>
<td></td>
</tr>
</table>

### T-Deck / T-Deck Plus

<table>
<tr>
<td align="center"><img src="docs/images/tdeck-clock.png" width="180"><br><sub>Color face</sub></td>
<td align="center"><img src="docs/images/tdeck-starlit.png" width="180"><br><sub>Your Starlit</sub></td>
<td align="center"><img src="docs/images/tdeck-roll.png" width="180"><br><sub>A random event's roll</sub></td>
<td align="center"><img src="docs/images/tdeck-quick.png" width="180"><br><sub>Quick settings</sub></td>
</tr>
<tr>
<td align="center"><img src="docs/images/tdeck-battery.png" width="180"><br><sub>Battery history</sub></td>
<td align="center"><img src="docs/images/tdeck-radio.png" width="180"><br><sub>Radio</sub></td>
<td align="center"><img src="docs/images/tdeck-signal.png" width="180"><br><sub>Signal test</sub></td>
<td align="center"><img src="docs/images/tdeck-settings.png" width="180"><br><sub>Settings</sub></td>
</tr>
</table>

## Firmwares

| Firmware | Use it for |
|---|---|
| **Companion** (both boards) | Your own node: pairs with the MeshCore phone app or the [Vesper app](#the-vesper-app) over Bluetooth, full touch UI |
| **Repeater** (both boards) | Extending the mesh. Configure with [config.meshcore.io](https://config.meshcore.io) |
| **Room server** (both boards) | A shared message board on the mesh |

On both boards all three share the node identity and settings on the board's flash, which
survive reflashing, so you can switch between them. (T-Deck: `tdeck-repeater.zip` and
`tdeck-room_server.zip` on the release, flashed like the companion: [FLASHING-TDECK.md](docs/FLASHING-TDECK.md).)

> [!IMPORTANT]
> **Battery switch:** the red I/O switch on the board disconnects the battery. On **O** the
> board only runs on USB, loses its clock on unplug, and the charger cycles with nothing
> attached. Keep it on **I**.

## Flashing without building

### T-Deck / T-Deck Plus

Download `tdeck.zip` from the [Releases](../../releases) page and **read `FLASHING-TDECK.md`
inside first** (also [here](docs/FLASHING-TDECK.md)): a first install (`tdeck-full.bin` at 0x0,
after erasing) or an update (`tdeck-update.bin` at 0xE000, your node and pairing kept), from
Chrome or Edge with Espressif's web flasher (nothing to install) or with esptool. Already running
Vesper: updates can go over Wi-Fi too, or (from 1.6.0) over Bluetooth from the Vesper app
(Settings > About > Update firmware).

### T-Display-SF32

No SDK or compiler needed: Python 3 and a USB cable.

1. Install pyserial:
   - Windows: `py -m pip install pyserial`
   - macOS: `python3 -m pip install pyserial`
   - Debian/Ubuntu: `sudo apt install python3-serial`
   - Fedora: `sudo dnf install python3-pyserial`
   - Arch/CachyOS: `sudo pacman -S python-pyserial`

   If pip refuses with "externally-managed-environment", use a virtual environment:
   `python3 -m venv ~/sf32-venv && ~/sf32-venv/bin/pip install pyserial`, then run the
   flasher with `~/sf32-venv/bin/python sf32-flash.py` instead of `python3 sf32-flash.py`.
2. Download [`flasher/sf32-flash.py`](flasher/sf32-flash.py) and a firmware zip
   (`companion.zip`, `repeater.zip` or `room_server.zip`) from the
   [Releases](../../releases) page (or let the flasher download the latest release).
3. Plug in the board and run:
   ```sh
   python3 sf32-flash.py companion.zip
   ```

It finds the board, downloads SiFli's flashing tool (`sftool`, checked against a pinned
checksum) on the first run, and flashes. Your settings, contacts and node identity are
kept. Run it with no arguments to pick a firmware from a menu (downloaded from this repo's
latest release).

> [!NOTE]
> Flashing a real board has been tested on Linux only. On Windows and macOS, automated
> checks cover everything except the flash itself (Windows may need the CH343 USB driver).

## Building from source

### T-Deck / T-Deck Plus

You need [PlatformIO](https://platformio.org/) and git. Fetch MeshCore (the tested version),
then build and flash from `tdeck/`:

```sh
git clone --depth 1 --branch companion-v1.19.0 https://github.com/meshcore-dev/MeshCore lib/MeshCore
cd tdeck && ./build.sh && ./flash.sh   # flash.sh saves the data partition first
```

`ci/build-tdeck.sh` makes the release images (`dist/tdeck.zip`) on a clean machine.
The released companion is `tdeck-pm/`'s: the same sources with ESP-IDF built from source, so the
chip can sleep with the screen off (`tdeck-pm/build.sh -e tdeck_pm`, `tdeck-pm/flash.sh`; see
[tdeck/README.md](tdeck/README.md#light-sleep-tdeck-pm)).

### T-Display-SF32

You need Linux or macOS with bash or zsh, git, and the board on USB.

1. Get the [LilyGo SiFli SDK](https://github.com/Xinyuan-LilyGO/SlFli-SDK-Lilygo) v2.5.1
   (folder `sifli-sdk-v2.5.1`) and install its toolchain: run `./install.sh` in that folder
   (it needs [uv](https://docs.astral.sh/uv/)).
2. Clone the upstream [SiFli SDK](https://github.com/OpenSiFli/SiFli-SDK) too: LilyGo's
   download lacks `rtos/env/packages`.
3. Run setup. It fetches MeshCore into `lib/MeshCore` (the tested version,
   `companion-v1.19.0`; pick another with `MESHCORE_REF=<tag>`), applies the SDK fixes in
   `sdk-patches/`, and links the SDK at `~/sifli-lilygo-sdk` (its build breaks on paths
   with spaces):
   ```sh
   ./setup.sh /path/to/sifli-sdk-v2.5.1 /path/to/SiFli-SDK
   ```
4. Build and flash:
   ```sh
   ./build.sh companion && ./flash.sh companion
   ```

Everyday commands:

```sh
./build.sh [repeater|room_server|companion]   # default: repeater
./flash.sh [repeater|room_server|companion]   # flash over USB (auto-picks the port)
./monitor.sh                                  # serial console at 115200; Ctrl+] to quit
```

> [!TIP]
> **Serial port permission on Linux:** add yourself to the `uucp`/`dialout` group, or add a
> udev rule such as `SUBSYSTEM=="tty", ATTRS{idVendor}=="1a86", MODE="0666"`.
> From fish, run the scripts as normal; they start bash themselves.

## Using the companion

Written for the SF32; the T-Deck works the same way, with the trackball's press as button A and
its keyboard and trackball as well (see [tdeck/README.md](tdeck/README.md#controls)).

### Pairing

The board advertises as `MeshCore-<name>`. On first connect the phone asks for a PIN: it's
the 6-digit **Pin** shown on the screen (new each boot until a phone is paired). Pairing
uses LE Secure Connections with bonding, so later connections need no PIN.

> If a phone was paired with older test firmware, remove the device from the phone's
> Bluetooth settings first.

### Gestures

A new board starts with a short tutorial that has you try these (Skip leaves it). It's in Settings >
System > About > **Tutorial** any time.

| Gesture | Does |
|---|---|
| **Swipe left / right** | Next / previous page. The clock is first and the pages don't wrap round (as a Galaxy watch's tiles); **swipe right on the clock**: your conversations, newest first, unread ones marked (the SF32 shows them to read: what came in and what your phone sent through it; replies stay on the phone). Swipe left there to go back to the clock |
| **Tap** | What's under your finger (buttons, rows, your Starlit, the Unread card, a new-message banner); taps never change the page |
| Button **A** (or **B**, or **C**: all three do the same) | **Home**: the clock, from anywhere (as a Wear OS crown press). Long press: the page's action. On a dark screen any press only wakes it |
| **Hold** an icon | The page's action (Advert, Bot, Signal, Discover, Power); a short tap on it shows a reminder |
| **Swipe down** | Quick settings: a brightness slider (drag or tap); tiles you tap on / off (lit = on) and hold for their page: Light, Bluetooth, Sound, Quiet (no message alerts), Low power, Always-on (SF32), Wi-Fi clock and GPS (T-Deck); Screen off, Power (reboot / off), and SOS (hold it). Swipe up, a swipe right from the left edge, or Back closes it |
| **Swipe up** | The current page's menu, plus **Settings** |
| **Swipe right from the left edge** in Settings and other screens | Back one level, as on Wear OS: start in the left fifth of the screen; it follows your finger, and goes back past halfway or with a flick (otherwise it springs back). A swipe right that starts elsewhere does nothing |
| **Page swipes** | From anywhere on the page; on the Starlit page start them near an edge (its middle is for stroking it) |
| **Messages** | Tap: the next one; **All read** (bottom right, with more than one) or a hold: mark them all read |
| **Rows** on Nodes, Heard, Discover | That node's card |
| Button **A** in menus and pickers | Long press: choose the highlighted row (a press goes Home) |
| **Hold** the clock | The clock face picker (a ring fills; at 0.6 s it opens with a pop) |
| **Triple-press A** | Mesh SOS |

Button **A** wakes a dark screen (taps too, with Settings > Display > **Tap to wake** on).
Woken within 5 minutes, it comes back where it was; after that, on the clock (Settings >
Display > **Resume** changes the time). Long lists follow
your finger and glide after a flick.

### Pages

<details>
<summary><b>All 13 pages</b> (the T-Deck adds Messages, and GPS on the Plus)</summary>

| Page | Shows |
|---|---|
| **Clock** | Time, date, unread envelope (tap to read), battery and the status icons. Seven faces |
| **Status** | Unread, messages waiting for the app, Bluetooth PIN or node name |
| **Battery** | Charge, voltage, chip temperature, time left, 48 h graph |
| **Heard** | Recently heard nodes |
| **Radio** | Frequency, BW, SF, CR, TX power, noise floor. Menu: edit radio, **RX gain** (Boost: hears weaker signals for ~0.7 mA more; Normal), band scan, LoRa networks |
| **Advert** | Send an advert (hold the icon or long press button A: nearby or whole mesh, your choice) |
| **Bot** | Optional auto-reply to senders using 1-byte path hashes (off by default), and how many nearby nodes are on 2-byte |
| **Discover** | Scan for nearby nodes |
| **Signal** | Signal tester and repeater finder |
| **Activity** | Packets per hour over 24 h and how busy the channel is |
| **Nodes** | Your favourite contacts: last heard, hops; tap one for its card (battery on request, Ping for a repeater) |
| **Starlit** | Your Starlit, its needs and its line (mood, device state, today's finds). Stroke it, tap it, hold it to play; its menu has **Friends**. See [Starlits](#starlits) |
| **Power** | Hold the icon for quick settings (Power: reboot / off) |

Pages can be hidden in **Settings > Display > Pages** (the clock always shows).

**Status icons**, left of the battery % on the clock and every page header, in one style:
bolt (USB power), leaf (low power mode), moon (night: do not disturb), envelope (unread
messages; on the clock it's the big one top left) and Bluetooth (a phone connected). When
space is short the bolt, leaf and moon come before the %, mail and Bluetooth after it.

</details>

### Settings

<details>
<summary><b>All the menus</b></summary>

Settings has eleven groups, each one tap away (laid out like a Galaxy watch's, with the radio
first as other mesh firmwares do): **Radio**, **Connections**, **Messages**, **Sound**,
**Display**, **Clock**, **Modes**, **Battery**, **Safety**, **Extras** and **System**. A swipe
right from the left edge (or Back) goes up one level, onto the row you came from. On / off
settings are switches: tap the row to flip it (a row that opens more settings shows On / Off as text).

| Group | Row | Contains |
|---|---|---|
| **Radio** | **Edit radio** | Frequency, bandwidth, spreading factor, coding rate, power: review, then apply (also on the Radio page's menu) |
|  | **RX gain** | Boost (hears weaker signals, a little more current) or Normal |
|  | **Region** | The region your messages are scoped to (MeshCore's flood scopes; None by default): Find nearby, add by name |
|  | **Adverts** | Nearby every 1/3/6/12 h, mesh every 12/24/48 h (both off by default), what the Advert page's hold sends |
|  | **Resend** | Off / 1x / 2x / 3x (Off by default): a channel message that no repeater was heard passing on is sent again, the same packet, so repeaters that already passed it on drop it |
| **Connections** | **Bluetooth** | On / off (remembered), **Pair phone** (the Status page shows the PIN and the time left; on the SF32 a new phone can pair only for 2 min after this, or in the first 5 min after start while none is paired, and one wrong PIN closes it; the T-Deck accepts a pairing whenever the PIN is right; the PIN is random at each restart unless a fixed one is set in the app), **Forget phones**, **Name** |
|  | **Wi-Fi**, **GPS** | T-Deck only: see [tdeck/README.md](tdeck/README.md) |
|  | **PC link** | The app protocol over the USB cable as well, for PC tools (off by default) |
| **Messages** | **Alerts** | Which new messages chime and wake it: all / direct / off |
|  | **Muted** | Mute single channels (no sound, wake or unread) |
|  | **Spam filter** | Blocked senders, words, repeats, the hidden list. An SOS, and anything in an emergency channel or the SOS channel, always gets through |
| **Sound** | **Sound** | Volume, **Theme** (Classic / Soft / Retro / Nature: all the sounds together), **Direct** and **Channel** message chimes (the theme's, or one of 10), **Events** (advert sent, phone connected or gone, charger in or out, low battery, bot replied, a Starlit visit; quiet in do not disturb), taps (click / pop / tick / thump / bubble / chirp / type / the theme's) |
| **Display** | **Display** | Brightness, timeout, always-on (SF32), tap to wake, rotation (SF32: Normal / Auto / Right / Flipped / Left) |
|  | **Theme** | Style (Normal / Glass), Color (each style keeps its own), Tilt light for Glass (SF32: a glint of light on the glass that follows how you tilt the board; uses the motion sensor only while the screen is on, off in low power mode) |
|  | **Wallpaper** | A picture behind the screens, in either style (Glass frosts it, Normal shows it dimmed behind its cards): on/off, the picture (Aurora / Dunes / Blend / Petals / Arcane), and Match theme (picking Sakura picks Petals, Magic picks Arcane) |
|  | **Pages** | Show or hide each home page; **Order**: tap a page to pick it up, then tap where it goes (the clock stays first), or reset the order |
|  | **Motion** | SF32: lift to wake, flip to quiet |
| **Clock** | **Clock** | Face, zone, daylight saving (off/US/EU), 12/24 h, mesh time, reset clock |
| **Modes** | **Night** | From, until, dim and how far, do not disturb |
|  | **Low power** | Mode on / off, and Auto at (off / 10 / 15 / 20 / 30 % battery): see [Battery and power](#battery-and-power) |
| **Battery** | **Battery** | Show (icon + % / % only), graph span (6/12/24/48 h), low alert (10/15/20/30 % / off), charge to (SF32: 100/90/80 %), **Usage**: what used the battery since it was unplugged (screen, system, radio listening and sending, tap to wake, kept awake, Bluetooth; the T-Deck adds GPS and Wi-Fi) as shares, and the average draw (an estimate: time in each state times a typical current; the T-Deck's not yet calibrated), **Colors** (red / yellow / green by charge, or Plain), **Sleep** (let the chip sleep with the screen off; on by default) |
| **Safety** | **SOS** | **SOS to**: the channel Mesh SOS goes to (#emergency by default); **3 presses: SOS** on / off |
| **Extras** | **Bot** | Auto-reply, to DMs, channels, daily max (5/10/20/50), repeat per sender (12 h / 24 h / 7 d), gap between replies (1/5/15 min) |
|  | **Starlit** | Random events (off / rare / normal / often), the free roll (when), seasons, the Journal, its sounds, reset (fresh needs, the same look) |
| **System** | **SD card** | The card's size and free space (or Retry), Logs on / off, Daily backup on / off, Back up now: see [microSD card](#everything-else) |
|  | **Logs** | The last 20 events; tap one for a board snapshot |
|  | **Reboot / off** | Reboot, power off |
|  | **About** | **Name** (what others see on the mesh: typed on the T-Deck; on the SF32 the Vesper app or the MeshCore app sets it), **Device** (versions, board, chip, CPU, flash, PSRAM, screen, radio, GPS on the T-Deck Plus, free RAM, up time), **Storage** (used and left on the flash and on the SD card; the T-Deck adds messages, contacts and an earlier firmware's old files), **Credits** |

A page's swipe-up menu has that page's actions, and a "... menu" row for its settings
(the same submenu as in Settings; Back returns to where you came from).

Saved in `/sf32_ui` on the board.

</details>

## The Vesper app

An Android app for Vesper boards, used next to the official MeshCore app (one app connected to
the board at a time). Its source is in [`app/`](app) (Flutter). It comes with the releases
from v1.6.0 on (its betas too); before that, build it yourself: [app/README.md](app/README.md). What it
stores and sends: [app/PRIVACY.md](app/PRIVACY.md).

| Part | What it does |
|---|---|
| **Chats** | Channels and direct messages in two tabs, newest first, with unread counts and the phone's notifications. Hold a chat to mark it read; hold a message for its details; one that failed offers **Send again**. Only the Send button sends |
| **Contacts** | People, Repeaters, Rooms and **Heard** (nodes heard but not saved, with Add), with search. A contact's page: route, favourite, share, reset route, remove. Log in to a repeater (status, telemetry, neighbours, commands) or a room |
| **Map** | The nodes that share a position, on a topographic, satellite or street map, and you. **Line of sight** to a node or any spot (hold the map): the ground between, the signal's zone at your radio's frequency, antenna heights. A **3D** view with real terrain, an eye-level view and a compass. **Offline areas** for places without signal. Nothing on the map is sent on the mesh |
| **Settings** | The board's own Settings groups, changed on the board as you tap, typing included (the node's name, the region, the spam filter's lists: the SF32 has no keyboard). **About > Update firmware** |

- **Firmware updates over Bluetooth** (T-Deck): Settings > About > Update firmware, or the
  dashboard's "Update available" banner. From the latest release (checked at most once a day;
  nothing about you or the board is sent) or a file on the phone, installed only when you tap
  Install. The board checks that it's for this board and build, signed with Vesper's release
  key, undamaged and not a debug build; it backs up to its microSD card (if one is in), restarts,
  and goes back to the firmware before by itself if the new one fails in its first minute. A
  dropped link carries on where it stopped. The SF32 needs one USB update first, so not yet.
- It stays connected in the background (a silent notification), reconnects by itself for up to
  5 minutes when the link drops, and sets the board's clock to the phone's.
- Boards running plain MeshCore (a T1000-E, say) work too: chats, contacts, the map and
  MeshCore's own settings.

## Features in detail

Click a feature to expand it.

### Clock and time

<details>
<summary><b>Clock faces</b></summary>

- **Color**: a ring of minute dots filling up through the hour and a colour per digit, in the
  theme's colours (the whole rainbow with the Rainbow theme).
- **Sun**: the sky as an arc: the sun from sunrise to sunset, and the moon where it really is
  (between its own rise and set, often in the day too) with its phase, plus the sun's times
  and how long until the next. Worked out on the device from the node's location as set in
  the app (the sunrise equation and a lunar formula good to a few minutes; no network).
- **Digital**, **Analog**, **Big** (stacked hours and minutes), **Info** (time plus unread,
  battery, phone and last-heard cards; also shows the next sunrise or sunset).
- **Starlit**: the time and date with your Starlit below, as on its page (it reflects the
  device: asleep at night, holding mail, and so on), and its line under it: its state or mood,
  then today's finds. It animates gently (about 12 frames a second).

Switch by holding the clock, or Settings > Clock > Face (also via the clock page's menu > Clock menu).
The time comes from the phone app when it connects; until then the clock shows `--:--`.

</details>

<details>
<summary><b>Time zone</b></summary>

Settings > Clock > Zone: **-** / **+**, **Done** (button A: click = +1 h, double
click = -1 h, long press = done). The phone can't set it: MeshCore's companion protocol only
sends UTC. With **Daylight saving** set to US or EU, the zone is your standard time (e.g.
UTC-5 for US Eastern) and summer time is added automatically. It's MeshCore's own
`tz_offset` setting (also `set tz.offset N` via the app's CLI).

</details>

<details>
<summary><b>Mesh time</b></summary>

While the clock isn't known (battery ran flat, battery switch, fresh flash), the times in
received adverts set it once 3 different nodes agree within 5 minutes. The clock shows
"(mesh)" after the date until the phone syncs. Only nodes already in your contacts count;
outliers are ignored. **Reset clock** (Settings > Clock, tap twice) sets the clock back to
"unknown", the way out of a wrong time ahead (MeshCore only moves the clock forward).

</details>

### Messages and safety

<details>
<summary><b>Messages</b></summary>

The device shows messages but doesn't send them: no typing or replies, by design. A new
message that alerts (Settings > Messages > Alerts) shows a banner at the top for 6 s with the
sender and the start of the text. Tap the envelope on the clock to read; swipe left for the
next, right to go back. Messages count as read once the phone app downloads them, or when
viewed on the device. **Do not disturb** (Settings > Modes > Night) keeps them silent and dark.

632 emoji show in colour, country flags included (one that isn't built in shows its letters,
"IS"; other emoji show as a small block); curly quotes, dashes and accented letters show as
their plain versions.

**Muted channels** (Settings > Messages > Muted): a muted channel's messages make no sound,
don't light the screen and aren't kept as unread on the device; the phone still gets them.
The app's own channel mute stays on the phone (MeshCore doesn't send it to the device), so
mute a channel in both places. The list shows up to 19 channels.

</details>

<details>
<summary><b>Mesh SOS</b></summary>

Triple-press button A, or swipe down and hold **SOS**. After a 5 s countdown with beeps (Cancel,
or press A), it sends "SOS! I need help. Location: lat,lon. Battery N%." to the channel in
Settings > Safety > SOS to (default: **#emergency**, the shared hashtag channel, added to the channel
list when an SOS needs it; a chosen channel that has gone falls back to it), and repeats
every 5 min, 6 times in all, until you **hold Stop** (a tap only reminds you, and button A
doesn't stop it, so a stray press can't). It runs in the background: swipe away to read
replies or use the device, and a red **SOS** chip in the header (tap it) or swipe down >
**SOS on** brings its screen back. The location is the node's as set in the app.

The first send also turns on **low power mode** (if it isn't on already), so the battery lasts
as long as it can, but the radio keeps its full receive sensitivity, to hear any reply.
Stopping it turns that back off; when the 6 sends are done it stays on. If a send can't go
out (MeshCore has no free packet), the screen says "SOS retrying" and it tries again after 30 s.

</details>

> [!CAUTION]
> An SOS is real: it goes out over the mesh to everyone on that channel (#emergency is
> shared). To try it, set **Settings > Safety > SOS to** a private channel of your own first.

### Starlits

<details>
<summary><b>Your Starlit, Friends and today's finds</b></summary>

Every node has a **Starlit**: a little original critter with a glowing star mark, made from the
node's own key, so each one is different. There are four kinds, each its own shape: the
**Drake** (sturdy, snouted, horns, wings, a spade tail), the **Fluff** (a puffball with crystal
ears and a comet tail), the **Glimmer** (floats on a glowing wisp, petal wings, light-stalks)
and the **Ember** (squat, with flame tufts and a flame-tipped tail). The kind sets the shape and
face; its head (horns, crystal ears, light-stalks or flame tufts), tail and wings mix, each its
kind's own about half the time, plus markings (none, spots or stripes), 8 colours, 4 eye colours
and its build: about 345,000 different Starlits.

- **It lives on the mesh**: it's fed by the packets your radio hears, grows curious from adverts
  and new nodes, and rests while the screen is off. Three bars show how it's doing; the line
  under them says its mood, and in turn **today's finds**: new nodes met, the farthest packet
  (hops, and who sent it), adverts and packets heard, and from the Signal page the finder's
  strongest reply and the tester's best link (they start over at local midnight).
- **Random events**: every 10 minutes of screen time (Starlit menu > Events: Off, Rare 20 min,
  Normal 10, Often 5) your Starlit gets a roll. The next time its page is open, a d20 drops in and
  lands where you can see it, so nothing made up is ever mistaken for a real Starlit nearby. A 1:
  the die bonks it. 2-5: nothing. 6 and up: something turns up, rarer the higher: a shooting star
  (tap it to catch it), a space pebble, a rain cloud, glow bubbles (tap to pop), a comet, a
  satellite, a tiny UFO, an aurora, a meteor shower, or (a 19) a wandering Starlit with a "?" over
  it. A 20 (and 1 in 64 of the rest) is a gold **shiny** one. They cheer it up and make it curious;
  **Journal** (Starlit menu) keeps count of what's turned up. The die is a 3D d20, tumbling as it
  falls. A **free roll** waits by its feet every 12 hours: tap the die (and now and then it was never
  a die: the **mimic** opens its eyes and goes for your Starlit). **Seasons** (on in its menu):
  snow in winter, petals in spring, warm motes in summer, leaves in autumn. Nothing in low power
  mode; nothing is ever sent. (Ideas from SquachWatch.)
- **Starlits meet**: open the Starlit page near another Vesper board (about the same room) and
  its Starlit comes to visit yours: side by side, with hearts. Both get happier and more curious
  (once an hour per friend), and it shows in today's finds and Logs. Opening the page sends one
  tiny hello (at most once a minute) straight to boards in range: zero-hop, so repeaters never
  pass it on, and other firmware ignores it. With the screen off, the visit waits for the page.
- **Tap a need's bar** (or the line under them) for what it means: how it goes up and down,
  where it is now and today's gain; tap again to go back.
- **Tutorial**: four short steps the first time you open its page (Skip leaves it); again from its
  settings > Tutorial.
- **Care**: stroke it to pet it (hearts), tap it to boop it, hold it to play (a star-ball). It
  breathes, blinks, looks at your finger, and does little things on its own.
- **It reflects the device**: it holds an envelope when you have unread messages (tap it to read
  them), sleeps during your night hours (do not disturb) and naps in low power mode, gets
  drowsy when the battery is low, sparks now and then while charging, and looks worried while an
  SOS is on. The line under its bars says so.
- **Friends** (its swipe-up menu): the Starlits of your favourite nodes and the 10 others heard
  most recently, a still gallery that scrolls; tap one for its card (it comes to life, with
  the node's details, its battery on request and, for a repeater, Ping, as from the Nodes page).
- **Path-hash size**: each Starlit glows with a faint aura for its node's path-hash size:
  amber for 1-byte, cyan for 2-byte, violet for 3-byte (none until it's known; yours from your
  setting). The node's card says it in words. Learnt from the node's flooded adverts and
  messages, and channel messages whose sender is one of your contacts by name (nodes heard
  only directly stay unknown for a while), kept in a tiny file (5 bytes a node, the 64 heard
  most recently).
- **Mesh health**: a node the bot nudged about its 1-byte path hashes gets a small amber
  bubble in Friends ("nudged" on its card), and when it moves up to 2-byte, today's finds say
  so ("upgraded to 2-byte: NAME").
- **Gentle by design**: it never dies or nags. It's saved on the board and survives
  reflashing. Sounds and Reset are in Settings > Extras > Starlit.

</details>

> [!NOTE]
> Starlits never transmit anything: friends' Starlits are drawn from their keys, and every
> find comes from traffic your radio hears anyway. With the screen off they do nothing at all
> (no battery cost); time away is caught up when you look.

### Radio and mesh tools

<details>
<summary><b>Signal tester and repeater finder</b></summary>

**Signal tester** (Signal page, hold the icon or the results to start/stop): every 10/15/30/60 s it pings the
repeaters in direct range (zero-hop discovery) and shows how well the best one hears us and
we hear it (SNR), its name, replies/pings and a graph of the last 40 pings (no reply: red
tick). A beep per ping, higher for a better link. Swipe up > Target locks onto the repeater
just heard. The screen stays on while testing; it stops by itself after 30 min.

**Finder** (Signal menu): locked onto one repeater, a ping every 5 s, its signal strength
big (RSSI, which keeps rising as you get close) and **warmer / colder / about the same**
against the last few pings, the best so far, and a beep whose pitch follows the strength.
No compass on the board, so no direction: walk, and follow the trend.

</details>

<details>
<summary><b>Radio editor and band scan</b></summary>

**Edit radio** (Radio page menu): one card per setting (Preset, Frequency, BW, SF, CR, TX
power). Tap one for its own screen with saved vs new value, **-** / **+** (frequency has a
step size and is limited to 902-928 MHz) and **Done**. Changes are tinted amber; **Apply N
changes** lists them (old -> new) to confirm. Nothing reaches the radio until then.
Presets: MeshCore's USA/Canada, Australia and New Zealand (narrow).

**Band scan** (Radio page menu): the noise level across 902-928 MHz in 250 kHz steps, swept
continuously, with max-hold marks, our channel marked, and the strongest frequency below.
MeshCore keeps receiving while it runs. Tap to reset.

**LoRa networks** (Radio page menu): which LoRa networks are on the air nearby, each with when
it was last heard and how strong. The radio checks each one's settings in turn with channel
activity detection (two checks in a row must agree, so noise rarely counts): your own mesh,
MeshCore's US default, Meshtastic's US presets (**MT** LongFast 906.875 MHz, MediumFast,
MediumSlow, ShortFast, ShortTurbo) and LoRaWAN (sub-band 2 devices, which hop and are caught
less often, and gateways). It only tells that they're there: nothing is decoded. About 40% of
the time the radio is off our channel, so the mesh hears less well while it's open. Tap to clear.

</details>

<details>
<summary><b>Activity</b></summary>

Packets heard in the last hour and 24 h, how busy the channel is (share of the time the
radio spent receiving or sending) and packets per hour as a bar graph. From the radio's own
counters: no extra traffic. RAM only (starts over at boot).

</details>

<details>
<summary><b>My Nodes</b></summary>

The contacts you starred as favourites in the app (up to 4): when each was last heard,
direct / hops / flood. **Tap a row for the node's card** (the same card Friends opens): its
Starlit, kind, when it was last heard and how far, its path-hash size, and a **Battery**
button: one telemetry request to that node, at most one every 5 s and nothing on a
schedule, so the mesh isn't loaded with polling. It shows "no reply" after 10 s (longer for
far nodes, up to 20 s); an answer that comes later still shows. A node answers only if its
own telemetry setting shares with you; repeaters want a login for it.

A repeater's or room server's card also has **Ping**: one MeshCore trace along the route to
it and back the same way. It shows the round trip time and each link's SNR in both
directions (you > first repeater > ... > it > ... > you), so you can see which hop is weak.
The route is the contact's stored path, or else the path its latest advert came in by; with
neither, Ping says there's no route yet. Chat nodes don't pass traces on, so they have no
Ping. Tap the result to ping again (at most one every 3 s).

</details>

<details>
<summary><b>Auto advert</b></summary>

Send adverts on a schedule, as repeaters do, so other nodes keep a fresh path: **Nearby**
(zero hop) every 1, 3, 6 or 12 h and **Mesh** (flood) every 12, 24 or 48 h. The Advert,
Heard and Radio page menus have **Send nearby** and **Send to mesh**; the Advert page's
menu > Advert menu > **Hold** picks what its icon hold sends.

</details>

### Everything else

<details>
<summary><b>microSD card: logs and backups</b></summary>

With a microSD card in (FAT32 with an MBR partition table, as cards come from the shop; the
SF32 also reads exFAT), Vesper keeps a folder **`vesper`** on it and touches nothing else. It
never formats a card. Settings > System > SD card shows its size and free space; a card put in later
is found when that page opens (or with Retry).

- **Logs** (on by default): `events.log` has every event-log line (the board itself keeps the
  last 20), `battery.csv` the battery once a minute (time, uptime, mV, %, USB, screen on: for
  power tests), `lora.csv` the LoRa networks the finder heard (each at most once a minute).
  Lines wait in memory and go to the card every 10 minutes and before powering off, so the
  card is rarely woken. A log over 4 MB is renamed `.old`.
- **Daily backup** (on by default, once the clock is known): the contacts, channels, node
  settings and Vesper's settings go to `vesper/backup/YYYYMMDD`; the last 7 days are kept.
  **Never the node's private key**, so a lost card can't be used to copy the node (keep your
  own export of it). Restoring is done from a PC. **Back up now** makes one at once.

Cards formatted on a PC often get a GPT partition table, which neither board can read: make a
new MS-DOS (MBR) partition table with one FAT32 partition.

</details>

<details>
<summary><b>Share QR, flashlight, rotation</b></summary>

- **Share QR** (Clock or Status page menu): this node as a QR code for the MeshCore app to
  scan (`meshcore://contact/add?...`).
- **Flashlight** (quick settings: Light): the whole panel at full brightness, white or red (tap
  switches; red keeps night vision), 5 min unless touched.
- **Rotation** (Settings > Display): Normal, Right, Flipped, Left, or **Auto** (the way
  it's held, from the accelerometer; lying flat keeps the last). Touches turn with it.

</details>

<details>
<summary><b>Display, sound and motion options</b></summary>

- **Glass style** (Settings > Display > Theme): a wallpaper in the theme's colours (Aurora, Dunes or
  Blend) or plain black (None), with cards as frosted panes and popups that blur what's
  behind them. It lights more of the screen than Normal, so it uses more power while the
  screen is on. The always-on clock stays on black. **Tilt light**: a glint on the glass
  that follows how you tilt the board.
- **Themes**: Vesper's own Night (a new board's), Dusk and Afterglow; MeshCore blue, cyan, teal, green, purple, pink, red, orange, mono,
  Rainbow (every page in its own hue), and ChattaMesh ([chattamesh.com](https://chattamesh.com)'s
  colours in full: navy background, periwinkle, gold and green; the navy lights the whole
  panel, so it uses a little more power with the screen on than the black-background themes).
- **Tap to wake** (Settings > Display, Off by default): taps wake a dark screen. Off, the
  touch controller sleeps while the screen is dark and only button A wakes it: in a night
  test that cut the screen-off battery drain by about 60%.
- **Always-on**: instead of going dark, the time, date and an unread envelope on black at
  6 % brightness, moved each minute (burn-in care).
- **Night** (Settings > Modes > Night): a lower brightness between two hours and/or do not disturb
  (silent, dark, and your Starlit sleeps). There's no light sensor for auto brightness.
- **Timeout**: 15 s, 30 s, 1 min, 5 min, or never while on USB (then it dims after a minute).
- **Resume**: woken within this long, the screen comes back where it was; later, on the clock.
  Off (always the clock), 10 s, 1 min, 5 min (the default), 15 min, or Always.
- **Sound** (Settings > Sound): volume off / low / medium / high, a sound theme (Classic, Soft,
  Retro, Nature), message chimes, tap styles, and a whoosh on swipes that change the page or
  open a menu. Optional event sounds (advert sent, phone connected, charger, low battery, bot
  reply, a Starlit visit). No vibration motor on this board.
- **Lift to wake**: lying still, then tilted, turns the screen on (walking or a pocket
  doesn't). **Flip to quiet**: face down turns the screen off and silences alerts.

</details>

<details>
<summary><b>PC link (PC tools and observer, over USB)</b></summary>

Settings > Connections > PC link (off by default): the MeshCore app protocol over the USB serial port as
well as Bluetooth, both at once. Use it with PC apps (meshcore-cli, the Python library) or
as an **observer**: every packet heard is pushed raw with its SNR / RSSI
(`PUSH_CODE_LOG_RX_DATA`), for logging or an MQTT bridge on the PC. 115200 baud on the
CH343 port; flashing still works. Nothing is written until an app sends a frame.

</details>

<details>
<summary><b>Bot (optional)</b></summary>

Off by default; hold the Bot page's icon to turn it on. It auto-replies to messages sent with
**1-byte path hashes**, asking the sender to switch to 2-byte. Settings > Extras > Bot (or the
page's menu > Bot menu): **Auto-reply**, **To DMs**, and **Channels** (off / DM / post in
the channel), and its limits: by default each sender gets it at most once a day (**Repeat**),
at most one reply a minute (**Gap**) and 20 a day in all (**Daily max**); never to
auto-replies, and never in an emergency: not to an SOS or anything that says "emergency", and
not in a channel named for emergencies or the one Settings > Safety > SOS to sends to.

Your phone app won't show the bot's replies: MeshCore only gives the app messages from other
nodes. To show they got out, the board listens for a repeater passing each channel reply on:
the Bot page and Logs show **heard 2x** (two repeats heard) or **not heard** (no repeater
picked it up, or this radio missed the repeat). Logs also name the channel.

The Bot page also shows your local mesh's health: of the nodes whose path-hash size is known,
how many are on 2-byte and on 1-byte, and how many the bot has nudged (they're marked in
Starlit > Friends).

</details>

## Battery and power

The T-Display-SF32 (the T-Deck's: [tdeck/README.md](tdeck/README.md#power)).

- **Battery life** (companion, screen mostly off): an estimated **28-30 hours** on the
  480 mAh battery (about 29 mV per hour overnight, roughly 16-17 mA, measured with Bluetooth
  off; a connected phone and a busy mesh add roughly 10 %). With regular use, about a day
  (a full charge lasted about 21 hours in real use, with the bot on). With the screen off,
  the touch controller sleeps (unless Settings > Display > Tap to wake is on), the
  audio chip powers down and the main loop waits for something to happen (a packet, a touch,
  a button, Bluetooth) instead of checking 40 times a second; the LoRa radio keeps listening
  all the time (about 5 mA of that).
- **Low power mode** (quick settings, or Settings > Modes > Low power): for when only the mesh matters,
  say someone lost. The clock page becomes a minimal one (dimmer time on black, "Low power"
  under the date) and a small green leaf shows in the status icons. It turns off tap and
  swipe sounds (message chimes stay), the auto-reply bot, the motion sensor (button A wakes
  the screen), the always-on clock and the Glass style. Bluetooth advertises every 2 s
  instead of 500 ms while no phone is connected, and once a connected phone has been quiet
  for 30 s it's asked for a slower rhythm (messages from the phone then take up to ~0.4 s).
  The radio uses power-saving receive gain (about 0.7 mA less, a little less sensitive; the
  app's setting comes back afterwards). The screen draws at most 30 frames a second, and
  Starlits hold still. The radio keeps listening and your phone can still connect.

  Your settings aren't changed: turning it off puts everything back. **Auto at** turns it on
  by itself when the battery reaches that level (once per discharge, not again if you turn it
  off), and USB power turns an automatic one back off. An SOS turns it on too (see Mesh
  SOS). It saves power while the screen is on; with the screen off the board is already
  about as lean as it gets.
- **Sleep** (on by default): the chip light-sleeps whenever the screen is off; the
  radio keeps listening and Bluetooth stays up. It stays awake on USB (charging), which
  keeps flashing working.
- **Charge shown**: from the battery voltage, with 0 % at the power-off below. While charging (which lifts the voltage) it
  carries on from the reading before USB at the charger's pace, and shows 100 % only when
  the charger reports done.
- **Warnings** (Settings > Battery > Low alert): a popup at 20 % by default; at 10 % a
  second one wakes the screen (at 5 % when the first is set to 10 %).
- **Protection**: on battery below 3.55 V for 30 s the board powers off (same threshold as
  LilyGo's factory firmware). Started again on battery before it's charged (the D key), it
  needs 3.65 V in its first minute, or it shows "Battery empty" and powers off again.
- **Clock**: kept across reboots and the menu's power off; lost on a battery-empty
  shutdown, with the battery switch off, and on flashing.

## Repeater and room server

Configure them with [config.meshcore.io](https://config.meshcore.io) (Chrome/Edge, USB, the
CH343P port on the SF32, the USB-C port on the T-Deck): the board speaks MeshCore's stock serial CLI at 115200 baud. Over LoRa, use
Remote Management in the MeshCore app.

| Default | Value |
|---|---|
| Radio | USA/Canada preset: 910.525 MHz, BW 62.5, SF7, CR 4/5, 22 dBm |
| Names | Repeater "SF32 Repeater" / "T-Deck Repeater", room server "SF32 Room" / "T-Deck Room" (room password "hello") |
| Admin password | **"password"**: change it |

> [!WARNING]
> Repeaters and room servers ship with MeshCore's default admin password (`password`).
> Anyone in range who knows it can manage your node, so change it after flashing.

The screen shows MeshCore's repeater/room screen and turns off after 20 s. **SF32:** button
**A** turns it on; holding A for 1 s powers off. To power on, press **D** (the charger's button
on the bottom edge, below the antenna) or plug in USB. The touchscreen isn't used here: its
controller is put to sleep at boot, which saves battery. **T-Deck:** a trackball click turns
the screen on; holding it powers off, and holding it a second powers on again. The keyboard
isn't used. The battery protection (power off at empty), the battery log and the GPS's clock
setting work as in the companion; Wi-Fi (sync, remote access, updates over Wi-Fi) is the
companion's only, so go back to it over USB. MeshCore's `start ota` (a Wi-Fi hotspot) is off.

<details>
<summary><b>Board-specific CLI commands</b></summary>

"USB only" means typed at the USB console: the phone app, the PC link and remote CLI can't run them.

| Command | Does |
|---|---|
| `battery` | Battery voltage over 20 samples, USB, charger state and faults |
| `charger` | Raw SGM41562B registers 00-0B, plus HIZ / CEB / FET_DIS |
| `charger test` | (USB only) Pauses charging for 3 s and reads VBAT (0 V = no battery) |
| `clock reset` | (USB only) RTC back to MeshCore's default start date |
| `buttons` | Levels and change counts for buttons C, A, B |
| `display on` / `display off` | Screen |
| `noise` / `noise test` / `noise scan FROM TO STEP` | Radio background level, tests and sweeps (kHz; USB only) |
| `i2c scan` | (USB only) Devices on the I2C buses |
| `wdt test` | (USB only) Stalls the main loop; the watchdog reboots in about a minute |
</details>

## Status and to-do

Working: all three firmwares, Bluetooth pairing, touch UI, sleep, sound, motion, PC link.

- **T-Deck / T-Deck Plus**: the companion, in daily use (tested on a T-Deck Plus). Full-screen
  animations ~30 fps, phone sync of 338 contacts in ~8 s, about a day on a charge with the GPS
  on. A light-sleep build is being measured. Details in [tdeck/README.md](tdeck/README.md).

- **Power**: about 28-30 hours with the screen mostly off and Bluetooth off (roughly 16-17 mA
  on the rated 480 mAh), up from about 22. The touch controller sleeps and the audio chip powers down
  while the screen is off; the radio keeps listening all the time (about 5 mA). See
  [the measurements](docs/DEVELOPMENT.md#measurements).
- **WiFi**: needs the T-SF32-Keyboard expansion's ESP32-C6 (per LilyGo).
- Noise floor reads about -103 to -106 dBm vs -115 on a T1000-E nearby (broadband; a spur at
  912 MHz from the board's own clock).
- **microSD on the SF32**: built in (Settings > System > SD card, SPI SD + FAT/exFAT) but not yet tried
  with a card in the board; the T-Deck's is tested.

## Development

Internals, build details, SDK patches, debugging over the debug UART, screenshots and test
builds are in **[docs/DEVELOPMENT.md](docs/DEVELOPMENT.md)**.

```
project*/         one SiFli/SCons project per firmware
src/main.cpp      runs MeshCore's setup()/loop() as the RT-Thread main thread
src/platform/     board support: battery, radio, display, touch, BLE, USB, RTC, motion, sound
src/arduino/      a minimal Arduino layer for MeshCore
src/companion_ui/ the companion's screen UI (MeshCore's ui-new plus ui_*.inc)
src/vesper/       Vesper's logic apart from the screens (messages, bot, spam filter, Starlits, updates...): plain C++, every board
src/tdeck/        the LilyGo T-Deck port (PlatformIO: tdeck/, see tdeck/README.md)
tdeck-pm/         the T-Deck companion as released: ESP-IDF from source, for light sleep
lib/              vendored libraries; MeshCore is fetched by setup.sh (its files used as they are: tools/gen_meshcore.py)
tools/            flashing helper, screenshots, remote touch, battery counters, font/emoji/logo generators, vup.py (update packages)
tests/            host/: src/vesper's tests on a PC (run on every push); fuzz/: fuzzing it (by hand)
app/              the Vesper app (Flutter)
flasher/          stand-alone flasher for users (no SDK needed)
ci/               build-all.sh: the clean build GitHub Actions runs on code pushes
sdk-patches/      fixes the LilyGo SDK needs (applied by setup.sh)
```

## License and credits

Vesper is MIT, see [LICENSE](LICENSE). Bundled code and the font keep their own licenses: see
[THIRD_PARTY.md](THIRD_PARTY.md) and `licenses/`. Built on [MeshCore](https://github.com/meshcore-dev/MeshCore),
the LilyGo SiFli SDK, Noto Sans (SIL OFL) and Nayuki's QR code generator (MIT).

Special thanks to **Xach**.

Developed with help from Claude (Anthropic).
