#!/usr/bin/env bash
# Fuzzing src/vesper (a development tool, run by hand: minutes, not on every push). Each fz_*.cpp
# feeds a part of Vesper's logic made-up input from libFuzzer: packets anyone on the radio could
# send, the phone app's frames, the app's commands and damaged saved files. Built 32-bit, as the
# boards are, with AddressSanitizer and UndefinedBehaviorSanitizer: a crash, a read or write out of
# bounds, undefined behaviour or a broken rule (ORACLE) stops it, and the input is kept.
#
#   tests/fuzz/run.sh                  every target, 60 s each, 4 at a time
#   T=300 tests/fuzz/run.sh fz_store   one (or more), 5 min each
#   J=8 tests/fuzz/run.sh              8 at a time
#
# Needs clang with libFuzzer and 32-bit libraries (the i386 compiler-rt and glibc). Work files go
# to $FUZZ_DIR (default: /tmp/vesper-fuzz): corpora (kept between runs, so each run starts where
# the last left off), logs and any crash inputs. Replay one: $FUZZ_DIR/bin/<target> <input file>.
set -u
here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../../src/vesper"
W="${FUZZ_DIR:-/tmp/vesper-fuzz}"
T="${T:-60}"
J="${J:-4}"
mkdir -p "$W/obj" "$W/bin"
CXX="clang++ -m32 -std=gnu++17 -g -O1 -fno-sanitize-recover=all"

echo "building src/vesper..."
for f in "$src"/*.cpp; do
  $CXX -fsanitize=fuzzer-no-link,address,undefined -I "$src" -c "$f" -o "$W/obj/$(basename "$f" .cpp).o" &
done
wait
targets=("$@")
if [ ${#targets[@]} -eq 0 ]; then
  for f in "$here"/fz_*.cpp; do targets+=("$(basename "$f" .cpp)"); done
fi
for t in "${targets[@]}"; do
  $CXX -fsanitize=fuzzer,address,undefined -I "$src" -I "$here" "$here/$t.cpp" "$W"/obj/*.o -o "$W/bin/$t" || { echo "$t: didn't build"; exit 1; }
done

echo "fuzzing ${#targets[@]} targets, ${T} s each, $J at a time..."
run() {
  local t="$1"
  mkdir -p "$W/corp/$t" "$W/out/$t"
  (cd "$W/out/$t" && "$W/bin/$t" -max_total_time="$T" -timeout=2 -rss_limit_mb=2048 -max_len=4096 \
     -print_final_stats=1 "$W/corp/$t" > log.txt 2>&1; echo "exit $?" >> log.txt)
  local runs
  runs=$(grep -o "stat::number_of_executed_units: *[0-9]*" "$W/out/$t/log.txt" | grep -o "[0-9]*$")
  if grep -q "^exit 0$" "$W/out/$t/log.txt"; then
    echo "  ok      $t: ${runs:-?} inputs"
  else
    echo "  FOUND   $t: see $W/out/$t/log.txt (the input: $W/out/$t/crash-* / oom-* / timeout-*)"
  fi
}
n=0
for t in "${targets[@]}"; do
  run "$t" &
  n=$((n + 1))
  if [ $((n % J)) -eq 0 ]; then wait; fi
done
wait
