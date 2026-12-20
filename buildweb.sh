#!/bin/sh
# builds the wasm runner into build/web/dist with streamed assets
# --help has the flags and the variables
usage() {
    cat <<'EOF'
usage: ./buildweb.sh [--only GAME] [--notest] [--nopack] [--serve [port]] [--https] [--debug]
builds the wasm runner into build/web/dist with streamed assets, after the web tests (ctest -L web,
on the host build). -h or --help anywhere does only this.

  --only GAME     only that game of games.tsv (any case; also a,b or several --only): rikn, rikwa,
                  riwc.
                  compiled and packed; all of them by default, the page then starts with a launcher
  --notest        no web tests; also --no-tests. assetpack still checks its shared sounds
  --nopack        compiles, but packs nothing: no assetpack, webp, ogg, cnv, zcache, shared/,
                  launcher or index brotli step; build/web/dist/data stays as the last run without it
                  left it. it fails when that is missing or of other games (also --no-pack)
  --serve [port]  after the build, serve build/web/dist with tools/serve.py on that port (default 8080)
  --https         serve over https with a local certificate (phones on the lan need it for the
                  threaded build: browsers only allow it on secure, isolated pages)
  --debug         the scripts and wasm are asked for by content hash (?v=hash on each url, the page
                  itself always fresh): a rebuild always gets through, the service worker keeps
                  what is unchanged, without one they are fetched every load; the dist also has
                  stackprobe.html, which measures this browser's stack, and
                  haptictest.html, which tries the ways to make a phone tick
  -h, --help      this text

environment:
  RIKN_DIR, RIKWA_DIR, RIWC_DIR  the game folders (default: next to the repository); GAME is RIKN_DIR too
  WAVSND               the sound archive (default: RiKN-Original/wavs/wav.snd next to the repository)
  SKIP_TESTS=1         the same as --notest
  TITLE, SHORT         the installed app's name and short name (default: from games.tsv)
  EMSDK_PYTHON         the python 3.10 or newer for emscripten (default: the first found)

examples:
  ./buildweb.sh --serve
  ./buildweb.sh --only rikn --notest --serve 8080 --https
  ./buildweb.sh --debug
  ./buildweb.sh --nopack --notest --debug
EOF
}
for a in "$@"; do
    case $a in -h|--help) usage; exit 0 ;; esac
done
set -e
cd "$(dirname "$0")"
# emscripten needs python 3.10 or newer; macos's own python3 (xcode) is 3.9 and can come first
# on the path, so take the first new enough one unless EMSDK_PYTHON already says which
if [ -z "$EMSDK_PYTHON" ]; then
    for p in $(which -a python3 python3.13 python3.12 python3.11 python3.10 2>/dev/null) /opt/homebrew/bin/python3 /usr/local/bin/python3; do
        if [ -x "$p" ] && "$p" -c 'import sys; sys.exit(sys.version_info < (3, 10))' 2>/dev/null; then
            export EMSDK_PYTHON="$p"
            break
        fi
    done
fi
ROOT=$(pwd)
. tools/games.sh
SERVE=
DEBUG=0
HTTPS=
while [ $# -gt 0 ]; do
    case "$1" in
    --serve)
        SERVE=8080
        case "$2" in ''|-*) ;; *) SERVE=$2; shift ;; esac ;;
    --https) HTTPS=--https ;;
    --debug) DEBUG=1 ;;
    --only)
        [ -n "$2" ] || { echo "--only: which game?" >&2; exit 1; }
        games_select "$2"
        shift ;;
    --only=*) games_select "${1#--only=}" ;;
    --notest|--no-tests) SKIP_TESTS=1 ;;
    --nopack|--no-pack) NOPACK=1 ;;
    --static|--dynamic) echo "$1: gone, build/web/dist is for a host that only serves files (HOSTING.txt)" >&2; exit 1 ;;
    *) echo "unknown option: $1 (see --help)" >&2; exit 1 ;;
    esac
    shift
