#!/bin/sh
# a save state loaded into the running game of its own scene (--state-load-at: the game ends and starts again from
# it, the pictures the running game had decoded kept for the load, engine/resources.h keepImgs) gives the game a
# fresh process's load of it gives: for each game:SCENE, Z = a state of a short run in the scene; A loads Z at the
# start (--state-load), B starts in the scene and loads Z at frame 60 (--state-load-at); both run on and save again.
# the two state.bin and the picture hashes after the load (BLOOMOO_TRACEHASH) must be the same, and B must have
# read fewer picture files than its start alone and A's load together (BLOOMOO_FILELOG)
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/stateinplace_test.sh BLOOMOO [PACKED_DATA [GAME:SCENE ...]]
for each GAME:SCENE (default: rikn:DOROZKA rikwa:PIRACI, those of them packed in PACKED_DATA): a state Z saved at frame
80 of a run started with --scene SCENE; A: --state-load Z; B: --scene SCENE --state-load-at 60 Z. both save again
120 frames after Z's frame: the same state.bin, the same "hash frame" lines after the load, and B reads fewer .img
files than its 60 frames alone and A's load together. exits 77 (skipped) when none is packed. ctest runs it as
state_inplace.

  -h, --help  this text

example:
  sh tests/shell/stateinplace_test.sh build/mac/bloomoo build/mac/data rikn:DOROZKA
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
shift 2 2>/dev/null
CASES=${*:-rikn:DOROZKA rikwa:PIRACI}
T=$(mktemp -d)
trap '[ -n "${STATEINPLACE_KEEPTMP:-}" ] || rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
export BLOOMOO_NOPREF=1 BLOOMOO_FIXEDRANDOM=1 BLOOMOO_TRACEHASH=1
ran=0
fail=0
# run NAME ARGS...: its own home and save root, stderr in $T/NAME.err
run() {
    n=$1
    shift
    mkdir -p "$T/$n/home" "$T/$n/save"
    HOME="$T/$n/home" CFFIXED_USER_HOME="$T/$n/home" BLOOMOO_SAVE_ROOT="$T/$n/save" BLOOMOO_FILELOG="$T/$n/files.txt" \
        "$BIN" --data "$D" --headless "$@" > /dev/null 2> "$T/$n.err"
}
for gs in $CASES; do
    g=${gs%%:*}
    sc=${gs#*:}
    [ -d "$D/$g" ] || continue
    ran=$((ran + 1))
    k=${g}_$sc
    run "$k.z" --game "$g" --scene "$sc" --state-save "$T/$k.z.zip" --at-frame 80 --frames 400
    f=$(sed -n 's/^state: saved at frame \([0-9]*\) .* scene '"$sc"'$/\1/p' "$T/$k.z.err" | head -1)
    if [ -z "$f" ] || [ ! -s "$T/$k.z.zip" ]; then
        echo "FAIL $gs: no state saved in the scene"
        fail=1
        continue
    fi
    at=$((f + 120))
    run "$k.a" --game "$g" --state-load "$T/$k.z.zip" --state-save "$T/$k.a.zip" --at-frame $at --frames $((at + 10))
    run "$k.b" --game "$g" --scene "$sc" --state-load-at 60 "$T/$k.z.zip" --state-save "$T/$k.b.zip" --at-frame $at --frames $((at + 10))
    ok=1
    for x in a b; do
        mkdir -p "$T/$k.$x.un"
        unzip -qo "$T/$k.$x.zip" state.bin -d "$T/$k.$x.un" 2>/dev/null || ok=0
        sed -n '/^state: loaded at frame/,$p' "$T/$k.$x.err" | grep '^hash frame' > "$T/$k.$x.hash"
    done
    if [ $ok = 0 ] || ! cmp -s "$T/$k.a.un/state.bin" "$T/$k.b.un/state.bin"; then
        echo "FAIL $gs: the state saved again after the load in place is not the fresh load's"
        fail=1
        continue
    fi
    if [ ! -s "$T/$k.a.hash" ] || ! cmp -s "$T/$k.a.hash" "$T/$k.b.hash"; then
        echo "FAIL $gs: the pictures after the load in place are not the fresh load's"
        fail=1
        continue
    fi
    # the picture files B read: C is its start alone (the 60 frames before the load), A a load that keeps nothing
    run "$k.c" --game "$g" --scene "$sc" --frames 60
    na=$(grep -ci '^[^?].*\.img$' "$T/$k.a/files.txt")
    nc=$(grep -ci '^[^?].*\.img$' "$T/$k.c/files.txt")
    nb=$(grep -ci '^[^?].*\.img$' "$T/$k.b/files.txt")
    if [ "$nb" -ge $((nc + na)) ]; then
        echo "FAIL $gs: the load in place read every picture again ($nb reads: the start $nc, a fresh load $na)"
        fail=1
        continue
    fi
    echo "ok $gs: state.bin and $(wc -l < "$T/$k.a.hash" | tr -d ' ') pictures the same; picture reads $nb (the start $nc + a fresh load $na)"
done
[ $ran = 0 ] && { echo "none of the games packed here, skipped"; exit 77; }
exit $fail
