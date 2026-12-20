#!/bin/sh
# tools/pages.sh: the static site for github pages, made from the web build
usage() {
    cat <<'TEXT'
usage: tools/pages.sh [DIST] [SITE]
copies the web build DIST (default build/web/dist, made by ./buildweb.sh) into SITE (default site/) as
a static host needs it, game data included: each file once, in a start pack or on its own
(tools/webmode.py), no .br/.gz copies (github pages packs by itself), no debug files, and a .nojekyll.
what SITE held before goes, its .git stays. fails when a file is over 100 mb or the site over 1 gb,
github's limits.

  -h, --help  this text

example:
  ./buildweb.sh && tools/pages.sh
TEXT
}
case "${1:-}" in -h|--help) usage; exit 0 ;; esac
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
DIST=${1:-$ROOT/build/web/dist}
SITE=${2:-$ROOT/site}
[ -f "$DIST/index.html" ] && [ -d "$DIST/data" ] || { echo "pages: no web build in $DIST, run ./buildweb.sh first" >&2; exit 1; }
# only a site made here, or an empty folder, is cleared
if [ -d "$SITE" ] && [ ! -f "$SITE/.nojekyll" ] && [ -n "$(ls -A "$SITE" | grep -vx .git)" ]; then
    echo "pages: $SITE has other files in it" >&2
    exit 1
fi
mkdir -p "$SITE"
rsync -a --delete --exclude=/.git --exclude=.DS_Store --exclude='*.br' --exclude='*.gz' --exclude='*.tmp' \
    --exclude='*.symbols' --exclude='/stackprobe.*' --exclude=/haptictest.html --exclude=/_headers \
    "$DIST/" "$SITE/"
python3 "$ROOT/tools/webmode.py" "$SITE"
find "$SITE" -path "$SITE/.git" -prune -o -type d -empty -exec rmdir {} + 2>/dev/null || true
: > "$SITE/.nojekyll"
# nothing of the machine that built it goes online
if leak=$(LC_ALL=C grep -rlaF --exclude-dir=.git --exclude=.git "$HOME/" "$SITE" --include='*.js' --include='*.wasm' --include='*.html' --include='*.txt' --include='*.webmanifest'); then
    echo "pages: the path of your home folder is in: $leak (build the web again)" >&2
    exit 1
fi
big=$(find "$SITE" -path "$SITE/.git" -prune -o -type f -size +100000000c -print)
[ -z "$big" ] || { echo "pages: over 100 mb: $big" >&2; exit 1; }
total=$(find "$SITE" -path "$SITE/.git" -prune -o -type f -exec ls -ln {} + | awk '{ s += $5 } END { print int(s / 1000000) }')
echo "pages: $SITE, $total mb"
[ "$total" -lt 1000 ] || { echo "pages: over github pages' 1 gb" >&2; exit 1; }
