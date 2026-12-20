#!/usr/bin/env python3
"""the save state sweep: every scene of a game through tools/stateroundtrip.py, at several save
points, with recorded random input.

  scenes   the episodes' SCENES rows of the game's application.def, read from the packed data (<game>_cnv.bin)
  entry    --scene NAME, or the scene's row in tools/statesweep.tsv: a save folder to start from and the input that
           leads into the scene the game's own way
  input    the runner's monkey (app_main.cpp feedMonkey: a click every 8 frames, now and then a drag or a key) as a
           fixed --events string per seed, made here: both sides of a round trip replay the same string
  points   a dry run per scene and seed writes the trace; from it: early, mid, late (never right after a scene
           switch), and where the trace shows them: anim (an ANIMO playing), framesound (one whose file names a wav),
           seq (a SEQUENCE playing), speech (one whose file has a SPEAKING node), sound (a SOUND playing), timer (the
           frame before an ONTICK), press (a button held after ONCLICKED / ONFOCUSON), hover (the button let go, the
           pointer still on what it clicked), key (an arrow key held over the save), drag (after ONSTARTDRAGGING),
           coll (after ONCOLLISION), music (the frame before the music's first loop back to its start)
           a row of tools/statesweep.tsv may name its own: NAME[+K][#N]=REGEX is the frame of the first (the Nth) trace
           line the regex finds in the scene, K frames on (a lost life, a boss, a falling stone); NAME=@F is frame F
  cells    scene x point x seed, each one round trip of --frames frames after the save. a result file per cell:
           same / different (the first differing line) / refused (the "not yet serialized" names) / busy (no save
           point from the frame on) / stop (a strict stop or the game ended first) / error
  a rerun skips every cell that has its result file; --redo STATUS runs those of that status again.

usage: statesweep.py GAME --bin BINARY --data DATA --out DIR [options]

  --bin BINARY     side A's bloomoo
  --bin2 BINARY    side B's (default: --bin), e.g. build/mac-o0/bloomoo
  --data DIR       the packed data (build/mac/data)
  --out DIR        the result files, the dry runs and the logs of every cell that is not the same
  --scenes A,B     only these scenes (default: all)
  --seeds 1,2      the input's seeds (default 1,2)
  --frames N       frames after the save (default 1800)
  --dry N          frames of the dry run after the scene is entered (default 1500): the save points lie in it
  --points a,b     only these kinds of points (default: all)
  --strict         BLOOMOO_STRICT=1 on both sides (the dll's behaviour where the default guards)
  --jobs N         cells at a time (default 4), each niced
  --tag NAME       a name for this run's results (default: guarded or strict, + "-x" with --bin2): its own cells
  --redo STATUS    run the cells of that status again (different, refused, busy, stop, error, all)
  --recipes FILE   rows read after tools/statesweep.tsv's (the same columns): entries of a data copy of your own
  --list           print the scenes and their entry, run nothing
  --plan           the dry runs only: print every scene's points
  --table          print the table of the results there are, run nothing
  --diff A.zip B.zip   compare two states section by section, record by record, and print what differs
  --after CELL     for a cell that differs: save both sides again K frames after the state (--after-frames K,
                   default 1: side B after the first frame it runs) and compare the two states' sections. a part
                   that differs at 1 was not put back; one that differs only later is fed by something not stored
  -h, --help       this text

environment:
  BLOOMOO_QUIET_FLAG  a file; while it exists no dry run and no cell is started (default
                      a merge gate's; not set or empty: never waits)

examples:
  tools/statesweep.py rikn --bin build/mac/bloomoo --data build/mac/data --out /tmp/statesweep/rikn
  tools/statesweep.py rikn --bin build/mac/bloomoo --bin2 build/mac-o0/bloomoo --data build/mac/data --out /tmp/statesweep/rikn --seeds 1
  tools/statesweep.py rikn --out /tmp/statesweep/rikn --table
"""
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import threading
import time
import zipfile
import zlib
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROUNDTRIP = os.path.join(ROOT, "tools", "stateroundtrip.py")
RECIPES = os.path.join(ROOT, "tools", "statesweep.tsv")
# the kinds of points in the order the table shows them
KINDS = ["early", "mid", "late", "anim", "framesound", "seq", "speech", "sound", "timer", "press", "hover", "key", "drag", "coll", "music"]
# a cell of the kind key holds an arrow key over its save point: down KEY_BEFORE frames before it, up KEY_AFTER after
KEY_HELD, KEY_BEFORE, KEY_AFTER = 205, 4, 40


def pack_entries(path):
    """the files of a <game>_cnv.bin (formats/cnvpack.cpp): name -> bytes"""
    blob = open(path, "rb").read()
    if blob[:4] != b"BCZ1":
        sys.exit(f"{path}: not a script pack")
    d = zlib.decompress(blob[20:], -15)
    n = struct.unpack("<I", d[:4])[0]
    at, rows = 4, []
    for _ in range(n):
        size = struct.unpack("<I", d[at:at + 4])[0]
        name = d[at + 4:at + 4 + size].decode("latin-1")
        at += 4 + size
        rows.append((name, *struct.unpack("<II", d[at:at + 8])))
        at += 8
    return {name.lower().replace("\\", "/"): d[at + o:at + o + s] for name, o, s in rows}


