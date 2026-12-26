# Third-party code and assets

| What | Where | License |
|---|---|---|
| MeshCore (Scott Powell / rippleradios.com and contributors) | fetched into `lib/MeshCore` by `setup.sh`, not in this repo | MIT |
| Companion screen UI, based on MeshCore's `examples/companion_radio/ui-new` | `src/companion_ui/` (changes marked "SF32") | MIT, `licenses/MeshCore-LICENSE.txt` |
| Crypto 0.4.0 (Rhys Weatherley / Southern Storm Software) | `lib/Crypto` (subset) | MIT, in each file's header |
| CayenneLPP 1.6.1 (Electronic Cats) | `lib/CayenneLPP` | MIT, `lib/CayenneLPP/LICENSE.md` |
| base64 1.4.0 (Densaugeo) | `lib/base64` | MIT, `lib/base64/LICENSE` |
| ed25519 (Orson Peters), part of MeshCore | `lib/MeshCore/lib/ed25519` | zlib |
| Arm GNU Toolchain runtime libraries (newlib, libstdc++, libgcc) | not in this repo, linked into the firmware | `licenses/toolchain-license.txt` in the firmware zips |
| Noto Sans Medium (The Noto Project Authors), rendered into glyph bitmaps | `src/platform/SF32Font.h` (made by `tools/gen_font.py`) | SIL OFL 1.1, `licenses/OFL-NotoSans.txt` |
| Noto Emoji images (Google): 118 from its PNGs, 505 drawn from the Noto Color Emoji font (same artwork), 9 coloured circles drawn by the script; resized for messages | `src/platform/SF32Emoji.h`, `src/tdeck/TDeckEmoji.h` (made by `tools/gen_emoji.py`) | Apache 2.0 per the project's README; its LICENSE file (and the font's) is SIL OFL 1.1: `licenses/Noto-Emoji-LICENSE.txt` |
| Michroma (The Michroma Project Authors), drawn as outlines in the README logo | `docs/images/logo-*.svg` (made by `tools/gen_logo.py`) | SIL OFL 1.1, `licenses/OFL-Michroma.txt` |
| LilyGo SiFli SDK (with RT-Thread, SiFli HAL, CMSIS, FlashDB, liblc3, mbedTLS, LilyGo's board support and C radio library) | not in this repo (see README), compiled into the firmware | Apache 2.0, `licenses/SiFli-SDK-LICENSE.txt` (LilyGo's readme points to this file for the SDK) |
| BSD-licensed parts of that SDK: littlefs, ST-derived parts of the HAL, board files, RT-Thread's allocator | not in this repo, compiled into the firmware | BSD-3-Clause, `licenses/BSD-3-Clause-notices.txt` |
| SiFli's binary-only libraries in that SDK: Bluetooth stack (`lib_bt_gcc.a`), EPIC (`libhal_epic_ex_gcc.a`) | not in this repo, linked into the firmware | the SDK's license; no separate terms ship with them |
| Bosch BHI260AP driver and sensor firmware image, part of LilyGo's SDK | not in this repo, compiled into the companion | BSD-3-Clause, `licenses/Bosch-BHY2-LICENSE.txt` (Bosch's BHY2_SensorAPI) |

**The T-Deck firmware** (`tdeck.zip`, built by `ci/build-tdeck.sh` with PlatformIO) links, besides
MeshCore and this project's code:

| What | License |
|---|---|
| ESP32 Arduino core 2.0 (Espressif, with code from the Arduino project), via PlatformIO's espressif32 6.11.0 | LGPL 2.1 for the Arduino-derived core files (`licenses/LGPL-2.1.txt`), Apache 2.0 for Espressif's own |
| ESP-IDF (Espressif), precompiled in that core: FreeRTOS, lwIP, Wi-Fi, Bluetooth (Bluedroid), mbedTLS, LittleFS | Apache 2.0 (the text: `licenses/SiFli-SDK-LICENSE.txt`); FreeRTOS MIT; lwIP, LittleFS BSD |
| The core's BLE library and libb64 | their files in `licenses/tdeck/` in the zip |
| RadioLib, Crypto, RTClib, Adafruit BusIO, Melopero RV3028, CayenneLPP, base64, ArduinoJson (PlatformIO libraries) | each one's file in `licenses/tdeck/` in the zip (Crypto: MIT, in its sources) |
| Xtensa GCC runtime (libgcc, libstdc++, newlib) | GCC runtime library exception / newlib's: `licenses/tdeck/toolchain-*` in the zip |

The Arduino core is linked statically: the whole source of this firmware is in this repository,
so it can be rebuilt against a changed core (LGPL 2.1, section 6).

Small changes this port needs in the SDK are in `sdk-patches/`. The firmware zips carry this
file, `LICENSE` and `licenses/`.

## QR Code generator library (src/qrcodegen)

Copyright (c) Project Nayuki. MIT License (the full notice is at the top of
`src/qrcodegen/qrcodegen.h`). https://www.nayuki.io/page/qr-code-generator-library
Copied from the SiFli SDK's LVGL (`external/lvgl_v8/src/extra/libs/qrcode`).

**The Vesper app** (`app/`, Flutter) uses, besides Flutter itself (BSD-3-Clause):

| What | License |
|---|---|
| universal_ble (Navideck), Bluetooth LE for Android / iOS | BSD-3-Clause |
| material_ui (The Flutter Authors), Material widgets | BSD-3-Clause |
| cryptography 2.9 (Gohilla and contributors), the encryption and signature checks for a T-Deck over Wi-Fi | Apache 2.0 |
| MapLibre GL JS 5.24.1 (MapLibre contributors), the 3D map (`app/assets/map3d/`). Modified: the ground's haze worked out per pixel (`tools/patch_maplibre_fog.py`) | BSD-3-Clause, `app/assets/map3d/MAPLIBRE_LICENSE.txt` |

The app's About box (and any store build) must carry these packages' notices; Flutter's
`showLicensePage` lists them all.
