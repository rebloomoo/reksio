#!/bin/sh
# a movie's keyframes: the states every BLOOMOO_TAS_KEYFRAME_EVERY passes at its bottom, a
# fresh load's seek from them. usage: taskeyframes_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/taskeyframes_test.sh BLOOMOO [PACKED_DATA]
keyframes are on as built; with BLOOMOO_TAS_KEYFRAMES=0 a recording writes format 1 with none. the rest as built:
a risp movie of 2000 passes recorded headless with a keyframe every 600 passes (BLOOMOO_TAS_KEYFRAME_EVERY=600):
  - the file: its header and body on top as before, "keyframes" and three "keyframe" lines after its end line
  - a fresh load's seek to 1900 starts from keyframe 1800 (100 passes run, the keyframe checked after its pass);
    the same movie without them (format 1, as an older file) runs all 1895; the check lines after the landing, the
    state hashes among them, are the same bit for bit in both and the recording's
  - keyframes of another build are ignored (said), the seek replays, the same checks
  - a keyframe whose hash is not the replay's is dropped (warned), the seek goes on from the one before, the same
  - a playback writes the recording's keyframes again byte for byte (ctrl+s, --tas-keys write)
  - a fork at 1000 keeps keyframe 600, makes 1200 again on its own branch, and its file seeks from it
sdl's dummy drivers, the saves in a folder of the test's own. exits 77 (skipped) without risp packed. ctest runs it as
taskeyframes.

  -h, --help  this text

example:
  sh tests/shell/taskeyframes_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
[ -d "$D/risp" ] || { echo "risp not packed here, skipped"; exit 77; }
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy TMPDIR="$T"
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
export BLOOMOO_TAS_KEYFRAME_EVERY=600
mkdir -p "$T/saves" "$T/home"
run() { "$BIN" --data "$D" --headless "$@"; }
# keyframes off by the checks' switch: a recording writes format 1, no keyframe line
# (in a subshell: sh keeps an assignment before a function's call after it)
(export BLOOMOO_TAS_KEYFRAMES=0; run --game risp --frames 2000 --events "100:move:300,300;110:down;116:up" --tas-record "$T/off.tas" 2>"$T/off.rec" >/dev/null) ||
    { echo "the recording without keyframes failed"; exit 1; }
if grep -q '^keyframe' "$T/off.tas" || ! grep -q '^format 1$' "$T/off.tas"; then
    echo "keyframes off: the movie has keyframes or is not format 1"
    exit 1
fi
echo "keyframes off (BLOOMOO_TAS_KEYFRAMES=0): a recording of 2000 passes is format 1 with none"
# the rest as built: keyframes on
# (strict: under risp's refresh regions the screen is state, each keyframe's a lossless webp beside it)
(export BLOOMOO_STRICT=1; run --game risp --frames 2000 --events "100:move:300,300;110:down;116:up;700:move:500,200;710:down;716:up" \
    --tas-record "$T/m.tas" --tas-verify-out "$T/m.v" 2>"$T/rec" >/dev/null) || { echo "the recording failed"; tail -20 "$T/rec"; exit 1; }
# the same movie without its keyframes (an older file's form)
grep -v '^keyframe' "$T/m.tas" | sed 's/^format 3$/format 1/' > "$T/old.tas"
# another build's keyframes; a keyframe's hash not the replay's
sed 's/^keyframes build .* data /keyframes build 0.9.9 deadbeef data /' "$T/m.tas" > "$T/other.tas"
sed 's/^\(keyframe 1800 \)[0-9a-f]\{16\}/\10123456789abcdef/' "$T/m.tas" > "$T/bad.tas"
fail=0
for m in m old other bad; do
    run --tas-play "$T/$m.tas" --tas-verify "$T/m.v" --tas-verify-out "$T/$m.v" --tas-keys "5:seek:1900" 2>"$T/$m.err" >/dev/null ||
        { echo "$m: the playback failed"; tail -10 "$T/$m.err"; fail=1; }
done
cp "$T/old.tas" "$T/w.tas"
run --tas-play "$T/w.tas" --tas-no-verify --tas-keys "1990:write;1991:quit" 2>"$T/w.err" >/dev/null || { echo "the write failed"; fail=1; }
run --tas-play "$T/m.tas" --tas-no-verify --tas-keys "1000:fork;1500:write;1501:quit" 2>"$T/f.err" >/dev/null || { echo "the fork failed"; fail=1; }
run --tas-play "$T/m-fork1.tas" --tas-no-verify --tas-keys "5:seek:1400;1450:quit" 2>"$T/f2.err" >/dev/null || { echo "the fork's seek failed"; fail=1; }
# the bake (the route movies built by scripts had none): the old file played to its end and written
# with keyframes, its input as it was; then a fresh load's far seek from a pass past one keyframe jumps to the next one
# rather than running on
run --tas-play "$T/old.tas" --tas-no-verify --tas-bake "$T/baked.tas" 2>"$T/bake.err" >/dev/null || { echo "the bake failed"; tail -5 "$T/bake.err"; fail=1; }
run --tas-play "$T/baked.tas" --tas-verify "$T/m.v" --tas-keys "5:seek:700;700:seek:1900;1960:quit" 2>"$T/far.err" >/dev/null || { echo "the far seek failed"; fail=1; }
python3 -I - "$T" <<'PY' || fail=1
import os, re, sys
T = sys.argv[1]
def rd(n):
    return open(os.path.join(T, n), encoding='latin-1').read()