def cnv_objects(text):
    """a cnv's objects: name -> {property: value} (the first value of a property)"""
    out, cur = {}, None
    for row in text.splitlines():
        row = row.strip()
        # (risp writes object=Name and Name:type = SCENE)
        if row[:7].upper() == "OBJECT=":
            cur = out.setdefault(row[7:].strip().upper(), {})
        elif cur is not None and ":" in row and "=" in row:
            key, val = row.split("=", 1)
            cur.setdefault(key.split(":", 1)[1].strip().upper(), val.strip())
    return out


class Game:
    """what the sweep reads of a game's packed data: the scenes, the objects' types, which files have sound"""

    def __init__(self, data, game):
        self.data, self.game = data, game
        folder = os.path.join(data, game)
        self.pack = pack_entries(os.path.join(folder, game + "_cnv.bin"))
        # (riu's and risp's scripts are packed as the game has them, coded: CTextCoder, tools/winetrace/cnvcat.py)
        sys.path.insert(0, os.path.join(ROOT, "tools", "winetrace"))
        import cnvcat
        for n, b in self.pack.items():
            if b[:4] in (b"{<C:", b"{<D:"):
                self.pack[n] = cnvcat.decode(b).encode("latin-1")
        self.files = {}
        for row in open(os.path.join(folder, "index.txt"), encoding="latin-1"):
            c = row.rstrip("\n").split("\t")
            if len(c) >= 2:
                self.files[c[0].lower()] = os.path.join(data, c[1])
        name = next(n for n in self.pack if n.endswith("application.def"))
        self.dane = name.rsplit("/", 1)[0]
        d = cnv_objects(self.pack[name].decode("latin-1"))
        self.scenes = []   # (episode, scene, folder)
        for ep, p in d.items():
            if p.get("TYPE") == "EPISODE":
                for s in p.get("SCENES", "").split(","):
                    s = s.strip().upper()
                    if s:
                        self.scenes.append((ep, s, d.get(s, {}).get("PATH", "").lower().replace("\\", "/")))
        # every object of every cnv and class by name (a name's type is the same wherever the sweep needs it: a guess
        # is only a save point more or less)
        self.types, self.fileof = {}, {}
        for n, b in self.pack.items():
            if n.endswith((".cnv", ".class")):
                for o, p in cnv_objects(b.decode("latin-1")).items():
                    if "TYPE" in p:
                        self.types.setdefault(o, p["TYPE"].upper())
                        if "FILENAME" in p:
                            self.fileof.setdefault(o, p["FILENAME"].lower().replace("\\", "/").rsplit("/", 1)[-1])
        self.speaking = {n.rsplit("/", 1)[-1] for n, b in self.pack.items() if n.endswith(".seq") and re.search(rb"TYPE\s*=\s*SPEAKING", b)}
        self._wav = {}

    def frame_sound(self, obj):
        """whether the ANIMO's file names a wav (a frame sound)"""
        f = self.fileof.get(obj)
        if not f:
            return False
        if f not in self._wav:
            hit = False
            for n, p in self.files.items():
                if n.rsplit("/", 1)[-1] == f and os.path.exists(p) and re.search(rb"\.wav", open(p, "rb").read(), re.I):
                    hit = True
                    break
            self._wav[f] = hit
        return self._wav[f]

    def kind_of(self, obj):
        """the object's type by its name; a clone or a class instance's member by its stem"""
        o = obj.upper()
        while o:
            if o in self.types:
                return self.types[o], o
            m = re.match(r"(.*)_\d+$", o)
            o = m.group(1) if m else ""
        return "", obj.upper()


def monkey(seed, first, last):
    """app_main.cpp's feedMonkey as --events rows, from frame first to last"""
    state = [seed & 0xFFFFFFFF]

    def rnd(n):
        state[0] = (state[0] * 1103515245 + 12345) & 0xFFFFFFFF
        return (state[0] >> 16) % n

    x, y, rows = 400, 300, []
    keys = [28, 57, 200, 203, 205, 208, 28]
    for f in range(first, last + 1):
        phase = f % 8
        if phase == 0:
            x, y = rnd(800), rnd(600)
            rows.append(f"{f}:move:{x},{y}")
        elif phase == 2:
            rows.append(f"{f}:down")
        elif phase == 4 and rnd(4) == 0:
            mx = min(max(x + rnd(200) - 100, 0), 799)
            my = min(max(y + rnd(200) - 100, 0), 599)
            rows.append(f"{f}:move:{mx},{my}")
        elif phase == 5:
            rows.append(f"{f}:up")
        elif phase == 6 and rnd(40) == 0:
            k = keys[rnd(7)]
            rows.append(f"{f}:key:{k}")
            rows.append(f"{f}:keyup:{k}")
    return rows


def keywalk(seed, first, last, spec):
    """tools/winetrace/keys.py's walk as --events rows: every EVERY frames one of KEYS goes down for 1 to HOLD frames
    and each of FIRE down and up within 6. spec: EVERY:HOLD:KEYS:FIRE (dik codes, comma separated)"""
    every, hold, keys, fire = (spec.split(":") + ["", "", "", ""])[:4]
    every, hold = int(every or 40), int(hold or 60)
    keys = [int(k) for k in keys.split(",") if k]
    fire = [int(k) for k in fire.split(",") if k]
    state = [seed & 0x7FFFFFFF]

    def rnd(n):
        state[0] = (state[0] * 1103515245 + 12345) & 0x7FFFFFFF
        return (state[0] >> 8) % n

    ev = []
    for f in range(first, last + 1, every):
        if keys:
            c = keys[rnd(len(keys))]
            ev.append((f, "key", c))
            ev.append((f + 1 + rnd(hold), "keyup", c))
        for c in fire:
            ev.append((f + 3, "key", c))
            ev.append((f + 8, "keyup", c))
    # one key's up may fall past its next down: the order is by frame, downs after ups
    ev.sort(key=lambda e: (e[0], e[1] != "keyup"))
    return ["%d:%s:%d" % e for e in ev]


