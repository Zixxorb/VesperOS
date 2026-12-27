# Vesper app

An Android app for Vesper boards (the T-Display-SF32 and the T-Deck), used next to the official
MeshCore app. It talks to the board over the same Bluetooth link as the MeshCore app, one app at
a time: disconnect the MeshCore app first. Boards running plain MeshCore (a T1000-E, say) work
too, with MeshCore's own settings only.

**Getting it:** the APK on the GitHub release, from v1.6.0 (its betas too). Before that, build it
yourself (below). What it stores and sends: [PRIVACY.md](PRIVACY.md).

| Part | What it does |
|---|---|
| **Dashboard** | The board's battery, radio and versions, tiles for the rest, and an "Update available" banner when a newer Vesper is out for the board |
| **Chats** | Channels and direct messages in two tabs, newest first, with unread counts and the phone's notifications (a tap opens the conversation; they have no reply button). Hold a chat to mark it read; hold a message for its details; one that failed to send offers **Send again** |
| **Contacts** | People, Repeaters, Rooms and **Heard** (nodes heard but not saved, with Add), with search. A contact's page: its route, favourite, message, share, reset route, remove. Log in to a repeater (tabs: Status, Telemetry, Neighbours, Commands) or a room |
| **Map** | The nodes that share a position, on a topographic or satellite map (USGS National Map) or a street map (OpenStreetMap), and you. For a node or any spot (hold the map): its ground height, distance and direction, and the **line of sight** from you: the ground between, the signal's zone (first Fresnel zone at your radio's frequency), what's in the way, antenna heights you can change. A **3D** view (terrain at its real height or up to 3x, nodes on poles as tall as their antennas), an **eye-level** view where you stand, a **compass** mode, dark maps with the phone's dark mode. **Offline areas** save what the map shows (and the heights) for places without signal; street maps can't be saved (OpenStreetMap's rules) |
| **Settings** | The board's own Settings groups (Radio, Connections, Messages, ... System, About), changed on the board as you tap. Text too: the node's name, the Bluetooth name, the region, the spam filter's lists, which a board without a keyboard (the SF32) can't type itself. MeshCore's own settings sit in their groups (the radio, the position, adding contacts). The phone's own notification settings are under Messages |
| **Update firmware** | Settings > About: a firmware update over Bluetooth (the T-Deck; below) |
| **A board over Wi-Fi** | Settings > About, or the first screen (no Bluetooth needed): reads a board's logs and updates its firmware over the phone's hotspot (below) |

- **Nothing is sent on its own.** A message goes out only from the Send button, and every request
  to a node (a login, a status) is a button. The map never sends anything on the mesh.
- **Staying connected**: while a board is connected, a silent notification ("Connected to ...")
  keeps the app running in the background so messages keep coming in. If the link drops it tries
  the board again for up to 5 minutes. The last board is connected again when the app opens (unless you left it with Back).
- **The board's clock** is set to the phone's on each connect.
- **Privacy**: positions show on the map only, never as numbers. Map tiles and heights come from
  the servers above (or saved areas); the update check asks GitHub for the latest release, once
  a day at most (again on the next connect if it failed), and sends nothing about you or the board.

## Firmware updates over Bluetooth

