#!/usr/bin/env bash
# Phase 6l step 5: the class tables of the port's own classes, as clang lays them out, into re/names/port-vtables.tsv
# (tools/names/port_vtables.py describes the rows). Compiles every source of the game's link list to nothing with
# -fdump-vtable-layouts; no object is written and the build directory is not touched.
#   bash scratch/s77/hostwall.sh bash tools/names/port_vtables.sh [WORKDIR, default scratch/port-vtables]
# JOBS=N parallel compiles (default: a quarter of the cores).
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
WORK="${1:-$ROOT/scratch/port-vtables}"
mkdir -p "$WORK"
rm -f "$WORK"/*.rows "$WORK"/*.err
cd "$ROOT/native" || exit 1
. scripts/warning_flags.sh
PKG="$(pkg-config --cflags sdl3 epoxy freetype2 libpng libjpeg libmpg123)"
FFMPEG_PKGS="libavformat libavcodec libavutil libswscale libswresample"
if pkg-config --exists $FFMPEG_PKGS; then PKG="$PKG $(pkg-config --cflags $FFMPEG_PKGS) -DOCB_HAVE_FFMPEG"; fi
LUA=../third_party/lua-5.0.2
CF="-std=c++20 -stdlib=libc++ -ffp-contract=off -include cstdlib -include cmath -include platform/linux_char_traits.h -Dst_atimespec=st_atim -Dst_mtimespec=st_mtim -Dst_ctimespec=st_ctim -D_CS_DARWIN_USER_TEMP_DIR=_CS_PATH -O0 $OCB_WARN -Isrc $PKG -Ibuild/generated -I$LUA/include -I$LUA/src"
export CF WORK ROOT
N=$(nproc --all)
JOBS="${JOBS:-$(( N > 4 ? N / 4 : 1 ))}"
grep -v '^#' scripts/linux_game_link_list.txt | xargs -r -P "$JOBS" -n 1 sh -c '
  o="$WORK/$(echo "$0" | tr "/" "_")"
  clang++ $CF -Xclang -fdump-vtable-layouts -emit-llvm -c "$0" -o /dev/null 2>"$o.err" | python3 -I "$ROOT/tools/names/port_vtables.py" --digest > "$o.rows"
  [ -s "$o.err" ] || rm -f "$o.err"'
bad=$(ls "$WORK"/*.err 2>/dev/null | wc -l)
echo "sources with compiler messages: $bad"
python3 -I "$ROOT/tools/names/port_vtables.py" --merge "$WORK" "$ROOT/re/names/port-vtables.tsv"
