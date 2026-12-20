#!/bin/sh
# builds the physics alone with emcc as buildweb.sh's release does (-O3, no fast math) and replays
# tests/data's recordings under node against the original's float digests. needs emcc and node.
case "${1:-}" in -h|--help)
    echo "usage: tools/newton_wasm_check.sh [out dir]"
    echo "builds tests/web/newton_replay_main.cpp for wasm and checks RTYPE's physics; exit 0 when all match"
    exit 0 ;;
esac
set -e
root=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-${TMPDIR:-/tmp}/newton_wasm}
mkdir -p "$out"
em++ -std=c++20 -O3 -DNDEBUG -I"$root/src" "$root/tests/web/newton_replay_main.cpp" "$root/src/objects/newton_rikwa.cpp" \
    -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=node -o "$out/replay.js"
args=
for f in "$root"/tests/data/rtype_*.ops; do args="$args $f ${f%.ops}.digest"; done
exec node "$out/replay.js" $args
