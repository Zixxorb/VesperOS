# Vesper app: privacy

This page is about the Vesper app for Android, version 1.6.0.

The short version: there are no accounts, no ads, no analytics and no crash reports. The app has no
server of its own. Your messages stay on your phone and your board, except for Android's own backup
(below). The app uses the internet for two things: maps, and checking for new board firmware.

## What stays on your phone

The app keeps these in its own private storage, which other apps can't read:

- Your messages, up to the newest 2000 in each chat.
- Your board's contacts (names, keys, last heard, and the position of any that share one) and the
  names of your channels. Channel keys are not kept with your chats.
- The last board you used (its name and Bluetooth address), and the last address you typed for a
  board over Wi-Fi. The Wi-Fi key is never saved.
- Your choices in the app: map style, notifications, antenna heights.
- Passwords for repeaters and rooms, only if you ask the app to remember them.
- Map pictures and ground heights you've looked at, and any offline areas you saved.
- Logs read from a board over Wi-Fi, and the backup made before a Wi-Fi update. The newest 5 of each
  are kept for each kind of board. A backup can hold contacts, messages, settings and channel keys.

The app doesn't encrypt these files itself. It relies on your phone's own protection.

Your phone's location is used while the Map is open. The app doesn't save it or send it to your
board. It does decide which map squares are asked for (see below).

## Android's backup

If backup is turned on in your phone's settings, Android copies app data to your Google account. It
can also copy it to a new phone. For this app that includes **your messages, contacts and their
positions, channel names and app settings**.

These are left out: remembered passwords, offline areas, looked-at map pictures, board logs and
board backups.

To stop it, turn off backup in your phone's settings.

## What goes out to the internet, and to whom

Any server you contact can see your IP address. These also see the app's name.

| Who | When | What they learn |
|---|---|---|
| US Geological Survey (basemap.nationalmap.gov) | Topographic or satellite map, the eye-level view (always satellite), and saving an offline area | Which map squares you look at or save |
| OpenStreetMap (tile.openstreetmap.org) | Street map | Which map squares you look at |
| Amazon (s3.amazonaws.com), which hosts the public Terrain Tiles | The Map, 3D view, line of sight, and saving an offline area | Which squares you need ground heights for |
| GitHub (api.github.com and its download servers) | Checking for new firmware, and downloading it when you tap | That someone using the app asked for the latest Vesper release |

Three things to know about the map:

- It opens at your board's position, or near the nodes you know. It then moves to where you are, if
  you allowed location. So the map servers can tell roughly where you are.
- When the Map is open, the app asks Amazon for the ground height at every repeater whose position it
  knows, even ones that aren't on the screen. Each request is for a square roughly 2 km wide, not
  the exact spot.
- Squares already on your phone aren't asked for again for 30 days. Offline areas aren't asked for
  again at all.

The firmware check runs after you connect a board that takes updates over Bluetooth. It normally runs
once a day at most. It runs again if the last one failed, or when you tap Check. It sends nothing
about you or your board.

The 3D map is drawn by Android's built-in web view. It shows only a page that comes with the app.
Google says the web view can send it anonymous diagnostic data, if you agreed to that on your phone.

On phones with Google Play services, your location comes from Google's location service on the phone.

## What goes to your board

Messages you send go to your board over Bluetooth, and the board sends them by radio. The app also sets
the board's clock. If you turn on "Share position in adverts", your board sends its position by radio
for others to hear.

"Board over Wi-Fi" connects only to an address you type, and only on a private network such as your
hotspot or home Wi-Fi.

## Permissions, and why

| Permission | Why |
|---|---|
| Nearby devices (Bluetooth) | To find your board and talk to it |
| Location | To show you on the Map, and for distance, direction and line of sight. Android 11 and older also need it to find Bluetooth devices, so they ask on the first screen. Newer phones ask when you open the Map. It isn't used in the background |
| Notifications | New messages, and the "Connected to" notice |
| Internet | Maps, ground heights, the firmware check, and a board over Wi-Fi |
| Run in the background (connected device) | To stay connected to your board so messages keep coming in |
| Vibrate | For notifications |
| Keep the phone awake | Added by a part the app is built with. The app doesn't use it |

You can say no to location and notifications. The rest of the app still works, except that Android 11
and older can't find boards without location.

## How to delete it

- **A remembered password:** open the contact, then "Forget saved password".
- **An offline area:** Map, then Offline areas, then the bin next to it.
- **Looked-at map pictures:** Android Settings > Apps > Vesper > Storage > Clear cache.
- **Everything:** Clear storage on the same page, or uninstall the app.

There's no button to delete a single chat yet. Removing a contact doesn't delete its messages from the
phone.

If Android's backup was on, a copy may still be in your Google account, and Android may bring it back
when you install the app again. You can delete it in your phone's backup settings. What's stored on
the board stays on the board.

## Questions

Open an issue at https://github.com/Zixxorb/VesperOS/issues. Issues are public, so leave out anything
private.