def recipes(game, more=""):
    """tools/statesweep.tsv: game, scene (* every scene without a row; SCENE:VARIANT rows are the scene entered several
    ways), how, save folder, enter frame, events, and the row's own settings (the table's head names them)"""
    out = {}
    for path in [RECIPES] + ([more] if more else []):
        if not os.path.exists(path):
            continue
        for row in open(path, encoding="utf-8"):
            c = row.rstrip("\n").split("\t")
            if row.startswith("#") or len(c) < 6 or c[0] != game:
                continue
            r = {"how": c[2], "save": "" if c[3] == "-" else c[3], "enter": int(c[4]), "events": "" if c[5] == "-" else c[5],
                 "input": "monkey", "points": {}}
            for opt in (c[6].split(" ") if len(c) > 6 else []):
                k, _, v = opt.partition("=")
                if k == "point":
                    name, _, rx = v.partition("=")
                    r["points"][name] = rx
                elif k in ("input", "start", "dry", "frames"):
                    r[k] = int(v) if k in ("dry", "frames") else v
                elif k:
                    sys.exit(f"statesweep: {path}: what is {opt}?")
            out[c[1].upper()] = r
    return out


def units(g, rec):
    """what the sweep runs: [(label, scene, recipe)]. a scene with SCENE:VARIANT rows is run once per row, else by its
    own row, else by the game's * row, else started with --scene"""
    out = []
    for _, scene, _ in g.scenes:
        rows = [k for k in rec if k.split(":")[0] == scene]
        for label in rows or [scene]:
            r = dict(rec.get(label) or rec.get("*") or {"how": "scene", "save": "", "enter": 60, "events": "", "input": "monkey", "points": {}})
            variant = label.split(":", 1)[1] if ":" in label else ""
            for k in ("save", "events"):
                r[k] = r[k].replace("%SCENE%", scene).replace("%VARIANT%", variant)
            out.append((label.replace(":", "-"), scene, r))
    return out


TRACE_ENV = {"BLOOMOO_TRACE": "1", "BLOOMOO_DLLTRACE": "1", "BLOOMOO_SIGNALS": "1", "BLOOMOO_TRACERAND": "1", "BLOOMOO_TRACEAPOS": "1",
             "BLOOMOO_TRACEHASH": "1", "BLOOMOO_TRACEPHYS": "1", "BLOOMOO_FIXEDRANDOM": "1", "SDL_AUDIO_DRIVER": "dummy", "SDL_VIDEO_DRIVER": "dummy"}


def run_env(a):
    env = dict(os.environ, **TRACE_ENV)
    env.pop("BLOOMOO_STRICT", None)
    if a["strict"]:
        env["BLOOMOO_STRICT"] = "1"
    return env


def quiet():
    """the machine is someone else's while the file BLOOMOO_QUIET_FLAG names exists (a merge gate with real-time
    bounds runs): nothing is started until it is gone. what runs already goes on"""
    flag = os.environ.get("BLOOMOO_QUIET_FLAG", "")
    told = False
    while flag and os.path.exists(flag):
        if not told:
            print(f"waiting: {flag} is there", flush=True)
            told = True
        time.sleep(20)


def nice():
    try:
        os.nice(10)
    except OSError:
        pass


def start_scene(r, scene):
    """the row's how as the runner's arguments: scene starts in the scene, scene:OTHER in another one the row's events
    lead on from (riu's main menu), boot as a player starts the game"""
    if r["how"] == "scene":
        return ["--scene", r.get("start", scene)]
    if r["how"].startswith("scene:"):
        return ["--scene", r["how"][6:]]
    return []


def events_for(r, seed, last):
    """the row's events, then the seed's input from its enter frame on: the monkey, a key walk (keys:EVERY:HOLD:KEYS:FIRE),
    both (monkey+keys:...) or none"""
    rows = []
    for part in r["input"].split("+"):
        if part == "monkey":
            rows += monkey(seed, r["enter"], last)
        elif part.startswith("keys:"):
            rows += keywalk(seed, r["enter"], last, part[5:])
        elif part != "none":
            sys.exit(f"statesweep: what input is {part}?")
    # (by frame; a frame's rows stay in their order)
    rows.sort(key=lambda e: int(e.split(":", 1)[0]))
    return ";".join([e for e in r["events"].split(";") if e] + rows)


