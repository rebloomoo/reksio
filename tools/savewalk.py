# the save walks: scenes entered the game's own way (a save, the menu, the scene before), then the monkey, strict
#   python3 -I tools/savewalk.py BINARY riu RiU-piklib71 [--seeds 1,2] [--frames 8000] [--jobs 4] [--work DIR]
#   python3 -I tools/savewalk.py BINARY ric RiC-Patched  [--seeds 1,2] [--frames 16000] [--jobs 4] [--work DIR]
# riu: every scene of chapters 4..8 whose script writes its chapter's VARLEVELn (the game's save is ufo.ini: the open
#   chapters VARROZDZIALn and each chapter's last scene): tests/data/walks/riu_chN.ini is the port's own ufo.ini after
#   the main menu restarted chapter N (its reset, its first scene), the chapters above closed; the walk sets VARLEVELN
#   to the scene, starts the game (intro, main menu), clicks chapter N (the pawn stands there: MENUGLOWNE goes to
#   VARLEVELN) and lets the monkey go on from there
# ric: a new game played into the arcade (tests/data/walks/ric_hills.events hops the three hill screens: each click
#   on a point only the next hill answers to, two moves each, since the exe tells no move whose lX + lY is 0), then
#   from that save the menu's continue into ARCADE and the monkey; DIALOGS, MAGIC (LIMBO after a lost duel), DRAGON and
#   LEBIODKA from the running arcade with what the room scripts set before their GOTO (LEBIODKA has no GOTO in the
#   scripts at all)
# a run fails on a strict stop, a sanitizer report or a signal. about 5 minutes a game with 4 jobs: not a ctest
import os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

USAGE = '''usage: python3 -I tools/savewalk.py BINARY riu|ric GAMEFOLDER [--seeds 1,2] [--frames N] [--jobs 4] [--work DIR]
scenes entered the game's own way (a save, the menu, the scene before), then the monkey, BLOOMOO_STRICT=1:
riu's chapters 4..8 scene by scene from tests/data/walks/riu_chN.ini, ric's arcade and the scenes it leads to
after tests/data/walks/ric_hills.events played a new game through the hills. a line per run; exit 1 on a stop.

  --seeds A,B   the monkey's seeds (default 1,2)
  --frames N    frames a run (default riu 8000, ric 16000; 4 passes each)
  --jobs N      runs at a time (default 4)
  --work DIR    the save folders and logs (default /tmp/savewalk)
  -h, --help    this text

example:
  python3 -I tools/savewalk.py build/mac/bloomoo riu ../RiU-piklib71'''

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, 'tests', 'data', 'walks')
RIU = {
    4: 'S41_0_CRASH S42_0_SKLADZIK S42_1_SKLADZIK S43_LRBIN S44_511_PODKOP S45_0_CELA S46_ODKURZACZ S47_0_MILOSC',
    5: 'S34_PRZELOT_A S43_LRBIN S44_511_PODKOP S51_0_INDOR S51_1_INDOR S52_0_WIOSKA S52_1_WIOSKA S53_0_PLAT1 '
       'S54_0_WAWOZ S55_0_PLAT2 S56_0_WIOSKA S57_0_PLAT3 S58_0_PUSTELNIK S59_0_PLAT4 S510_0_GENERATOR',
    6: 'S34_PRZELOT_A S61_LADOWANIE S62_PAKMAN S63_OBOZ S64_BRAMA S65_ZAMEK S66_WYBOR S68_LEBIOLIGHT S69_0_LEBIODKA '
       'S610_ZAMEK',
    7: 'S43_LRBIN S71_DROGA S72_0_BRAMA S73_0_KOD S74_LOTNAJAJO_1 S75_PORT',
    8: 'S82_DOK S83_LABIRYNT S84_MOSTEK S85_SLONCE S86_JAJO O1B',
}
# the middles of MENUGLOWNE's BUTTONROZDZIAL1..8
RIU_CHAPTER_AT = [(80, 430), (231, 495), (398, 490), (555, 490), (600, 357), (443, 253), (304, 244), (211, 315)]
# ric's menu: the book (BTNMENU) slides it in, the arrow on top is continue
RIC_CONTINUE = '100:move:760,30;101:move:767,27;102:down;104:up;300:move:630,40;301:move:640,45;302:down;304:up'
RIC = [
    ('ARCADE', ''),
    ('DIALOGS', '700:var:G_SDIALOGCHARACTER=BUREKTOR;701:goto:DIALOGS'),
    ('MAGIC', '700:var:S_IMAGICFIGHTER=9;701:goto:MAGIC'),
    ('DRAGON0', '700:var:G_SARCADEOBJECTS=0;701:goto:DRAGON'),
    ('DRAGON1', '700:var:G_SARCADEOBJECTS=1;701:goto:DRAGON'),
    ('DRAGON3', '700:var:G_SARCADEOBJECTS=3;701:goto:DRAGON'),
    ('DRAGON4', '700:var:G_SARCADEOBJECTS=4;701:goto:DRAGON'),
    ('LEBIODKA', '700:goto:LEBIODKA'),
]


