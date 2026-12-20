#!/bin/zsh
# the web build's preload, scene by scene: every scene of every game (application.def's), entered from a scene that
# links to it (tests/web/stalls_e2e.js --scenes), cold (a fresh chrome profile each), on an 8 mbit 40 ms line, timed
# to its first picture with every wait of 100 ms or more and the bytes it took. one scene per e2e lock (LOCK, with
# an owner file; nothing starts while LOCK.gate exists), then tools/preload_table.py makes the tables.
#   tools/preload_harness.sh DIST OUT [--subset] [--phone] [--games a,b] [--scenes A,B]
#     --subset   a scene or two per game (the gate's): each game's intro chain and a board
#     --phone    a phone: E2E_PHONE=1 (390 x 844, touch, cpu at a quarter)
# environment: CDP_PORT (9481), PORT (8981), PLAYMS (20000), LOCK (unset: no lock), CHROME
set -u
for a in "$@"; do
  case $a in -h|--help)
    echo "usage: tools/preload_harness.sh DIST OUT [--subset] [--phone] [--games a,b] [--scenes A,B]"
    echo "every scene of every game entered from a scene that links to it, timed, its waits and bytes (stalls_e2e --scenes);"
    echo "--subset the gate's few, --phone a phone (cpu at a quarter). environment: CDP_PORT, PORT, PLAYMS, LOCK, CHROME"
    exit 0 ;;
  esac
done
R=$(cd "$(dirname "$0")/.." && pwd)
D=${1:?dist} O=${2:?out dir}
shift 2
SUBSET= PHONE= GAMES=rikn,rikwa,riwc,ric,riu,risp ONLY=
while [ $# -gt 0 ]; do
  case $1 in
    --subset) SUBSET=1 ;;
    --phone) PHONE=1 ;;
    --games) GAMES=$2; shift ;;
    --scenes) ONLY=$2; shift ;;
  esac
  shift
done
CH=${CHROME:-"/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"}
CDP=${CDP_PORT:-9481} P=${PORT:-8981}
# the gate's few: a cutscene chain, a menu, an arcade start
typeset -A SUB
SUB=(rikn CUTSCENKI,MENUSLOTY rikwa MG ric INTRO_2,ARCADE riwc CS_INTRO1 riu MENUGLOWNE risp INTRO2)
mkdir -p "$O"
for g in ${(s:,:)GAMES}; do
  [ -f "$D/data/$g/manifest.txt" ] || continue
  if [ -n "$ONLY" ]; then LIST=$ONLY
  elif [ -n "$SUBSET" ]; then LIST=${SUB[$g]:-}
  else LIST=$(awk -F'\t' '$1=="scene"{print $2}' "$D/data/$g/manifest.txt" | tr '\n' ',')
  fi
  mkdir -p "$O/$g"
  for s in ${(s:,:)LIST}; do
    [ -z "$s" ] && continue
    N=$s${PHONE:+-phone}
    [ -s "$O/$g/$N.json" ] && continue
    if [ -n "${LOCK:-}" ]; then
      until [ ! -e "$LOCK.gate" ] && mkdir "$LOCK" 2>/dev/null; do sleep 5; done
      echo "preload_harness $g $s $O $(date '+%F %T') pid $$" > "$LOCK/owner"
    fi
    U=$(mktemp -d "$O/ud.XXXXXX")
    nice -n 10 "$CH" --headless=new --mute-audio --remote-debugging-port=$CDP --user-data-dir="$U" about:blank >/dev/null 2>&1 &
    C=$!
    sleep 4
    ( cd "$R" && E2E_PHONE=${PHONE:+1} E2E_PLAY_MS=${PLAYMS:-20000} E2E_SCENES=$s timeout 400 node tests/web/stalls_e2e.js "$D" $CDP $P \
        --scenes $g --measure --json "$O/$g/$N.json" > "$O/$g/$N.log" 2>&1 )
    echo "$g $s rc=$?"
    kill $C 2>/dev/null; sleep 1; kill -9 $C 2>/dev/null
    pkill -f "serve.py $P" 2>/dev/null
    rm -rf "$U"
    if [ -n "${LOCK:-}" ]; then rm -f "$LOCK/owner"; rmdir "$LOCK"; sleep 6; fi
  done
done
python3 -I "$R/tools/preload_table.py" "$O"
