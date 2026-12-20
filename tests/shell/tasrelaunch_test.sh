#!/bin/sh
# a relaunch in a tas movie: the game quits and starts again from power-on, its save folder
# kept. a risp movie recorded with one at pass 1500 plays back in sync through it; what the game wrote before it is
# read after it (Template.ini's PIERWSZEWEJSCIEDOGRY, set by the first life's clicks, read 1 at the new boot where a
# power-on reads nothing); seeks forward and back across it, a rewind over it, and a slot saved before it loaded after
# it land bit for bit. usage: tasrelaunch_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/tasrelaunch_test.sh BLOOMOO [PACKED_DATA]
risp, strict mode, headless with scripted clicks: a recording with a relaunch at pass 1500 (--tas-keys 1500:relaunch)
plays back in sync; the ini the first life wrote is read by the second; in a hidden window, seeks across it, a
rewind over it and a slot of before it loaded after it land as a straight playback has it. sdl's dummy audio, the
saves in a folder of the test's own. exits 77 (skipped) without risp packed. ctest runs it as tasrelaunch.

  -h, --help  this text

example:
  sh tests/shell/tasrelaunch_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
[ -d "$D/risp" ] || { echo "risp not packed here, skipped"; exit 77; }
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy TMPDIR="$T"
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home"
EV=""
for k in 0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29; do
    f=$((200 + k * 60)); EV="$EV;$f:move:$((60 + k * 23 % 700)),$((60 + k * 37 % 480));$((f + 8)):down;$((f + 14)):up"
