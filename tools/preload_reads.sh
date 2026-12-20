#!/bin/sh
# what the engine reads in each scene, against what the page fetches ahead for it, no browser: the desktop binary runs
# every scene of every game (the dist's manifest) headless on the dist's data, once left alone and once per seed with
# the engine's monkey on it, its file log and scene marks (BLOOMOO_FILELOG, BLOOMOO_TRACE) into
# OUT/<game>/<SCENE>.<n>.log; then assetpack --preload-check --reads per game looks each read up in the scene's plan.
#   tools/preload_reads.sh DIST OUT [--games a,b] [--seeds N] [--jobs N] [--list]
# a second call reads the logs OUT has again instead of running. environment: BLOOMOO, ASSETPACK (build/mac's)
usage() {
    echo "usage: tools/preload_reads.sh DIST OUT [--games a,b] [--seeds N] [--jobs N] [--list]"
    echo "every scene of every game run headless by the desktop binary on DIST's data, left alone and with --monkey 1 .. N"
    echo "(default 3), each file it reads looked up in what the page fetches ahead for the scene (assetpack --preload-check"
    echo "--reads; --list: each file). OUT keeps the runs' logs. environment: BLOOMOO, ASSETPACK (default build/mac's)"
}
for a in "$@"; do
    case $a in -h|--help) usage; exit 0 ;; esac
done
ROOT=$(cd "$(dirname "$0")/.." && pwd)
. "$ROOT/tools/games.sh"
D=${1:?dist} O=${2:?out dir}
shift 2
GAMES=$(games_ids | tr '\n' ',') SEEDS=3 JOBS=4 LIST=
while [ $# -gt 0 ]; do
    case $1 in
    --games) GAMES=$2; shift ;;
    --seeds) SEEDS=$2; shift ;;
    --jobs) JOBS=$2; shift ;;
    --list) LIST=--list ;;
    esac
    shift
done
BIN=${BLOOMOO:-$ROOT/build/mac/bloomoo} PACKER=${ASSETPACK:-$ROOT/build/mac/assetpack}
# one run: game, scene, seed (0: left alone)
if [ "${PRELOAD_READS_RUN:-}" = 1 ]; then
    g=$GAMES s=$SEEDS n=$JOBS
    [ -s "$O/$g/$s.$n.log" ] && exit 0
    mkdir -p "$O/$g"
    save="$O/$g/save.$s.$n"
    rm -rf "$save"
    if [ "$n" = 0 ]; then set -- --frames 3000; else set -- --frames 12000 --monkey "$n"; fi
    BLOOMOO_FILELOG=/dev/stderr BLOOMOO_TRACE=1 SDL_AUDIO_DRIVER=dummy SDL_VIDEO_DRIVER=dummy \
        "$BIN" --data "$D/data" --save "$save" --game "$g" --scene "$s" --headless --speed 8 "$@" 2>&1 >/dev/null |
        grep -v '^?' > "$O/$g/$s.$n.part"
    mv "$O/$g/$s.$n.part" "$O/$g/$s.$n.log"
    rm -rf "$save"
    exit 0
fi
rc=0
for g in $(printf '%s' "$GAMES" | tr ',' ' '); do
    [ -f "$D/data/$g/manifest.txt" ] || continue
    awk -F '\t' -v n="$SEEDS" '$1 == "scene" { for (k = 0; k <= n; k++) print $2, k }' "$D/data/$g/manifest.txt" |
        while read -r s n; do printf '%s\0%s\0' "$s" "$n"; done |
        PRELOAD_READS_RUN=1 xargs -0 -n 2 -P "$JOBS" sh -c '"$0" "$1" "$2" --games "$3" --seeds "$4" --jobs "$5"' "$0" "$D" "$O" "$g"
    "$PACKER" --preload-check "$(game_dir "$g")" "$D/data" --game "$g" --reads "$O/$g" $LIST || rc=1
done
exit $rc
