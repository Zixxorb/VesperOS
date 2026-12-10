# Vesper app

A phone app for Vesper boards (the T-Display-SF32 and the T-Deck), next to the official
MeshCore app: it shows what that app can't. Version 1: **Vesper's settings**, in tabs (the board's
Settings groups: Radio, Connections, Messages, ... System), changed on the board as you tap.
Text too: the node's name, the Bluetooth name, the region, the spam filter's lists, which a
board without a keyboard (the SF32) can't type itself.

It talks to the board over the same Bluetooth link as the MeshCore app, one app at a time:
disconnect the MeshCore app first. It only reads and changes Vesper's own things; it never
collects messages (they stay on the board for the MeshCore app) and never sends anything to
the mesh.

## How it talks to the board

MeshCore's companion protocol over the Nordic UART service. Besides the usual device query,
app start and battery frames, it sends text commands with `CMD_RUN_CLI_COMMAND` (66), which the
firmware hands to Vesper (`src/companion_ui/ui_vesper_cli.inc`):

| Command | Reply |
|---|---|
| `vesper info` | `api=1 ver=<Vesper version> board=<board> n=<settings>` |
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
    flutter install                # to a phone on USB (developer options, USB debugging on)

iPhone: the same code, built on a Mac with Xcode (`flutter build ios`) and an Apple
developer account to install it.

`flutter test` runs the protocol against a fake board.
