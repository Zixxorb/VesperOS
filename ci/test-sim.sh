#!/usr/bin/env bash
# Vesper's screens on a PC (tests/sim), looking for memory mistakes: GitHub Actions runs this (see
# .github/workflows/build.yml), and it works the same locally.
#
#   ci/test-sim.sh [--long]    --long: also every menu of both boards (about 15 minutes), before a release
#
# Needs g++ 12 or newer with its 32-bit libraries (Ubuntu: g++-multilib) and Python 3. Fetches
# MeshCore (the version in ci/pins.sh) if it isn't there.
set -euo pipefail
cd "$(dirname "$0")/.."
source ci/pins.sh
[ -e lib/MeshCore ] || git clone -q --depth 1 --branch "${MESHCORE_REF:-$MESHCORE_PIN}" https://github.com/meshcore-dev/MeshCore lib/MeshCore

bad=0
echo "== Checks, watching every memory access"
python3 tests/sim/checks.py --san || bad=1
echo "== Checks, watching for text too long for its field"
python3 tests/sim/checks.py --hard || bad=1
echo "== Random fingers, keys and messages (always the same ones)"
for board in tdeck sf32; do
  python3 tests/sim/fuzz.py --board $board --san --seeds 1-8 --steps 300 || bad=1
  python3 tests/sim/fuzz.py --board $board --hard --seeds 101-108 --steps 300 || bad=1
done
if [ "${1:-}" = --long ]; then
  for board in tdeck sf32; do
    python3 tests/sim/tour.py --board $board --san || bad=1
    python3 tests/sim/tour.py --board $board --san --glass || bad=1
  done
fi
exit $bad
