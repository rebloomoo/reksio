#!/bin/sh
# builds the macos runner, packs assets, wraps them into an .app and starts the launcher (or the
# game, when the build has one)
# --help has the flags and the variables
usage() {
    cat <<'EOF'
usage: ./build.sh [--arch ARCH] [--zip] [--only GAME] [--notest] [--nopack] [--run] [arguments for the game]
       ./build.sh --release [--only GAME] [--notest]
builds the macos runner, runs the tests, packs the assets, wraps them into an .app and starts it
(the launcher, or the game when the build has one). -h or --help anywhere does only this.

  --only GAME     only that game of games.tsv (any case; also a,b or several --only): rikn, rikwa,
                  riwc.
                  compiled and packed; all of them by default
  --arch ARCH     arm64 (the default) or x86_64, one of them per build (no universal binary).
                  x86_64 builds into build/mac-x86_64, with sdl3, ogg and vorbis built static from
                  their pinned sources (cmake/deps.cmake), so nothing of homebrew gets in. on an
                  arm64 mac its tools and tests run under rosetta. also --arch=ARCH
  --zip           also makes build/bloomoo-macos-ARCH.zip: the .app with its data inside, to unpack
                  and run as it is. the dependencies from source as for x86_64 (arm64 then builds
                  into build/mac-arm64) and the game is not started
  --notest        no test binary built, no ctest, no tools/checkapp.sh; the wav.snd byte check runs
                  by itself and assetpack still checks its shared sounds. also --no-tests
  --nopack        compiles, but packs nothing: no assetpack, webp, ogg, cnv, shared/ or launcher
                  step; the build folder's data as the last run without it left it goes into the .app. it
                  fails when that is missing or of other games (also --no-pack)
  --run           no build, no tests, no packing: only starts what the last build made (of --arch)
  --release       a zip for every platform this machine builds (macos arm64 and x86_64, windows
                  x86_64 with llvm-mingw, linux on linux) and the web build for a static host, in
                  build/release/bloomoo-VERSION-COMMIT-PLATFORM.zip with SHA256SUMS; each has the
                  data inside. takes --only and --notest only; tools/release.sh --help has the rest
  -h, --help      this text
  anything else   goes to the game; see build/mac/bloomoo --help

environment:
  RIKN_DIR, RIKWA_DIR, RIWC_DIR  the game folders (default: next to the repository); GAME is RIKN_DIR too
  WAVSND               the sound archive (default: RiKN-Original/wavs/wav.snd next to the repository)
  NO_RUN=1             build and pack, do not start it
  SKIP_TESTS=1         the same as --notest
  JOBS                 how many compile, test and pack at once (default: every core)
  MACOS_MIN            the oldest macos to build for (default 15.0, homebrew's sdl3; with the
                       dependencies from source 11.0 for arm64 and 10.15 for x86_64)
  BLOOMOO_DEPS_FROM_SOURCE=1  the dependencies from source in an arm64 build without --zip too
  BLOOMOO_DEPS_DIR     a folder of the pinned source archives, used before their urls
                       (default build/deps; cmake/deps.cmake has the names)
  BLOOMOO_VERSION      the version the app has and shows (default: the VERSION.txt file)

examples:
  ./build.sh
  ./build.sh --only rikwa --notest
  NO_RUN=1 ./build.sh --nopack --notest
  NO_RUN=1 WAVSND=/path/to/wav.snd ./build.sh
  ./build.sh --notest --headless --frames 600
  ./build.sh --run
  NO_RUN=1 ./build.sh --arch x86_64
  ./build.sh --arch x86_64 --zip
  BLOOMOO_VERSION=1.1 ./build.sh --release
EOF
}
for a in "$@"; do
    case $a in -h|--help) usage; exit 0 ;; esac
done
set -e
cd "$(dirname "$0")"
ROOT=$(pwd)
# every platform's zip: tools/release.sh does it, with the other flags as they are
for a in "$@"; do
    if [ "$a" = --release ]; then
        n=$#
        while [ "$n" -gt 0 ]; do
            [ "$1" = --release ] || set -- "$@" "$1"
            shift
            n=$((n - 1))
        done
        exec sh tools/release.sh build "$@"
    fi
