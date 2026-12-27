#!/usr/bin/env bash
# Check and build the Vesper app for Android on a clean machine: GitHub Actions runs this
# (.github/workflows/build.yml, release.yml), and it works the same locally.
#
#   ci/build-app.sh   -> dist/vesper-app-<version>.apk (64-bit ARM: phones since about 2017)
#
# Signed with the app's own key when it has it: VESPER_APP_KEYSTORE_B64 (the PKCS12 file in base64) and
# VESPER_APP_KEY_PASSWORD, GitHub's secrets, or ~/.config/vesper/ (app/README.md, Signing). Without it,
# with a debug key, for checking that it builds; RELEASE=1 (release.yml) refuses that.
#
# Always the arm64 split: Flutter adds 2000 to its version code, and Android refuses an update to a
# lower one, so a universal APK couldn't update it.
set -euo pipefail
cd "$(dirname "$0")/.."
FLUTTER_VERSION=3.50.2  # (what the app was developed with)
CERT=8ea2fc79ef5e998c80aa3788dac1b43df6e4431153c06ff37134d6f55f42eb3a  # (the app's key: its certificate's SHA-256)

if command -v flutter >/dev/null; then flutter=flutter
elif [ -x "$HOME/flutter/bin/flutter" ]; then flutter="$HOME/flutter/bin/flutter"
else
  echo "== Flutter $FLUTTER_VERSION"
  git clone -q --depth 1 --branch "$FLUTTER_VERSION" https://github.com/flutter/flutter "$HOME/flutter"
  flutter="$HOME/flutter/bin/flutter"
fi
if [ -n "${JAVA_HOME_17_X64:-}" ]; then export JAVA_HOME="$JAVA_HOME_17_X64"; fi  # (GitHub's machines have several)

if [ -n "${VESPER_APP_KEYSTORE_B64:-}" ]; then
  tmp=$(mktemp -d)
  trap 'rm -rf "$tmp"' EXIT
  (umask 077; base64 -d <<<"$VESPER_APP_KEYSTORE_B64" > "$tmp/app-signing.p12")
  export VESPER_APP_KEYSTORE="$tmp/app-signing.p12"
fi

cd app
"$flutter" --version
"$flutter" pub get --enforce-lockfile
echo "== Check"
"$flutter" analyze
"$flutter" test
echo "== Build"
"$flutter" build apk --release --split-per-abi --target-platform android-arm64
cd ..

v=$(sed -n 's/^version: \([^+]*\)+.*/\1/p' app/pubspec.yaml)
mkdir -p dist
out="dist/vesper-app-$v.apk"
cp app/build/app/outputs/flutter-apk/app-arm64-v8a-release.apk "$out"
as=$(ls -d "${ANDROID_HOME:-$HOME/Android/Sdk}"/build-tools/*/apksigner | sort -V | tail -1)
certs=$("$as" verify --print-certs "$out" 2>/dev/null)
if grep -q "certificate SHA-256 digest: $CERT" <<<"$certs"; then echo "$out: signed with Vesper's key"
elif [ "${RELEASE:-}" = 1 ]; then echo "$out isn't signed with Vesper's key: phones that have the app would refuse it" >&2; exit 1
else echo "$out: signed with a debug key (no Vesper key here)"; fi
