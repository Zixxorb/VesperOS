#!/usr/bin/env bash
# Build the Vesper app for iPhone and iPad on a Mac: GitHub Actions runs this (.github/workflows/ios.yml),
# and it works the same on any Mac with Xcode. The app's own checks are ci/build-app.sh's.
#
#   ci/build-ios.sh device     -> dist/vesper-app-<version>-ios-unsigned.ipa: not signed, so it can't be
#                                 installed as it is: the tool that installs it signs it with your Apple ID
#   ci/build-ios.sh simulator  -> the Swift tests, then the app started on a simulated iPhone and iPad:
#                                 still running after 20 s, and after a while in the background, and a
#                                 picture of each in dist/ios/
set -euo pipefail
cd "$(dirname "$0")/.."
FLUTTER_VERSION=3.50.2  # (as in ci/build-app.sh)
ID=io.github.zixxorb.vesper

if command -v flutter >/dev/null; then flutter=flutter
elif [ -x "$HOME/flutter/bin/flutter" ]; then flutter="$HOME/flutter/bin/flutter"
else
  echo "== Flutter $FLUTTER_VERSION"
  git clone -q --depth 1 --branch "$FLUTTER_VERSION" https://github.com/flutter/flutter "$HOME/flutter"
  flutter="$HOME/flutter/bin/flutter"
fi
xcodebuild -version
mkdir -p dist/ios
v=$(sed -n 's/^version: \([^+]*\)+.*/\1/p' app/pubspec.yaml)
cd app
"$flutter" --version
"$flutter" pub get --enforce-lockfile

case "${1:-}" in
device)
  "$flutter" build ios --release --no-codesign
  out="$PWD/../dist/vesper-app-$v-ios-unsigned.ipa"
  tmp=$(mktemp -d)
  mkdir "$tmp/Payload"
  cp -R build/ios/iphoneos/Runner.app "$tmp/Payload/"
  rm -f "$out"
  (cd "$tmp" && zip -qry "$out" Payload)
  ls -l "$out"
  ;;
simulator)
  "$flutter" build ios --simulator --debug
  # one simulated device of each kind, the newest there is
  pick() { xcrun simctl list devices available -j | python3 -c '
import json, re, sys
found = [(tuple(map(int, re.findall(r"\d+", r))), d["name"], d["udid"]) for r, ds in json.load(sys.stdin)["devices"].items()
         if "iOS" in r for d in ds if d["name"].startswith(sys.argv[1])]
print(max(found)[2])' "$1"; }
  failed=0
  for kind in iPhone iPad; do
    dev=$(pick "$kind")
    echo "== $kind $dev"
    xcrun simctl boot "$dev" || true
    xcrun simctl bootstatus "$dev" -b >/dev/null
    if [ "$kind" = iPhone ]; then
      echo "== Swift tests"
      if xcodebuild test -quiet -parallel-testing-enabled NO -workspace ios/Runner.xcworkspace -scheme Runner \
          -destination "id=$dev"; then echo "Swift tests: passed"
      else
        echo "Swift tests: failed" >&2
        failed=1
      fi
      xcrun simctl bootstatus "$dev" -b >/dev/null  # (the tests can leave it switched off)
    fi
    xcrun simctl install "$dev" build/ios/iphonesimulator/Runner.app
    pid=$(xcrun simctl launch "$dev" "$ID" | awk '{print $NF}')
    sleep 20
    xcrun simctl io "$dev" screenshot "../dist/ios/$kind.png"
    # In the background: a plugin asks iOS for a background task then (AppDelegate.swift)
    xcrun simctl launch "$dev" com.apple.Preferences >/dev/null
    sleep 8
    # (a simulated app is an ordinary program on the Mac)
    if kill -0 "$pid" 2>/dev/null; then echo "$kind: running"
    else
      echo "$kind: the app stopped by itself" >&2
      failed=1
    fi
    xcrun simctl shutdown "$dev"
  done
  cp "$HOME"/Library/Logs/DiagnosticReports/Runner* ../dist/ios/ 2>/dev/null || true
  exit $failed
  ;;
*) echo "ci/build-ios.sh device | simulator" >&2; exit 2 ;;
esac