bad = []
def ok(c, what):
    if not c:
        bad.append(what)
m = rd('m.tas')
lines = m.split('\n')
ends = [i for i, l in enumerate(lines) if l.startswith('end ')]
kf = [i for i, l in enumerate(lines) if l.startswith('keyframe ')]
ok(re.search(r'^format 3$', m, re.M), 'the movie with keyframes is format 3')
ok(ends and kf and min(kf) > ends[0] and lines[ends[0] + 1].startswith('keyframes build '), 'the keyframes below the end line')
ok([int(lines[i].split()[1]) for i in kf] == [600, 1200, 1800], 'keyframes at 600, 1200, 1800')
ok(all(len(l) < 200 for l in lines[:ends[0] + 1]), 'the top stays readable')
ok(re.search(r'^mode strict$', m, re.M), 'the movie is strict')
# each keyframe a delta (format 3): its base the one before, the screen a webp of its own
import base64, io, zipfile
zs = [zipfile.ZipFile(io.BytesIO(base64.b64decode(lines[i].split()[3]))) for i in kf]
ok([z.read('kf').decode().split() for z in zs] == [['base', '0'], ['base', '600'], ['base', '1200']], 'each keyframe against the one before')
ok(all('screen.webp' in z.namelist() for z in zs), 'each keyframe has its screen as a webp')
def seek(n):
    s = re.search(r'^tas: seek 5 -> 1900 took (\d+) ms, (\d+) passes run', rd(n + '.err'), re.M)
    return (int(s.group(1)), int(s.group(2))) if s else None
want = rd('m.v').split('\n')[1900:]
for n in ('m', 'old', 'other', 'bad'):
    e = rd(n + '.err')
    ok(seek(n), n + ': the seek landed')
    ok(re.search(r'^tas: in sync, 2000 passes checked$', e, re.M) and 'DESYNC' not in e, n + ': in sync')
    ok(rd(n + '.v').split('\n')[1900:] == want, n + ': the checks after the landing are the recording\'s')
e = rd('m.err')
ok('tas: keyframe 1800 loaded' in e and 'tas: keyframe 1800 checked' in e, 'm: the seek from keyframe 1800, checked')
ok(seek('m') and seek('m')[1] == 100, 'm: 100 passes run')
ok(seek('old') and seek('old')[1] >= 1800, 'old: the whole way replayed')
ok('keyframes of 0.9.9 deadbeef ignored' in rd('other.err') and 'keyframe 1800 loaded' not in rd('other.err'), 'other: ignored')
ok(seek('other') and seek('other')[1] >= 1800, 'other: replayed')
e = rd('bad.err')
ok('the keyframe of pass 1800 dropped' in e and 'tas: keyframe 1200 checked' in e, 'bad: dropped, from 1200')
w = [l for l in rd('w-fork1.tas').split('\n') if l.startswith('keyframe')] if os.path.exists(os.path.join(T, 'w-fork1.tas')) else []
ok(w == [l for l in lines if l.startswith('keyframe')], 'a playback writes the same keyframes byte for byte')
f = rd('m-fork1.tas')
fk = [l.split()[:3] for l in f.split('\n') if l.startswith('keyframe ')]
mk = {l.split()[1]: l.split()[2] for l in lines if l.startswith('keyframe ')}
ok([k[1] for k in fk] == ['600', '1200'], 'the fork: keyframes 600 and 1200 (1800 past its end)')
ok(fk and fk[0][2] == mk['600'], 'the fork kept 600')
ok('the keyframe of pass' not in rd('f2.err') and 'tas: keyframe 1200 checked' in rd('f2.err'), 'the fork seeks from its 1200')
b = rd('baked.tas')
above = lambda t: [l for l in t.split('\n')[:t.split('\n').index('end 2000') + 1] if not l.startswith('format ')]
ok(above(b) == above(rd('old.tas')), 'the baked movie\'s input and header are the old one\'s')
ok([l.split()[1] for l in b.split('\n') if l.startswith('keyframe ')] == ['600', '1200', '1800'], 'the bake has keyframes at 600, 1200, 1800')
e = rd('far.err')
ok('tas: seeking 5 -> 700 from keyframe 600' in e, 'a fresh load\'s seek to 700 from keyframe 600')
ok('tas: seeking 700 -> 1900 from keyframe 1800' in e, 'the far seek on from 700 jumps to keyframe 1800')
ok('desync' not in e.lower(), 'the baked movie in sync')
print('seek with keyframes %s, without %s (ms, passes run)' % (seek('m'), seek('old')))
print('keyframe sizes (bytes):', [len(l) for l in lines if l.startswith('keyframe ')])
if bad:
    print('failed:', '; '.join(bad))
    sys.exit(1)
PY
[ $fail = 0 ] && echo "taskeyframes: ok"
exit $fail
