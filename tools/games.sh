# the games of games.tsv for the build scripts: sourced, with ROOT set to the repository
#   games_select ARG      takes one --only value (any case, also a,b); SELECTED ends up in table order
#   games_all             selects every row when no --only came, but those whose runs column is
#                         "only" (built and packed only when --only names them)
#   game_field ID COLUMN  a column of a row, by the names of games.tsv's header
#   game_dir ID           where its folder is: $<ID>_DIR ($GAME too for rikn), else next to the repository
#   games_check_dirs      a clear message and false when a selected game's folder is missing
#   wav_snd_path          the sound archive: $WAVSND, else RiKN-Original's next to the repository
#   games_need_archive    false when no selected game takes its sounds from the archive
#   games_pack ID ARGS..  assetpack ($PACKER) on that game: its folder, the archive or the earlier games
#                         its wavs are compared with, then ARGS
#   games_clean DATA      what the games not selected left in a data folder goes
#   games_check_packed DATA  for --nopack: a clear message and false unless DATA holds what a pack of
#                         the selected games left (each one's index, the launcher's, no other game)
#   games_running         of SELECTED, the games the engine runs (runs column yes or only); the rest
#                         is packed only. what is built, named and listed for the page is these
SELECTED=

games_rows() { grep -v '^#' "$ROOT/games.tsv"; }
games_ids() { games_rows | cut -f1; }

game_field() {
    case $2 in
    id) c=1 ;; title) c=2 ;; short) c=3 ;; data) c=4 ;; folder) c=5 ;; exe) c=6 ;; websave) c=7 ;; sounds) c=8 ;; share) c=9 ;; runs) c=10 ;;
    *) echo "game_field: no column $2" >&2; return 1 ;;
    esac
    games_rows | awk -F '\t' -v id="$1" -v c="$c" '$1 == id { print $c }'
}

# the folder holding this repository; from a git worktree that of its main checkout
games_parent() {
    common=$(git -C "$ROOT" rev-parse --path-format=absolute --git-common-dir 2>/dev/null) || common=
    case $common in
    */.git) dirname "$(dirname "$common")" ;;
    *) dirname "$ROOT" ;;
    esac
}

games_select() {
    for want in $(printf '%s' "$1" | tr ',' ' ' | tr '[:upper:]' '[:lower:]'); do
        if ! games_ids | grep -qx "$want"; then
            echo "--only: no game called $want (there are: $(games_ids | tr '\n' ' '))" >&2
            return 1
        fi
        WANTED="$WANTED $want"
    done
    if [ -z "$WANTED" ]; then
        echo "--only: which game? (there are: $(games_ids | tr '\n' ' '))" >&2
        return 1
    fi
    SELECTED=
    for id in $(games_ids); do
        case " $WANTED " in *" $id "*) SELECTED="$SELECTED $id" ;; esac
    done
    SELECTED=${SELECTED# }
}

games_all() {
    if [ -z "$SELECTED" ]; then
        SELECTED=$(games_rows | awk -F '\t' '$10 != "only" { print $1 }' | tr '\n' ' ')
        SELECTED=${SELECTED% }
    fi
}

game_dir() {
    var=$(printf '%s_DIR' "$1" | tr '[:lower:]' '[:upper:]')
    eval "dir=\${$var:-}"
    if [ -z "$dir" ] && [ "$1" = rikn ]; then dir=${GAME:-}; fi
    if [ -z "$dir" ]; then dir="$(games_parent)/$(game_field "$1" folder)"; fi
    printf '%s\n' "$dir"
}

games_check_dirs() {
    bad=0
    for id in $SELECTED; do
        dir=$(game_dir "$id")
        if [ ! -d "$dir/dane" ]; then
            var=$(printf '%s_DIR' "$id" | tr '[:lower:]' '[:upper:]')
            echo "$(game_field "$id" title): game folder not found at $dir (expected a dane/ folder inside)." >&2
            echo "put $(game_field "$id" folder) next to the repository, or set $var=/path/to/game, or leave it out with --only." >&2
            bad=1
        fi
    done
    return $bad
}

wav_snd_path() { printf '%s\n' "${WAVSND:-$(games_parent)/RiKN-Original/wavs/wav.snd}"; }

games_need_archive() {
    for id in $SELECTED; do
        [ "$(game_field "$id" sounds)" = names ] && return 0
    done
    return 1
}

games_pack() {
    id=$1
    shift
    set -- --src "$(game_dir "$id")" --game "$id" "$@"
    if [ "$(game_field "$id" sounds)" = names ]; then
        set -- "$@" --wav-snd "$(wav_snd_path)"
    elif [ "$(game_field "$id" sounds)" = match ] || [ "$(game_field "$id" sounds)" = exact ]; then
        for other in $SELECTED; do
            [ "$other" = "$id" ] && break
            set -- "$@" --match-from "$other=$(game_dir "$other")"
        done
    fi
    [ "$(game_field "$id" share)" = pixels ] && set -- "$@" --share-pixels
    "$PACKER" "$@"
}

