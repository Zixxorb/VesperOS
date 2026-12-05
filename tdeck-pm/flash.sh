#!/usr/bin/env bash
# Flash tdeck-pm's app onto the T-Deck: the data partition saved first (as tdeck/flash.sh), then
# only the boot selector (otadata: boot from app0, as a normal upload writes it) and the app. The
# bootloader and the partition table stay as the normal firmware left them. EXPERIMENT: back to the
# normal firmware with tdeck/flash.sh.
set -e
cd "$(dirname "$0")"
source ../tdeck/port.sh
source ../tdeck/tools_env.sh
port=$(tdeck_port "$1") || { echo "T-Deck not found (USB)."; exit 1; }
build="${PLATFORMIO_BUILD_DIR:-$HOME/.cache/vesper-tdeck-pm}/tdeck_pm"
[ -f "$build/firmware.bin" ] || { echo "Not built yet: ./build.sh"; exit 1; }
nm=~/.platformio/packages/toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-nm
grep -q tdeckStorageBegin <("$nm" "$build/firmware.elf") || { echo "Refused: no tdeckStorageBegin (would erase the identity)" >&2; exit 1; }
cmp -s "$build/partitions.bin" ../tdeck/.pio/build/tdeck_companion/partitions.bin || { echo "Refused: its partition table differs from the normal build's" >&2; exit 1; }
py=$(tools_python) || py=python3
(cd ../tdeck && "$py" -I save_data.py "$port" "../board-logs/$(date +%Y-%m-%d_%H%M)_tdeck_preflash") || { echo "Not flashing: the data wasn't saved."; exit 1; }
"$py" -I -m esptool --chip esp32s3 --port "$port" --baud 460800 \
  --before default-reset --after hard-reset write-flash -z \
  0xe000 ~/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin \
  0x10000 "$build/firmware.bin"
