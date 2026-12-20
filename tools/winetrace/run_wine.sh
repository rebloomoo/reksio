#!/bin/bash
# run_wine.sh GAMECOPY SECONDS OUT [exe args]
# runs nemo.exe or Rex5.exe, whichever the folder has, from a writable copy of the game folder (never the original) with the traced
# dll from patch_dll.py, and writes the trace lines to OUT. a prefix of its own is made in
# GAMECOPY/../wpfx. wine's own ddraw, never cnc-ddraw: the game windowed by its own -window switch
# (CCommandLine6::parse's "window" token, isWindowMode), wined3d drawing through gdi
case "${1:-}" in
-h|--help)
    cat <<'EOF'
usage: tools/winetrace/run_wine.sh GAMECOPY SECONDS OUT [nemo args]
runs nemo.exe under wine from a writable copy of the game folder (never the original) with the
traced dll from patch_dll.py for SECONDS, and writes the trace lines to OUT (wine's raw output to
OUT.raw). the wine prefix is GAMECOPY/../wpfx. wine's own ddraw (a copy with cnc-ddraw's ddraw.dll is refused), the game
windowed by its own -window switch, wined3d's gdi renderer; and the game's own msvcr80, msvcp80
and msvcm80 are forced: wine's builtin crt would not be the original's maths.

  -h, --help  this text