def save_folder(g, r, into):
    """the save folder a run starts with. the row's save column: a folder (copied, never used itself), or files made
    from the game's packed ones with rows changed: DST<SRC:KEY=VALUE,KEY=VALUE;DST2<SRC2:... (a row `key|value` of a
    .dta or `KEY=VALUE` of an .ini; the key's case as the file has it; `@ROW.COL=VALUE` the cell of a file of blank
    separated rows), or walk:FILE:FRAMES, what the game leaves in its save folder after FILE's events played from the
    start for FRAMES frames (made once, kept in OUT/walks)"""
    shutil.rmtree(into, ignore_errors=True)
    parts = r["save"].split(";")
    if parts[0].startswith("walk:"):
        # (files made after it go over the walk's)
        shutil.copytree(walk_save(g, parts.pop(0)), into)
    elif "<" not in r["save"]:
        if r["save"]:
            shutil.copytree(r["save"] if os.path.isabs(r["save"]) else os.path.join(ROOT, r["save"]), into)
        else:
            os.makedirs(into)
        return
    for part in parts:
        dst, rest = part.split("<", 1)
        src, _, edits = rest.partition(":")
        # (a source the game's pack has not is a file of this repository: tests/data/walks/riu_ch4.ini)
        text = (g.pack[src.lower()] if src.lower() in g.pack else open(os.path.join(ROOT, src), "rb").read()).decode("latin-1")
        for e in [e for e in edits.split(",") if e]:
            key, val = e.split("=", 1)
            m = re.match(r"@(\d+)\.(\d+)$", key)
            if m:
                # a cell of a table of blanks: row.column, both from 0 (a level file's field)
                rows = text.split("\r\n")
                cells = rows[int(m.group(1))].split(" ")
                cells[int(m.group(2))] = val
                rows[int(m.group(1))] = " ".join(cells)
                text = "\r\n".join(rows)
                continue
            text, n = re.subn(r"(?mi)^(" + re.escape(key) + r")([|=]).*?(\r?)$", lambda m: m.group(1) + m.group(2) + val + m.group(3), text)
            if n != 1:
                sys.exit(f"statesweep: {src} has {n} rows {key}")
        path = os.path.join(into, dst)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "wb").write(text.encode("latin-1"))


WALK_LOCK = threading.Lock()


def walk_save(g, spec):
    """the save folder of a walk:FILE:FRAMES row (tools/savewalk.py's new game: 4 passes a frame, strict)"""
    _, name, frames = spec.split(":")
    folder = os.path.join(g.out, "walks", os.path.basename(name))
    with WALK_LOCK:
        if not os.path.exists(folder + ".done"):
            shutil.rmtree(folder, ignore_errors=True)
            os.makedirs(folder)
            cmd = [g.bin, "--data", g.data, "--game", g.game, "--headless", "--frames", frames, "--speed", "4", "--save", folder,
                   "--events", open(os.path.join(ROOT, name)).read().strip()]
            env = dict(os.environ, BLOOMOO_STRICT="1", BLOOMOO_TRACE="1", SDL_AUDIO_DRIVER="dummy", SDL_VIDEO_DRIVER="dummy")
            quiet()
            with open(folder + ".log", "wb") as f:
                rc = subprocess.run(cmd, env=env, stdout=subprocess.DEVNULL, stderr=f, preexec_fn=nice).returncode
            if rc:
                sys.exit(f"statesweep: the walk {name} ended with {rc}; {folder}.log")
            open(folder + ".done", "w").close()
    return folder


def dry_run(a, g, label, scene, r, seed):
    """the scene's trace with the seed's input and no state; the points it gives. cached in OUT/dry"""
    base = os.path.join(a["out"], "dry", f"{label}.{seed}.{'strict' if a['strict'] else 'guarded'}")
    done = base + ".json"
    if os.path.exists(done):
        return json.load(open(done))
    last = r["enter"] + r.get("dry", a["dry"])
    save = base + ".save"
    save_folder(g, r, save)
    cmd = [a["bin"], "--data", a["data"], "--game", g.game, "--headless", "--frames", str(last + 1), "--save", save,
           "--events", events_for(r, seed, last)]
    cmd += start_scene(r, scene)
    os.makedirs(os.path.dirname(base), exist_ok=True)
    quiet()
    with open(base + ".log", "wb") as f:
        rc = subprocess.run(cmd, env=run_env(a), stdout=subprocess.DEVNULL, stderr=f, preexec_fn=nice).returncode
    info = read_trace(g, base + ".log", scene, r, last)
    info["rc"] = rc
    shutil.rmtree(save, ignore_errors=True)
    json.dump(info, open(done, "w"), indent=1)
    if not info.get("stop") and rc == 0:
        os.remove(base + ".log")
    return info


