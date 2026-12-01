#!/usr/bin/env bash
# Flash the T-Deck.   ./flash.sh [/dev/ttyACM1]   (debug firmware: ENV=tdeck_debug ./flash.sh)
#
# First it saves the T-Deck's data partition (LittleFS: identity, contacts, channels, settings)
# to ../board-logs/ (save_data.py: before every flash, reading only the 4 KB blocks changed since the
# newest copy: a few seconds with esptool 5.7, tools_env.sh), like the SF32's savelogs: flashing doesn't erase it, but a bad build could. The copy holds the node's private key: board-logs/ is never committed.
# SKIP_SAVELOGS=1 skips it.
# If the T-Deck doesn't show up (a crashing build): hold the trackball down, press reset.
set -e
cd "$(dirname "$0")"
source ./port.sh
source ./tools_env.sh
pio=$(command -v pio || echo ~/.platformio/penv/bin/pio)
port=$(tdeck_port "$1") || { echo "T-Deck not found (USB). Pass the port: ./flash.sh /dev/ttyACM1"; exit 1; }
env=${ENV:-tdeck_companion}
[ -f .pio/build/$env/firmware.bin ] || { echo "Not built yet: ./build.sh -e $env"; exit 1; }

# Checked before anything is written (the build is what gets uploaded: pio rebuilds it first,
# so build it here and check that):
"$pio" run -e "$env" > /dev/null
nm=~/.platformio/packages/toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-nm
# The data partition is LittleFS since 2026-11-29: a firmware from before (no tdeckStorageBegin)
# would format it and make a new identity. Never flash one (write the SPIFFS copy back first).
if ! grep -q tdeckStorageBegin <("$nm" .pio/build/$env/firmware.elf); then
  echo "Refused: this firmware predates the LittleFS data partition and would erase the identity" >&2
  exit 1
fi
# the normal firmware must not have the debug tools
if [ "$env" != tdeck_debug ] && grep -q tdeck_shot_poll <("$nm" .pio/build/$env/firmware.elf); then
  echo "Refused: the normal build has the debug tools in it" >&2
  exit 1
fi

if [ -z "$SKIP_SAVELOGS" ]; then
  py=$(tools_python) || py=python3  # (esptool 5.7: fast reads; else PlatformIO's, slow)
  "$py" -I save_data.py "$port" "../board-logs/$(date +%Y-%m-%d_%H%M)_tdeck_preflash" || {
    echo "Not flashing: the data partition wasn't saved. SKIP_SAVELOGS=1 ./flash.sh to flash anyway."
    exit 1
  }
fi

# bootloader, partition table, boot_app0 and the app only: the data partition isn't written
"$pio" run -e "$env" -t upload --upload-port "$port"
