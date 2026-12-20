# what build-windows.sh and build-linux.sh share: sourced, with ROOT set to the repository and tools/games.sh
# sourced before it. run by build-linux.sh on debian 11 and by build-windows.sh
#   desktop_args "$@"        the flags of build.sh that both take (--only, --notest, --nopack, --zip, --arch);
#                            what it does not know is left in REST, one argument a line
#   desktop_jobs             the cpu count, or JOBS
#   desktop_host_tools DIR   assetpack and mkicons that run here: PACKER and MKICONS, built in DIR when it has none
#   desktop_pack DATA        the selected games packed into DATA, as build.sh packs them (the caches are shared)
#   desktop_stage OUT BIN NAME DATA   the folder that ships: BIN as OUT/NAME, DATA as OUT/data
#   desktop_zip OUT ZIP      OUT's folder as ZIP (its name is the zip's top folder)

desktop_args() {
    REST=
    while [ $# -gt 0 ]; do
        case $1 in
        --only)
            [ $# -gt 1 ] || { echo "--only: which game?" >&2; return 1; }
            games_select "$2" || return 1
            shift
            ;;
        --only=*) games_select "${1#--only=}" || return 1 ;;
        --notest|--no-tests) SKIP_TESTS=1 ;;
        --nopack|--no-pack) NOPACK=1 ;;
        --zip) ZIP=1 ;;
        --arch)
            [ $# -gt 1 ] || { echo "--arch: which one?" >&2; return 1; }
            ARCH=$2
            shift
            ;;
        --arch=*) ARCH=${1#--arch=} ;;
        *) REST="$REST$1
" ;;
        esac
        shift
    done
}

desktop_jobs() { [ -z "${JOBS:-}" ] || { echo "$JOBS"; return; }; sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 8; }

desktop_host_tools() {
    PACKER="$1/assetpack"
    MKICONS="$1/mkicons"
    if [ ! -x "$PACKER" ] || [ ! -x "$MKICONS" ]; then
        # this machine's own compiler and libraries, the two tools only
        cmake -S "$ROOT" -B "$1" -DCMAKE_BUILD_TYPE=Release -DBLOOMOO_TESTS=OFF || return 1
        cmake --build "$1" -j "$(desktop_jobs)" --target assetpack mkicons || return 1
    fi
}

desktop_pack() {
    WAVSND=$(wav_snd_path)
    if games_need_archive && [ ! -f "$WAVSND" ]; then
        echo "sound archive not found at $WAVSND." >&2
        echo "put RiKN-Original next to the repository or set WAVSND=/path/to/wav.snd" >&2
        return 1
    fi
    mkdir -p "$1"
    games_clean "$1"
    for pid in $SELECTED; do
        games_pack "$pid" --dst "$1" --jobs "$(desktop_jobs)" --webp-cache "$ROOT/build/webpcache" --audio-cache "$ROOT/build/audiocache" || return 1
    done
    games_share "$1" && games_launcher "$1" || return 1
    # finder / explorer leftovers stay out of what ships
    find "$1" \( -name .DS_Store -o -name '._*' -o -iname Thumbs.db -o -iname desktop.ini \) -type f -delete
}

desktop_stage() {
    rm -rf "${1:?}"
    mkdir -p "$1"
    cp -f "$2" "$1/$3"
    # apfs clones where the disk has them, hard links on linux, else a copy
    cp -cR "$4" "$1/data" 2>/dev/null || cp -al "$4" "$1/data" 2>/dev/null || cp -R "$4" "$1/data"
}

desktop_zip() {
    rm -f "$2"
    (cd "$(dirname "$1")" && zip -q -r -X "$2" "$(basename "$1")")
    echo "made $2"
}

# run by itself rather than sourced
case ${0##*/} in
desktopbuild.sh)
    cat <<'TEXT'
usage: . tools/desktopbuild.sh    (sourced, with ROOT set and tools/games.sh sourced first)
what build-windows.sh and build-linux.sh share: the flags, the pack step, the folder that ships and
its zip. run by itself it only has this text.

functions:
  desktop_args "$@"                 --only, --notest, --nopack, --zip, --arch; the rest in REST
  desktop_jobs                      the cpu count, or JOBS
  desktop_host_tools DIR            assetpack and mkicons that run on this machine
  desktop_pack DATA                 the selected games packed into DATA
  desktop_stage OUT BIN NAME DATA   the folder that ships
  desktop_zip OUT ZIP               that folder as a zip

example:
  ROOT=$(pwd); . tools/games.sh; . tools/desktopbuild.sh; desktop_args --only rikwa --zip
TEXT
    ;;
esac