# leaves in a data folder only the selected games' folders, shared/ and launcher/ (those two with
# several games); earlier layouts had a game's files at the top
games_clean() {
    for f in "${1:?}"/* "${1:?}"/.[!.]*; do
        [ -e "$f" ] || continue
        name=$(basename "$f")
        keep=0
        for id in $SELECTED; do
            [ "$(game_field "$id" data)" = "$name" ] && keep=1
        done
        case $SELECTED in *' '*) case $name in shared | launcher) keep=1 ;; esac ;; esac
        [ "$keep" = 1 ] || rm -rf "${1:?}/${name:?}"
    done
}

# for --nopack: the packed output a run without it left in DATA, for exactly the selected games
games_check_packed() {
    # nothing there at all names the folder, else the first index missing
    missing=
    [ -d "$1" ] || missing=$1
    for id in $SELECTED; do
        [ -n "$missing" ] || [ -f "$1/$(game_field "$id" data)/index.txt" ] || missing="$1/$(game_field "$id" data)/index.txt"
    done
    case $(games_running) in *' '*) [ -n "$missing" ] || [ -f "$1/launcher/index.txt" ] || missing="$1/launcher/index.txt" ;; esac
    if [ -n "$missing" ]; then
        echo "packed assets missing at $missing; run without --nopack once" >&2
        return 1
    fi
    # another game's folder means the pack was made for other games: shared/ would not fit
    other=
    for id in $(games_ids); do
        case " $SELECTED " in *" $id "*) continue ;; esac
        [ -d "$1/$(game_field "$id" data)" ] && other="$other $id"
    done
    case $SELECTED in *' '*) ;; *) [ -d "$1/shared" ] && other="$other shared" ;; esac
    if [ -n "$other" ]; then
        echo "packed assets at $1 are of another game selection (also has:$other); run without --nopack once" >&2
        return 1
    fi
}

# the launcher's files, with several games that run
games_launcher() {
    case $(games_running) in *' '*) sh "$ROOT/tools/launcherpack.sh" "$1" "${LAUNCHER_IMGS:-$ROOT/launcher-imgs}" "$ROOT" ;; esac
}

# after all games are packed: what a later one named of an earlier one goes to shared/
games_share() {
    case $SELECTED in *' '*) "$PACKER" --move-shared --dst "$1" --games "$(echo "$SELECTED" | tr ' ' ,)" ;; esac
}

# the selected games the engine runs
games_running() {
    out=
    for id in $SELECTED; do
        case $(game_field "$id" runs) in yes | only) out="$out $id" ;; esac
    done
    echo "${out# }"
}

# false, with a message, when nothing selected runs: a build needs one game it can start
games_check_running() {
    [ -n "$(games_running)" ] && return 0
    echo "--only $SELECTED: none of them runs yet (games.tsv's runs column); pack it alongside a game that does" >&2
    return 1
}

# one app or page name for what is selected: the game's own, or the series'
games_title() {
    r=$(games_running)
    case $r in
    *' '*) echo "Reksio" ;;
    *) game_field "$r" title ;;
    esac
}
games_short() {
    r=$(games_running)
    case $r in
    *' '*) echo "Reksio" ;;
    *) game_field "$r" short ;;
    esac
}
games_first() { r=$(games_running); echo "${r%% *}"; }
games_cmake() { games_running | tr ' ' ';'; }

# for the page: [{"id":..,"title":..,"dir":..,"save":..},...]
games_json() {
    out=
    for id in $(games_running); do
        sub=$(game_field "$id" data)
        out="$out,{\"id\":\"$id\",\"title\":\"$(game_field "$id" title)\",\"dir\":\"$sub\",\"save\":\"$(game_field "$id" websave)\"}"
    done
    echo "[${out#,}]"
}
# for the service worker: every selected game's index and manifest, under data/
games_indexes_json() {
    out=
    for id in $(games_running); do
        sub=$(game_field "$id" data)
        out="$out,\"data/$sub/index.txt\",\"data/$sub/manifest.txt\""
    done
    case $(games_running) in *' '*) out="$out,\"data/launcher/index.txt\"" ;; esac
    echo "[${out#,}]"
}

# run by itself rather than sourced
case ${0##*/} in
games.sh)
    case "${1:-}" in
    -h|--help)
        cat <<'EOF'
usage: . tools/games.sh    (sourced, with ROOT set to the repository)
the games of games.tsv for the build scripts. run by itself it only has this text.

functions:
  games_select ARG      takes one --only value (any case, also a,b)
  games_all             selects every row when no --only came (not a row whose runs is "only")
  game_field ID COLUMN  a column of a row: id title short data folder exe websave sounds share runs
  game_dir ID           where its folder is
  games_check_dirs      a clear message and false when a selected game's folder is missing
  wav_snd_path          the sound archive
  games_need_archive    false when no selected game takes its sounds from the archive
  games_pack ID ARGS..  assetpack ($PACKER) on that game
  games_clean DATA      what the games not selected left in a data folder goes
  games_check_packed DATA  for --nopack: false with a message unless DATA holds a pack of the selected games
  games_running         of the selected games those the engine runs, the rest is packed only

  -h, --help  this text

environment:
  RIKN_DIR, RIKWA_DIR, RIWC_DIR  the game folders, <ID>_DIR for a game of games.tsv (default: next to
                       the repository)
  GAME                 RiKN's folder too, after RIKN_DIR
  WAVSND               the sound archive (default: RiKN-Original/wavs/wav.snd next to the repository)

example:
  ROOT=$(pwd); . tools/games.sh; game_dir rikwa
EOF
        exit 0 ;;
    esac ;;
esac
