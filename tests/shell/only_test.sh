#!/bin/sh
# tools/games.sh: --only parsing, the table, the folder checks. no build
case "${1:-}" in
-h|--help)
    cat <<'EOF'
usage: tests/shell/only_test.sh
checks tools/games.sh as the build scripts read it: --only parsing, the table, the folder checks.
builds nothing. ctest runs it as build_only.

  -h, --help  this text

example:
  sh tests/shell/only_test.sh
EOF
    exit 0 ;;
esac
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
. "$ROOT/tools/games.sh"
# a build that names its folders runs this too: here the defaults are looked at
unset GAME RIKN_DIR RIKWA_DIR RIWC_DIR RIC_DIR RIU_DIR RISP_DIR
fails=0
same() {
    if [ "$2" != "$3" ]; then
        echo "FAIL $1: got '$2', wanted '$3'"
        fails=$((fails + 1))
    fi
}
only() (
    SELECTED=
    WANTED=
    for a in "$@"; do games_select "$a" || exit 1; done
    games_all
    echo "$SELECTED"
)

same "default" "$(only)" "rikn rikwa riwc ric riu risp"
same "lower" "$(only rikn)" "rikn"
# ric runs (its runs column "yes"): in the default selection, alone or with others when named
same "ric named" "$(only ric)" "ric"
same "ric with riwc" "$(only riwc,ric)" "riwc ric"
same "runs ric" "$(game_field ric runs)" "yes"
same "ric runs when named" "$(SELECTED=ric games_running)" "ric"
same "cmake ric" "$(SELECTED=ric games_cmake)" "ric"
same "pack ric alone" "$(SELECTED=ric RIC_DIR=/r PACKER=echo games_pack ric --dst d)" "--src /r --game ric --dst d --share-pixels"
# riu runs (its runs column "yes", since riu-int): in the default selection, alone or with others when named
same "riu named" "$(only riu)" "riu"
same "riu with ric" "$(only ric,riu)" "ric riu"
same "runs riu" "$(game_field riu runs)" "yes"
same "riu runs when named" "$(SELECTED=riu games_running)" "riu"
same "cmake riu" "$(SELECTED=riu games_cmake)" "riu"
same "folder riu" "$(game_field riu folder)" "RiU-piklib71"
same "exe riu" "$(game_field riu exe)" "ReksioUfo.exe"
# risp runs since risp-int: named alone it builds alone, by default it is in
same "risp named" "$(only risp)" "risp"
same "risp with riu" "$(only riu,risp)" "riu risp"
same "runs risp" "$(game_field risp runs)" "yes"
same "risp runs when named" "$(SELECTED=risp games_running)" "risp"
same "cmake risp" "$(SELECTED=risp games_cmake)" "risp"
same "folder risp" "$(game_field risp folder)" "RiSP-piklib61"
same "exe risp" "$(game_field risp exe)" "ReksioPiraci.exe"
same "upper" "$(only RIKWA)" "rikwa"
same "mixed case" "$(only RiKwA)" "rikwa"
same "both, table order" "$(only rikwa rikn)" "rikn rikwa"
same "comma" "$(only rikwa,rikn)" "rikn rikwa"
out=$(only nosuch 2>&1) && same "unknown fails" "ok" "not ok"
case $out in *"no game called nosuch"*) ;; *) same "unknown says why" "$out" "no game called nosuch" ;; esac

same "folder" "$(game_field rikwa folder)" "RiKwA-Patched"
same "exe" "$(game_field rikwa exe)" "Rex5.exe"
same "exe rikn" "$(game_field rikn exe)" "nemo.exe"
same "title" "$(game_field rikn title)" "Reksio i Kapitan Nemo"
same "data" "$(game_field rikn data)" "rikn"

T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
# paths: the variables win, then the folder next to the repository
same "env" "$(RIKWA_DIR=/x/y game_dir rikwa)" "/x/y"
same "GAME is rikn's" "$(GAME=/g game_dir rikn)" "/g"
same "RIKN_DIR before GAME" "$(GAME=/g RIKN_DIR=/h game_dir rikn)" "/h"
same "default" "$(game_dir rikwa)" "$(games_parent)/RiKwA-Patched"
same "wav.snd" "$(WAVSND=/w wav_snd_path)" "/w"

# the archive is only needed by a game that takes its sounds from it
SELECTED=rikwa
games_need_archive && same "rikwa alone needs no wav.snd" needs "does not"
SELECTED=rikn
games_need_archive || same "rikn needs wav.snd" "does not" needs
# what the packer gets for each game
SELECTED="rikn rikwa"
PACKER="echo"
same "pack rikn" "$(RIKN_DIR=/n WAVSND=/w games_pack rikn --dst d)" "--src /n --game rikn --dst d --wav-snd /w"
same "pack rikwa" "$(RIKN_DIR=/n RIKWA_DIR=/k games_pack rikwa --dst d)" "--src /k --game rikwa --dst d --match-from rikn=/n"
SELECTED=rikwa
same "pack rikwa alone" "$(RIKWA_DIR=/k games_pack rikwa --dst d)" "--src /k --game rikwa --dst d"
# riwc's sounds are compared with the earlier games' wavs (an exact share only), no archive; its img
# and ann may take an earlier game's frames
SELECTED="rikn rikwa riwc"
same "pack riwc" "$(RIKN_DIR=/n RIKWA_DIR=/k RIWC_DIR=/c games_pack riwc --dst d)" "--src /c --game riwc --dst d --match-from rikn=/n --match-from rikwa=/k --share-pixels"
SELECTED=riwc
same "pack riwc alone" "$(RIWC_DIR=/c games_pack riwc --dst d)" "--src /c --game riwc --dst d --share-pixels"
SELECTED="rikn rikwa riwc"

