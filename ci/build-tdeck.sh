#!/usr/bin/env bash
# Build Vesper for the LilyGo T-Deck / T-Deck Plus on a clean machine: GitHub Actions runs this
# (.github/workflows/build.yml, release.yml), and it works the same locally.
#
#   ci/build-tdeck.sh   -> dist/tdeck.zip (the companion: tdeck-pm/'s build, the only one since
#                          1.6.0), dist/tdeck-repeater.zip and dist/tdeck-room_server.zip (the same
#                          files, MeshCore's repeater and room server: they share the companion's
#                          identity), each:
#     tdeck-full.bin     everything up to the program (bootloader, partition table, boot_app0, the
#                        program), one file to write at 0x0: a first install. The data partition
#                        (identity, contacts, settings) is past its end, but NVS (the phone's
#                        Bluetooth pairing) is inside it and comes out blank.
#     tdeck-update.bin   boot_app0 and the program, written at 0xe000: an update, pairing kept
#     firmware.bin       the program alone (for wremote.py's update over Wi-Fi)
#     firmware.elf       the same with symbols (wremote.py checks it isn't a debug build)
#     FLASHING-TDECK.md  how to flash it
#     license notices    the project's, and the T-Deck build's own (the ESP32 Arduino core,
#                        ESP-IDF, the libraries, the toolchain's runtime)
#
# and, signed for the Vesper app, dist/vesper-tdeck-companion-pm-<version>.vup (with
# VESPER_UPDATE_KEY set). tdeck/'s own companion (Arduino's ready-made ESP-IDF, no sleep) is built
# too, not released: its bootloader and partition table start tdeck-pm's program.
#
# MeshCore (unmodified, the version in ci/pins.sh) goes into lib/MeshCore if it isn't there.
# PlatformIO: `pio` on PATH, or installed with uv at the version below.
set -euo pipefail
cd "$(dirname "$0")/.."
root="$(pwd -P)"
source ci/pins.sh
PIO_VERSION=6.1.19  # (what the port was developed with)

echo "== MeshCore ($MESHCORE_PIN)"
if [ ! -e lib/MeshCore ]; then
  git clone -q --depth 1 --branch "$MESHCORE_PIN" https://github.com/meshcore-dev/MeshCore lib/MeshCore
else
  echo "lib/MeshCore already present"
fi

echo "== PlatformIO"
if ! command -v pio >/dev/null; then
  if [ -x "$HOME/.platformio/penv/bin/pio" ]; then
    export PATH="$HOME/.platformio/penv/bin:$PATH"
  else
    uv tool install "platformio==$PIO_VERSION"
    export PATH="$HOME/.local/bin:$PATH"
  fi
fi
pio --version
pio_py="$(dirname "$(readlink -f "$(command -v pio)")")/python"  # (PlatformIO's own Python: it has pyserial for esptool)
[ -x "$pio_py" ] || pio_py=python3
core="${PLATFORMIO_CORE_DIR:-$HOME/.platformio}"

# the build date shown in About: the commit's, so a rebuild of the same commit is the same
export SOURCE_DATE_EPOCH="${SOURCE_DATE_EPOCH:-$(git log -1 --format=%ct 2>/dev/null || date +%s)}"