done
EV=${EV#;}
fail=0
BLOOMOO_STRICT=1 "$BIN" --data "$D" --game risp --headless --frames 2400 --events "$EV" --tas-keys "1500:relaunch" --tas-record "$T/m.tas" \
    2>"$T/rec" >/dev/null || { echo "the recording failed"; tail -20 "$T/rec"; exit 1; }
grep -q "^1500 relaunch$" "$T/m.tas" || { echo "no '1500 relaunch' line in the movie"; fail=1; }
# played back: in sync through the relaunch; the second life reads what the first wrote
BLOOMOO_TRACEINI=1 "$BIN" --data "$D" --tas-play "$T/m.tas" --headless 2>"$T/play" >/dev/null
grep -q "^tas: in sync, 2400 passes checked$" "$T/play" || { echo "not in sync through the relaunch"; grep "^tas:" "$T/play"; fail=1; }
python3 -I - "$T/play" <<'PY' || fail=1
import sys
lines = open(sys.argv[1], encoding='latin-1').read().split('\n')
at = next(i for i, l in enumerate(lines) if l.startswith('tas: relaunch at pass 1500'))
key = 'ini: get [PIRACI] PIERWSZEWEJSCIEDOGRY='
first = next(l for l in lines if l.startswith(key))
after = next(l for l in lines[at:] if l.startswith(key))
if first != key or after != key + '1':
    print('the first boot read %r, the boot after the relaunch %r (want empty, then 1)' % (first, after)); sys.exit(1)
PY
# played from the game box's "play tas recording" (the picker stubbed by BLOOMOO_DIALOG_TAS): a tas started in the game
# (no --tas-play) keeps its own save folder over the relaunch's start too, never the player's (whose Template.ini the
# game's own start wrote first): no desync through it. it waits at the end: stopped once it says so
BLOOMOO_HIDDENWINDOW=1 BLOOMOO_DIALOG_TAS="$T/m.tas" BLOOMOO_TAS_ANSWER=yes "$BIN" --data "$D" --game risp --speed 20 \
    --box-keys 100 "escape wait wait down down down down return" 2>"$T/box" >/dev/null &
pid=$!
i=0
while [ $i -lt 480 ] && ! grep -q "the movie's end" "$T/box"; do sleep 0.5; i=$((i + 1)); done
kill $pid 2>/dev/null
wait $pid 2>/dev/null
grep -q "^tas: relaunched: the game started again at pass 1501" "$T/box" || { echo "the box's playback did not relaunch"; grep "^tas:" "$T/box"; fail=1; }
grep -q "the movie's end" "$T/box" || { echo "the box's playback did not reach its end"; fail=1; }
# the box's dialog opens in that game's tas folder, given as a folder (its separator at the end)
grep -q "^file dialog: tas opens in .*/tas-risp/$" "$T/box" || { echo "the box's dialog does not open in tas-risp/:"; grep "file dialog" "$T/box"; fail=1; }
if grep -q "^tas: desync" "$T/box"; then echo "the box's playback desynced"; grep "^tas:" "$T/box"; fail=1; fi
# and the player's own save folder has only what the game's start before the tas wrote, as a plain start's 100
# frames write it (none of the tas's lives: their clicks set PIERWSZEWEJSCIEDOGRY and the rest)
BLOOMOO_HIDDENWINDOW=1 "$BIN" --data "$D" --game risp --frames 100 --save "$T/ref" 2>/dev/null >/dev/null
p=$(ls "$T/saves"/*/template.ini 2>/dev/null | head -1)
if [ -z "$p" ] || ! cmp -s "$p" "$T/ref/template.ini"; then
    echo "the player's save folder is not as the game's start left it (${p:-none}):"; diff "$T/ref/template.ini" "$p" | head -8; fail=1
fi
# played 4 times at once, the save root and the temp folder shared: every run has a sandbox of its own (a name no other
# run has), so each plays in sync and the four check files are the same
for k in 1 2 3 4; do
    "$BIN" --data "$D" --tas-play "$T/m.tas" --headless --tas-verify-out "$T/par$k.v" 2>"$T/par$k" >/dev/null &
done
wait
for k in 1 2 3 4; do
    grep -q "^tas: in sync, 2400 passes checked$" "$T/par$k" || { echo "the parallel playback $k not in sync"; grep "^tas:" "$T/par$k"; fail=1; }
    cmp -s "$T/par1.v" "$T/par$k.v" || { echo "the parallel playbacks 1 and $k differ"; fail=1; }
done
n=$(grep -h "save folder" "$T"/par[1-4] | sed 's/.*save folder //' | sort -u | wc -l)
[ "$n" -eq 4 ] || { echo "the parallel playbacks shared a sandbox ($n folders for 4 runs)"; fail=1; }
# seeks, a rewind and a slot across it (a hidden window), the check lines after each landing the recording's
run() {
    BLOOMOO_HIDDENWINDOW=1 "$BIN" --data "$D" --tas-play "$T/m.tas" --tas-no-verify --tas-keys "$2" --frames 99999 --tas-verify-out "$T/$1.v" \
        2>"$T/$1" >/dev/null || { echo "the run $1 failed"; tail -20 "$T/$1"; exit 1; }
    python3 -I - "$T/$1.v" "$T/m.tas.verify" "$3" "$1" <<'PY' || fail=1
import sys
got = open(sys.argv[1]).read().split('\n'); want = open(sys.argv[2]).read().split('\n'); a = int(sys.argv[3])
n = 0
for i in range(a, a + 200):
    if i >= len(got) or not got[i]: continue
    n += 1
    if got[i] != want[i]:
        print('%s: pass %d after the landing\n  got  %s\n  want %s' % (sys.argv[4], i, got[i], want[i])); sys.exit(1)
if n < 150: print('%s: only %d passes checked after %d' % (sys.argv[4], n, a)); sys.exit(1)
PY
}
run forward "10:seek:1700;1950:quit" 1700
run back "10:seek:1800;1900:seek:1300;1550:quit" 1300
run rewind "1600:back5;1650:quit" 1300 "--speed 20"
grep -q "^tas: relaunch at pass 1500" "$T/rewind" || { echo "the rewind did not go back over the relaunch"; fail=1; }
grep -q "^tas: relaunch at pass 1500" "$T/forward" || { echo "the forward seek did not cross the relaunch"; fail=1; }
# a slot saved before the relaunch, loaded after it: the recording goes on from it (a rerecord) and plays back in sync
BLOOMOO_STRICT=1 "$BIN" --data "$D" --game risp --headless --frames 2400 --events "$EV" --tas-keys "1400:save;1500:relaunch;1700:load" \
    --tas-record "$T/s.tas" 2>"$T/srec" >/dev/null || { echo "the slot recording failed"; tail -20 "$T/srec"; exit 1; }
grep -q "^rerecords 1$" "$T/s.tas" || { echo "the slot's load counted no rerecord"; fail=1; }
"$BIN" --data "$D" --tas-play "$T/s.tas" --headless 2>"$T/splay" >/dev/null
grep -q "^tas: in sync, [0-9]* passes checked$" "$T/splay" || { echo "the slot's movie not in sync"; grep "^tas:" "$T/splay"; fail=1; }
[ $fail = 0 ] && echo "tasrelaunch: ok"
exit $fail
