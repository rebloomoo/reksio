#!/bin/sh
# builds the linux runner, on linux itself (an old distribution in a vm or container, for an old glibc) or from
# macos against a debian 11 sysroot (cmake/toolchains/linux-cross-*.cmake), packs the assets and puts binary and
# data in one folder that runs as it is
# --help has the flags and the variables.
usage() {
    cat <<'TEXT'
usage: ./build-linux.sh [--arch x86_64|arm64] [--only GAME] [--notest] [--nopack] [--zip]
builds the linux runner with clang and libc++, runs the tests, packs the assets and makes
build/linux-ARCH/NAME/ with the binary bloomoo and data/ in it: copy the folder anywhere and start
bloomoo. -h or --help anywhere does only this.
on linux: ARCH is this machine's (the linux preset); clang, clang++ and ld.lld are taken from the PATH
(debian: PATH=/usr/lib/llvm-19/bin:$PATH).
on macos: a cross-build (the linux-cross-ARCH preset) with homebrew's clang (llvm) and lld against the
debian 11 sysroot in BLOOMOO_LINUX_SYSROOT; nothing of it runs here, so no tests (as --notest), and the
assets are packed and the icon made by this mac's assetpack and mkicons.
the assets are the same on every platform: with --nopack, data packed elsewhere and copied to
build/linux-ARCH/data is used as it is.

  --arch ARCH     x86_64 or arm64 (also aarch64); on linux only this machine's. also --arch=ARCH
  --only GAME     only that game of games.tsv (any case; also a,b or several --only)
  --notest        no test binary built, no ctest. also --no-tests
  --nopack        packs nothing: build/linux-ARCH/data as the last run left it. also --no-pack
  --zip           also bloomoo-linux-ARCH.tar.gz of the folder (file modes kept), in build/
  -h, --help      this text

environment:
  RIKN_DIR, RIKWA_DIR, RIWC_DIR  the game folders (default: next to the repository)
  WAVSND               the sound archive (default: RiKN-Original/wavs/wav.snd next to the repository)
  SKIP_TESTS=1         the same as --notest
  BLOOMOO_DEPS_DIR     a folder of the pinned source archives, used before their urls (default: build/deps)
  BLOOMOO_LINUX_SYSROOT  macos: the debian 11 sysroot of ARCH (tools/linux-sysroot.py makes one)
  LLVM_BIN             macos: the folder of llvm's clang when it is not homebrew's
  HOSTBUILD            macos: where this mac's assetpack and mkicons are or get built (default build/mac
                       when it has them, else build/host)

examples:
  ./build-linux.sh
  ./build-linux.sh --only rikwa --notest --zip
  BLOOMOO_LINUX_SYSROOT=~/sysroot-arm64 ./build-linux.sh --arch arm64 --zip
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
desktop_args "$@"
[ -z "$REST" ] || { echo "unknown argument: $(echo "$REST" | head -1)" >&2; usage >&2; exit 1; }
# arm64 is what the release names it; the kernel says aarch64
here=$(uname -m)
[ "$here" != aarch64 ] || here=arm64
case ${ARCH:-} in aarch64) ARCH=arm64 ;; esac
if [ "$(uname -s)" = Linux ]; then
    CROSS=0
    [ -z "${ARCH:-}" ] || [ "$ARCH" = "$here" ] || { echo "--arch: the linux build on linux is this machine's ($here)" >&2; exit 1; }
    ARCH=$here
elif [ "$(uname -s)" = Darwin ]; then
    CROSS=1
    ARCH=${ARCH:-x86_64}
    case $ARCH in x86_64|arm64) ;; *) echo "--arch: x86_64 or arm64" >&2; exit 1 ;; esac
    [ -n "${BLOOMOO_LINUX_SYSROOT:-}" ] || { echo "BLOOMOO_LINUX_SYSROOT: the debian 11 $ARCH sysroot of the cross-build" >&2; exit 1; }
    # nothing built for linux runs here
    SKIP_TESTS=1