# all three run: the build, the names and the page's lists have riwc
same "running" "$(games_running)" "rikn rikwa riwc"
same "runs riwc" "$(game_field riwc runs)" "yes"
SELECTED=riwc
games_check_running 2>/dev/null || same "riwc alone builds" fails builds
SELECTED="rikn riwc"
games_check_running || same "riwc with rikn builds" fails builds
same "cmake rikn and riwc" "$(games_cmake)" "rikn;riwc"
same "title of two" "$(games_title)" "Reksio"
same "json rikn and riwc" "$(games_json)" '[{"id":"rikn","title":"Reksio i Kapitan Nemo","dir":"rikn","save":"/save-rikn"},{"id":"riwc","title":"Reksio i Wehikuł Czasu","dir":"riwc","save":"/save-riwc"}]'
# a row whose runs column is "no" is packed, not run: the build, the names and the page's lists leave it out
mkdir -p "$T/norun"
grep -v '^#' "$ROOT/games.tsv" | awk -F '\t' -v OFS='\t' '{ $10 = $1 == "rikn" ? "yes" : "no"; print }' > "$T/norun/games.tsv"
(
    ROOT="$T/norun"
    SELECTED="rikn rikwa riwc"
    same "running, one runs" "$(games_running)" "rikn"
    same "runs riwc, no" "$(game_field riwc runs)" "no"
    SELECTED=riwc
    games_check_running 2>/dev/null && same "a row that does not run alone does not build" builds "fails"
    SELECTED="rikn riwc"
    same "cmake without riwc" "$(games_cmake)" "rikn"
    same "title of one that runs" "$(games_title)" "Reksio i Kapitan Nemo"
    same "json without riwc" "$(games_json)" '[{"id":"rikn","title":"Reksio i Kapitan Nemo","dir":"rikn","save":"/save-rikn"}]'
    exit "$fails"
) || fails=$((fails + $?))

# the check names what is missing
mkdir -p "$T/a/dane"
SELECTED="rikn rikwa"
out=$(RIKN_DIR="$T/a" RIKWA_DIR="$T/nope" games_check_dirs 2>&1) && same "missing folder fails" ok "not ok"
case $out in *"Reksio i Kretes w Akcji: game folder not found at $T/nope"*RIKWA_DIR*) ;; *) same "missing folder says which" "$out" "..." ;; esac
case $out in *"Reksio i Kapitan Nemo"*) same "only the missing one named" "$out" "..." ;; esac
SELECTED=rikn
RIKN_DIR="$T/a" RIKWA_DIR="$T/nope" games_check_dirs 2>/dev/null || same "a game left out need not be there" "fails" "passes"

# what a game left out leaves behind goes, the rest stays; also an older layout's top level
D="$T/data"
mkdir -p "$D/rikwa/dane" "$D/rikn/dane" "$D/dane" "$D/packs" "$D/shared" "$D/launcher"
touch "$D/index.txt" "$D/rikwa/index.txt" "$D/rikn/index.txt" "$D/dane/x"
SELECTED="rikn rikwa"
games_clean "$D"
[ -f "$D/rikn/index.txt" ] && [ -f "$D/rikwa/index.txt" ] && [ -d "$D/shared" ] && [ -d "$D/launcher" ] || same "all stay" gone there
[ ! -e "$D/index.txt" ] && [ ! -e "$D/dane" ] && [ ! -e "$D/packs" ] || same "the old top level goes" there gone
SELECTED=rikwa
games_clean "$D"
[ -f "$D/rikwa/index.txt" ] || same "rikwa stays" gone there
[ ! -e "$D/rikn" ] && [ ! -e "$D/shared" ] && [ ! -e "$D/launcher" ] || same "the rest goes with one game" there gone

# names and the page's lists
SELECTED="rikn rikwa riwc"
same "title of several" "$(games_title)" "Reksio"
same "first" "$(games_first)" "rikn"
same "cmake" "$(games_cmake)" "rikn;rikwa;riwc"
same "json" "$(games_json)" '[{"id":"rikn","title":"Reksio i Kapitan Nemo","dir":"rikn","save":"/save-rikn"},{"id":"rikwa","title":"Reksio i Kretes w Akcji","dir":"rikwa","save":"/save-rikwa"},{"id":"riwc","title":"Reksio i Wehikuł Czasu","dir":"riwc","save":"/save-riwc"}]'
same "indexes" "$(games_indexes_json)" '["data/rikn/index.txt","data/rikn/manifest.txt","data/rikwa/index.txt","data/rikwa/manifest.txt","data/riwc/index.txt","data/riwc/manifest.txt","data/launcher/index.txt"]'
SELECTED=rikwa
same "title of one" "$(games_title)" "Reksio i Kretes w Akcji"

# the scripts themselves stop before anything is built
for s in build.sh buildweb.sh; do
    out=$(cd "$T" && "$ROOT/$s" --only nosuch 2>&1) && same "$s --only nosuch" ok "fails"
    case $out in *"no game called nosuch"*) ;; *) same "$s says why" "$out" "..." ;; esac
    out=$(cd "$T" && RIKWA_DIR="$T/nope" "$ROOT/$s" --only RIKWA 2>&1) && same "$s missing folder" ok "fails"
    case $out in *"game folder not found at $T/nope"*) ;; *) same "$s missing folder says why" "$out" "..." ;; esac
done

[ "$fails" = 0 ] && echo "only_test ok"
exit "$fails"
