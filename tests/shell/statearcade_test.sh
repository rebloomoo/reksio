#!/bin/sh
# a save state of ric's ARCADE in strict mode (the refresh regions: the picture is game state) loads with every
# graphics object's canvas mark (+0x3c, set by CRefreshScreen::put and never set back) and invalidated flag
# (gfx/canvas_state.cpp, GFX version 3). without them an object shown after the scene's start had no canvas after the
# load, its frame changes invalidated nothing and its old frames stayed on the screen. a straight run from the scene
# and a run loading its state of frame 300 get the same click; the picture hashes of every frame after 300 and the
# graphic the click hits (GETGRAPHICSAT, VARINEXTTRIGGER) must be the same
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/statearcade_test.sh BLOOMOO [PACKED_DATA]
ric strict, headless, --scene ARCADE with the save folder tests/data/ric_arcade_saves (the room's table, from a played
game): Z saves a state at frame 300; A runs straight on, B loads Z; both click at 270,215 (frames 302 to 304), save at
frame 320 (the walk to the hit graphic under way) and run to frame 401. the "hash frame" lines of frames 301 to 400
must be the same, and so must VARINEXTTRIGGER in the states (not -1: the click hits). exits 77 (skipped) without ric packed. ctest runs it as state_arcade.

  -h, --help  this text

example:
  sh tests/shell/statearcade_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
[ -d "$D/ric" ] || { echo "ric not packed here, skipped"; exit 77; }
SAVES=$(cd "$(dirname "$0")/../data/ric_arcade_saves" && pwd)
T=$(mktemp -d)
trap '[ -n "${STATEARCADE_KEEPTMP:-}" ] || rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
export BLOOMOO_STRICT=1 BLOOMOO_NOPREF=1 BLOOMOO_FIXEDRANDOM=1 BLOOMOO_TRACEHASH=1
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/root" HOME="$T/home" CFFIXED_USER_HOME="$T/home"
mkdir -p "$T/root" "$T/home"
EV="302:move:270,215;303:down;304:up"
# run NAME ARGS...: a copy of the save folder of its own, stderr in $T/NAME.err
run() {
    n=$1
    shift
    cp -R "$SAVES" "$T/$n.saves"
    "$BIN" --data "$D" --game ric --headless --save "$T/$n.saves" "$@" > /dev/null 2> "$T/$n.err"
}
run z --scene ARCADE --frames 301 --state-save "$T/z.zip" --at-frame 300
grep -q "^state: saved at frame 300 " "$T/z.err" || { echo "FAIL: no state saved at frame 300"; tail -5 "$T/z.err"; exit 1; }
run a --scene ARCADE --frames 401 --events "$EV" --state-save "$T/a.zip" --at-frame 320
run b --state-load "$T/z.zip" --frames 401 --events "$EV" --state-save "$T/b.zip" --at-frame 320
fail=0
for x in a b; do
    grep -q "^state: saved at frame 320 " "$T/$x.err" || { echo "FAIL: run $x saved no state at frame 320"; tail -5 "$T/$x.err"; exit 1; }
    awk '$1 == "hash" && $3 > 300 && $3 <= 400 {print $3, $9}' "$T/$x.err" > "$T/$x.hash"
done
[ "$(wc -l < "$T/a.hash")" -eq 100 ] || { echo "FAIL: the straight run has no hash line for every frame"; fail=1; }
if ! cmp -s "$T/a.hash" "$T/b.hash"; then
    echo "FAIL: the pictures after the load are not the straight run's (frame, a, b):"
    paste -d' ' "$T/a.hash" "$T/b.hash" | awk '$2 != $4 {print $1, $2, $4}' | head -5
    fail=1
fi
# VARINEXTTRIGGER out of each state (the VARS part)
trig() {
    python3 -I - "$1" <<'EOF2'
import struct, sys, zipfile
b = zipfile.ZipFile(sys.argv[1]).read("state.bin")
o = 8
while o < len(b):
    ver, ln = struct.unpack_from("<IQ", b, o + 4)
    if b[o:o + 4] == b"VARS":
        break
    o += 16 + ln
o += 16
n = struct.unpack_from("<I", b, o)[0]
o += 4
def s(o):
    l = struct.unpack_from("<I", b, o)[0]
    return b[o + 4:o + 4 + l].decode("latin-1"), o + 4 + l
for _ in range(n):
    path, o = s(o)
    kind, o = s(o)
    ver, hl = struct.unpack_from("<II", b, o)
    o += 8 + hl
    l = struct.unpack_from("<I", b, o)[0]
    d = o + 4
    o = d + l
    if kind == "VARIABLE" and path.endswith("/ARCADE/VARINEXTTRIGGER"):
        print(struct.unpack_from("<i", b, d + 4)[0])
        break
EOF2
}
ta=$(trig "$T/a.zip")
tb=$(trig "$T/b.zip")
if [ -z "$ta" ] || [ "$ta" = -1 ] || [ "$ta" != "$tb" ]; then
    echo "FAIL: the click's VARINEXTTRIGGER: straight run '$ta', after the load '$tb' (the same and not -1 wanted)"
    fail=1
fi
[ $fail = 0 ] && echo "statearcade: ok (VARINEXTTRIGGER $ta)"
exit $fail