done
games_all
games_check_dirs
games_check_running
# the installed app's name (home screen, task switcher)
TITLE=${TITLE:-"$(games_title)"}
SHORT=${SHORT:-"$(games_short)"}
# the tab's title: the launcher's with the version (the VERSION.txt file, or BLOOMOO_VERSION as cmake takes it) when
# the build has several games, else the game's; a game picked sets its own (web/index.html)
case $(games_running) in
*' '*) PAGETITLE="rebloomoo v${BLOOMOO_VERSION:-$(cat "$ROOT/VERSION.txt")}" ;;
*) PAGETITLE=$TITLE ;;
esac
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 8)}
# with --nopack the last pack is used as it is: before compiling, say when there is none
if [ "${NOPACK:-0}" = 1 ]; then
    games_check_packed "$ROOT/build/web/dist/data"
fi

if ! command -v emcmake >/dev/null 2>&1; then
    if [ -f "$ROOT/../emsdk/emsdk_env.sh" ]; then . "$ROOT/../emsdk/emsdk_env.sh" >/dev/null; fi
fi

# host tools first, the packer runs natively
cmake -S . -B build/mac -DCMAKE_BUILD_TYPE=Release -DBLOOMOO_GAMES="$(games_cmake)"
cmake --build build/mac -j "$JOBS" --target assetpack mkicons
# the web tests need node or python only, nothing built
if [ "${SKIP_TESTS:-0}" != 1 ]; then
    ctest --test-dir build/mac -L web --output-on-failure -j "$JOBS"
fi

# two builds: worker threads for cross-origin isolated pages, and a single thread fallback
emcmake cmake -S . -B build/web -DCMAKE_BUILD_TYPE=Release -DBLOOMOO_WEB_THREADS=OFF -DBLOOMOO_GAMES="$(games_cmake)"
cmake --build build/web -j "$JOBS"
emcmake cmake -S . -B build/web-mt -DCMAKE_BUILD_TYPE=Release -DBLOOMOO_WEB_THREADS=ON -DBLOOMOO_GAMES="$(games_cmake)"
cmake --build build/web-mt -j "$JOBS"
# webkit's omg tier and the run switches' size (tests/web/omgsize_test.js)
node tests/web/omgsize_test.js build/web/game.wasm build/web/game.js.symbols
node tests/web/omgsize_test.js build/web-mt/game-mt.wasm build/web-mt/game-mt.js.symbols

