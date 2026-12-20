#!/bin/sh
# a zip dropped on the mac app's window (dropzip.h): over a running game and on the launcher, its pane answered by
# enter (load) or escape (cancel) through --drop-at and --launcher-drop. usage: dropzip_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/dropzip_test.sh BLOOMOO [PACKED_DATA]
rikwa saves a state at frame 100 (--state-save). then, over the running game: that state dropped and cancelled (the
game goes on), dropped and loaded (the game starts again from it); a saves zip of rikwa cancelled (nothing written)
and imported (the folder replaced, the game starts again); all data over it (its settings and play records as the zip
has them, written again after the ending game's own write); rikn's saves zip and an old image state refused with the
save box's words. an old rikn zip with no mark (the first save box's): refused over rikwa, imported over rikn as
"RiKN saves". on the launcher: the state dropped and loaded starts rikwa from it. sdl's dummy drivers, the
saves in a folder of the test's own (--save). exits 77 (skipped) without rikwa's packed data or the launcher's files.
ctest runs it as dropzip.

  -h, --help  this text

example:
  sh tests/shell/dropzip_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
if [ ! -f "$D/launcher/index.txt" ] || [ ! -d "$D/rikwa" ]; then
    echo "no rikwa or launcher packed here, skipped"
    exit 77
fi
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
export BLOOMOO_SETTINGS="$T/settings.ini"
# a run that would write the user's application data stops instead (saveroot_test.sh)
export BLOOMOO_NOPREF=1
S="$T/save"
mkdir -p "$S/common/save"
printf 'old' > "$S/common/save/old.dta"
run() {
    out=$1
    shift
    "$BIN" --data "$D" --save "$S" "$@" 2>"$T/log-$out" >/dev/null || { echo "the run $out failed"; tail -20 "$T/log-$out"; exit 1; }
}
has() { grep -q "$2" "$T/log-$1" || { echo "$1: no line $2"; grep -v '^video: ' "$T/log-$1" | tail -20; exit 1; }; }
hasnt() { if grep -q "$2" "$T/log-$1"; then echo "$1: a line $2"; grep -v '^video: ' "$T/log-$1" | tail -20; exit 1; fi; }
run save --game rikwa --frames 120 --state-save "$T/st.zip" --at-frame 100
has save '^state: saved at frame 100'
python3 -I - "$T" <<'EOF2'
import sys, zipfile
d = sys.argv[1]
for name, mark, files in (('rikwa.zip', 'rikwa', {'common/save/slot9.dta': 'dropped'}), ('rikn.zip', 'rikn', {'common/save/slot9.dta': 'rikn'})):
    with zipfile.ZipFile(d + '/' + name, 'w') as z:
        for k, v in files.items():
            z.writestr(k, v)
        z.writestr('.bloomoo-game', mark)
# an old rikn zip as the web's first save box made it: the save folder whole, no mark (made-up bytes)
with zipfile.ZipFile(d + '/old-rikn.zip', 'w') as z:
    z.writestr('nemo.ini', '[MAIN]\r\n')
    z.writestr('common/save/global_info.dta', 'old rikn')
    z.writestr('common/save/slot1FREE.dta', 'old slot')
# all data: rikwa's saves, the settings and a play record
with zipfile.ZipFile(d + '/all.zip', 'w') as z:
    z.writestr('.bloomoo-game', 'all')
    z.writestr('bloomoo-data.json', '{"format":"bloomoo-data","version":1,"games":["rikwa"]}')
    z.writestr('settings.ini', 'aliasing=2\n')
    z.writestr('stats.ini', 'played.rikwa=4242\n')
    z.writestr('saves/rikwa/common/save/slot7.dta', 'all')
# rikwa's saves with its play record (a game's zip carries the game's play time)
with zipfile.ZipFile(d + '/rikwa-play.zip', 'w') as z:
    z.writestr('common/save/slot5.dta', 'played')
    z.writestr('.bloomoo-game', 'rikwa')
    z.writestr('.bloomoo-play', 'played=777\nlastPlayed=1762950000\n')
with zipfile.ZipFile(d + '/image.zip', 'w') as z:
    z.writestr('state.json', '{"game":"rikwa","sp":1,"data":2,"size":1}')
    z.writestr('memory.bin', 'x')
EOF2

