#!/usr/bin/env python3
"""a save state loads on changed game data, with no word ("load save states even when game data
changed, no warnings"; engine/state/savestate.cpp checkCnvs, Ctx::dataChanged).

run A saves a state of the game's start (--state-save at frame 300). then a throwaway copy of the packed data: every
file a link to the real one, but <game>_cnv.bin written again with the state's scene cnv changed (an object added,
one of its variables' start values changed). run B loads the state on that copy: "state: loaded" with no "refused"
line and no "not yet serialized", and runs on to its last frame. run C loads it on the real data, the same. the real
data is never written.

usage: statedata_test.py BLOOMOO PACKED_DATA [GAME]
exits 77 (skipped) when the game is not packed there. ctest runs it as state_data.
"""
import io
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
import zlib


def unpack(blob):
    """a <game>_cnv.bin (formats/cnvpack.h): its key and [(name, bytes)] in its order"""
    assert blob[:4] == b"BCZ1", "not a script pack"
    key, d = blob[4:20], zlib.decompress(blob[20:], -15)
    n = struct.unpack("<I", d[:4])[0]
    at, rows = 4, []
    for _ in range(n):
        size = struct.unpack("<I", d[at:at + 4])[0]
        name = d[at + 4:at + 4 + size]
        at += 4 + size
        rows.append((name, *struct.unpack("<II", d[at:at + 8])))
        at += 8
    return key, [(name, d[at + o:at + o + s]) for name, o, s in rows]


def pack(key, files):
    head, body = [struct.pack("<I", len(files))], []
    off = 0
    for name, data in files:
        head.append(struct.pack("<I", len(name)) + name + struct.pack("<II", off, len(data)))
        body.append(data)
        off += len(data)
    c = zlib.compressobj(9, zlib.DEFLATED, -15)
    return b"BCZ1" + key + c.compress(b"".join(head + body)) + c.flush()