else
    echo "build-linux.sh runs on linux, or on macos with a debian 11 sysroot" >&2
    exit 1
fi
games_all
games_check_dirs
games_check_running
BUILD="$ROOT/build/linux-$ARCH"
DATA="$BUILD/data"
if [ "${NOPACK:-0}" = 1 ]; then
    games_check_packed "$DATA"
fi
JOBS=$(desktop_jobs)

TESTS=ON
[ "${SKIP_TESTS:-0}" != 1 ] || TESTS=OFF
set -- -DBLOOMOO_GAMES="$(games_cmake)" -DBLOOMOO_GAME_DIR="$(game_dir rikn)" -DBLOOMOO_TESTS=$TESTS
if [ -n "${BLOOMOO_DEPS_DIR:-}" ]; then set -- "$@" -DBLOOMOO_DEPS_DIR="$BLOOMOO_DEPS_DIR"; fi
if [ "$CROSS" = 1 ]; then
    export BLOOMOO_LINUX_SYSROOT
    cmake --preset "linux-cross-$ARCH" -B "$BUILD" "$@" -DBLOOMOO_LINUX_SYSROOT="$BLOOMOO_LINUX_SYSROOT"
else
    cmake --preset linux -B "$BUILD" "$@"
fi
# before the tests: they look at what is packed, which must be of the games this build has
if [ "${NOPACK:-0}" != 1 ]; then
    mkdir -p "$DATA"
    games_clean "$DATA"
fi
if [ "$TESTS" = ON ]; then
    cmake --build "$BUILD" -j "$JOBS"
    ctest --test-dir "$BUILD" --output-on-failure -j "$JOBS"
elif [ "$CROSS" = 1 ]; then
    cmake --build "$BUILD" -j "$JOBS" --target bloomoo
else
    cmake --build "$BUILD" -j "$JOBS" --target bloomoo assetpack mkicons
fi
# the tools that run here: the build's own on linux, this mac's (as build-windows.sh takes them) in a cross-build
if [ "$CROSS" = 1 ]; then
    if [ -z "${HOSTBUILD:-}" ]; then
        HOSTBUILD="$ROOT/build/host"
        [ ! -x "$ROOT/build/mac/assetpack" ] || [ ! -x "$ROOT/build/mac/mkicons" ] || HOSTBUILD="$ROOT/build/mac"
    fi
    desktop_host_tools "$HOSTBUILD"
else
    desktop_host_tools "$BUILD"
fi
if [ "${NOPACK:-0}" != 1 ]; then
    desktop_pack "$DATA"
fi

OUT="$BUILD/$(games_title)"
desktop_stage "$OUT" "$BUILD/bloomoo" bloomoo "$DATA"
# the icon a desktop file can name
mkdir -p "$BUILD/icons"
"$MKICONS" "$(game_dir "$(games_first)")/$(game_field "$(games_first)" exe)" "$BUILD/icons"
cp -f "$BUILD/icons/icon-512.png" "$OUT/bloomoo.png"
echo "made $OUT (linux $ARCH)"
if [ "${ZIP:-0}" = 1 ]; then
    rm -f "$ROOT/build/bloomoo-linux-$ARCH.tar.gz"
    if [ "$CROSS" = 1 ]; then
        # macos's tar: no ._ files, extended attributes or the mac's user in it (gnu tar on linux warns of them)
        COPYFILE_DISABLE=1 tar --no-mac-metadata --no-xattrs --uid 0 --gid 0 --uname root --gname root \
            -C "$BUILD" -czf "$ROOT/build/bloomoo-linux-$ARCH.tar.gz" "$(basename "$OUT")"
    else
        tar -C "$BUILD" -czf "$ROOT/build/bloomoo-linux-$ARCH.tar.gz" "$(basename "$OUT")"
    fi
    echo "made $ROOT/build/bloomoo-linux-$ARCH.tar.gz"
fi
