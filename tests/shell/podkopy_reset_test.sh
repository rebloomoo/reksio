#!/bin/sh
# riu's PODKOPY (S44_511_PODKOP) reset: the restart button (BUT_PAUSE at 670,537) sets B_PODKOP_AR and goes to the
# scene again, whose BEHINIT lays the board out with BEH_LEVEL_FIELDS_RESTART_LOOP, a RUNC of itself as its last
# line, once per cell: 220 behaviours inside each other, as in the dll. the tail hop (objects/behaviour_riu_risp.cpp)
# must leave the trace byte for byte as the plain calls make it, and hold it on a small stack
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/podkopy_reset_test.sh BLOOMOO DATA
DATA: packed data with riu, or the RiU-piklib71 folder.
PODKOPY entered by --scene, its restart button clicked at frame 100, 400 frames headless with BLOOMOO_DLLTRACE and
BLOOMOO_FIXEDRANDOM. checks: the second entry's trace from BEHINIT to CONAFTERRESTART^CHECK is the first's, 221
rounds of the board's loop each (220 cells, the last one's condition fails); BLOOMOO_HOP=0 and =8 give the trace of
BLOOMOO_HOP=-1 (the plain calls) byte for byte; with a 300 kb stack (ulimit -s, a phone's browser in small) the run
with the hop from 8 ends well. exits 77 (skipped) when DATA has no riu. ctest runs it as podkopy_reset.

  -h, --help  this text

example:
  sh tests/shell/podkopy_reset_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=$2
# packed data with riu, or riu's own folder (RiU-piklib71)
[ -d "$D/riu" ] || [ -f "$D/Ufo.ini" ] || { echo "no riu in $D, skipped"; exit 77; }
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
export HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_SAVE_ROOT="$T/save" BLOOMOO_NOPREF=1 BLOOMOO_SETTINGS="$T/settings.ini"
mkdir -p "$HOME"
run() {
    "$BIN" --data "$D" --game riu --scene S44_511_PODKOP --headless --frames 400 --events "100:move:702,568;110:down;115:up"
}
fail=0
for h in -1 0 8; do
    BLOOMOO_HOP=$h BLOOMOO_DLLTRACE=1 BLOOMOO_FIXEDRANDOM=1 run >/dev/null 2>"$T/hop$h.err" || { echo "hop $h: the run failed"; tail -5 "$T/hop$h.err"; fail=1; }
done
[ "$fail" = 0 ] || exit 1
n=$(grep -c '^dll beh BEHINIT$' "$T/hop-1.err")
[ "$n" = 2 ] || { echo "BEHINIT ran $n times, not 2 (the entry and the reset)"; exit 1; }
grep -q '^dll lin B_PODKOP_AR^SET(TRUE)' "$T/hop-1.err" || { echo "no click on the restart button"; exit 1; }
for k in 1 2; do
    awk -v k=$k '/^dll beh BEHINIT$/{n++} n==k' "$T/hop-1.err" | sed '/CONAFTERRESTART^CHECK/q' >"$T/init$k"
    r=$(grep -c '^dll beh BEH_LEVEL_FIELDS_RESTART_LOOP$' "$T/init$k")
    [ "$r" = 221 ] || { echo "entry $k: the board's loop ran $r times, not 221"; fail=1; }
done
cmp -s "$T/init1" "$T/init2" || { echo "the reset's board is not the first entry's"; diff "$T/init1" "$T/init2" | head -10; fail=1; }
for h in 0 8; do
    cmp -s "$T/hop-1.err" "$T/hop$h.err" || { echo "BLOOMOO_HOP=$h: the trace differs from the plain calls"; diff "$T/hop-1.err" "$T/hop$h.err" | head -10; fail=1; }
done
( ulimit -s 300 && BLOOMOO_HOP=8 run >/dev/null 2>"$T/small.err" ) || { echo "a 300 kb stack with the hop from 8: the run failed"; tail -5 "$T/small.err"; fail=1; }
[ "$fail" = 0 ] && echo "podkopy_reset: ok"
exit $fail
