#!/usr/bin/env bash
# The Vesper app's one-time change of signing key (2026-12-26): signs a release APK so that it installs
# over one signed with this PC's old debug key, keeping its data (Android 9 and later: the APK carries
# the old key's word for the new one, ~/.config/vesper/app-signing.lineage). Only for phones that had
# the app before then: once this is on, the ordinary APKs (the new key alone) update it, and
# everyone else only ever gets those.
#   tools/app_bridge.sh app-arm64-v8a-release.apk OUT.apk
set -euo pipefail
[ $# = 2 ] || { sed -n '2,8p' "$0"; exit 1; }
k="$HOME/.config/vesper"
as=$(ls -d "${ANDROID_HOME:-$HOME/Android/Sdk}"/build-tools/*/apksigner | sort -V | tail -1)
"$as" sign --v1-signing-enabled false --v2-signing-enabled true --v3-signing-enabled true --v4-signing-enabled false \
  --lineage "$k/app-signing.lineage" --rotation-min-sdk-version 28 \
  --ks "$HOME/.android/debug.keystore" --ks-pass pass:android --ks-key-alias androiddebugkey \
  --next-signer --ks "$k/app-signing.p12" --ks-pass "file:$k/app-signing.pass" --ks-key-alias vesper \
  --out "$2" "$1" 2>&1 | { grep -v '^WARNING' || true; }
"$as" verify --print-certs "$2" 2>/dev/null | grep -E 'DN|SHA-256' || { echo "not signed"; exit 1; }
