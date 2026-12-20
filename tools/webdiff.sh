#!/bin/bash
# webdiff.sh: a whole game's physics and script trace from the wasm build under node against the
# desktop build's, line by line. same scene start, keys, fixed clock and sound ends.
usage() {
    cat <<'EOF'
usage: tools/webdiff.sh GAMECOPY OUTDIR LEVEL PASSES SEED SOUNDENDS
START jumps to RTYPE with GSAVE RTYPE_LEVEL set to LEVEL in the throwaway GAMECOPY (startat.py),
then the desktop build and the wasm build each run PASSES headless passes of it on the fixed clock,
with tools/winetrace/keys.py's walk (400 30 110 SEED) as the keys, FIXEDRANDOM, and the sounds ending
as trace SOUNDENDS shows ("-": each build's own file lengths). each trace has DLLTRACE, TRACEPHYS,
TRACERAND and TRACEAPOS lines. prints the line counts and the first difference.
exit 0 when the traces are the same, 1 when not (a different length is a difference), 2 on a run
that failed or stopped early. writes OUTDIR/desktop.trace and OUTDIR/wasm.trace.

  -h, --help  this text

environment:
  BLOOMOO_BIN   the desktop binary (default: build/mac/bloomoo)
  WEBDIFF_JS    the wasm build's game.js (default: build/webnode/game.js). made with
                emcmake cmake -S . -B build/webnode -DCMAKE_BUILD_TYPE=Release -DBLOOMOO_WEB_NODE=ON
                cmake --build build/webnode
  WEBDIFF_HOP   BLOOMOO_HOP for the wasm side (default: none, the web's own 8)

example:
  tools/webdiff.sh /tmp/gameW /tmp/wd1 1 3600 21 /tmp/F1/RTYPE.dll
EOF
}
case "${1:-}" in -h|--help) usage; exit 0 ;; esac
[ $# -eq 6 ] || { usage >&2; exit 2; }
game=$1; out=$2; level=$3; passes=$4; seed=$5; ends=$6
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
bin=${BLOOMOO_BIN:-$root/build/mac/bloomoo}
js=${WEBDIFF_JS:-$root/build/webnode/game.js}
mkdir -p "$out"
python3 -I "$here/winetrace/startat.py" "$game" RTYPE "GSAVE^SET(\"RTYPE_LEVEL\",$level);" || exit 2
events=$(python3 -I "$here/winetrace/keys.py" 400 30 110 "$seed" 200,208,203,205 120) || exit 2
# an empty variable still counts as set for getenv: only the ones wanted are passed
envs=(SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy BLOOMOO_DLLTRACE=1 BLOOMOO_FIXEDRANDOM=1
      BLOOMOO_TRACEPHYS=1 BLOOMOO_TRACERAND=1 BLOOMOO_TRACEAPOS=1)
[ "$ends" != - ] && envs+=(BLOOMOO_SOUNDENDS="$ends")
args=(--data "$game" --game rikwa --headless --frames "$passes" --events "$events")
rm -rf "$out/save-desktop" "$out/save-wasm"
env "${envs[@]}" "$bin" "${args[@]}" --save "$out/save-desktop" 2> "$out/desktop.trace"; dc=$?
hop=(); [ -n "$WEBDIFF_HOP" ] && hop=(BLOOMOO_HOP="$WEBDIFF_HOP")
env "${envs[@]}" "${hop[@]}" node "$js" "${args[@]}" --save "$out/save-wasm" 2> "$out/wasm.trace"; wc=$?
dl=$(wc -l < "$out/desktop.trace" | tr -d ' '); wl=$(wc -l < "$out/wasm.trace" | tr -d ' ')
dt=$(grep -acE '^(dll )?tick$' "$out/desktop.trace"); wt=$(grep -acE '^(dll )?tick$' "$out/wasm.trace")
echo "level $level: desktop $dl lines, $dt passes, exit $dc; wasm $wl lines, $wt passes, exit $wc"
[ "$dc" = 0 ] && [ "$wc" = 0 ] && [ "$dl" -gt 0 ] || { tail -3 "$out/wasm.trace" >&2; exit 2; }
if cmp -s "$out/desktop.trace" "$out/wasm.trace"; then
    echo "level $level: the same, every line"
    exit 0
fi
# cmp's first differing line, or which file ended first
c=$(cmp "$out/desktop.trace" "$out/wasm.trace" 2>&1)
case "$c" in
*EOF*) echo "level $level: length differs: $c"; n=$((dl < wl ? dl : wl)); n=$((n + 1)) ;;
*) n=${c##* line }; echo "level $level: first difference at line $n" ;;
esac
echo "  pass $(head -n "$n" "$out/desktop.trace" | grep -acE '^(dll )?tick$')"
echo "  desktop: $(sed -n "${n}p" "$out/desktop.trace" | cut -c1-200)"
echo "  wasm:    $(sed -n "${n}p" "$out/wasm.trace" | cut -c1-200)"
exit 1
