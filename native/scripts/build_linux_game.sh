#!/bin/bash
# Builds build/sc4_game_linux: the game on Linux (SDL3 window and audio, OpenGL 3.3 core through cGLGDriver).
# Incremental: one object per source of scripts/linux_game_link_list.txt under build/linux_obj (debug: build/linux_obj_debug).
#   scripts/build_linux_game.sh [debug]      debug: -O0 + AddressSanitizer + the main-thread check (platform/MainThread.h)
#   scripts/build_linux_game.sh cover        function coverage: every function entry recorded, written to $SC4_FUNC_COVERAGE at exit
#                                            (build/sc4_game_linux_cover; src/platform/FuncCoverage.cpp; tools/names/port_cover.py)
#   JOBS=N scripts/build_linux_game.sh      N parallel compiles (default: a quarter of the cores, so the desktop stays usable)
#   WERROR=1 scripts/build_linux_game.sh    any compiler warning fails the build (the gate builds this way)
#   SC4_GAME_CONTENTS=<folder with GameData/> build/sc4_game_linux [--shot out.png [--frames N] | --script scenario.txt]
# A header edit rebuilds only the objects that include it (each object keeps the list of what it included in <object>.d).
# Needs clang, ar, xxd, libc++, SDL3, libepoxy, FreeType, libpng, libjpeg(-turbo) and libmpg123 (the Mac-derived classes assert libc++'s layouts).
set -e
cd "$(dirname "$0")/.."
MODE=${1:-fast}
if [ "$MODE" = debug ]; then OBJ=build/linux_obj_debug; OUT=build/sc4_game_linux_debug; OPT="-O0 -g -fno-omit-frame-pointer -fsanitize=address -DOCB_THREADCHECK"; LD="-fsanitize=address"
elif [ "$MODE" = cover ]; then OBJ=build/linux_obj_cover; OUT=build/sc4_game_linux_cover; OPT="-O1 -g -finstrument-functions"; LD=""
else OBJ=build/linux_obj; OUT=build/sc4_game_linux; OPT="-O1 -g"; LD=""; fi
mkdir -p $OBJ
PKG="$(pkg-config --cflags sdl3 epoxy freetype2 libpng libjpeg libmpg123)"
# The intro movies decode through FFmpeg when it is installed (libavformat, libavcodec, libavutil, libswscale, libswresample);
# without it the game builds the same and skips the intro.
FFMPEG_PKGS="libavformat libavcodec libavutil libswscale libswresample"
if pkg-config --exists $FFMPEG_PKGS; then PKG="$PKG $(pkg-config --cflags $FFMPEG_PKGS) -DOCB_HAVE_FFMPEG"; FFMPEG_LIBS="$(pkg-config --libs $FFMPEG_PKGS)"; else FFMPEG_LIBS=""; fi
. scripts/warning_flags.sh
WARN="$OCB_WARN"
CF="-std=c++20 -stdlib=libc++ -ffp-contract=off -include cstdlib -include cmath -include platform/linux_char_traits.h -Dst_atimespec=st_atim -Dst_mtimespec=st_mtim -Dst_ctimespec=st_ctim -D_CS_DARWIN_USER_TEMP_DIR=_CS_PATH $OPT $WARN -Isrc -Iscripts/tests/stubs $PKG"
# The window and taskbar icon (art/logo-256.png) is compiled into the game; a new logo rebuilds the file that includes it.
mkdir -p build/generated
if [ ! -f build/generated/app_icon.inc ] || [ ../art/logo-256.png -nt build/generated/app_icon.inc ]; then
  (cd ../art && xxd -i -n app_icon_png logo-256.png) > build/generated/app_icon.inc
  rm -f $OBJ/src_app_linux_game_main_linux.cpp.o
fi
CF="$CF -Ibuild/generated"
# The scripting language: Lua 5.0.2 as a static library, and its Lua 4 compatibility script compiled into the host.
LUA=../third_party/lua-5.0.2
CF="$CF -I$LUA/include -I$LUA/src"
[ $LUA/etc/compat.lua -nt build/generated/lua_compat.inc ] && rm -f $OBJ/src_lua_SCLuaInstance.cpp.o
LUA_OPT="$OPT" bash scripts/build_lua50.sh $OBJ/lua50
LIST=scripts/linux_game_link_list.txt
if [ "$MODE" = cover ]; then grep -v "^#" scripts/linux_game_link_list.txt > $OBJ/link_list.txt; echo src/platform/FuncCoverage.cpp >> $OBJ/link_list.txt; LIST=$OBJ/link_list.txt; fi
# Objects compiled with other flags are rebuilt: a flag change (a new warning, a new define) reaches every object.
if [ "$(cat $OBJ/.flags 2>/dev/null)" != "$CF" ]; then rm -f $OBJ/*.o; echo "$CF" > $OBJ/.flags; fi
OBJS=""
for s in $(grep -v '^#' $LIST); do OBJS="$OBJS $OBJ/$(echo "$s" | tr '/' '_').o"; done
FAILED=$(mktemp)
# An object is rebuilt when its source or any file it included is newer. The compiler writes the list of included files next to
# the object (<object>.d); an object without that list is rebuilt.
stale() {
  local o=$1 line d
  [ -f "$o.d" ] || return 0
  while read -r line; do
    for d in $line; do
      case $d in *:|\\) continue;; esac
      [ "$d" -nt "$o" ] && return 0
    done
  done < "$o.d"
  return 1
}
for s in $(grep -v '^#' $LIST); do
  o=$OBJ/$(echo "$s" | tr '/' '_').o
  if [ -f "$o" ] && [ "$o" -nt "$s" ] && ! stale "$o"; then continue; fi
  echo "$s $o"
done | xargs -r -P "${JOBS:-$(( $(nproc) > 4 ? $(nproc) / 4 : 1 ))}" -L 1 sh -c 'clang++ '"$CF"' -MMD -MF "$1.d" -c "$0" -o "$1" 2>"$1.err" || { rm -f "$1.d"; echo "$0" >>'"$FAILED"'; }'
if [ -s "$FAILED" ]; then
  echo "COMPILE ERRORS:"; for s in $(cat "$FAILED"); do echo "--- $s"; grep -m5 error "$OBJ/$(echo "$s" | tr '/' '_').o.err"; done
  rm -f "$FAILED"; exit 1
fi
rm -f "$FAILED"
# Every object's warnings (kept in <object>.err from its last compile), each once.
WARNINGS=$(for s in $(grep -v '^#' $LIST); do cat "$OBJ/$(echo "$s" | tr '/' '_').o.err" 2>/dev/null; done | grep -E '^[^ ]+:[0-9]+:[0-9]+: warning:' | sort -u)
if [ -n "$WARNINGS" ]; then
  echo "$WARNINGS"; echo "$(echo "$WARNINGS" | wc -l) compiler warnings"
  [ "${WERROR:-0}" = 1 ] && { echo "WERROR=1: warnings fail the build"; exit 1; }
fi
clang++ -stdlib=libc++ $LD $OBJS $OBJ/lua50/liblua50.a $(pkg-config --libs sdl3 epoxy freetype2 libpng libjpeg libmpg123) $FFMPEG_LIBS -o $OUT
echo "built $OUT"
# The runnable dev build in the project's bin/ folder (gitignored): the executable and its launcher, bin/open-city-builder.
if [ "$MODE" = fast ]; then
  mkdir -p ../bin
  cp -f "$OUT" ../bin/sc4_game_linux
  cp -f scripts/open-city-builder.sh ../bin/open-city-builder
  chmod +x ../bin/open-city-builder
  echo "installed ../bin/open-city-builder"
fi
