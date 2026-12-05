#!/usr/bin/env bash
# Build tdeck-pm (ESP-IDF from source). ESP-IDF's build can't have a space in its paths (this
# project sits under "Meshcore Porting"): the build folder is elsewhere, and the sources are
# reached through a link with no spaces (~/.cache/vesper-root -> the project's root).
set -e
cd "$(dirname "$0")"
root="$(cd .. && pwd)"
link="$HOME/.cache/vesper-root"
mkdir -p "$HOME/.cache"
[ "$(readlink "$link" 2>/dev/null)" = "$root" ] || ln -sfn "$root" "$link"
export PLATFORMIO_BUILD_DIR="${PLATFORMIO_BUILD_DIR:-$HOME/.cache/vesper-tdeck-pm}"
# LittleFS: the Arduino package's own prebuilt library (the exact LittleFS the normal firmware
# uses, so the data partition's format is handled identically), alone in a folder of its own
libs="$HOME/.cache/vesper-tdeck-pm-libs"
mkdir -p "$libs"
for l in libesp_littlefs.a libqrcode.a; do  # (and the QR code library, as the normal T-Deck build links it)
  cp -u ~/.platformio/packages/framework-arduinoespressif32/tools/sdk/esp32s3/lib/$l "$libs/"
done
export PLATFORMIO_SRC_DIR="$link/tdeck-pm/src"
pio=$(command -v pio || echo ~/.platformio/penv/bin/pio)
"$pio" run "$@"
