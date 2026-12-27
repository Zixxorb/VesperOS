#!/usr/bin/env bash
# release.yml's last step: checksums, then the GitHub release for $TAG, from what's in dist/.
#
#   TAG=v1.6.0 ci/publish.sh          a full release: every board's files
#   TAG=v1.6.0-beta.1 ci/publish.sh   a beta: the T-Deck's files and the app, marked as a pre-release
#   TAG=... ci/publish.sh --check     only that the tag, the version and the notes agree (before building)
#   DRY_RUN=1 TAG=... ci/publish.sh   says what it would do, and publishes nothing
#
# Stops if a file is missing, or if one is there that doesn't belong in it.
set -euo pipefail
cd "$(dirname "$0")/.."
v=$(sed -n 's/^#define VESPER_VERSION "\(.*\)"/\1/p' src/platform/variant.h)
[ "${TAG:-}" = "v$v" ] || { echo "tag ${TAG:-(none)} doesn't match VESPER_VERSION $v (src/platform/variant.h)"; exit 1; }

app=$(sed -n 's/^version: \([^+]*\)+.*/\1/p' app/pubspec.yaml)  # (the app has its own version)
want=(tdeck.zip "vesper-tdeck-companion-pm-$v.vup" "vesper-app-$app.apk")
# the T-Deck's repeater and room server have never run on a board (docs/TODO.md): built, held back.
# Tried on one: move them up into want.
held=(tdeck-repeater.zip tdeck-room_server.zip)
case "$v" in
  *-*) notes=docs/RELEASE_NOTES_BETA.md; more=(--prerelease) ;;
  *)   notes=docs/RELEASE_NOTES.md; more=(); want+=(companion.zip repeater.zip room_server.zip sf32-flash.py) ;;
esac
grep -qF "vesper-app-$app.apk" "$notes" || { echo "$notes doesn't mention vesper-app-$app.apk (app/pubspec.yaml)"; exit 1; }
grep -qF "v$v" "$notes" || { echo "$notes doesn't mention v$v: written for another release?"; exit 1; }
[ "${1:-}" != --check ] || exit 0

cd dist
rm -f SHA256SUMS.txt
diff <(printf '%s\n' "${want[@]}" "${held[@]}" | sort) <(ls | sort) || { echo "dist/ isn't what this release should have (< missing, > extra)"; exit 1; }
sha256sum "${want[@]}" > SHA256SUMS.txt
cat SHA256SUMS.txt
echo "built but not published: ${held[*]}"
run=(gh release create "$TAG" "${want[@]}" SHA256SUMS.txt --title "Vesper $TAG" --notes-file "../$notes" --verify-tag ${more[@]+"${more[@]}"})
if [ -n "${DRY_RUN:-}" ]; then echo "would run: ${run[*]}"; else "${run[@]}"; fi
