**Vesper v1.6.0-beta.2: a test release for the LilyGo T-Deck / T-Deck Plus only.** For people who
don't mind trying things early. **T-Display-SF32: stay on v1.5.0**; this hasn't run on that board
yet (its USB socket is broken here), so there are no files for it below.

MeshCore v1.19 is underneath now (was v1.18). Everything below is since v1.5.0. Built by CI from
this tag.

**The Vesper app (Android), for the first time**
- **`vesper-app-1.6.0.apk`:** the board's settings, messages and a map from your phone, and firmware
  updates over Bluetooth or Wi-Fi (Settings > About > Update firmware, with the `.vup` file below).
  For 64-bit phones. Android asks to allow installing from your browser. It's one app at a time:
  disconnect the MeshCore app first. What it stores and sends: `app/PRIVACY.md`.
- Coming from v1.5.0: over Wi-Fi from the app (Settings > Connections > Wi-Fi > Remote access on the
  T-Deck), or by USB. Bluetooth updates start with this version.

**New**
- **Sleep:** the chip sleeps while the screen is off. About 40 hours on a charge, twice, on a T-Deck
  Plus with the screen mostly off. Settings > Battery > Sleep turns it off. It also restarts itself
  if it ever freezes, and notes where.
- **Recovery screen:** after three crashes in a row it stops at a plain text screen, where you can
  start normally or go back to the version before.
- **Quick settings:** swipe down from the top for brightness and the common switches.
- **Spam filter** (Settings > Messages): blocked senders, words and repeats, with a Hidden list. It
  never hides an SOS or emergency traffic. Off until you turn it on.
- **Themes and clock faces:** Night, Dusk, Afterglow, Sakura, Anime, Magic and Alchemy, the Arcane and Alchemy faces,
  and wallpapers.
- **Settings regrouped** into short menus with switches, and gestures closer to a phone's: swipe
  back from the edge, Back returns to the row you left.
- **Battery usage:** an estimate of what's using the battery (Settings > Battery > Usage).
- **PC link:** the MeshCore app protocol over USB.
- **Half-hour time zones,** a Bluetooth name of your own, and a more accurate clock from GPS or
  Wi-Fi.
- **A tutorial** on a new board: pages, menus, holding, going back, Mesh SOS and first setup, each gesture tried
  as you go. On a board already in use: Settings > System > About > Tutorial.
- **Starlit:** a short tutorial the first time you open it, a 3D die, random events and seasons.

**Fixed**
- T-Deck: with the coverage log on (Settings > Connections > GPS), a full log could overwrite other memory and crash the
  board. Off unless you turned it on; v1.5.0 has it too.
- Long names no longer run under the battery icon.
- T-Deck: the SOS screen wrote a few bytes outside the screen's memory each time it was drawn.
- "+N more (press: all)" on the Messages page opens all your conversations.
- A Wi-Fi update that's cut off partway is dropped, so you can just try again.
- Faster drawing, and phone sync that doesn't hold up the screen.
- Hop counts in message previews on meshes with longer path hashes.

**Little tested, or not yet**
- Updating over Bluetooth: done once.
- The Vesper app on phones other than the one it's made on (Android).
- The recovery screen after real crashes (it's been opened by hand).
- A plain T-Deck: this was tested on a T-Deck Plus. It's the same board without the GPS.
- A Wi-Fi update cut off on purpose.

**Installing**
- **Read `FLASHING-TDECK.md` in the zip first.** Already on Vesper: `tdeck-update.bin` at
  **0xE000** keeps your data and the pairing. A first install: `tdeck-full.bin` at **0x0**.
- Keep a copy of your node's private key if it matters to you (the MeshCore app can export it).
- Going back: flash v1.5.0's `tdeck-update.bin` the same way.
- The full v1.6.0 will be a normal release. v1.5.0 stays the latest one until then.

Something wrong? Open an issue with what you did and, if you can, Settings > System > Logs.
