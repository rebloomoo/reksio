#!/bin/sh
# builds the windows runner (windows 7 and later) with mingw-w64 from macos or linux, packs the assets with
# this machine's assetpack and puts exe and data in one folder that runs as it is
# --help has the flags and the variables.
usage() {
    cat <<'TEXT'
usage: ./build-windows.sh [--arch x86_64|i686] [--only GAME] [--notest] [--nopack] [--zip]
cross-builds the windows runner with mingw-w64 (cmake/toolchains), packs the assets and makes
build/windows-ARCH/NAME/ with NAME.exe and data/ in it: copy the folder to windows 7 or later and
start the exe. -h or --help anywhere does only this.

  --arch ARCH     x86_64 (default) or i686
  --only GAME     only that game of games.tsv (any case; also a,b or several --only)
  --notest        no test binary built, none run under wine. also --no-tests
  --nopack        packs nothing: build/windows-ARCH/data as the last run left it. also --no-pack
  --zip           also bloomoo-windows-ARCH.zip of the folder, in build/
  -h, --help      this text

environment:
  MINGW_BIN            the toolchain's bin folder when it is not on the PATH (llvm-mingw or mingw-w64)
  BLOOMOO_MINGW        clang (llvm-mingw) or gcc (mingw-w64); unset: clang when it is there, else gcc
  HOSTBUILD            where this machine's assetpack and mkicons are or get built (default build/mac
                       when it has them, else build/host)
  JOBS                 parallel compile jobs (default: the cpu count)
  RIKN_DIR, RIKWA_DIR, RIWC_DIR  the game folders (default: next to the repository)
  WAVSND               the sound archive (default: RiKN-Original/wavs/wav.snd next to the repository)
  SKIP_TESTS=1         the same as --notest
  BLOOMOO_VERSION      the exe's version (default: the VERSION.txt file; cmake reads it)
  BLOOMOO_DEPS_DIR     a folder of the pinned source archives (cmake/deps.cmake), used before their urls

examples:
  ./build-windows.sh --notest
  MINGW_BIN=~/llvm-mingw/bin ./build-windows.sh --arch i686 --only rikwa --zip
TEXT
}
for a in "$@"; do
    case $a in -h|--help) usage; exit 0 ;; esac
done
set -e
cd "$(dirname "$0")"
ROOT=$(pwd)
. tools/games.sh
. tools/desktopbuild.sh
ARCH=x86_64
desktop_args "$@"
[ -z "$REST" ] || { echo "unknown argument: $(echo "$REST" | head -1)" >&2; usage >&2; exit 1; }
case $ARCH in x86_64|i686) ;; *) echo "--arch: x86_64 or i686" >&2; exit 1 ;; esac
games_all
games_check_dirs
games_check_running
BUILD="$ROOT/build/windows-$ARCH"
DATA="$BUILD/data"
if [ "${NOPACK:-0}" = 1 ]; then
    games_check_packed "$DATA"
fi
# this machine's assetpack and mkicons: the macos build's when it is there, else built into build/host
if [ -z "${HOSTBUILD:-}" ]; then
    HOSTBUILD="$ROOT/build/host"
    [ ! -x "$ROOT/build/mac/assetpack" ] || [ ! -x "$ROOT/build/mac/mkicons" ] || HOSTBUILD="$ROOT/build/mac"
fi
desktop_host_tools "$HOSTBUILD"
JOBS=$(desktop_jobs)

# the exe's icon from the first game's exe, as the .app's
mkdir -p "$BUILD"
FIRST=$(games_first)
"$MKICONS" --ico "$(game_dir "$FIRST")/$(game_field "$FIRST" exe)" "$BUILD/bloomoo.ico"

TESTS=ON
[ "${SKIP_TESTS:-0}" != 1 ] || TESTS=OFF
# the pinned source archives from a folder (no network) when BLOOMOO_DEPS_DIR names one
set --
[ -z "${BLOOMOO_DEPS_DIR:-}" ] || set -- -DBLOOMOO_DEPS_DIR="$BLOOMOO_DEPS_DIR"
cmake --preset "windows-$ARCH" "$@" -DBLOOMOO_GAMES="$(games_cmake)" -DBLOOMOO_GAME_DIR="$(game_dir rikn)" \
    -DBLOOMOO_TESTS=$TESTS -DBLOOMOO_ICO="$BUILD/bloomoo.ico" -DBLOOMOO_TITLE="$(games_title)"
if [ "${NOPACK:-0}" != 1 ]; then
    desktop_pack "$DATA"
fi
if [ "$TESTS" = ON ]; then
    cmake --build "$BUILD" -j "$JOBS"
    # the unit tests under wine (the toolchain file names it as the emulator); the script tests are the host's
    ctest --test-dir "$BUILD" --output-on-failure -R '^test_'
else
    cmake --build "$BUILD" -j "$JOBS" --target bloomoo
fi

OUT="$BUILD/$(games_title)"
desktop_stage "$OUT" "$BUILD/bloomoo.exe" "$(games_title).exe" "$DATA"
echo "made $OUT (windows $ARCH)"
if [ "${ZIP:-0}" = 1 ]; then
    desktop_zip "$OUT" "$ROOT/build/bloomoo-windows-$ARCH.zip"
fi