def read_trace(g, log, scene, r, last):
    """the dry trace as points: {kind: frame}. the lines before `hash frame N` are frame N's"""
    frame, frames = 0, 0
    scenes = []            # (frame, name)
    playing = {}           # object -> (type, the cnv's name, frame of PLAY)
    found = {}             # kind -> frame
    stop = ""
    ticks = []
    want = {"ANIMO": 4, "SEQUENCE": 12, "SOUND": 6}

    def ok(f):
        # in the wanted scene, after the input began, never the frames right after a scene switch
        return bool(scenes) and scenes[-1][1] == scene and max(r["enter"], scenes[-1][0] + 5) < f < last - 5

    def note(kind, f):
        if kind not in found and ok(f):
            found[kind] = f

    # the row's own points: name -> [regex, frames on, matches still to pass]
    own = {}
    for spec, rx in r["points"].items():
        if rx.startswith("@"):
            # a frame by its number
            found[spec] = int(rx[1:])
            continue
        m = re.match(r"([^+#]+)(?:\+(\d+))?(?:#(\d+))?$", spec)
        if not m:
            sys.exit(f"statesweep: what point is {spec}?")
        own[m.group(1)] = [re.compile(rx), int(m.group(2) or 0), int(m.group(3) or 1)]

    def flush(name):
        # something that played from its PLAY to here: a point where it was still playing
        t, o, f0 = playing.pop(name)
        f = f0 + want[t]
        if frame <= f:
            return
        note({"ANIMO": "anim", "SEQUENCE": "seq", "SOUND": "sound"}[t], f)
        if t == "ANIMO" and g.frame_sound(o):
            note("framesound", f)
        if t == "SEQUENCE" and g.fileof.get(o) in g.speaking:
            # (deeper in: the SPEAKING node comes after the sequence's start)
            note("speech", f0 + 30 if frame > f0 + 30 else f)

    with open(log, "rb") as fh:
        for raw in fh:
            row = raw.decode("latin-1").rstrip("\n")
            for name, o in own.items():
                # (these may lie right after the scene started again: a row asks for that)
                if name not in found and scenes and scenes[-1][1] == scene and r["enter"] < frame + o[1] < last - 5 and o[0].search(row):
                    o[2] -= 1
                    if o[2] == 0:
                        found[name] = frame + o[1]
            if row.startswith("hash frame "):
                frames = int(row.split()[2])
                frame = frames + 1
            elif row.startswith("scene "):
                for n in list(playing):
                    flush(n)
                scenes.append((frame, row[6:].strip().upper()))
            elif "strict mode" in row or "AddressSanitizer" in row or "runtime error" in row:
                stop = stop or row[:200]
            elif row.startswith("music ") and len(row) > 7 and "not opened" not in row:
                # the stream's ring is 1.2 s, 72 frames (CStreamedWAV::Open): two frames before a wrap of it
                f = frame + 70
                while f < last and not ok(f):
                    f += 72
                note("music", f)
            elif row.startswith(("dll ent ", "dll lin ")):
                # (riu's and risp's line interpreters trace the line itself: dll lin NAME^PLAY("EVENT"))
                m = re.match(r"dll ent .*\|([^|]*)\|(PLAY|STOP|PAUSE)$", row) or re.match(r"dll lin (\w+)\^(PLAY|STOP|PAUSE)\(", row)
                if m:
                    if m.group(1) in playing:
                        flush(m.group(1))
                    t, o = g.kind_of(m.group(1))
                    if m.group(2) == "PLAY" and t in want:
                        playing[m.group(1)] = (t, o, frame)
            elif row.startswith("dll sig "):
                c = row.split(" ", 3)
                if len(c) < 4:
                    continue
                name, sig = c[2], c[3]
                if sig.startswith("ONFINISHED"):
                    if name in playing:
                        flush(name)
                elif sig.startswith("ONTICK"):
                    ticks.append(frame)
                    if len(ticks) > 1 and ticks[-2] < frame - 2:
                        note("timer", frame - 1)
                elif sig.startswith(("ONCLICKED", "ONFOCUSON")) and frame % 8 in (2, 3):
                    note("press", frame + 1)
                    # the button let go (the input's phase 5), the pointer still on what it clicked
                    if sig.startswith("ONCLICKED"):
                        note("hover", frame - frame % 8 + 6)
                elif sig.startswith("ONSTARTDRAGGING"):
                    note("drag", frame + 1)
                elif sig.startswith("ONCOLLISION") and not sig.startswith("ONCOLLISIONFINISHED"):
                    note("coll", frame + 1)
    frame = frames + 1
    for n in list(playing):
        flush(n)
    return {"frames": frames, "scenes": scenes, "stop": stop, "entered": any(n == scene for _, n in scenes), "points": found}


