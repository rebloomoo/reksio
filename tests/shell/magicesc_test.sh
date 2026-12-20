#!/bin/sh
# escape in ric's magic with the mouse moving (platform/mousekeep.h PointerLock, app_main.cpp): the pointer is locked
# there and the scene's MOUSE:ONMOVE puts the mouse back at 400,300 at every move.
# a move, escape and another move
# read by one poll; the pointer put elsewhere over the box; escape and a move in one poll again; a move after it.
# a line per picture shown (BLOOMOO_TRACEPRESENT) and per lock, move and warp (BLOOMOO_TRACEPOINTER).
# usage: magicesc_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/magicesc_test.sh BLOOMOO [PACKED_DATA]
ric's MAGIC, the pointer locked: a move and escape in one frame open the game options box, escape and a move in one
frame close it. once the lock was taken no script's warp reaches the system's pointer (none to 400,300); the lock is
let go at the wand as the frame's moves left it and the box's pictures have the wand there; the first picture after
the close has it there too, and the move after it takes it that far and no further. sdl's dummy drivers, the saves in
a folder of the test's own. exits 77 (skipped) without ric's packed data or the launcher's files. ctest runs it as
magicesc.

  -h, --help  this text

example:
  sh tests/shell/magicesc_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
if [ ! -f "$D/launcher/index.txt" ] || [ ! -d "$D/ric" ]; then
    echo "no ric or launcher packed here, skipped"
    exit 77
fi
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T" HOME="$T" CFFIXED_USER_HOME="$T"
# a run that would write the user's application data stops instead (saveroot_test.sh)
export BLOOMOO_NOPREF=1
mkdir -p "$T/save"
# (every frame 16 ms, as a screen's: each has passes to run, the frame escape comes in too)
BLOOMOO_FRAMEMS=16 BLOOMOO_TRACEPRESENT=1 BLOOMOO_TRACEPOINTER=1 "$BIN" --data "$D" --save "$T/save" --game ric --scene MAGIC --frames 340 \
    --box-keys 300 "move:400,300 wait wait rel:60,-40 wait wait wait rel:30,10+escape+rel:20,5 wait wait wait move:650,450 wait wait escape+rel:9,9 wait wait wait rel:-5,-5 wait wait wait wait" \
    2>"$T/log" >/dev/null || { echo "the run failed"; tail -20 "$T/log"; exit 1; }
python3 -I - "$T/log" <<'EOF2'
import re, sys
lines = [l.rstrip('\n') for l in open(sys.argv[1], encoding='latin-1')]
ev = []
for l in lines:
    m = re.match(r'present frame (\d+) pass (\d+) mouse (-?\d+),(-?\d+) hand (-?\d+),(-?\d+) box (\d)', l)
    if m:
        ev.append(('present',) + tuple(int(x) for x in m.groups()))
        continue
    m = re.match(r'pointer: lock (taken|let go) wand (-?\d+),(-?\d+)', l)
    if m:
        ev.append((m.group(1), int(m.group(2)), int(m.group(3))))
        continue
    m = re.match(r'pointer: host warp (-?\d+),(-?\d+)', l)
    if m:
        ev.append(('warp', int(m.group(1)), int(m.group(2))))
        continue
    m = re.match(r'pointer: game move (-?\d+),(-?\d+) (\w+)', l)
    if m:
        ev.append(('move', int(m.group(1)), int(m.group(2)), m.group(3)))
kinds = [e[0] for e in ev]
assert 'taken' in kinds, 'the pointer was never locked'
first = kinds.index('taken')
assert kinds.count('taken') == 2 and kinds.count('let go') == 1, 'locks: %d taken, %d let go' % (kinds.count('taken'), kinds.count('let go'))
go = kinds.index('let go')
again = len(kinds) - 1 - kinds[::-1].index('taken')
wand = ev[go][1:3]
print('the lock let go at the wand %d,%d' % wand)
# the moves of escape's frame were the game's, before the let go
told = [e for e in ev[first:go] if e[0] == 'move']
assert [e[1:3] for e in told[-2:]] == [(430, 310), (450, 315)], "escape's frame: the game was told %s" % told[-2:]
assert all(e[3] == 'locked' for e in told), 'a move told as the pointer\'s place while locked: %s' % told
# no script's warp at the pointer once it was locked: the let go's own, at the wand, is the only one
warps = [e[1:3] for e in ev[first:] if e[0] == 'warp']
print('warps of the pointer after the lock:', warps)
assert warps == [wand], 'the pointer was warped to %s' % warps
assert (400, 300) not in warps
# the box's pictures: the wand where the lock was let go
box = [e for e in ev if e[0] == 'present' and e[7] == 1]
assert len(box) >= 3, 'too few pictures of the box: %d' % len(box)
assert all(e[5:7] == wand for e in box), "the box's pictures have the wand at %s" % sorted(set(e[5:7] for e in box))
assert wand == (510, 275), 'the wand after the moves of escape\'s frame: %d,%d' % wand
# after the close: the wand stays, then goes by the move made and no further
after = [e for e in ev[again:] if e[0] == 'present']
assert len(after) >= 6, 'too few pictures after the box: %d' % len(after)
assert all(e[7] == 0 for e in after)
assert after[0][5:7] == wand, 'the first picture after the close has the wand at %d,%d' % after[0][5:7]
assert after[-1][5:7] == (wand[0] - 5, wand[1] - 5), 'the wand ended at %d,%d' % after[-1][5:7]
seen = sorted(set(e[5:7] for e in after))
assert seen == sorted([wand, (wand[0] - 5, wand[1] - 5)]), 'the wand after the close was at %s' % seen
moved = [e for e in ev[again:] if e[0] == 'move']
assert [e[1:] for e in moved] == [(395, 295, 'locked')], 'after the close the game was told %s' % moved
print('after the close: the wand at %d,%d, then %d,%d' % (after[0][5:7] + after[-1][5:7]))
EOF2