# the state, cancelled: the game goes on, nothing loaded
run stno --game rikwa --frames 120 --drop-at 60 "$T/st.zip" no
has stno '^drop: load this state?$'
hasnt stno '^state: dropped'
hasnt stno '^state: loaded'
# loaded: the game starts again from it
run styes --game rikwa --frames 200 --drop-at 60 "$T/st.zip" yes
has styes '^state: dropped, the game starts again from it$'
has styes '^restart: rikwa starts again$'
has styes '^state: loaded at frame 100 '
# rikwa's saves, cancelled: nothing written
run svno --game rikwa --frames 120 --drop-at 60 "$T/rikwa.zip" no
has svno "^drop: replace rikwa's saves?$"
hasnt svno '^load save:'
[ -f "$S/common/save/old.dta" ] || { echo "the old save went at a cancel"; exit 1; }
# imported: the folder replaced, the game starts again
run svyes --game rikwa --frames 200 --drop-at 60 "$T/rikwa.zip" yes
has svyes '^load save: 1 files, the game starts again$'
has svyes '^restart: rikwa starts again$'
[ -f "$S/common/save/old.dta" ] && { echo "the old save is still there"; exit 1; }
[ "$(cat "$S/common/save/slot9.dta" 2>/dev/null)" = "dropped" ] || { echo "the dropped save is not there"; find "$S" -type f; exit 1; }
# another game's saves, an old image state: the refusal, nothing written, a "yes" only closes the pane
run svother --game rikwa --frames 120 --drop-at 60 "$T/rikn.zip" yes
has svother "^drop: replace rikn's saves?: that is a save of another game.$"
hasnt svother '^load save:'
run image --game rikwa --frames 120 --drop-at 60 "$T/image.zip" yes
has image '^drop: save state: this state is from an older build and cannot be loaded$'
[ "$(cat "$S/common/save/slot9.dta" 2>/dev/null)" = "dropped" ] || { echo "a refused zip wrote something"; exit 1; }
# an old rikn zip with no mark: over rikwa the refusal; over rikn "RiKN saves", imported, the game starts again
run oldother --game rikwa --frames 120 --drop-at 60 "$T/old-rikn.zip" yes
has oldother "^drop: replace RiKN's saves?: that is a save of another game.$"
hasnt oldother '^load save:'
if [ -d "$D/rikn" ]; then
    R="$T/rikn-save"
    mkdir -p "$R/common/save"
    printf 'x' > "$R/common/save/slot0.dta"
    "$BIN" --data "$D" --save "$R" --game rikn --frames 200 --drop-at 60 "$T/old-rikn.zip" yes 2>"$T/log-oldrikn" >/dev/null || { echo "the run oldrikn failed"; tail -20 "$T/log-oldrikn"; exit 1; }
    has oldrikn "^drop: replace RiKN's saves?$"
    has oldrikn '^load save: 3 files, the game starts again$'
    [ -f "$R/common/save/slot0.dta" ] && { echo "rikn's old slot is still there"; exit 1; }
    [ "$(cat "$R/common/save/slot1FREE.dta" 2>/dev/null)" = "old slot" ] || { echo "the old rikn zip's slot is not there"; find "$R" -type f; exit 1; }
fi
# all data over the running game, its play clock on (BLOOMOO_PLAYCLOCK): the game's way out adds the time since its
# last write (playtime.cpp ~PlayClock), and the loaded settings go in again after it, so the play record is the zip's
# plus only what the game after the restart wrote
BLOOMOO_PLAYCLOCK=1 run all --game rikwa --frames 250 --drop-at 240 "$T/all.zip" yes
has all '^drop: load all data?$'
has all '^load all data: the settings written again after the game$'
has all '^restart: rikwa starts again$'
[ "$(cat "$S/common/save/slot7.dta" 2>/dev/null)" = "all" ] || { echo "all data's save is not there"; find "$S" -type f; exit 1; }
after=$(sed -n '/^load all data: the settings written again/,$p' "$T/log-all" | sed -n 's/^play: rikwa +\([0-9]*\) s$/\1/p' | awk '{n += $1} END {print n + 0}')
played=$(sed -n 's/^played\.rikwa=//p' "$BLOOMOO_SETTINGS")
[ "$played" = "$((4242 + after))" ] || { echo "the play record is $played, not 4242 + $after"; grep '^play:\|^load all' "$T/log-all"; exit 1; }
# a game's saves zip with its play record over the running game, its play clock on: dropped (the pane's import) and
# loaded by the box's "load save" (--load-save-at). the zip's play time goes in after the game's own way out, so the
# record is the zip's plus only what the game after the restart wrote; the folder is the zip's (no .bloomoo-play in it)
for how in drop box; do
    if [ "$how" = drop ]; then
        BLOOMOO_PLAYCLOCK=1 run play$how --game rikwa --frames 250 --drop-at 240 "$T/rikwa-play.zip" yes
    else
        BLOOMOO_PLAYCLOCK=1 run play$how --game rikwa --frames 250 --load-save-at 240 "$T/rikwa-play.zip"
    fi
    has play$how "^load save: rikwa's play time 777s from the zip$"
    has play$how '^restart: rikwa starts again$'
    [ "$(cat "$S/common/save/slot5.dta" 2>/dev/null)" = "played" ] || { echo "$how: the zip's save is not there"; find "$S" -type f; exit 1; }
    [ -f "$S/.bloomoo-play" ] && { echo "$how: the play record went into the save folder"; exit 1; }
    after=$(sed -n "/^load save: rikwa's play time/,\$p" "$T/log-play$how" | sed -n 's/^play: rikwa +\([0-9]*\) s$/\1/p' | awk '{n += $1} END {print n + 0}')
    before=$(sed -n "1,/^load save: rikwa's play time/p" "$T/log-play$how" | grep -c '^play: rikwa +')
    played=$(sed -n 's/^played\.rikwa=//p' "$BLOOMOO_SETTINGS")
    [ "$played" = "$((777 + after))" ] || { echo "$how: the play record is $played, not 777 + $after"; grep "^play:\|^load save" "$T/log-play$how"; exit 1; }
    [ "$before" -gt 0 ] || { echo "$how: the game before the load wrote no play time (the check proves nothing)"; grep "^play:\|^load save" "$T/log-play$how"; exit 1; }
