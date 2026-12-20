#!/bin/sh
# a playback handed to the player:
# escape at any pass of a playback, space or
# escape at its end, and the game is the player's from that pass, live: started again from that pass's state as a
# game without a tas, its save folder the tas's own (never the player's), nothing recorded, no .tas written.
# usage: taslive_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/taslive_test.sh BLOOMOO [PACKED_DATA]
a risp movie of 600 passes recorded headless, then played in a hidden window: escape at frame 200 (the game live from
pass 201), and in another run space once the movie has ended (live from pass 600). each: the game starts again from
that pass's state as a game without a tas and runs on to --frames, its save folder the tas's own under the run's temp
folder, gone when the run ends; no .tas file anywhere new, the player's save root untouched. sdl's dummy audio, the
saves in a folder of the test's own. exits 77 (skipped) without risp packed. ctest runs it as taslive.

  -h, --help  this text

example:
  sh tests/shell/taslive_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
[ -d "$D/risp" ] || { echo "risp not packed here, skipped"; exit 77; }
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy TMPDIR="$T/tmp"
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home" "$T/tmp"
SDL_VIDEODRIVER=dummy "$BIN" --data "$D" --game risp --headless --frames 600 --events "100:move:300,300;110:down;116:up" \
    --tas-record "$T/m.tas" 2>"$T/rec" >/dev/null || { echo "the recording failed"; tail -20 "$T/rec"; exit 1; }
touch "$T/stamp"
fail=0
# escape mid playback
BLOOMOO_HIDDENWINDOW=1 "$BIN" --data "$D" --tas-play "$T/m.tas" --tas-no-verify --box-keys 200 "escape" --frames 500 2>"$T/esc" >/dev/null ||
    { echo "the escape run failed"; tail -10 "$T/esc"; fail=1; }
# space once the movie has ended (the box keys go on each frame while the end holds the passes)
K="$(i=0; while [ $i -lt 120 ]; do printf 'wait '; i=$((i + 1)); done)space"
BLOOMOO_HIDDENWINDOW=1 "$BIN" --data "$D" --tas-play "$T/m.tas" --tas-no-verify --box-keys 590 "$K" --frames 800 2>"$T/space" >/dev/null ||
    { echo "the space run failed"; tail -10 "$T/space"; fail=1; }
python3 -I - "$T" <<'PY' || fail=1
import os, re, sys
T = sys.argv[1]
bad = []
for name, want in (('esc', 201), ('space', 600)):
    t = open(os.path.join(T, name), encoding='latin-1').read()
    m = re.search(r'^tas: live from pass (\d+): .*its save folder (\S+)\)$', t, re.M)
    if not m or int(m.group(1)) != want:
        bad.append('%s: not live from pass %d' % (name, want)); continue
    folder = m.group(2)
    if not folder.startswith(os.path.join(T, 'tmp')) or os.path.exists(folder):
        bad.append('%s: the save folder %s not the tas\'s own temp one, or not gone at the end' % (name, folder))
    live = re.search(r'^live: the game the player\'s, its save folder (\S+),', t, re.M)
    if not live or live.group(1) != folder:
        bad.append('%s: the game after it not the player\'s in the tas\'s save folder' % name)
    if not re.search(r'^state: loaded at frame \d+ pass %d ' % want, t, re.M):
        bad.append('%s: the game did not start again from pass %d' % (name, want))
    if 'recording on from pass' in t or 'tas: wrote' in t:
        bad.append('%s: something was recorded or written' % name)
    print('%s: live from pass %d, the save folder the tas\'s own, gone at the end' % (name, want))
stamp = os.path.getmtime(os.path.join(T, 'stamp'))
new = [os.path.join(r, f) for r, _, fs in os.walk(T) for f in fs if f.endswith('.tas') and os.path.getmtime(os.path.join(r, f)) > stamp]
if new:
    bad.append('new .tas files: %s' % new)
if any(fs for _, _, fs in os.walk(os.path.join(T, 'saves'))):
    bad.append('the player\'s save root has files')
if bad:
    print('failed: ' + '; '.join(bad)); sys.exit(1)
PY
[ $fail = 0 ] && echo "taslive: ok"
exit $fail