DIST="$ROOT/build/web/dist"
mkdir -p "$DIST"
# the page, its scripts and the wasm are made here first and moved into the dist in one go at the end,
# each file by a rename: a page served from the dist while it is rebuilt (./buildweb.sh --serve elsewhere)
# never gets a half written file, or a new game.js with the old wasm
STAGE="$ROOT/build/web/shell-next"
rm -rf "$STAGE"
mkdir -p "$STAGE"
rm -f "$DIST"/*.symbols "$DIST"/stackprobe.* "$DIST"/haptictest.html
# loading.js is in the page now
rm -f "$DIST"/loading.js "$DIST"/loading.js.br "$DIST"/loading.js.gz
cp build/web/game.js build/web/game.wasm build/web-mt/game-mt.js build/web-mt/game-mt.wasm "$STAGE/"
cp web/_headers web/HOSTING.txt web/inflate.js web/bundle.js web/saves.js web/joystick.js web/tilemenu.js web/disc.js web/cachesize.js web/audioout.js web/launcher.js web/savemigrate.js web/savequeue.js web/noswipe.js web/raceghost.js "$STAGE/"
# app icons from the first game's exe, the page and manifest with the title filled in
FIRST=$(games_first)
build/mac/mkicons "$(game_dir "$FIRST")/$(game_field "$FIRST" exe)" "$STAGE"
python3 tools/blacksplash.py "$STAGE"
GAMES_JSON=$(games_json)
INDEXES_JSON=$(games_indexes_json)
BUILT=$(date +%m%d.%H%M)
fill() { sed -e "s|@BUILT@|$BUILT|g" -e "s|@TITLE@|$TITLE|g" -e "s|@PAGETITLE@|$PAGETITLE|g" -e "s|@SHORT@|$SHORT|g" -e "s|@VERSION@|$2|g" -e "s|@DEBUG@|$DEBUG|g" -e "s|@GAMES@|$GAMES_JSON|g" -e "s|@INDEXES@|$INDEXES_JSON|g" "$1"; }
# ios takes the home screen icon from the page itself: a file it fetches on its own can fail
# (a local https server whose root only safari trusts) and leaves a letter tile
TOUCH="data:image/png;base64,$(base64 < "$STAGE/apple-touch-icon.png" | tr -d '\n')"
fill web/index.html | sed -e "s|href=\"apple-touch-icon.png\"|href=\"$TOUCH\"|g" > "$STAGE/index.html"
# the page's downloads (web/net.js) go in the page itself: a script of its own could fail to load
# and the count behind its text (web/loading.js): it moves with the page's first downloads
python3 -c 'import sys; p = sys.argv[1]; t = open(p).read()
for a in sys.argv[2:]: k, n = a.split("="); t = t.replace(k, open(n).read().rstrip("\n"))
open(p, "w").write(t)' "$STAGE/index.html" @NET@=web/net.js @LOADING@=web/loading.js
grep -q 'root.BloomooNet = api' "$STAGE/index.html" || { echo "buildweb: net.js not inlined" >&2; exit 1; }
grep -q 'root.BloomooLoading = api' "$STAGE/index.html" || { echo "buildweb: loading.js not inlined" >&2; exit 1; }
fill web/manifest.webmanifest > "$STAGE/manifest.webmanifest"
grep -q 'rel="apple-touch-icon" sizes="180x180" href="data:image/png;base64,' "$STAGE/index.html" || { echo "buildweb: touch icon not inlined" >&2; exit 1; }
# each file's deflated piece, for the start packs, is kept out of the dist, in build/web/zcache
# img/ann become lossless webp, wav ogg opus, encoded once into build/webpcache and
# build/audiocache (shared with build.sh)
# the sounds come from wav.snd, decoded the way the installer does; only the original release has
# it (WAVSND=/path/to/wav.snd for another place)
if [ "${NOPACK:-0}" != 1 ]; then
    WAVSND=$(wav_snd_path)
    if games_need_archive && [ ! -f "$WAVSND" ]; then
        echo "sound archive not found at $WAVSND." >&2
        echo "put RiKN-Original next to the repository or run: WAVSND=/path/to/wav.snd $0" >&2
        exit 1
    fi
    mkdir -p "$DIST/data"
    games_clean "$DIST/data"
    # one game after the other: a later one names what an earlier one has by that one's stored path,
    # so a browser that went through the earlier one has it in its cache already
    PACKER=build/mac/assetpack
    for pid in $SELECTED; do
        games_pack "$pid" --dst "$DIST/data" --jobs "$JOBS" --no-packs \
            --webp-cache "$ROOT/build/webpcache" --audio-cache "$ROOT/build/audiocache" --web --zcache "$ROOT/build/web/zcache"
    done
    games_share "$DIST/data"
    games_launcher "$DIST/data"
    # the packs come last: what ended up in shared/ is in none of them
    for pid in $SELECTED; do
        games_pack "$pid" --dst "$DIST/data" --jobs "$JOBS" --packs-only --web --zcache "$ROOT/build/web/zcache"
    done
    # the loose copies of what the packs hold stay (the packer reads them on the next build; a browser that
    # cannot inflate takes them): tools/webmode.py takes them out of a copy for a smaller upload
fi
# what the page's "downloading..." counts against (web/loading.js): unpacked bytes
SIZES='{"main":{'
for f in game.js game.wasm game-mt.js game-mt.wasm; do SIZES="$SIZES\"$f\":$(wc -c < "$STAGE/$f" | tr -d ' '),"; done
SIZES="${SIZES%,}},\"launcher\":{"
if [ -f "$DIST/data/launcher/index.txt" ]; then
    SIZES="$SIZES\"launcher/index.txt\":$(wc -c < "$DIST/data/launcher/index.txt" | tr -d ' '),"
    SIZES="$SIZES$(awk -F '\t' 'NF >= 3 { printf "\"%s\":%s,", $2, $3 }' "$DIST/data/launcher/index.txt")"
fi
# and the page's own downloads, which BloomooNet holds each answer of to (web/net.js): its scripts,
# the wasm and the games' indexes, as they are in the dist
SIZES="${SIZES%,}},\"files\":{"
for f in noswipe.js launcher.js savemigrate.js savequeue.js inflate.js bundle.js saves.js joystick.js tilemenu.js disc.js cachesize.js audioout.js game.js game.wasm game-mt.js game-mt.wasm; do
    SIZES="$SIZES\"$f\":$(wc -c < "$STAGE/$f" | tr -d ' '),"
done
for f in $(echo "$INDEXES_JSON" | tr -d '[]"' | tr ',' ' '); do
    [ -f "$DIST/$f" ] && SIZES="$SIZES\"$f\":$(wc -c < "$DIST/$f" | tr -d ' '),"
done
SIZES="${SIZES%,}}}"
GLYPHS=$(cat "$ROOT/third_party/launcher-font/loading.json")
sed -e "s|@SIZES@|$SIZES|" -e "s|@GLYPHS@|$GLYPHS|" "$STAGE/index.html" > "$STAGE/index.html.tmp"
mv "$STAGE/index.html.tmp" "$STAGE/index.html"
# a debug page names its scripts and wasm by their content hash; a release page none
BUSTS='{}'
if [ "$DEBUG" = 1 ]; then
    BUSTS='{'
    for f in game.js game.wasm game-mt.js game-mt.wasm saves.js joystick.js tilemenu.js disc.js cachesize.js audioout.js inflate.js bundle.js launcher.js savemigrate.js savequeue.js noswipe.js; do
        BUSTS="$BUSTS\"$f\":\"$(shasum "$STAGE/$f" | cut -c1-12)\","
    done
    BUSTS="${BUSTS%,}}"
fi
sed -e "s|@BUSTS@|$BUSTS|" "$STAGE/index.html" > "$STAGE/index.html.tmp"
mv "$STAGE/index.html.tmp" "$STAGE/index.html"
if [ "$DEBUG" = 1 ]; then
    # names for the error bar's wasm frames; a release page does not ship them
    cp build/web/game.js.symbols build/web-mt/game-mt.js.symbols "$STAGE/"
    # what this browser's stack holds, for phones: stackprobe.html (tools/stackprobe)
    (cd build/web && em++ -O3 -DNDEBUG -std=c++20 --use-port=sdl3 -I"$ROOT/src" -Igenerated -c "$ROOT/tools/stackprobe/stackprobe.cpp" -o stackprobe.o &&
        em++ -O3 -DNDEBUG --use-port=sdl3 -sUSE_ZLIB=1 -sUSE_OGG=1 -sUSE_VORBIS=1 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=67108864 \
            -sASYNCIFY=1 -sASYNCIFY_STACK_SIZE=4194304 -sSTACK_SIZE=8388608 -sFETCH=1 -sFORCE_FILESYSTEM=1 \
            -sENVIRONMENT=web,worker -sMODULARIZE=1 -sEXPORT_NAME=StackProbe -sEXPORTED_FUNCTIONS=_main,_probeGo,_probeDeepest,_probeFrames,_probeHopFrom \
            -lidbfs.js stackprobe.o -o stackprobe.js libbloomoo_core.a _deps/libwebp-build/libwebpdemux.a _deps/libwebp-build/libwebp.a \
            _deps/libwebp-build/libsharpyuv.a _deps/opus-build/libopus.a libsetupvorbis.a -lm)
    cp build/web/stackprobe.js build/web/stackprobe.wasm tools/stackprobe/stackprobe.html "$STAGE/"
    # which way of making a phone tick works there: haptictest.html
    cp tools/hapticprobe/haptictest.html "$STAGE/"
fi
# the service worker's shell cache is named after the build (a new one replaces it); the data
# cache keeps each file under its content hash (index.txt), so only changed files come again
VERSION=$(cd "$STAGE" && cat index.html inflate.js bundle.js saves.js joystick.js tilemenu.js disc.js cachesize.js audioout.js launcher.js savemigrate.js savequeue.js noswipe.js raceghost.js manifest.webmanifest game.js game.wasm game-mt.js game-mt.wasm icon-*.png apple-touch-icon.png | shasum | cut -c1-12)
fill web/sw.js "$VERSION" > "$STAGE/sw.js"
# finder / explorer leftovers (opening the folder makes a .DS_Store) stay out of what ships
find "$DIST" \( -name .DS_Store -o -name '._*' -o -iname Thumbs.db -o -iname desktop.ini \) -type f -delete

# the wasm, the scripts and the data indexes (asked for anew on every load) also as .br (quality 11) and .gz beside them: tools/serve.py hands out
# the smallest one the browser takes, a static host can be set to do the same (HOSTING.txt).
# remade only when the file is newer than its packed copy
BEFORE=0 AFTER=0
# packed into a temporary name and renamed: tools/serve.py takes a packed copy newer than the file, so
# one half written would go out
pack() {
    [ "$1.br" -nt "$1" ] || { brotli -q 11 -n -f -o "$1.br.tmp" "$1" && mv -f "$1.br.tmp" "$1.br"; }
    [ "$1.gz" -nt "$1" ] || { gzip -9 -n -c "$1" > "$1.gz.tmp" && mv -f "$1.gz.tmp" "$1.gz"; }
}
for f in "$STAGE"/*.wasm "$STAGE"/*.js; do
    [ -f "$f" ] || continue
    # the same bytes as in the dist: its packed copies again, no second brotli of the wasm
    o="$DIST/${f##*/}"
    if cmp -s "$f" "$o" && [ "$o.br" -nt "$o" ] && [ "$o.gz" -nt "$o" ]; then
        cp "$o.br" "$f.br" && cp "$o.gz" "$f.gz"
    fi
    pack "$f"
    BEFORE=$((BEFORE + $(wc -c < "$f"))) AFTER=$((AFTER + $(wc -c < "$f.br")))
