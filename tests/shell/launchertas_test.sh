#!/bin/sh
# the launcher's esc menu row "play tas recording..." (gamepicker.cpp): pressed, the open dialog (stubbed by
# BLOOMOO_DIALOG_TAS) gives a risp movie, its header picks the game as a drop does, and the movie plays in sync.
# usage: launchertas_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/launchertas_test.sh BLOOMOO [PACKED_DATA]
a risp movie of 300 passes recorded headless; then the launcher, escape opens its settings, the "play tas recording..."
row pressed (BLOOMOO_LAUNCHER_ROW), the dialog (opening in the folder of the tas-<game> folders, a trailing
separator: "file dialog: tas opens in") answered with the movie (BLOOMOO_DIALOG_TAS): risp starts and plays it
in sync to its end. sdl's dummy drivers, the saves and settings in a folder of the test's own. exits 77 (skipped)
without the launcher's files, with fewer than two packed games or without risp. ctest runs it as launchertas.

  -h, --help  this text

example:
  sh tests/shell/launchertas_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
[ -f "$D/launcher/index.txt" ] || { echo "no launcher packed here, skipped"; exit 77; }
[ -d "$D/risp" ] || { echo "risp not packed here, skipped"; exit 77; }
n=0
for g in rikn rikwa riwc ric riu risp; do [ -d "$D/$g" ] && n=$((n + 1)); done
[ "$n" -ge 2 ] || { echo "fewer than two games packed: no launcher, skipped"; exit 77; }
T=$(mktemp -d)
trap 'kill $P 2>/dev/null; rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy TMPDIR="$T"
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home"
"$BIN" --data "$D" --game risp --headless --frames 300 --events "100:move:300,300;110:down;116:up" \
    --tas-record "$T/m.tas" 2>"$T/rec" >/dev/null || { echo "the recording failed"; tail -20 "$T/rec"; exit 1; }
# the played game runs on after the movie's end (a key records on): the log read until the end's line, then stopped (the sync line is the stop's)
BLOOMOO_DIALOG_TAS="$T/m.tas" BLOOMOO_LAUNCHER_KEYS="escape" BLOOMOO_LAUNCHER_ROW="play tas recording..." \
    "$BIN" --data "$D" 2>"$T/log" >/dev/null &
P=$!
i=0
while [ $i -lt 240 ] && kill -0 $P 2>/dev/null && ! grep -q "^tas: the movie's end" "$T/log"; do sleep 0.5; i=$((i + 1)); done
kill $P 2>/dev/null
wait $P 2>/dev/null
python3 -I - "$T/log" <<'PY'
import os, sys
lines = [l.rstrip('\n') for l in open(sys.argv[1], encoding='latin-1')]
# the dialog's folder: the one of the tas-<game> folders, given as a folder (its separator at the end: sdl's dialogs
# take a location without one as a file's)
at = [l.split('file dialog: tas opens in ', 1)[1] for l in lines if 'file dialog: tas opens in ' in l]
folder = at[0] if at else ''
if not folder.endswith('/') or not any(n.startswith('tas-') and os.path.isdir(os.path.join(folder, n)) for n in os.listdir(folder or '.')):
    print('the dialog opens in %r: not the folder of the tas-<game> folders, as a folder' % folder)
    sys.exit(1)
print('the dialog opens in', folder)
def at(text, start=0):
    for i in range(start, len(lines)):
        if text in lines[i]:
            return i
    return -1
pressed = at('launcher: row play tas recording... pressed')
started = at('restart: risp starts again', pressed + 1)
playing = at('tas: playing ', started + 1)
sync = at('tas: in sync, 300 passes checked', playing + 1)
ok = pressed >= 0 and started > pressed and playing > started and sync > playing
print('pressed %d, risp started %d, playing %d, in sync %d' % (pressed, started, playing, sync))
if not ok:
    print('\n'.join(l for l in lines if not l.startswith('dll'))[-2000:])
    sys.exit(1)
print('launchertas: ok')
PY