done
# a zip without one leaves the play time as it is (the record grows by what the runs add)
was=$(sed -n 's/^played\.rikwa=//p' "$BLOOMOO_SETTINGS")
BLOOMOO_PLAYCLOCK=1 run noplay --game rikwa --frames 250 --load-save-at 240 "$T/rikwa.zip"
hasnt noplay "^load save: rikwa's play time"
added=$(sed -n 's/^play: rikwa +\([0-9]*\) s$/\1/p' "$T/log-noplay" | awk '{n += $1} END {print n + 0}')
played=$(sed -n 's/^played\.rikwa=//p' "$BLOOMOO_SETTINGS")
[ "$played" = "$((was + added))" ] || { echo "no play record: $played, not $was + $added"; exit 1; }
# a game's saves zip with its state slots: three of rikwa's own states under their saved times,
# dropped over the running game: written after the game ends, the slot folder then the zip's three, its other files
# kept; a zip of before leaves the slots. the zip's size with three real states said
ST="$T/states-rikwa"
mkdir -p "$ST"
cp "$T/st.zip" "$ST/7.zip"
printf 'kept' > "$ST/notes.txt"
python3 -I - "$T" <<'EOF2'
import sys, zipfile
d = sys.argv[1]
st = open(d + '/st.zip', 'rb').read()
with zipfile.ZipFile(d + '/rikwa-states.zip', 'w', zipfile.ZIP_DEFLATED) as z:
    z.writestr('common/save/slot4.dta', 'with states')
    z.writestr('.bloomoo-game', 'rikwa')
    z.writestr('.bloomoo-states/', '')
    for n in ('2026-01-02_03-04-05.zip', '2026-01-02_03-04-05_2.zip', '2026-01-03_00-00-00.zip'):
        z.writestr(n and '.bloomoo-states/' + n, st)
EOF2
echo "a saves zip with 3 states: $(wc -c < "$T/rikwa-states.zip" | tr -d ' ') bytes (each state $(wc -c < "$T/st.zip" | tr -d ' '))"
run states --game rikwa --frames 250 --drop-at 120 "$T/rikwa-states.zip" yes
has states "^drop: replace rikwa's saves?$"
has states '^load save: loaded 1 file, 3 states$'
has states '^load save: 3 states from the zip$'
has states '^restart: rikwa starts again$'
[ "$(cd "$ST" && ls *.zip | sort | tr '\n' ' ')" = "2026-01-02_03-04-05.zip 2026-01-02_03-04-05_2.zip 2026-01-03_00-00-00.zip " ] ||
    { echo "the slots are not the zip's"; ls "$ST"; exit 1; }
[ "$(cat "$ST/notes.txt")" = "kept" ] || { echo "the slot folder's other file went"; exit 1; }
cmp -s "$ST/2026-01-03_00-00-00.zip" "$T/st.zip" || { echo "a slot is not the zip's bytes"; exit 1; }
run nostates --game rikwa --frames 200 --drop-at 60 "$T/rikwa.zip" yes
hasnt nostates '^load save: .* states from the zip$'
[ "$(cd "$ST" && ls *.zip | wc -l | tr -d ' ')" = 3 ] || { echo "a zip of before changed the slots"; ls "$ST"; exit 1; }
# the box's own "load save" (--load-save-at): the same pane as the drop, then "saves replaced"
run boxload --game rikwa --frames 250 --load-save-at 120 "$T/rikwa-states.zip"
has boxload "^drop: replace rikwa's saves?$"
has boxload '^load save: loaded 1 file, 3 states$'
# the launcher: the state dropped and loaded starts rikwa from it
run launcher --frames 60 --launcher-drop "$T/st.zip" yes
has launcher '^drop: start from this state?$'
has launcher '^state: loaded at frame 100 '
# its load pressed by enter: the click sound, no hover (the row was hovered as the pane opened)
has launcher '^launcher: sounds hover 0 click 1$'
echo "dropzip ok"
