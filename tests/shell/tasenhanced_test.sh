#!/bin/sh
# shift held on "play tas recording...": a strict movie plays with enhanced mode forced for that run
# only. usage: tasenhanced_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/tasenhanced_test.sh BLOOMOO [PACKED_DATA]
a strict risp movie of 600 passes recorded headless, then:
  - the launcher's esc menu, its "play tas recording..." row pressed with shift held (BLOOMOO_LAUNCHER_SHIFT=1): the
    movie plays in enhanced mode ("tas: mode enhanced (forced by shift"), the note said, no "desync" error; the same row
    without shift plays it in the movie's strict mode, in sync
  - the game's esc box, its row pressed with shift (--box-keys shift:1 row:...): enhanced; without shift: strict
  - headless, --tas-enhanced (what shift asks for): ctrl+s (write) and a fork refused, the run's exit 0 whatever its
    checks say, enhanced in its log; the same without it strict and in sync
  - a race from an enhanced playback (tab): the ghost started with --tas-enhanced, its check lines those of a plain
    enhanced playback's
every run: the movie file the same bytes, no file written beside it (no fork, no .verify of its own), the settings
file's enhanced=0 (enhanced off) as it was. sdl's dummy drivers, the saves and settings in a folder of the test's own. exits
77 (skipped) without risp packed (the launcher parts without the launcher's files or a second game). ctest runs it as
tasenhanced.

  -h, --help  this text

example:
  sh tests/shell/tasenhanced_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
[ -d "$D/risp" ] || { echo "risp not packed here, skipped"; exit 77; }
T=$(mktemp -d)
trap 'kill $P 2>/dev/null; rm -rf "${T:?}"' EXIT
P=
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy TMPDIR="$T/tmp"
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home" "$T/tmp" "$T/m"
# the player's settings: enhanced mode off (as in strict runs), never changed by a shift playback
printf 'enhanced=0\n' > "$T/settings.ini"
(export BLOOMOO_STRICT=1; "$BIN" --data "$D" --game risp --headless --frames 600 \
    --events "100:move:300,300;110:down;116:up;400:move:500,200;410:down;416:up" --tas-record "$T/m/m.tas" 2>"$T/rec" >/dev/null) ||
    { echo "the recording failed"; tail -20 "$T/rec"; exit 1; }
grep -q '^mode strict$' "$T/m/m.tas" || { echo "the movie is not strict"; exit 1; }
# (the movie's folder as it is now: every run after leaves it so)
ls -l "$T/m" | md5 > "$T/m.before" 2>/dev/null || ls -l "$T/m" | md5sum > "$T/m.before"
cksum "$T/m/m.tas" > "$T/m.sum"
same_folder() {
    ls -l "$T/m" | md5 > "$T/m.now" 2>/dev/null || ls -l "$T/m" | md5sum > "$T/m.now"
    cmp -s "$T/m.before" "$T/m.now" && cksum "$T/m/m.tas" | cmp -s - "$T/m.sum" || { echo "$1: the movie's folder changed:"; ls -l "$T/m"; exit 1; }
    grep -q '^enhanced=0$' "$T/settings.ini" || { echo "$1: the settings' enhanced=0 changed:"; cat "$T/settings.ini"; exit 1; }
}

# headless, --tas-enhanced: what shift asks for, with the write and the fork keys
"$BIN" --data "$D" --headless --tas-play "$T/m/m.tas" --tas-enhanced --tas-keys "200:write;250:fork" 2>"$T/enh" >/dev/null
rc=$?
[ $rc -eq 0 ] || { echo "the enhanced playback ended $rc"; tail -20 "$T/enh"; exit 1; }
"$BIN" --data "$D" --headless --tas-play "$T/m/m.tas" 2>"$T/str" >/dev/null || { echo "the strict playback failed"; tail -20 "$T/str"; exit 1; }
same_folder "headless"

# the race from an enhanced playback: the ghost enhanced too, its lines a plain enhanced playback's
"$BIN" --data "$D" --headless --tas-play "$T/m/m.tas" --tas-enhanced --tas-no-verify --tas-verify-out "$T/enh.v" 2>"$T/enhplain" >/dev/null ||
    { echo "the plain enhanced playback failed"; tail -10 "$T/enhplain"; exit 1; }
BLOOMOO_HIDDENWINDOW=1 BLOOMOO_RACE_CHECKS="$T/ghost" "$BIN" --data "$D" --tas-play "$T/m/m.tas" --tas-enhanced --tas-no-verify \
    --box-keys 150 "tab wait:1500" --frames 400 2>"$T/race" >/dev/null || { echo "the race run failed"; tail -20 "$T/race"; exit 1; }
same_folder "race"

# the game's esc box: its row with shift held, and without (the dialog answered with the movie)
# (the played game waits at the movie's end: the log read until the end's line, then stopped)
run_box() {
    BLOOMOO_DIALOG_TAS="$T/m/m.tas" "$BIN" --data "$D" --game risp --box-keys 60 "$1" 2>"$2" >/dev/null &
    P=$!
    i=0
    while [ $i -lt 240 ] && kill -0 $P 2>/dev/null && ! grep -q "^tas: the movie's end" "$2"; do sleep 0.5; i=$((i + 1)); done
    kill $P 2>/dev/null
    wait $P 2>/dev/null
    P=
}
run_box "escape wait wait shift:1 row:play_tas_recording... shift:0" "$T/box1"
run_box "escape wait wait shift:0 row:play_tas_recording..." "$T/box0"
same_folder "box"

# the launcher's esc menu (with the launcher's files and two games)
L=0
n=0
for g in rikn rikwa riwc ric riu risp; do [ -d "$D/$g" ] && n=$((n + 1)); done
if [ -f "$D/launcher/index.txt" ] && [ "$n" -ge 2 ]; then
    L=1
    for s in 1 0; do
        if [ $s = 1 ]; then export BLOOMOO_LAUNCHER_SHIFT=1; else unset BLOOMOO_LAUNCHER_SHIFT; fi
        BLOOMOO_DIALOG_TAS="$T/m/m.tas" BLOOMOO_LAUNCHER_KEYS="escape" BLOOMOO_LAUNCHER_ROW="play tas recording..." \
            "$BIN" --data "$D" 2>"$T/launch$s" >/dev/null &
        P=$!
        i=0
        while [ $i -lt 240 ] && kill -0 $P 2>/dev/null && ! grep -q "^tas: the movie's end" "$T/launch$s"; do sleep 0.5; i=$((i + 1)); done
        kill $P 2>/dev/null
        wait $P 2>/dev/null
        P=
    done
    unset BLOOMOO_LAUNCHER_SHIFT
    same_folder "launcher"
else
    echo "no launcher or one game packed: the launcher's row not tried"
fi

python3 -I - "$T" "$L" <<'PY'
import glob, os, re, sys
T, L = sys.argv[1], sys.argv[2] == '1'
def read(n):
    return open(os.path.join(T, n), encoding='latin-1').read()
bad = []
FORCED = 'tas: mode enhanced (forced by shift, the movie\'s is strict)'
NOTE = 'tas: enhanced mode (shift): may not match the recording'
def enhanced(name, t):
    if FORCED not in t: bad.append(name + ': not played in enhanced mode')
    if NOTE not in t: bad.append(name + ': no note that it may not match')
    if re.search(r'^tas: desync at', t, re.M): bad.append(name + ': a desync said as an error')
    if 'tas: mode strict' in t: bad.append(name + ': a strict start in it')
def strict(name, t, end=True):
    if 'tas: mode strict (the movie\'s)' not in t: bad.append(name + ': not in the movie\'s strict mode')
    if 'enhanced' in t.replace('enhanced mode off', ''): bad.append(name + ': enhanced said')
    if re.search(r'desync', t): bad.append(name + ': a desync')
    if end and "tas: the movie's end: space or esc plays on live, another key" not in t: bad.append(name + ': the end not reached')
t = read('enh')
enhanced('headless', t)
if 'tas: enhanced playback (shift): no movie is written' not in t: bad.append('headless: ctrl+s not refused')
if 'tas: enhanced playback (shift): no fork, nothing is recorded' not in t: bad.append('headless: the fork not refused')
if 'tas: wrote' in t or 'recording from pass' in t: bad.append('headless: something written or recorded')
part = re.search(r'^tas: enhanced \(shift\): parted from the recording at pass (\d+), not an error$', t, re.M)
synced = re.search(r'^tas: in sync, (\d+) passes checked', t, re.M)
if not (part or synced): bad.append('headless: no verdict')
print('headless enhanced:', ('parts from the recording at pass ' + part.group(1)) if part else 'in sync (risp\'s 600 passes the same in both modes)')
strict('headless strict', read('str'), False)
if not re.search(r'^tas: in sync, \d+ passes checked', read('str'), re.M): bad.append('headless strict: not in sync')
# the race
t = read('race')
starts = re.findall(r'^race: the ghost from pass (\d+)$', t, re.M)
if len(starts) != 1: bad.append('race: one ghost: %s' % starts)
if t.count(FORCED) < 3: bad.append('race: the playback, the player\'s game and the ghost each enhanced (%d said)' % t.count(FORCED))
plain = read('enh.v').split('\n')
gs = sorted(glob.glob(os.path.join(T, 'ghost-*')))
for f in gs:
    g = open(f).read().split('\n')
    n = same = 0
    for i, l in enumerate(g):
        if l and i < len(plain):
            n += 1
            same += l == plain[i]
    print('race: %s %d passes, %d the plain enhanced playback\'s' % (os.path.basename(f), n, same))
    if n < 30 or same != n: bad.append('race: the ghost\'s lines %d of %d the enhanced playback\'s' % (same, n))
if len(gs) != 1: bad.append('race: the ghost\'s check lines: %d files' % len(gs))
# the box
t = read('box1')
if 'box: row play tas recording... pressed' not in t: bad.append('box: the row not pressed')
enhanced('box with shift', t)
t = read('box0')
if 'box: row play tas recording... pressed' not in t: bad.append('box: the row not pressed (no shift)')
strict('box without shift', t)
if L:
    t = read('launch1')
    if 'launcher: row play tas recording... pressed with shift' not in t: bad.append('launcher: the row not pressed with shift')
    enhanced('launcher with shift', t)
    if "tas: the movie's end: space or esc plays on live (an enhanced playback records nothing)" not in t: bad.append('launcher with shift: the end\'s words')
    t = read('launch0')
    strict('launcher without shift', t)
if bad:
    print('\n'.join(bad))
    sys.exit(1)
print('tasenhanced: ok')
PY