done
. tools/games.sh
n=$#
while [ "$n" -gt 0 ]; do
    a=$1
    shift
    n=$((n - 1))
    case $a in
    --only)
        [ "$n" -gt 0 ] || { echo "--only: which game?" >&2; exit 1; }
        games_select "$1"
        shift
        n=$((n - 1))
        ;;
    --only=*) games_select "${a#--only=}" ;;
    --arch)
        [ "$n" -gt 0 ] || { echo "--arch: arm64 or x86_64?" >&2; exit 1; }
        ARCH=$1
        shift
        n=$((n - 1))
        ;;
    --arch=*) ARCH=${a#--arch=} ;;
    --zip) ZIP=1 ;;
    --notest|--no-tests) SKIP_TESTS=1 ;;
    --nopack|--no-pack) NOPACK=1 ;;
    --run) RUN_ONLY=1 ;;
    # all the rest goes to the game
    *) set -- "$@" "$a" ;;
    esac
done
ARCH=${ARCH:-arm64}
case $ARCH in
arm64|x86_64) ;;
*) echo "--arch: arm64 or x86_64, not $ARCH" >&2; exit 1 ;;
esac
# the arm64 build with homebrew's libraries is build/mac, as ever; one with the dependencies from
# source has a folder of its own per architecture
if [ "$ARCH" != arm64 ] || [ "${ZIP:-0}" = 1 ]; then BLOOMOO_DEPS_FROM_SOURCE=1; fi
if [ "${BLOOMOO_DEPS_FROM_SOURCE:-0}" = 1 ]; then BUILD="$ROOT/build/mac-$ARCH"; else BUILD="$ROOT/build/mac"; fi
if [ "${RUN_ONLY:-0}" = 1 ]; then
    for app in "$BUILD"/*.app; do
        if [ -x "$app/Contents/MacOS/bloomoo" ]; then
            exec "$app/Contents/MacOS/bloomoo" "$@"
        fi
    done
    echo "nothing built yet: run ./build.sh first" >&2
    exit 1
fi
games_all
games_check_dirs
games_check_running
DATA="$BUILD/data"
# with --nopack the last pack is used as it is: before compiling, say when there is none
if [ "${NOPACK:-0}" = 1 ]; then
    games_check_packed "$DATA"
fi
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 8)}
# the tests read RiKN wherever it is, and skip what needs it when it is not there
TESTGAME=$(game_dir rikn)

# the tools and the tests of a build for the other architecture run here too: on arm64 through rosetta
if [ "$ARCH" != "$(uname -m)" ] && ! arch "-$ARCH" /usr/bin/true 2>/dev/null; then
    echo "this mac cannot run $ARCH binaries (on arm64: softwareupdate --install-rosetta)" >&2
    exit 1
fi
# its own argument list: "$@" out here is the game's
configure() {
    set -- -S . -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DBLOOMOO_GAME_DIR="$TESTGAME" -DBLOOMOO_GAMES="$(games_cmake)"
    if [ "${BLOOMOO_DEPS_FROM_SOURCE:-0}" = 1 ]; then
        case $ARCH in x86_64) min=10.15 ;; *) min=11.0 ;; esac
        # nothing of homebrew: its libraries are of this mac's architecture and macos. node, a
        # tool of the tests, is looked up here wherever it is installed
        set -- "$@" -DCMAKE_OSX_ARCHITECTURES="$ARCH" -DBLOOMOO_DEPS_FROM_SOURCE=ON \
            "-DCMAKE_IGNORE_PREFIX_PATH=/opt/homebrew;/usr/local"
        node=$(command -v node || true)
        if [ -n "$node" ]; then set -- "$@" -DNODE_EXE="$node"; fi
    else
        min=15.0
        if [ "$ARCH" != "$(uname -m)" ]; then set -- "$@" -DCMAKE_OSX_ARCHITECTURES="$ARCH"; fi
    fi
    if [ -n "${BLOOMOO_DEPS_DIR:-}" ]; then set -- "$@" -DBLOOMOO_DEPS_DIR="$BLOOMOO_DEPS_DIR"; fi
    cmake "$@" -DCMAKE_OSX_DEPLOYMENT_TARGET="${MACOS_MIN:-$min}"
}
configure
# before the tests: they look at what is packed, which must be of the games this build has
if [ "${NOPACK:-0}" != 1 ]; then
    mkdir -p "$DATA"
    games_clean "$DATA"
fi
if [ "${SKIP_TESTS:-0}" != 1 ]; then
    cmake --build "$BUILD" -j "$JOBS"
    ctest --test-dir "$BUILD" --output-on-failure -j "$JOBS"
else
    cmake --build "$BUILD" -j "$JOBS" --target bloomoo assetpack mkicons
fi

# stage assets: incremental, parallel, wav -> ogg opus, img/ann -> lossless webp (each encoded
# once into build/audiocache, build/webpcache by source hash and coder version, shared with
# buildweb.sh). the games one after the other: a later one stores what an earlier one has as that copy
# the sounds come from wav.snd, decoded the way the installer does; only the original release has
# it (WAVSND=/path/to/wav.snd for another place)
if [ "${NOPACK:-0}" != 1 ]; then
    WAVSND=$(wav_snd_path)
    if games_need_archive && [ ! -f "$WAVSND" ]; then
        echo "sound archive not found at $WAVSND." >&2
        echo "put RiKN-Original next to the repository or run: WAVSND=/path/to/wav.snd $0" >&2
        exit 1
    fi
    PACKER="$BUILD/assetpack"
    # the decoder against the installed wavs guards every sound that ships: ctest has it (wav_snd_decoder),
    # without the tests it runs here. only where both are at hand, as in cmake
    if [ "${SKIP_TESTS:-0}" = 1 ] && games_need_archive && [ -d "$TESTGAME/wavs" ]; then
        "$PACKER" --wav-snd-check "$WAVSND" "$TESTGAME/wavs"
    fi
    for pid in $SELECTED; do
        games_pack "$pid" --dst "$DATA" --jobs "$JOBS" --webp-cache "$ROOT/build/webpcache" --audio-cache "$ROOT/build/audiocache"
    done
    games_share "$DATA"
    games_launcher "$DATA"
fi
# finder / explorer leftovers (opening the folder makes a .DS_Store) stay out of what ships
find "$DATA" \( -name .DS_Store -o -name '._*' -o -iname Thumbs.db -o -iname desktop.ini \) -type f -delete

# the app icon from the first game's exe
FIRST=$(games_first)
rm -rf "${BUILD:?}/AppIcon.iconset"
"$BUILD/mkicons" --iconset "$(game_dir "$FIRST")/$(game_field "$FIRST" exe)" "$BUILD/AppIcon.iconset"
iconutil -c icns -o "$BUILD/AppIcon.icns" "$BUILD/AppIcon.iconset"

# self contained app: binary, its dylibs and the packed data (apfs clones, no extra space); one
# bundle, whatever number of games
rm -rf "${BUILD:?}"/*.app
APP="$BUILD/$(games_title).app"
case $(games_running) in
*' '*) export BLOOMOO_BUNDLE_ID=re.bloomoo.reksio ;;
*) export BLOOMOO_BUNDLE_ID="re.bloomoo.$(games_running)" ;;
esac
sh tools/mkapp.sh "$BUILD/bloomoo" "$DATA" "$APP" "$BUILD/AppIcon.icns" "$ARCH"
if [ "${SKIP_TESTS:-0}" != 1 ]; then
    sh tools/checkapp.sh "$APP" >/dev/null || sh tools/checkapp.sh "$APP"
fi

# the .app as it is, data and all: unpacked anywhere, it runs
if [ "${ZIP:-0}" = 1 ]; then
    OUT="$ROOT/build/bloomoo-macos-$ARCH.zip"
    rm -f "$OUT"
    ditto -c -k --keepParent "$APP" "$OUT"
    echo "made $OUT ($(du -h "$OUT" | cut -f1))"
    exit 0
fi
if [ "${NO_RUN:-0}" != 1 ]; then
    "$APP/Contents/MacOS/bloomoo" "$@"
fi
