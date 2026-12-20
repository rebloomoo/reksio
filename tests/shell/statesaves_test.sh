#!/bin/sh
# a save state holds the save folder (saves/ in its zip): a tas movie started from a state zip alone
# (no --tas-start-saves) goes on as the run it was saved from. risp: a state 100 passes after a relaunch (the ini the
# first life wrote is the folder's); ric: a state at the arcade's BIALO (its common/*.dta and *.arr, which the next
# location reads: without them CMC_Array_Runner::get stops on a slot before the elements). usage:
# statesaves_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/statesaves_test.sh BLOOMOO [PACKED_DATA]
risp: a movie with a relaunch, a state saved after it, a movie started from that zip with the rest of the input: its
checks the original's from there; the same in 15POSAG after a route's relaunches (tests/data/risp_15posag.tas). ric (tests/data/ric_bialo.tas, 26722 passes from power-on, about two minutes): a
state at BIALO, the same two clicks from it and in the original: the same checks. headless, strict, sdl's dummy
audio, the saves in a folder of the test's own. exits 77 (skipped) without risp packed; ric's part needs ric.
ctest runs it as statesaves.

  -h, --help  this text

example:
  sh tests/shell/statesaves_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
[ -d "$D/risp" ] || { echo "risp not packed here, skipped"; exit 77; }
SRC=$(cd "$(dirname "$0")/../data" && pwd)
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy TMPDIR="$T" BLOOMOO_STRICT=1
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home"
fail=0
# the checks of B from its pass 0 against A's from pass OFF: clock, rand, mouse, scene and state hash (the picture's
# hash of a state's first pass is the load's own)
same() {
    python3 -I - "$1" "$2" "$3" "$4" <<'PY' || fail=1
import sys
a = open(sys.argv[1]).read().split('\n'); b = open(sys.argv[2]).read().split('\n'); off = int(sys.argv[3])
def core(l):
    f = l.split()
    return ' '.join(f[1:f.index('screen')])
def st(l):
    f = l.split()
    return f[f.index('state') + 1] if 'state' in f else None
n = 0
for i, l in enumerate(b):
    if not l or i + off >= len(a) or not a[i + off]: continue
    n += 1
    sa, sb = st(a[i + off]), st(l)
    if core(l) != core(a[i + off]) or (sa and sb and sa != sb):
        print('%s: pass %d differs\n  original %s\n  from the state %s' % (sys.argv[4], i, a[i + off], l)); sys.exit(1)
if n < 100: print('%s: only %d passes compared' % (sys.argv[4], n)); sys.exit(1)
PY
}
# from a zip: the movie's head from the state alone, then the body
fromzip() {
    "$BIN" --data "$D" --game "$1" --headless --tas-record "$T/$2.base" --tas-start-state "$3" --tas-keys "1:quit" 2>"$T/$2.rec" >/dev/null
    grep -q "holds no save folder" "$T/$2.rec" && { echo "$2: the state holds no save folder"; fail=1; }
    { sed -n '1,/^---$/p' "$T/$2.base"; printf '%s\n' "$4"; grep '^state:' "$T/$2.base"; } > "$T/$2.tas"
    "$BIN" --data "$D" --headless --tas-play "$T/$2.tas" --tas-no-verify --tas-verify-out "$T/$2.v" 2>"$T/$2.err" >/dev/null
    if grep -q "strict mode: the original crashes" "$T/$2.err"; then echo "$2: a strict stop"; grep "strict mode" "$T/$2.err"; fail=1; fi
}
# risp: a relaunch at 1500, a state at frame 1600
EV=""
for k in 0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29; do
    f=$((200 + k * 60)); EV="$EV;$f:move:$((60 + k * 23 % 700)),$((60 + k * 37 % 480));$((f + 8)):down;$((f + 14)):up"
done
"$BIN" --data "$D" --game risp --headless --frames 2400 --events "${EV#;}" --tas-keys "1500:relaunch" --tas-record "$T/r.tas" 2>"$T/r.rec" >/dev/null ||
    { echo "the risp recording failed"; tail -20 "$T/r.rec"; exit 1; }
"$BIN" --data "$D" --headless --tas-play "$T/r.tas" --tas-no-verify --tas-verify-out "$T/r.v" --state-save "$T/r.zip" --at-frame 1600 \
    2>"$T/r.play" >/dev/null
grep -q "^state: saved at frame 1600" "$T/r.play" || { echo "no risp state at frame 1600"; grep "^state:" "$T/r.play"; fail=1; }
BODY=$(sed -n '/^---$/,/^end/p' "$T/r.tas" | sed '1d' | awk '$1 == "end" { print "end " ($2 - 1601); next } $1 + 0 > 1600 { $1 = $1 - 1601; print }')
fromzip risp rz "$T/r.zip" "$BODY"
same "$T/r.v" "$T/rz.v" 1601 "risp after a relaunch"
# risp: 15POSAG after the route's fourth relaunch (tests/data/risp_15posag.tas, 24493 passes from power-on), a state
# at frame 23500: refused before ("a pointer to an object outside the scene tree": the unit's scenes of the lives before)
"$BIN" --data "$D" --headless --tas-play "$SRC/risp_15posag.tas" --tas-no-verify --tas-verify-out "$T/p.v" --state-save "$T/p.zip" --at-frame 23500 \
    2>"$T/p.play" >/dev/null
grep -q "^state: saved at frame 23500 .* scene 15POSAG" "$T/p.play" || { echo "no risp state in 15POSAG at frame 23500"; grep "^state:" "$T/p.play"; fail=1; }
BODY=$(sed -n '/^---$/,/^end/p' "$SRC/risp_15posag.tas" | sed '1d' | awk '$1 == "end" { print "end " ($2 - 23501); next } $1 + 0 > 23500 { $1 = $1 - 23501; print }')
fromzip risp pz "$T/p.zip" "$BODY"
same "$T/p.v" "$T/pz.v" 23501 "risp in 15POSAG after relaunches"
# ric: BIALO from power-on, a state at frame 26721, two clicks from there
if [ -d "$D/ric" ]; then
    { sed -n '1,/^end/p' "$SRC/ric_bialo.tas" | grep -v '^end'; printf '27213 move 250,250\n27214 down\n27215 up\n27421 move 250,350\n27422 down\n27423 up\nend 28422\n'; } > "$T/b.tas"
    "$BIN" --data "$D" --headless --tas-play "$T/b.tas" --tas-no-verify --tas-verify-out "$T/b.v" --state-save "$T/b.zip" --at-frame 26721 2>"$T/b.play" >/dev/null
    grep -q "^state: saved at frame 26721" "$T/b.play" || { echo "no ric state at frame 26721"; grep "^state:" "$T/b.play"; fail=1; }
    fromzip ric bz "$T/b.zip" "$(printf '491 move 250,250\n492 down\n493 up\n699 move 250,350\n700 down\n701 up\nend 1700')"
    same "$T/b.v" "$T/bz.v" 26722 "ric at BIALO"
fi
[ $fail = 0 ] && echo "statesaves: ok"
exit $fail