environment (each is off when empty):
  WINETRACE_EVENTS       the --events string replayed through the dll's input (default none)
  WINETRACE_BASESCENE    the scene the replay's clock starts on (patch_dll.py --base-scene, default 0)
  WINETRACE_HOSTINPUT    leave the real mouse and keys in, no replay
  WINETRACE_VCLOCK       the dll's clocks run on passes, 60 a second (--virtual-clock)
  WINETRACE_FAST         with WINETRACE_VCLOCK: no real time wait, a virtual DirectSound and
                         the music timer on the pass clock (no audio driver, WINETRACE_SOUND
                         is left out), input polled by
                         the pass (--fast); with
                         WINETRACE_ENDPASSES the dll stops itself there (--end-passes)
  WINETRACE_FIXEDRANDOM  srand(0) and no counter half (--fixed-random)
  WINETRACE_RAND         a line for every rand() (--trace-rand)
  WINETRACE_INPUT        a line for input polls (--trace-input)
  WINETRACE_ONLY         only these line keys, a comma list with tick in it (--only of
                         patch_dll.py and patch_probe.py); unset: everything
  WINETRACE_SOUND        sound through coreaudio; a trace past START needs it
  WINETRACE_PROBE_NEWTON, WINETRACE_PROBE_INERTIA  patch_probe.py specs
  WINETRACE_DLLS         more for WINEDLLOVERRIDES
  WINETRACE_DEBUG        more for WINEDEBUG
  WINETRACE_ENDGLOB      stop early once a file in the game folder matches
  WINETRACE_ENDPASSES    stop early once the trace has this many passes (pixeldiff.py's run length)

example:
  WINETRACE_SOUND=1 tools/winetrace/run_wine.sh ../copy/game 30 /tmp/run.trace -window
EOF
    exit 0 ;;
esac
set -e
game=$1; secs=$2; out=$3; shift 3
here=$(cd "$(dirname "$0")" && pwd)
pfx=$(cd "$game/.." && pwd)/wpfx
exe=nemo.exe; [ -f "$game/Rex5.exe" ] && exe=Rex5.exe
[ -f "$game/$exe" ] || { echo "not a game folder: $game"; exit 1; }
# the no-cd patched dll is the one that runs; keep it once and trace a copy of it
[ -f "$game/bloomoodll.dll.nocd" ] || cp "$game/bloomoodll.dll" "$game/bloomoodll.dll.nocd"
# WINETRACE_EVENTS: the same --events string the rewrite takes, replayed through the dll's
# DirectInput reads (patch_dll.py --events). always on, empty is no input at all: the host's
# mouse and keys never reach the game. WINETRACE_HOSTINPUT=1 leaves the real devices in
# WINETRACE_VCLOCK=1: the dll's clocks run on passes, 60 a second (patch_dll.py
# --virtual-clock); WINETRACE_FIXEDRANDOM=1: srand(0) and no counter half (--fixed-random, the
# rewrite's BLOOMOO_FIXEDRANDOM=1); WINETRACE_RAND=1: a line for every rand() (--trace-rand)
extra=()
[ -n "$WINETRACE_VCLOCK" ] && extra+=(--virtual-clock)
[ -n "$WINETRACE_FAST" ] && extra+=(--fast)
# fast: the dll itself stops after WINETRACE_ENDPASSES passes, on the same line every run
[ -n "$WINETRACE_FAST" ] && [ -n "$WINETRACE_ENDPASSES" ] && extra+=(--end-passes "$WINETRACE_ENDPASSES")
[ -n "$WINETRACE_FIXEDRANDOM" ] && extra+=(--fixed-random)
[ -n "$WINETRACE_RAND" ] && extra+=(--trace-rand)
[ -n "$WINETRACE_INPUT" ] && extra+=(--trace-input)
[ -n "$WINETRACE_APOS" ] && extra+=(--trace-apos)
# WINETRACE_ONLY: a comma list of line keys, the dll's hooks and the probes left out of it are not
# put in (patch_dll.py and patch_probe.py --only); unset is the full trace
only=(); [ -n "$WINETRACE_ONLY" ] && only=(--only "$WINETRACE_ONLY")
extra+=("${only[@]}")
if [ -n "$WINETRACE_HOSTINPUT" ]; then
  python3 -I "$here/patch_dll.py" "$game/bloomoodll.dll.nocd" "$game/bloomoodll.dll" "${extra[@]}"
else
  python3 -I "$here/patch_dll.py" "$game/bloomoodll.dll.nocd" "$game/bloomoodll.dll" --events "${WINETRACE_EVENTS:-}" --base-scene "${WINETRACE_BASESCENE:-0}" "${extra[@]}"
fi
# Inertia.dll keeps its own clock: the same pass clock for it too
if [ -n "$WINETRACE_VCLOCK" ] && [ -f "$game/Inertia.dll" ]; then
  [ -f "$game/Inertia.dll.orig" ] || cp "$game/Inertia.dll" "$game/Inertia.dll.orig"
  python3 -I "$here/patch_inertia.py" "$game/Inertia.dll.orig" "$game/Inertia.dll" "$game/bloomoodll.dll"
fi
# WINETRACE_PROBE_NEWTON, WINETRACE_PROBE_INERTIA: spec files for patch_probe.py, lines of raw memory
if [ -n "$WINETRACE_PROBE_INERTIA" ]; then
  python3 -I "$here/patch_probe.py" "$game/Inertia.dll" "$game/Inertia.dll" "$game/bloomoodll.dll" "$WINETRACE_PROBE_INERTIA" "${only[@]}"
fi
if [ -f "$game/Newton.dll" ]; then
  [ -f "$game/Newton.dll.orig" ] || cp "$game/Newton.dll" "$game/Newton.dll.orig"
  cp "$game/Newton.dll.orig" "$game/Newton.dll"
  if [ -n "$WINETRACE_PROBE_NEWTON" ]; then
    python3 -I "$here/patch_probe.py" "$game/Newton.dll.orig" "$game/Newton.dll" "$game/bloomoodll.dll" "$WINETRACE_PROBE_NEWTON" "${only[@]}"
  fi
fi
# the exe's manifest asks for Microsoft.VC80.CRT, so its activation context resolves msvcr80 to the
# prefix's winsxs, where wine keeps a builtin. with msvcr80=n that file is refused and the game dies
# on load. this prefix is a scratch one: the game's own files go there, the same bytes
for sxs in "$pfx"/drive_c/windows/winsxs/x86_microsoft.vc80.crt_*; do
  [ -d "$sxs" ] || continue
  for f in msvcr80 msvcp80 msvcm80; do
    [ -f "$game/$f.dll" ] && cp "$game/$f.dll" "$sxs/$f.dll"
  done
done
cd "$game"
# never cnc-ddraw: its ddraw.dll in the copy would be loaded before wine's own
if [ -f ddraw.dll ]; then echo "run_wine.sh: $game has a ddraw.dll (cnc-ddraw): take it out of the copy" >&2; exit 1; fi
# wined3d draws through gdi, with no render thread: the opengl one takes and frees a 0x410000 block (a 4 mb buffer)
# while the main thread loads the first scene, and where the main thread's next reservations land then depends on
# which came first, and later on newton's heap with it (the bodies' addresses in the phy lines)
WINEPREFIX=$pfx wine reg add 'HKCU\Software\Wine\Direct3D' /v renderer /t REG_SZ /d gdi /f > /dev/null 2>&1
# no sound by default: an empty Audio driver list. the game then stops on its first pass in
# CUTSCENKI (it never gets past its sound start), so traces past START need WINETRACE_SOUND=1
# (coreaudio). dsound=d is no way out: bloomoodll.dll imports DSOUND.dll and does not load
# fast mode's DirectSound is virtual (patch_dll.py emit_dsound): no driver, nothing mixed
if [ -n "$WINETRACE_SOUND" ] && [ -z "$WINETRACE_FAST" ]; then audio=coreaudio; else audio=""; fi
WINEPREFIX=$pfx wine reg add 'HKCU\Software\Wine\Drivers' /v Audio /t REG_SZ /d "$audio" /f > /dev/null 2>&1
# the manifest sends msvcr80 to the prefix's winsxs folder, where wine keeps a stub of its builtin: =n alone then
# fails to load, so the stub is replaced by the game's own
for d in "$pfx"/drive_c/windows/winsxs/x86_microsoft.vc80.crt_*; do
  [ -d "$d" ] || continue
  for f in msvcr80 msvcp80 msvcm80; do [ -f "$game/$f.dll" ] && cp "$game/$f.dll" "$d/$f.dll"; done
done
# -window: the game's own windowed mode (BlooMooDLL CCommandLine6::parse, "window" after "-" or "/"); full screen,
# wine's ddraw cannot set 800x600 at 16 or 15 bits on this mac and the exe dies with no CApplication
WINEPREFIX=$pfx WINEDLLOVERRIDES="ddraw=b;msvcr80=n;msvcp80=n;msvcm80=n;${WINETRACE_DLLS:-}" WINEDEBUG=-all,+debugstr,+loaddll${WINETRACE_DEBUG:+,$WINETRACE_DEBUG} wine "$exe" -window "$@" 2> "$out.raw" &
pid=$!
# the whole time, or until the game exits by itself
end=$((SECONDS + secs))
passes=0; seen=0
while [ $SECONDS -lt $end ] && kill -0 $pid 2>/dev/null; do
  [ -n "$WINETRACE_ENDGLOB" ] && compgen -G "$WINETRACE_ENDGLOB" > /dev/null && break
  if [ -n "$WINETRACE_ENDPASSES" ]; then
    # only what the last look did not count: the file gets large. a line cut in two by the read counts
    # on neither side, one pass short at worst
    size=$(wc -c < "$out.raw")
    if [ "$size" -gt "$seen" ]; then
      passes=$((passes + $(tail -c +$((seen + 1)) "$out.raw" | head -c $((size - seen)) | grep -ac '"tick"$' || true)))
      seen=$size
    fi
    [ "$passes" -ge "$WINETRACE_ENDPASSES" ] && break
  fi
  sleep 1
done
[ -z "$WINETRACE_ENDPASSES" ] || echo "wine ended at $passes passes of $WINETRACE_ENDPASSES after ${SECONDS} s"
WINEPREFIX=$pfx wineserver -k || true
wait $pid 2>/dev/null || true
grep -q 'BlooMooDLL.dll" at 10000000' "$out.raw" || echo "warning: the dll did not load at 0x10000000, the trace is not valid"
grep -qi 'msvcr80.dll" at [0-9A-Fa-f]*: native' "$out.raw" || echo "warning: msvcr80 did not load native, the trace is not valid"
python3 -I "$here/debugstr.py" "$out.raw" "$out"
wc -l "$out"
