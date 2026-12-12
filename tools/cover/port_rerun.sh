#!/usr/bin/env bash
# tools/cover/port_rerun.sh [--no-build] [NAME...]: phase 18's port coverage in one command. Rebuilds the cover build
# (native/scripts/build_linux_game.sh cover, behind scratch/s77/hostwall.sh), then runs the six port scenarios with
# SC4_FUNC_COVERAGE and SC4_AUDIO=1, three at a time, writing scratch/s19/out/s163/port-hits-NAME.txt (what
# tools/names/port_frontier.py reads), then regenerates the frontier and prints the open count.
#   city build tools events scratch/s19/out/s163_cover_NAME.txt at 1280x960
#   in-city in-tools in-marks20   scratch/s19/out/s163_input_NAME.txt at 800x600 (retail's action scripts as SDL input)
# A run whose game exits non-zero is reported and its old hits file is kept. CPUs 8-15 (the build: 0-7).
set -u
R="$(cd "$(dirname "$0")/../.." && pwd)"; S="$R/scratch"; OUT="$S/s19/out/s163"; LOG="$S/s164/cover"; mkdir -p "$LOG"
build=1; [ "${1:-}" = --no-build ] && { build=0; shift; }
names=("$@"); [ ${#names[@]} -eq 0 ] && names=(city build tools events in-city in-tools in-marks20)
if [ $build = 1 ]; then
  ( cd "$R/native" && taskset -c 0-7 nice -n 10 bash "$S/s77/hostwall.sh" bash scripts/build_linux_game.sh cover ) > "$LOG/cover-build.log" 2>&1 \
    || { echo "cover build FAILED (log $LOG/cover-build.log)"; exit 1; }
fi
one() {
  local n=$1 script size
  case $n in in-*) script=s163_input_${n#in-}.txt; size=800x600;; *) script=s163_cover_$n.txt; size=1280x960;; esac
  SC4_FUNC_COVERAGE=/tmp/out/s163/port-hits-$n.new SC4_AUDIO=1 KIT_TIMEOUT=900 taskset -c 8-15 nice -n 10 \
    bash "$S/s19/run-linux.sh" sc4_game_linux_cover --size $size --script /tmp/out/$script > "$LOG/$n.log" 2>&1
  local rc=$?
  if [ $rc = 0 ] && [ -s "$OUT/port-hits-$n.new" ]; then mv "$OUT/port-hits-$n.new" "$OUT/port-hits-$n.txt"; echo "$n ok"
  else echo "$n FAILED rc=$rc (log $LOG/$n.log; old hits kept)"; rm -f "$OUT/port-hits-$n.new"; fi
}
i=0
for n in "${names[@]}"; do one "$n" & i=$((i + 1)); [ $((i % 3)) = 0 ] && wait; done; wait
cd "$R" && python3 -I tools/names/port_frontier.py > "$LOG/frontier.log" 2>&1; tail -2 "$LOG/frontier.log"
python3 -I tools/names/frontier_answers.py | tail -1