done
# with --nopack the indexes keep the packed copies they have
for f in "$DIST"/data/*/index.txt "$DIST"/data/*/manifest.txt; do
    [ -f "$f" ] || continue
    [ "${NOPACK:-0}" = 1 ] && continue
    pack "$f"
    BEFORE=$((BEFORE + $(wc -c < "$f"))) AFTER=$((AFTER + $(wc -c < "$f.br")))
done
echo "brotli: wasm, js and indexes $((BEFORE / 1000)) kB -> $((AFTER / 1000)) kB"
# into the dist: the engine's files first, the page last (it names their hashes). a packed copy before
# its file, so the one tools/serve.py picks is never the old one
publish() {
    for e in br gz; do [ -f "$STAGE/$1.$e" ] && mv -f "$STAGE/$1.$e" "$DIST/$1.$e"; done
    mv -f "$STAGE/$1" "$DIST/$1"
}
for f in game.wasm game-mt.wasm game.js game-mt.js; do publish "$f"; done
for f in "$STAGE"/*; do
    n="${f##*/}"
    case "$n" in *.br|*.gz|index.html|sw.js) continue ;; esac
    publish "$n"
done
publish sw.js
publish index.html
rmdir "$STAGE" 2>/dev/null || { echo "buildweb: left in $STAGE: $(ls "$STAGE")" >&2; exit 1; }

if [ -n "$SERVE" ]; then
    echo "done: $DIST"
    exec python3 "$ROOT/tools/serve.py" "$SERVE" "$DIST" $HTTPS
fi
echo "done: $DIST (serve it with: ./buildweb.sh --serve 8080)"