package() {  # env zip-name
local env="$1" name="$2"
echo "== Build $env"
local boot libdeps
if [ "$env" = tdeck_pm ]; then
  tdeck-pm/build.sh -e "$env"
  out="${PLATFORMIO_BUILD_DIR:-$HOME/.cache/vesper-tdeck-pm}/$env"
  libdeps="tdeck-pm/.pio/libdeps/$env"
  # started by the normal build's bootloader, as on every T-Deck it has run on (tdeck-pm/flash.sh
  # writes the program only); the same partition table, or an update would misplace the data
  boot=tdeck/.pio/build/tdeck_companion
  cmp "$out/partitions.bin" "$boot/partitions.bin" || { echo "tdeck_pm: another partition table: refusing"; exit 1; }
else
  pio run -d tdeck -e "$env"
  out="tdeck/.pio/build/$env"
  libdeps="tdeck/.pio/libdeps/$env"
  boot="$out"
fi

# the same checks as tdeck/flash.sh: a LittleFS firmware (an older one would format the data and
# make a new identity), and never the debug tools (screenshots, remote control over USB)
nm="$core/packages/toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-nm"
syms="$("$nm" "$out/firmware.elf")"
grep -q tdeckStorageBegin <<<"$syms" || { echo "not a LittleFS firmware: refusing"; exit 1; }
if grep -q tdeck_shot_poll <<<"$syms"; then echo "a debug build: refusing"; exit 1; fi
if [ "$env" = tdeck_pm ] && ! grep -q tdeck_watch_start <<<"$syms"; then echo "no freeze detector: refusing"; exit 1; fi

echo "== Package $name.zip"
stage="dist/$name"
rm -rf "$stage" "dist/$name.zip"
mkdir -p "$stage"
# the layout PlatformIO's upload writes (pio run -t upload -v): bootloader 0x0, partitions 0x8000,
# boot_app0 0xe000, the program 0x10000; dio / 80 MHz / 16 MB as it passes them
"$pio_py" "$core/packages/tool-esptoolpy/esptool.py" --chip esp32s3 merge_bin -o "$stage/tdeck-full.bin" \
  --flash_mode dio --flash_freq 80m --flash_size 16MB \
  0x0 "$boot/bootloader.bin" 0x8000 "$boot/partitions.bin" \
  0xe000 "$core/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin" \
  0x10000 "$out/firmware.bin"
# updates: from 0xe000 (boot_app0, which points the boot at app0, then the program), so NVS at
# 0x9000 (the phone's pairing) is left alone: tdeck-full.bin blanks it (merge_bin fills the gap)
"$pio_py" "$core/packages/tool-esptoolpy/esptool.py" --chip esp32s3 merge_bin -o "$stage/tdeck-update.bin" \
  --target-offset 0xe000 --flash_mode dio --flash_freq 80m --flash_size 16MB \
  0xe000 "$core/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin" \
  0x10000 "$out/firmware.bin"
cp "$out/firmware.bin" "$out/firmware.elf" "$stage/"
cp docs/FLASHING-TDECK.md "$stage/"
cp -r LICENSE THIRD_PARTY.md licenses "$stage/"
# the T-Deck build's own third-party code: each package's licence file, as shipped with it
tl="$stage/licenses/tdeck"
mkdir -p "$tl"
copy_licenses() {  # name dir
  local f
  for f in "$2"/LICENSE* "$2"/LICENCE* "$2"/COPYING* "$2"/license*; do
    if [ -f "$f" ]; then cp "$f" "$tl/$1-$(basename "$f")"; fi
  done
  return 0
}
# the ESP32 Arduino core (partly LGPL-2.1: licenses/LGPL-2.1.txt; its ESP-IDF, Apache 2.0) and the
# parts of it with their own files (the BLE library, libb64)
copy_licenses arduino-esp32-BLE "$core/packages/framework-arduinoespressif32/libraries/BLE"
copy_licenses arduino-esp32-libb64 "$core/packages/framework-arduinoespressif32/cores/esp32/libb64"
# the toolchain's runtime linked in (libgcc, libstdc++: GCC runtime exception; newlib)
tc="$core/packages/toolchain-xtensa-esp32s3/share/licenses"
for f in gcc/COPYING.RUNTIME gcc/COPYING3 gcc/COPYING3.LIB newlib/COPYING.NEWLIB; do
  if [ -f "$tc/$f" ]; then cp "$tc/$f" "$tl/toolchain-$(echo "$f" | tr '/' '-')"; fi
done
if [ "$env" = tdeck_pm ]; then copy_licenses esp-idf "$core/packages/framework-espidf"; fi
for d in "$libdeps"/*/; do
  copy_licenses "$(basename "$d" | tr ' ' '_')" "$d"
done
ls "$tl"
(cd dist && python3 -m zipfile -c "$name.zip" "$name" && rm -rf "$name")
echo "dist/$name.zip"
}

# (refresh-release.yml runs this script over an older tag's code: before 1.6.0 the companion was tdeck/'s)
pm=
if grep -q TDeckRecovery tdeck-pm/src/CMakeLists.txt 2>/dev/null; then
  pm=1
  echo "== Build tdeck_companion (for its bootloader and partition table)"
  pio run -d tdeck -e tdeck_companion
  package tdeck_pm tdeck
else
  package tdeck_companion tdeck
fi

# the update packages (the Vesper app sends them: tools/vup.py), signed with the release key
# (VESPER_UPDATE_KEY: release.yml's RELEASE_SECRET_KEY secret). A release without it fails (RELEASE=1: release.yml): an unsigned
# one would be refused by every board. Other builds skip it when the secret isn't there.
if grep -q vesper_ble_services src/tdeck/TDeckUpdate.cpp 2>/dev/null; then
  if [ -n "${VESPER_UPDATE_KEY:-}" ]; then
    v=$(sed -n 's/^#define VESPER_VERSION "\(.*\)"/\1/p' src/platform/variant.h)
    vup() {  # variant build-folder more...
      local variant="$1" b="$2"
      shift 2
      VUP_NM="$core/packages/toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-nm" \
        uv run --quiet --with cryptography python3 -I tools/vup.py pack --board tdeck --kind companion --variant "$variant" \
        --elf "$b/firmware.elf" "$@" "$b/firmware.bin" "dist/vesper-tdeck-companion-$variant-$v.vup"
    }
    normal=tdeck/.pio/build/tdeck_companion
    if [ -n "$pm" ]; then
      b="${PLATFORMIO_BUILD_DIR:-$HOME/.cache/vesper-tdeck-pm}/tdeck_pm"
      vup pm "$b" --partitions "$b/partitions.bin" --want-partitions "$normal/partitions.bin"
    else
      vup arduino "$normal"
    fi
  elif [ "${RELEASE:-}" = 1 ]; then
    echo "no VESPER_UPDATE_KEY secret: a release needs its signed Bluetooth update" >&2
    exit 1
  else
    echo "(no VESPER_UPDATE_KEY: no Bluetooth update package)"
  fi
fi
# (refresh-release.yml runs this script over an older tag's code: before 1.5.0 there were no servers)
if grep -q '^\[env:tdeck_repeater\]' tdeck/platformio.ini; then package tdeck_repeater tdeck-repeater; fi
if grep -q '^\[env:tdeck_room_server\]' tdeck/platformio.ini; then package tdeck_room_server tdeck-room_server; fi