def plan(a, g, label, scene, r, seed):
    """the cells of a scene and seed: the dry run's info with "plan": [[kind, frame]]"""
    info = dry_run(a, g, label, scene, r, seed)
    if "plan" in info:
        return info
    last = r["enter"] + r.get("dry", a["dry"])
    pts = dict(info["points"])
    info["plan"] = []
    if info["entered"] and not info["stop"] and info["rc"] == 0:
        # the stretch of the run inside the wanted scene: from its entry to where the input leaves it
        # (a row's events may pass through the scene on the way: the entry that counts is the last one before the input)
        inside = [f for f, n in info["scenes"] if n == scene]
        first = max([f for f in inside if f <= r["enter"]] or inside[:1])
        start = max(r["enter"], first + 5)
        left = [f for f, n in info["scenes"] if f > first and n != scene]
        end = min(info["frames"], last) if not left else left[0] - 2
        if end - start >= 40:
            span = end - start
            pts.setdefault("early", start + max(10, span // 12))
            pts.setdefault("mid", start + span // 2)
            pts.setdefault("late", start + span * 9 // 10)
            # a key held over the save (the keyboard models' tables): a third of the way in
            pts.setdefault("key", start + span // 3)
        info["plan"] = sorted(([k, f] for k, f in pts.items()), key=lambda p: KINDS.index(p[0]) if p[0] in KINDS else len(KINDS))
    # (never the frames right after the scene started again, but where a row's own point asks for them)
    for p in info["plan"]:
        while p[0] in KINDS and any(0 <= p[1] - f <= 5 for f, _ in info["scenes"]):
            p[1] += 6
    base = os.path.join(a["out"], "dry", f"{label}.{seed}.{'strict' if a['strict'] else 'guarded'}")
    json.dump(info, open(base + ".json", "w"), indent=1)
    return info


def cell_name(scene, kind, seed):
    return f"{scene}.{kind}.{seed}"


def run_cell(a, g, label, scene, r, seed, kind, at):
    """one round trip; the result as a dict, written to OUT/cells-TAG/NAME.json"""
    name = cell_name(label, kind, seed)
    res = os.path.join(a["out"], "cells-" + a["tag"], name + ".json")
    work = os.path.join(a["out"], "work-" + a["tag"], name)
    seed_save = work + ".seed"
    save_folder(g, r, seed_save)
    frames = r.get("frames", a["frames"])
    last = at + frames + 1
    events = events_for(r, seed, last)
    if kind == "key":
        events += f";{at - KEY_BEFORE}:key:{KEY_HELD};{at + KEY_AFTER}:keyup:{KEY_HELD}"
    cmd = [sys.executable, "-I", ROUNDTRIP, "--bin", a["bin"], "--data", a["data"], "--game", g.game, "--at", str(at), "--frames", str(frames),
           "--events", events, "--out", work, "--saves", seed_save, "--shot-every", "120"]
    if a["bin2"]:
        cmd += ["--bin2", a["bin2"]]
    cmd += start_scene(r, scene)
    quiet()
    p = subprocess.run(cmd, env=run_env(a), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, preexec_fn=nice)
    text = p.stdout.decode("latin-1")
    shutil.rmtree(seed_save, ignore_errors=True)
    out = {"scene": label, "kind": kind, "seed": seed, "at": at, "rc": p.returncode, "status": "error", "detail": []}
    alog = os.path.join(work, "a.log")
    saved = None
    stop = ""
    if os.path.exists(alog):
        for raw in open(alog, "rb"):
            if raw.startswith(b"state: saved at frame"):
                saved = raw.decode("latin-1").split()
            elif b"strict mode" in raw and not stop:
                stop = raw.decode("latin-1").strip()[:200]
    if saved:
        out["saved_frame"], out["saved_scene"] = int(saved[4]), saved[-1]
    missing = sorted(set(re.findall(r"state: not yet serialized: (.*)", text)))
    if p.returncode == 0:
        out["status"] = "same"
    elif p.returncode == 1:
        out["status"] = "different"
        out["detail"] = [x for x in text.splitlines() if x.startswith(("trace differs", "  A:", "  B:", "picture differs", "a note only"))]
    elif p.returncode == 3:
        out["status"] = "refused"
        out["detail"] = missing
    else:
        other = [x for x in text.splitlines() if "state:" in x]
        if not saved and not other:
            # side A never saved and said nothing: a strict stop, the game over, or no save point from the frame on
            out["status"] = "stop" if stop or "side A ended with" in text and "ended with 0" not in text else "busy"
            out["detail"] = [stop] if stop else [x for x in text.splitlines() if x][-2:]
        else:
            out["status"] = "error"
            out["detail"] = other or text.splitlines()[-3:]
    if stop and out["status"] == "different":
        out["detail"].append(stop)
    os.makedirs(os.path.dirname(res), exist_ok=True)
    json.dump(out, open(res, "w"), indent=1)
    if out["status"] in ("same", "refused", "busy"):
        shutil.rmtree(work, ignore_errors=True)
    return out


def table(a, g, labels):
    folder = os.path.join(a["out"], "cells-" + a["tag"])
    cells = {}
    if os.path.isdir(folder):
        for f in os.listdir(folder):
            if f.endswith(".json"):
                c = json.load(open(os.path.join(folder, f)))
                cells[(c["scene"], c["kind"], c["seed"])] = c
    seeds = sorted({k[2] for k in cells})
    kinds = [k for k in KINDS if any(c[1] == k for c in cells)] + sorted({c[1] for c in cells if c[1] not in KINDS})
    short = {"same": "=", "different": "D", "refused": "R", "busy": "b", "stop": "S", "error": "E"}
    print(f"{g.game} {a['tag']}: a column per point, a letter per seed ({','.join(map(str, seeds))}): = same, D different, R refused, b busy, S stop, E error, . no such point")
    print("scene".ljust(24) + " ".join(k[:10].ljust(10) for k in kinds))
    count = {}
    for scene in labels:
        row = scene.ljust(24)
        for k in kinds:
            cell = ""
            for s in seeds:
                c = cells.get((scene, k, s))
                cell += short[c["status"]] if c else "."
                if c:
                    count[c["status"]] = count.get(c["status"], 0) + 1
            row += cell.ljust(11)
        print(row.rstrip())
    print(f"{len(g.scenes)} scenes, {len(labels)} entries, {sum(count.values())} cells: " + ", ".join(f"{v} {k}" for k, v in sorted(count.items())))
    for status in ("different", "refused", "busy", "stop", "error"):
        rows = [c for c in cells.values() if c["status"] == status]
        if not rows:
            continue
        print(f"\n{status}:")
        if status == "refused":
            per = {}
            for c in rows:
                for d in c["detail"]:
                    per.setdefault(c["scene"], set()).add(d)
            for scene in sorted(per):
                print(f"  {scene}: " + "; ".join(sorted(per[scene])))
        else:
            for c in sorted(rows, key=lambda c: (c["scene"], c["kind"], c["seed"])):
                print(f"  {cell_name(c['scene'], c['kind'], c['seed'])} at {c['at']}: " + " | ".join(d.strip() for d in c["detail"])[:400])
    return count


# --- comparing two states -------------------------------------------------------------------------------------

def sections(path):
    """a state zip's sections: [(tag, version, bytes)]"""
    d = zipfile.ZipFile(path).read("state.bin")
    if d[:4] != b"BMST":
        sys.exit(f"{path}: not a save state")
    at, out = 8, []
    while at < len(d):
        tag, ver, n = struct.unpack("<IIQ", d[at:at + 16])
        out.append((struct.pack("<I", tag & 0x7FFFFFFF).decode("latin-1"), ver, d[at + 16:at + 16 + n]))
        at += 16 + n
    return out


def records(b):
    """VARS / OBJS: a count, then per record str path, str type, u32 version, u32 n + object block, u32 n + type block"""
    def s(at):
        n = struct.unpack("<I", b[at:at + 4])[0]
        return b[at + 4:at + 4 + n], at + 4 + n
    out, at = {}, 4
    try:
        for _ in range(struct.unpack("<I", b[:4])[0]):
            path, at = s(at)
            typ, at = s(at)
            at += 4
            obj, at = s(at)
            own, at = s(at)
            out[path.decode("latin-1")] = (typ.decode("latin-1"), obj, own)
    except struct.error:
        return None
    return out


def first_diff(x, y):
    n = next((i for i in range(min(len(x), len(y))) if x[i] != y[i]), min(len(x), len(y)))
    return f"{len(x)} / {len(y)} bytes, first at {n}: {x[max(0, n - 8):n + 24].hex()} / {y[max(0, n - 8):n + 24].hex()}"


def diff_states(pa, pb):
    """what differs between two states, to the record. returns the number of differing parts"""
    sa, sb = sections(pa), sections(pb)
    da, db = {t: b for t, _, b in sa}, {t: b for t, _, b in sb}
    bad = 0
    for tag in [t for t, _, _ in sa] + [t for t in db if t not in da]:
        x, y = da.get(tag), db.get(tag)
        if x == y:
            continue
        bad += 1
        if x is None or y is None:
            print(f"{tag}: only in {'A' if y is None else 'B'}")
            continue
        ra, rb = (records(x), records(y)) if tag in ("VARS", "OBJS") else (None, None)
        if ra is None or rb is None:
            print(f"{tag}: {first_diff(x, y)}")
            continue
        for path in list(ra) + [p for p in rb if p not in ra]:
            u, v = ra.get(path), rb.get(path)
            if u == v:
                continue
            if u is None or v is None:
                print(f"{tag} {path}: only in {'A' if v is None else 'B'}")
            else:
                if u[1] != v[1]:
                    print(f"{tag} {path} ({u[0]}) object part: {first_diff(u[1], v[1])}")
                if u[2] != v[2]:
                    print(f"{tag} {path} ({u[0]}) own part: {first_diff(u[2], v[2])}")
        if list(ra) != list(rb) and set(ra) == set(rb):
            print(f"{tag}: the records' order differs")
    print(f"{bad} parts differ" if bad else "the two states are the same")
    return bad


def after_cell(a, g, cellname, k):
    """a cell again with a second save on each side k frames after the state; the two compared"""
    label, kind, seed = cellname.rsplit(".", 2)
    seed = int(seed)
    scene, r = next((s, r) for l, s, r in units(g, recipes(g.game)) if l == label)
    c = json.load(open(os.path.join(a["out"], "cells-" + a["tag"], cellname + ".json")))
    at = c["at"]
    work = os.path.join(a["out"], "after-" + a["tag"], cellname)
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    last = at + k + 3
    ev = events_for(r, seed, last)
    if kind == "key":
        ev += f";{at - KEY_BEFORE}:key:{KEY_HELD};{at + KEY_AFTER}:keyup:{KEY_HELD}"
    common = ["--data", a["data"], "--game", g.game, "--headless", "--events", ev]
    env = run_env(a)
    quiet()
    first = os.path.join(work, "first.zip")
    save_folder(g, r, os.path.join(work, "saveA"))
    cmd = [a["bin"]] + common + ["--frames", str(at + 400), "--save", os.path.join(work, "saveA"), "--state-save", first, "--at-frame", str(at),
                                 "--state-keep-saves", os.path.join(work, "saveB")]
    cmd += start_scene(r, scene)
    subprocess.run(cmd, env=env, stdout=subprocess.DEVNULL, stderr=open(os.path.join(work, "a.log"), "wb"), preexec_fn=nice)
    saved = next((int(x.split()[4]) for x in open(os.path.join(work, "a.log"), encoding="latin-1") if x.startswith("state: saved at frame")), None)
    if saved is None:
        sys.exit(f"side A did not save; {work}/a.log")
    # (side B's first save point is the end of the first frame it runs)
    k = max(k, 1)
    target = saved + k
    if True:
        za = os.path.join(work, "a2.zip")
        save_folder(g, r, os.path.join(work, "saveA2"))
        cmd = [a["bin"]] + common + ["--frames", str(target + 200), "--save", os.path.join(work, "saveA2"), "--state-save", za, "--at-frame", str(target)]
        cmd += start_scene(r, scene)
        subprocess.run(cmd, env=env, stdout=subprocess.DEVNULL, stderr=open(os.path.join(work, "a2.log"), "wb"), preexec_fn=nice)
    zb = os.path.join(work, "b2.zip")
    cmd = [a["bin2"] or a["bin"]] + common + ["--frames", str(target + 200), "--save", os.path.join(work, "saveB"), "--state-load", first,
                                                "--state-save", zb, "--at-frame", str(target)]
    subprocess.run(cmd, env=env, stdout=subprocess.DEVNULL, stderr=open(os.path.join(work, "b2.log"), "wb"), preexec_fn=nice)
    for z in (za, zb):
        if not os.path.exists(z):
            sys.exit(f"no {z}; logs in {work}")
    print(f"{cellname}: the state of frame {saved}, both sides saved again at frame {target} ({work})")
    return diff_states(za, zb)


def main():
    argv = sys.argv[1:]
    if not argv or "-h" in argv or "--help" in argv:
        print(__doc__.strip())
        return 0 if argv else 2
    flags = {"--strict", "--list", "--table", "--plan"}
    a = {"bin": "", "bin2": "", "data": "", "out": "", "scenes": "", "seeds": "1,2", "frames": "1800", "dry": "1500", "points": "", "jobs": "4",
         "tag": "", "redo": "", "strict": False, "list": False, "table": False, "plan": False, "after": "", "after-frames": "1", "recipes": ""}
    game, i = None, 0
    while i < len(argv):
        x = argv[i]
        if x == "--diff" and i + 2 < len(argv):
            return 1 if diff_states(argv[i + 1], argv[i + 2]) else 0
        if x in flags:
            a[x[2:]] = True
        elif x.startswith("--") and x[2:] in a and i + 1 < len(argv):
            i += 1
            a[x[2:]] = argv[i]
        elif game is None and not x.startswith("-"):
            game = x
        else:
            sys.exit(f"statesweep: what is {x}? (--help)")
        i += 1
    if not game or not a["out"]:
        sys.exit("statesweep: GAME and --out are needed (--help)")
    a["tag"] = a["tag"] or ("strict" if a["strict"] else "guarded") + ("-x" if a["bin2"] else "")
    a["frames"], a["dry"] = int(a["frames"]), int(a["dry"])
    a["out"] = os.path.abspath(a["out"])
    for k in ("bin", "bin2", "data"):
        a[k] = os.path.abspath(a[k]) if a[k] else ""
    if not a["data"]:
        a["data"] = os.path.join(ROOT, "build", "mac", "data")
    g = Game(a["data"], game)
    g.bin, g.out = a["bin"], a["out"]
    wanted = [s.upper() for s in a["scenes"].split(",") if s]
    todo = [u for u in units(g, recipes(game, a["recipes"])) if not wanted or u[1] in wanted or u[0] in wanted]
    labels = [u[0] for u in todo]
    if a["table"]:
        table(a, g, labels)
        return 0
    if a["list"]:
        for label, scene, r in todo:
            print(f"{label}\t{r['how']}\t{r['save'][:60] or '-'}\tenter {r['enter']}\t{r['events'][:80] or '-'}")
        return 0
    if not a["bin"]:
        sys.exit("statesweep: --bin is needed")
    if a["after"]:
        return 1 if after_cell(a, g, a["after"], int(a["after-frames"])) else 0
    seeds = [int(s) for s in a["seeds"].split(",")]
    kinds = [k for k in a["points"].split(",") if k]
    os.makedirs(a["out"], exist_ok=True)
    jobs = int(a["jobs"])

    # the dry runs, then the cells
    # (a row with no seeded input is one run whatever the seed)
    pairs = [(u, seed) for u in todo for seed in (seeds[:1] if u[2]["input"] == "none" else seeds)]
    with ThreadPoolExecutor(jobs) as ex:
        plans = list(ex.map(lambda p: plan(a, g, *p[0], p[1]), pairs))
    cells = []
    for ((label, scene, r), seed), info in zip(pairs, plans):
        if not info["plan"]:
            why = info["stop"] or ("never in the scene" if not info["entered"] else f"the dry run ended with {info['rc']}" if info["rc"] else "left at once")
            print(f"no points: {label} seed {seed}: {why} (scenes: {' '.join(n for _, n in info['scenes'])})", flush=True)
        if a["plan"]:
            print(f"{label} seed {seed}: " + " ".join(f"{k}@{f}" for k, f in info["plan"]) + f" (scenes: {' '.join(f'{n}@{f}' for f, n in info['scenes'])})")
            continue
        for kind, at in info["plan"]:
            if kinds and kind not in kinds:
                continue
            res = os.path.join(a["out"], "cells-" + a["tag"], cell_name(label, kind, seed) + ".json")
            if os.path.exists(res):
                old = json.load(open(res))
                if a["redo"] not in ("all", old["status"]):
                    continue
            cells.append((label, scene, r, seed, kind, at))
    if a["plan"]:
        return 0

    def one(c):
        label, scene, r, seed, kind, at = c
        out = run_cell(a, g, label, scene, r, seed, kind, at)
        print(f"{out['status']:9} {cell_name(label, kind, seed)} at {at}" + (": " + " | ".join(d.strip() for d in out["detail"])[:300] if out["detail"] else ""), flush=True)
        return out

    with ThreadPoolExecutor(jobs) as ex:
        list(ex.map(one, cells))
    print()
    count = table(a, g, labels)
    return 1 if count.get("different") or count.get("error") else 0


if __name__ == "__main__":
    sys.exit(main())