def main():
    if len(sys.argv) < 3 or sys.argv[1] in ("-h", "--help"):
        print(__doc__)
        return 0 if len(sys.argv) > 1 and sys.argv[1] in ("-h", "--help") else 2
    exe, data = sys.argv[1], sys.argv[2]
    game = sys.argv[3] if len(sys.argv) > 3 else "rikn"
    blobPath = os.path.join(data, game, game + "_cnv.bin")
    if not os.path.isfile(blobPath):
        print(f"{game} is not packed in {data}, skipped")
        return 77
    tmp = tempfile.mkdtemp(prefix="state-data-")
    try:
        env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_VIDEO_DRIVER="dummy", SDL_AUDIODRIVER="dummy", SDL_AUDIO_DRIVER="dummy",
                   BLOOMOO_SETTINGS=os.path.join(tmp, "settings.ini"),
                   # (the packed game's own save and state folders are under HOME whatever --save says: the test's own)
                   HOME=os.path.join(tmp, "home"))
        os.makedirs(env["HOME"], exist_ok=True)

        def run(name, d, *args):
            save = os.path.join(tmp, "save-" + name)
            os.makedirs(save, exist_ok=True)
            p = subprocess.run([exe, "--data", d, "--save", save, "--game", game, "--headless"] + list(args), env=env,
                               stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, timeout=600)
            log = p.stderr.decode("latin-1")
            open(os.path.join(tmp, name + ".log"), "w").write(log)
            if p.returncode != 0:
                sys.exit(f"run {name} ended with {p.returncode}:\n" + "\n".join(log.split("\n")[-20:]))
            return log

        state = os.path.join(tmp, "s.zip")
        log = run("a", data, "--frames", "400", "--state-save", state, "--at-frame", "300")
        if not re.search(r"^state: saved at frame \d+", log, re.M):
            sys.exit("run a saved no state:\n" + log[-2000:])
        meta = json.loads(zipfile.ZipFile(state).read("state.json"))
        scene = meta["scene"].lower()

        # the copy: links to every file, the script pack written again
        copy = os.path.join(tmp, "data")
        for root, dirs, files in os.walk(data):
            rel = os.path.relpath(root, data)
            os.makedirs(os.path.join(copy, rel), exist_ok=True)
            for f in files:
                src = os.path.join(root, f)
                if os.path.abspath(src) != os.path.abspath(blobPath):
                    os.symlink(os.path.abspath(src), os.path.join(copy, rel, f))
        key, files = unpack(open(blobPath, "rb").read())
        hit = [i for i, (n, _) in enumerate(files) if n.decode("latin-1").lower().replace("\\", "/").endswith("/" + scene + ".cnv")]
        if not hit:
            sys.exit(f"no cnv of the scene {scene} in the pack")
        i = hit[0]
        name, text = files[i]
        changed = text + b"\nOBJECT=STATEDATATEST\nSTATEDATATEST:TYPE=INTEGER\nSTATEDATATEST:VALUE=5\n"
        # a variable's start value, where the cnv has one
        changed, n = re.subn(rb"(?im)^([A-Z0-9_]+:VALUE=)(\d+)\s*$", lambda m: m.group(1) + str(int(m.group(2)) + 1).encode(), changed, count=1)
        files[i] = (name, changed)
        open(os.path.join(copy, game, game + "_cnv.bin"), "wb").write(pack(key, files))
        print(f"{game}: state of {meta['scene']} at frame 300; {name.decode('latin-1')} changed ({'a value and ' if n else ''}an object added)")

        for side, d in (("b", copy), ("c", data)):
            log = run(side, d, "--frames", "200", "--state-load", state)
            bad = [r for r in log.split("\n") if r.startswith("state:") and ("refused" in r or "not yet serialized" in r or "changed" in r)]
            if bad:
                sys.exit(f"run {side}: " + "\n".join(bad))
            m = re.search(r"^state: loaded at frame \d+ pass \d+ clock \d+ scene (\S+)", log, re.M)
            if not m:
                sys.exit(f"run {side} loaded no state:\n" + log[-2000:])
            if m.group(1).lower() != scene:
                sys.exit(f"run {side} loaded into {m.group(1)}, the state is of {meta['scene']}")
            print(f"run {side} ({'changed' if d == copy else 'real'} data): {m.group(0)}")
        # ric: a state saved by a game that started from a state, the save folder shared. the game writes
        # common/page.img into the save folder (SERVER^SAVE("$COMMON\\PAGE.IMG")) after the second save: that file
        # is the saves', never rolled back, and no changed game data (it was refused: "the game data changed:
        # common/page.img")
        if os.path.isdir(os.path.join(data, "ric")):
            shared = os.path.join(tmp, "save-ric")
            os.makedirs(shared, exist_ok=True)

            def ric(name, *args):
                p = subprocess.run([exe, "--data", data, "--save", shared, "--game", "ric", "--headless"] + list(args), env=env,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, timeout=600)
                log = p.stderr.decode("latin-1")
                if p.returncode != 0 or [r for r in log.split("\n") if r.startswith("state:") and "refused" in r]:
                    sys.exit(f"ric {name} ended with {p.returncode}:\n" + "\n".join(log.split("\n")[-20:]))
                return log
            s1, s2 = os.path.join(tmp, "ric1.zip"), os.path.join(tmp, "ric2.zip")
            ric("save", "--frames", "400", "--state-save", s1, "--at-frame", "300")
            ric("save again", "--state-load", s1, "--frames", "3000", "--state-save", s2, "--at-frame", "400")
            if not os.path.isfile(os.path.join(shared, "common", "page.img")):
                sys.exit("ric wrote no common/page.img into the save folder: the case is not reached")
            log = ric("load", "--state-load", s2, "--frames", "500")
            m = re.search(r"^state: loaded at .*$", log, re.M)
            if not m:
                sys.exit("ric: the state of a state loaded nothing:\n" + log[-2000:])
            print("ric, a state of a state with common/page.img in the save folder since:", m.group(0))
        print("ok")
        return 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
