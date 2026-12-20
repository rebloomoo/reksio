#!/bin/sh
# the run after the game options box's load of saves (gamebox.h, app_main.cpp runMain) is a fresh start: for each
# game packed, run A starts it with save S and a monkey; run B starts it with other saves, loads S through
# --load-save-at and runs the same monkey after the restart. with BLOOMOO_DLLTRACE and BLOOMOO_FIXEDRANDOM the trace of
# B after its restart line is A's byte for byte. usage: restart_same_test.sh <bloomoo> <packed data> [games] [frames]
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/restart_same_test.sh BLOOMOO [PACKED_DATA [GAMES [FRAMES]]]
for each game (default: every game packed in PACKED_DATA, of rikn rikwa riwc ric riu risp; game:SCENE starts both
runs there): S = the save folder a short headless run leaves, as a zip. A: S, --monkey 7 --frames FRAMES (default
6000). B: other saves, --load-save-at 40 S.zip, the same monkey and frames after the restart. the traces (BLOOMOO_DLLTRACE, BLOOMOO_FIXEDRANDOM) of A and
of B after "restart:" must be the same. exits 77 (skipped) when no game is packed. ctest runs it as restart_same.

  -h, --help  this text

example:
  sh tests/shell/restart_same_test.sh build/mac/bloomoo build/mac/data rikn 2000
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
GAMES=${3:-rikn rikwa riwc ric riu risp}
FRAMES=${4:-6000}
[ -f "$D/launcher/index.txt" ] || { echo "no launcher packed here, skipped"; exit 77; }
T=$(mktemp -d)
trap '[ -n "${RESTART_KEEPTMP:-}" ] || rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
export BLOOMOO_SETTINGS="$T/settings.ini"
ran=0
fail=0
for gs in $GAMES; do
    # game:SCENE starts both runs in that scene (--scene)
    g=${gs%%:*}
    sc=
    [ "$g" != "$gs" ] && sc="--scene ${gs#*:}"
    k=$(echo "$gs" | tr ':' '_')
    [ -d "$D/$g" ] || continue
    ran=$((ran + 1))
    mkdir -p "$T/$k/s0" "$T/$k/b/common/save"
    "$BIN" --data "$D" --save "$T/$k/s0" --game "$g" --headless --frames 300 >/dev/null 2>&1 || { echo "$g: the run making S failed"; fail=1; continue; }
    python3 -I - "$T/$k/s0" "$T/$k/$g-save-20261113-1200.zip" "$g" <<'EOF2'
import os, sys, zipfile
src, out, game = sys.argv[1:]
with zipfile.ZipFile(out, 'w') as z:
    for d, _, fs in os.walk(src):
        for f in sorted(fs):
            p = os.path.join(d, f)
            z.write(p, os.path.relpath(p, src))
    z.writestr('.bloomoo-game', game)
EOF2
    cp -R "$T/$k/s0" "$T/$k/a"
    printf 'other' > "$T/$k/b/common/save/other.dta"
    BLOOMOO_DLLTRACE=1 BLOOMOO_FIXEDRANDOM=1 "$BIN" --data "$D" --save "$T/$k/a" --game "$g" $sc --headless --monkey 7 --frames "$FRAMES" \
        >/dev/null 2>"$T/$k/a.err" || { echo "$g: run A failed"; tail -5 "$T/$k/a.err"; fail=1; continue; }
    BLOOMOO_DLLTRACE=1 BLOOMOO_FIXEDRANDOM=1 "$BIN" --data "$D" --save "$T/$k/b" --game "$g" $sc --headless --monkey 7 --frames "$FRAMES" \
        --load-save-at 40 "$T/$k/$g-save-20261113-1200.zip" >/dev/null 2>"$T/$k/b.err" || { echo "$g: run B failed"; tail -5 "$T/$k/b.err"; fail=1; continue; }
    grep -q "^restart: $g starts again\$" "$T/$k/b.err" || { echo "$g: no restart in B"; grep -v '^dll ' "$T/$k/b.err" | tail -10; fail=1; continue; }
    sed -n '/^restart: /,$p' "$T/$k/b.err" | sed 1d > "$T/$k/b.after"
    if cmp -s "$T/$k/a.err" "$T/$k/b.after"; then
        echo "$gs: the same ($(wc -l < "$T/$k/a.err") lines)"
    else
        echo "$gs: differs"
        diff "$T/$k/a.err" "$T/$k/b.after" | head -20
        [ -n "${RESTART_KEEP:-}" ] && cp "$T/$k/a.err" "$T/$k/b.after" "$RESTART_KEEP/" 2>/dev/null
        fail=1
    fi
done
[ $ran -gt 0 ] || { echo "no game packed, skipped"; exit 77; }
[ $fail = 0 ] || exit 1
echo "restart_same ok"
