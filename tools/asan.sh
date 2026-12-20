#!/bin/sh
# the tests and the game under address and undefined behaviour sanitizers, in build/asan
usage() {
    cat <<'USAGE'
usage: tools/asan.sh [FRAMES]
builds build/asan (Debug, -fsanitize=address,undefined), runs the tests with ctest, then every scene of
both games headless with monkey input for FRAMES frames (default 1500), temp saves. the game folders
next to the repository are read, never written. any report fails it.

  -h, --help  this text
USAGE
}
case "$1" in -h|--help) usage; exit 0 ;; esac
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
FRAMES=${1:-1500}
A="$ROOT/build/asan"
. "$ROOT/tools/games.sh"
PARENT=$(games_parent)
F="-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -g"
cmake -S "$ROOT" -B "$A" -DCMAKE_BUILD_TYPE=Debug -DBLOOMOO_GAME_DIR="$PARENT/RiKN-Patched" -DCMAKE_CXX_FLAGS="$F" -DCMAKE_C_FLAGS="$F" -DCMAKE_EXE_LINKER_FLAGS="$F" >/dev/null
cmake --build "$A" -j "$(sysctl -n hw.ncpu)" --target bloomoo bloomoo_tests >/dev/null
export ASAN_OPTIONS=detect_leaks=0:detect_container_overflow=1:halt_on_error=1 UBSAN_OPTIONS=print_stacktrace=1
ctest --test-dir "$A" -j 10 --timeout 1800 -R '^test_' --output-on-failure
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
export SDL_AUDIO_DRIVER=dummy
fail=0
for g in "rikn:RiKN-Patched" "rikwa:RiKwA-Patched"; do
    id=${g%%:*} dir=$PARENT/${g#*:}
    [ -d "$dir" ] || continue
    def=$(find "$dir" -iname application.def | head -1)
    for s in $(python3 -I "$ROOT/tools/winetrace/cnvcat.py" "$def" | sed -n 's/^\([A-Za-z0-9_]*\):TYPE=SCENE.*/\1/p'); do
        if ! "$A/bloomoo" --game "$id" --data "$dir" --save "$TMP/$id$s" --scene "$s" --headless --frames "$FRAMES" --monkey 1 >/dev/null 2>"$TMP/log"; then
            echo "FAIL $id $s" >&2
            grep -a -m1 -A12 'ERROR: AddressSanitizer\|runtime error' "$TMP/log" >&2 || tail -5 "$TMP/log" >&2
            fail=1
        fi
    done
done
exit $fail
