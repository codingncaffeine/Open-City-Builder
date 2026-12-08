#!/usr/bin/env bash
# tools/leak/trips.sh [TRIPS=5] [REGION=Berlin] [CITY=Konradshohe] [BINARY=sc4_game_linux]
# Leak check: one sandboxed run (scratch/s19/run-linux.sh, fresh HOME) opens REGION, then enters CITY and goes back to the
# region TRIPS times. After every trip the scenario verb `live` prints the live-object counts (platform/LiveCount.h) and
# the resident memory. Every object a city makes must be gone once the player is back on the region screen, so from the
# second trip on no count may grow. Prints one row per trip and a verdict; exit 0 = no count grew, 1 = a leak, 2 = the
# run failed. The memory column is shown for reading only (the allocator keeps freed pages, so it is no verdict).
# SITES=NAME (a counted class, e.g. cGZBuffer): at the end the creation stacks of the NAME objects still alive are printed
# (tools/leak/sites.py), the most common first; SITES_TOP=N rows (default 12).
set -u
R="$(cd "$(dirname "$0")/../.." && pwd)"
S="$R/scratch"
TRIPS=${1:-5}; REGION=${2:-Berlin}; CITY=${3:-Konradshohe}; BIN=${4:-sc4_game_linux}
NAME=leak_trips
OUT="$S/leak"; mkdir -p "$OUT" "$S/s19/out"
HOMEDIR="$OUT/home"; rm -rf "$HOMEDIR"; mkdir -p "$HOMEDIR"
{
    printf 'wait-region 60000\nopen-region %s\nwait 2000\nwait-region 60000\nlive region0\n' "$REGION"
    for i in $(seq 1 "$TRIPS"); do
        printf 'open-city %s\nwait-city 120000\nwait 2000\nlive city%d\nregionview\nwait 1000\nwait-region 60000\nwait 3000\nlive region%d\n' "$CITY" "$i" "$i"
    done
    [ -n "${SITES:-}" ] && printf 'livesites %s\n' "${SITES_TOP:-12}"
    printf 'quit\n'
} > "$S/s19/out/$NAME.txt"
LOG="$OUT/$NAME.log"
(cd "$S" && env ${SITES:+SC4_LIVESITES=$SITES} SC4_KEEPHOME="$HOMEDIR" KIT_TIMEOUT=$((120 + TRIPS * 90)) choom -n 1000 -- \
    taskset -c "${CPUS:-8-15}" nice -n 10 bash s19/run-linux.sh "$BIN" --size 1600x1000 --script "/tmp/out/$NAME.txt") > "$LOG" 2>&1
rc=$?
rows=$(grep -c '^live: region[0-9]' "$LOG")
if [ "$rc" != 0 ] || [ "$rows" != $((TRIPS + 1)) ]; then
    echo "leak trips: the run failed (rc $rc, $rows of $((TRIPS + 1)) region rows; log $LOG)"
    exit 2
fi
[ -n "${SITES:-}" ] && python3 -I "$R/tools/leak/sites.py" "$R/native/build/$BIN" "$LOG"
python3 -I "$R/tools/leak/judge.py" "$LOG" "$TRIPS"
