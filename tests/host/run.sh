#!/usr/bin/env bash
# Vesper's logic apart from the screens (src/vesper/), checked on a PC: builds every src/vesper/*.cpp
# with the tests here (g++, warnings as errors) and runs them.
#   tests/host/run.sh
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../src/vesper"
out="${TMPDIR:-/tmp}/vesper-host-tests"
# every TEST is in main.cpp's list (one that isn't would never run)
missed="$(comm -23 <(grep -hoP '^TEST\(\K\w+' "$here"/*.cpp | sort -u) <(grep -oP '\bRUN\(\K\w+' "$here/main.cpp" | sort -u))"
[ -z "$missed" ] || { echo "not in main.cpp: $missed"; exit 1; }
${CXX:-g++} -std=gnu++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=undefined \
  -I "$src" -I "$here" "$here"/*.cpp "$src"/*.cpp -o "$out"
"$out"