def run(binary, game, folder, save, log, frames, events, seed=0, monkey_from=0):
    cmd = [binary, '--game', game, '--data', folder, '--save', save, '--headless', '--frames', str(frames), '--speed', '4']
    if events:
        cmd += ['--events', events]
    if seed:
        cmd += ['--monkey', str(seed), '--monkey-from', str(monkey_from)]
    env = dict(os.environ, BLOOMOO_STRICT='1', BLOOMOO_TRACE='1', SDL_AUDIODRIVER='dummy', SDL_AUDIO_DRIVER='dummy',
               ASAN_OPTIONS='detect_leaks=0')
    with open(log, 'wb') as f:
        rc = subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=f, env=env).returncode
    text = open(log, 'rb').read().decode('latin1')
    scenes = re.findall(r'(?m)^scene (\S+)', text)
    stop = re.search(r'(?m)^.*(strict mode|AddressSanitizer|runtime error).*$', text)
    return rc, scenes, stop.group(0)[:200] if stop else ''


def riu_save(ch, scene, out):
    t = open(os.path.join(DATA, 'riu_ch%d.ini' % ch), 'rb').read().decode('latin1')
    t, n = re.subn(r'(?m)^VARLEVEL%d=.*?(\r?)$' % ch, lambda m: 'VARLEVEL%d=%s%s' % (ch, scene, m.group(1)), t)
    assert n == 1
    os.makedirs(out)
    open(os.path.join(out, 'ufo.ini'), 'wb').write(t.encode('latin1'))


def main():
    a = sys.argv[1:]
    if any(x in ('-h', '--help') for x in a) or len(a) < 3 or a[1] not in ('riu', 'ric'):
        print(USAGE)
        sys.exit(0 if any(x in ('-h', '--help') for x in a) else 2)
    binary, game, folder = os.path.abspath(a[0]), a[1], os.path.abspath(a[2])
    opt = dict(zip(a[3::2], a[4::2]))
    seeds = [int(s) for s in opt.get('--seeds', '1,2').split(',')]
    frames = int(opt.get('--frames', 8000 if game == 'riu' else 16000))
    work = os.path.join(opt.get('--work', '/tmp/savewalk'), game)
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    jobs = []
    if game == 'riu':
        for ch, scenes in RIU.items():
            x, y = RIU_CHAPTER_AT[ch - 1]
            click = '1500:move:%d,%d;1501:move:%d,%d;1502:down;1504:up' % (x + 3, y + 2, x, y)
            for scene in scenes.split():
                for seed in seeds:
                    tag = '%d-%s-%d' % (ch, scene, seed)
                    riu_save(ch, scene, os.path.join(work, tag))
                    jobs.append((tag, scene, os.path.join(work, tag), click, seed, 1700))
    else:
        first = os.path.join(work, 'hills')
        os.makedirs(first)
        rc, scenes, stop = run(binary, game, folder, first, first + '.err', 30000,
                               open(os.path.join(DATA, 'ric_hills.events')).read().strip())
        print('hills rc=%d %s %s' % (rc, ' '.join(scenes), stop))
        if rc or stop or scenes[-1:] != ['ARCADE']:
            sys.exit('the new game did not reach ARCADE')
        for name, enter in RIC:
            for seed in seeds:
                tag = '%s-%d' % (name, seed)
                shutil.copytree(first, os.path.join(work, tag))
                want = re.sub(r'\d+$', '', name)
                jobs.append((tag, want, os.path.join(work, tag), RIC_CONTINUE + (';' + enter if enter else ''), seed, 800))

    def one(j):
        tag, want, save, events, seed, at = j
        rc, scenes, stop = run(binary, game, folder, save, save + '.err', frames, events, seed, at)
        seen = []
        for s in scenes:
            if not seen or seen[-1] != s:
                seen.append(s)
        bad = rc != 0 or bool(stop) or want not in scenes
        return bad, '%s rc=%d %s%s%s' % (tag, rc, ' '.join(seen)[:300], ' | ' + stop if stop else '',
                                        '' if want in scenes else ' | never in ' + want)

    fails = 0
    with ThreadPoolExecutor(int(opt.get('--jobs', 4))) as ex:
        for bad, line in ex.map(one, jobs):
            print(('FAIL ' if bad else '') + line, flush=True)
            fails += bad
    print('%d runs, %d failed' % (len(jobs), fails))
    sys.exit(1 if fails else 0)


main()
