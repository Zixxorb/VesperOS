# Vesper app 1.6.0 for Android

The first public release of the Vesper app. It's a companion for boards running Vesper (the LilyGo
T-Deck, T-Deck Plus and T-Display-SF32). It talks to your board over Bluetooth.

File: `vesper-app-1.6.0.apk`

## What it does

- **Messages:** channels and direct messages, with unread counts and phone notifications.
- **Contacts:** people, repeaters, rooms, and nodes heard but not saved. You can log in to repeaters
  and rooms.
- **Map:** nodes that share a position, on a topographic, satellite or street map. It shows distance,
  direction, ground height and line of sight, and has a 3D view. You can save areas for places without
  signal. It also opens without a board, with the nodes saved from your last one.
- **Settings:** change your board's settings from the phone. This includes text a board without a
  keyboard can't type.
- **Firmware updates:** over Bluetooth for the T-Deck, or over Wi-Fi for a board with Remote access on.
  Nothing is installed until you tap Install.
- **App colors:** Night, Dusk, Afterglow or Classic.
- **Theme colors shown as colors,** and a contact's position opens the map on it.
- **Your board's own Starlit** on the home screen, moving: tap it, tap again, or hold it.
- **Feet and miles, or meters:** in Settings.
- **Board logs:** read them over Wi-Fi and save them as a text file.

Messages and requests to other nodes go out only when you tap a button.

## What you need

- Android 7.0 or newer.
- A 64-bit ARM phone. Most phones from about 2017 on are.
- Bluetooth Low Energy.
- A Vesper or MeshCore companion board. To change Vesper's own settings from the app, the board needs
  firmware newer than Vesper 1.5.0. Other boards get messages, contacts, the map and MeshCore's own
  settings.

## How to install it

1. Download `vesper-app-1.6.0.apk` from this release on your phone.
2. Open it. Android asks you to allow installs from your browser or file app. Allow it, then go back.
3. Tap Install.
4. If the MeshCore app is connected to your board, disconnect it first. A board talks to one app at a
   time.
5. Open Vesper, allow Bluetooth, and pick your board.

To check the download, compare it with `SHA256SUMS.txt` in this release. For later versions, install the
new APK over the old one. Your chats stay.

## Known limits

- It has been used on one phone so far. Please report problems on other phones.
- It doesn't tell you about new versions of itself. Look at the releases page.
- The firmware check only sees full releases, not betas. To install a beta, choose its `.vup` file.
- Bluetooth firmware updates are for the T-Deck only, and have been done once so far. The
  T-Display-SF32 updates by USB.
- The T-Deck is the only board with Wi-Fi updates so far.
- Topographic and satellite maps cover the US only. The street map works anywhere, but can't be saved
  for offline use (OpenStreetMap's rules).
- Line of sight uses ground height. Trees and buildings are only partly in the data, so treat it as a
  guide.
- Swiping the app away from recent apps ends the connection. If the link drops, it tries again for up
  to 5 minutes.
- Notifications have no reply button.
- There's no button to delete a single chat. Each chat keeps its newest 2000 messages.
- The backup made before a Wi-Fi update can't be restored from the app yet.
- There's no iPhone version.

## Privacy

No accounts, ads or analytics. Map servers can see which area you look at. If Android's backup is on,
it includes your messages. Details are in PRIVACY.md.

## Credits

Maps: USGS The National Map, USDA, and © OpenStreetMap contributors
(https://www.openstreetmap.org/copyright). Ground heights: Terrain Tiles by Mapzen
(https://github.com/tilezen/joerd/blob/master/docs/attribution.md). 3D view: MapLibre GL JS. The app is
open source under the MIT licence: https://github.com/Zixxorb/VesperOS