Settings > About > **Update firmware** (or the dashboard's banner). The T-Deck only for now: the
SF32 needs one USB update first to make room for it (docs/TODO.md).

- **From the latest release** (Vesper's GitHub releases: the package for the board's build), or
  **from a file** on the phone (a `.vup`). Installed only when you tap Install in the
  confirmation, which says the version, and warns if it's older than the board's.
- The app checks the file is for this board; the board checks everything that matters before it
  installs: that it's for this board and build, signed with Vesper's release key, undamaged (its
  SHA-256), and not a debug build. Then it backs up to its microSD card (if one is in) and
  restarts. If the new firmware fails in its first minute, the board goes back to the one before
  by itself.
- About 2.6 MB, a few minutes; keep the phone near the board and the app open. A dropped link
  carries on where it stopped when you tap Install again.
- The board's update service and the package format: `src/tdeck/TDeckUpdate.h`,
  `src/vesper/UpdatePackage.h`; packages are made and signed with `tools/vup.py`
  (docs/DEVELOPMENT.md).

## A board over Wi-Fi

For a board away from home, or whose firmware has no Bluetooth update yet: with it on this phone's
hotspot (2.4 GHz) or the same Wi-Fi, and its Settings > Connections > Wi-Fi > **Remote access** on,
type the Address and Key it shows. No PC and no internet needed. The address is remembered, the key never.

- **Any Vesper board with Remote access**, not a list of them: once connected it says what it is (its
  name, which updates fit it, its build and version, the room it has), and the app goes by that. The
  T-Deck is the only one so far; its firmware from before 1.6.0 can't say, so the app knows its greeting.
- **Read logs**: the event log, freeze note and battery history, and the microSD card's
  `events.log` and `battery.csv`. Saved as one text file (or copied) to send on: only the logs, with
  network addresses and the time zone blanked. The app keeps each kind of board's last 5 in its own storage.
- **Update firmware** from a `.vup` file. Over Wi-Fi the board checks only the image's hash, so the
  app checks the package first: signed with Vesper's release key, undamaged, and for the board that's
  connected (asked again just before sending). Another build of the same board (standard or
  battery-saving) is allowed, and said before you confirm. The board's own logs have to be read first
  (a failing microSD card doesn't stop it); then its contacts, channels, messages, settings and logs are
  backed up to the app's private storage (the last 5 kept, out of Android's backups; no way to restore
  from the app yet; not the saved adverts, which come back as nodes are heard), then the image is sent. If the link drops the board keeps its firmware; switch Remote access off and on (a new
  key) before trying again.
- Only private addresses, one try per tap: 5 wrong keys switch Remote access off.
- The protocol: `src/tdeck/TDeckNetRemote.cpp` and `src/vesper/BoardInfo.h`; here
  `lib/wifi_remote.dart` (the PC's client is `tdeck/wremote.py`), `lib/wifi_files.dart` (logs, backup),
  `lib/vup_check.dart` (the package).

## How it talks to the board

MeshCore's companion protocol over the Nordic UART service. Besides the usual device query,
app start and battery frames, it sends text commands with `CMD_RUN_CLI_COMMAND` (66), which the
firmware hands to Vesper (`src/companion_ui/ui_vesper_cli.inc`):

| Command | Reply |
|---|---|
| `vesper info` | `api=1 ver=<Vesper version> board=<board> n=<settings>`, plus ` ota=<build>` on a board that takes firmware updates over Bluetooth (`pm` or `arduino`: the app offers only its own build's) |
| `vesper key <i>` | `<i>\|<key>\|<group>\|<label>\|<type>\|<value>\|<count>` (`<i>\|<key>\|-`: not on this board) |
| `vesper opt <i> <from>` | `<from>\|<name>;<name>;...` as many as fit (ask again from the next) |
| `vesper get <key>` | `<value>` |
| `vesper set <key> <value>` | `ok <value>` or `err ...` (text: the rest of the line, `ok <text>`) |
| `vesper item <i> <k>` | `<k>\|<text>`: item k of list setting i |
| `vesper add <key> <text>` | `ok <how many>` or `err ...` |
| `vesper del <key> <k>` | `ok <how many>` |

Types: `b` on/off, `e` one of `<count>` options, `p` a percentage (`<count>` is `min-max`),
`t` text (`<value>`: its length, `<count>`: its most bytes; `get` gives the text), `l` a list
(`<value>`: how many, `<count>`: the most). Text is checked on the board as its own keyboard
checks it (the T-Deck's), so a board without a keyboard (the SF32) gets its node name, Bluetooth
name, region and spam filter lists typed here. An app that doesn't know a type skips it. The
board names its settings and options, so new firmware settings appear without an app update.
The same commands work on the USB console (e.g. `vesper key 0`).

## Building

Flutter 3.50 or later. Android, from Linux:

    flutter build apk --debug      # build/app/outputs/flutter-apk/app-debug.apk
    flutter build apk --release --split-per-abi --target-platform android-arm64
    flutter install                # to a phone on USB (developer options, USB debugging on)

**Signing.** Release builds are signed with the app's own key (since 1.2.2): `VESPER_APP_KEYSTORE` (a
PKCS12 file, alias `vesper`) and `VESPER_APP_KEY_PASSWORD`, or `~/.config/vesper/app-signing.p12` and
`app-signing.pass`. Never in the repo. Without it the build says so and uses the PC's debug key: fine
for trying it, but it can't update a published Vesper. Losing the key means everyone reinstalls.
Its certificate's SHA-256: `8ea2fc79ef5e998c80aa3788dac1b43df6e4431153c06ff37134d6f55f42eb3a`.

Phones that had the app from before 1.2.2 (the maintainer's debug key) take one APK from
`tools/app_bridge.sh`, which keeps their data (Android 9 and later); after it, the ordinary ones.

iPhone: the same code, built on a Mac with Xcode (`flutter build ios`) and an Apple
developer account to install it.

`flutter test` runs the protocol against a fake board, the chats, the map's maths (line of sight,
the compass, 3D), the update packages, and the Wi-Fi link against a fake board.
