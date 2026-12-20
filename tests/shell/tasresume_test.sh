#!/bin/sh
# resume after the end: a playback that reaches its last pass records on from there, the movie appended to,
# one rerecord more. a read-write playback (--tas-continue) with clicks after the end appends to --tas-record's file; a
# read-only one in a hidden window, its first input after the end scripted (P:resume), goes to NAME-fork1.tas. each
# resumed movie then plays back in sync through the joint, and its first passes are the movie's. usage:
# tasresume_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/tasresume_test.sh BLOOMOO [PACKED_DATA]
a risp movie of 600 passes in strict mode, recorded headless; resumed at its end read-write (headless, clicks after
the end) and read-only (a hidden window): both movies play back in sync through the joint, their first 600 check
lines the movie's, one rerecord each; a playback with no input at its end waits there and writes nothing. sdl's
dummy audio, the saves in a folder of the test's own. exits 77 (skipped) without risp packed. ctest runs it as
tasresume.

  -h, --help  this text

example:
  sh tests/shell/tasresume_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
[ -d "$D/risp" ] || { echo "risp not packed here, skipped"; exit 77; }
BIN=$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")
D=$(cd "$D" && pwd)
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy BLOOMOO_HIDDENWINDOW=1 TMPDIR="$T"
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home"
cd "$T" || exit 1
EV=""
for k in 0 1 2 3 4 5 6 7; do
    f=$((100 + k * 60)); EV="$EV;$f:move:$((60 + k * 83 % 700)),$((60 + k * 37 % 480));$((f + 8)):down;$((f + 14)):up"
done
EV2=""
for k in 0 1 2 3 4 5 6 7; do
    f=$((620 + k * 60)); EV2="$EV2;$f:move:$((100 + k * 71 % 600)),$((80 + k * 53 % 400));$((f + 8)):down;$((f + 14)):up"
done
fail=0
BLOOMOO_STRICT=1 "$BIN" --data "$D" --game risp --headless --frames 600 --events "${EV#;}" --tas-record m.tas 2>rec >/dev/null ||
    { echo "the recording failed"; tail -20 rec; exit 1; }
# no input at the end: it waits there (no pass runs, so no --frames ends it: stopped once it has said so)
"$BIN" --data "$D" --tas-play m.tas 2>wait >/dev/null &
pid=$!
i=0
while [ $i -lt 240 ] && ! grep -q "the movie's end" wait; do sleep 0.5; i=$((i + 1)); done
sleep 1
kill $pid 2>/dev/null
wait $pid 2>/dev/null
grep -q "the movie's end: space or esc plays on live, another key or a click records on" wait || { echo "no word at the end"; fail=1; }
grep -q "recording on" wait && { echo "a playback with no input at its end recorded on"; fail=1; }
[ -e m-fork1.tas ] && { echo "a playback with no input at its end wrote a movie"; fail=1; rm -f m-fork1.tas m-fork1.tas.verify; }
"$BIN" --data "$D" --tas-play m.tas --tas-continue --tas-record r.tas --headless --frames 1200 --events "${EV2#;}" 2>rw >/dev/null ||
    { echo "the read-write resume failed"; tail -20 rw; exit 1; }
"$BIN" --data "$D" --tas-play m.tas --tas-keys "600:resume" --frames 900 2>ro >/dev/null ||
    { echo "the read-only resume failed"; tail -20 ro; exit 1; }
for x in r:1200 m-fork1:900; do
    f=${x%%:*}; n=${x#*:}
    [ -f "$f.tas" ] || { echo "no $f.tas"; fail=1; continue; }
    grep -q "^rerecords 1$" "$f.tas" || { echo "$f.tas: not one rerecord"; fail=1; }
    grep -q "^end $n$" "$f.tas" || { echo "$f.tas: not $n passes"; fail=1; }
    head -600 "$f.tas.verify" | cmp -s - m.tas.verify || { echo "$f.tas: its first 600 passes are not the movie's"; fail=1; }
    "$BIN" --data "$D" --tas-play "$f.tas" --headless 2>"$f.play" >/dev/null || { echo "$f.tas does not play"; tail -20 "$f.play"; fail=1; continue; }
    grep -q "tas: in sync, $n passes checked" "$f.play" || { echo "$f.tas: not in sync through the joint"; grep "^tas:" "$f.play"; fail=1; }
done
# the clicks after the end are in the read-write movie
awk '/^---/{b=1;next} b && $1+0 > 600 && $2 == "down"' r.tas | grep -q . || { echo "r.tas: no click after the joint"; fail=1; }
[ $fail = 0 ] && echo "tasresume: ok"
exit $fail
