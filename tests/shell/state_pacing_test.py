#!/usr/bin/env python3
"""a save state holds the shown game's pacing as the loop runs on with it (app_main.cpp, the save's HostLoop).

a shown game (no --headless; sdl's dummy video and audio) with logicHz flips at the vblank: the loop asks after each
pass whether it flipped (VblankPacer::passed) and a save asks it for its own pass first. the state has to hold the
pacing of after that question: it held the one of before. for each save point: run A saves there and writes its
"state: pacing" line (the loop's clock and the game's, the game time owed, the pass pacer's debt, the vblank gap, the vblank of the last
flip), run B loads the state and writes the line of what it took over. the two are the same.

the save points: four in the game's start (SCENE, "-" for its own; animations run, every one has flips behind it) and,
for rikn, two at a goto forced at frame 50: the save waits for the scene's hold and comes in the frame the hold ends,
whose last pass the loop has not asked yet. there the save asks the vblank itself ("state: the save asked the vblank
for its pass"), which is the case the state held the old pacing in: with the old order the loaded line has the flip
of before the scene (1033 against 1766). rikn's run has to reach it.

then a chain between the two kinds of run: a state saved on the fixed clock (--headless), loaded and saved again by a
shown game, loaded and saved again on the fixed clock, loaded by a shown game. every load has the pacing of the save
before it: a save wrote the kind of the state its run had loaded, and the load after it took the wrong clock (the
game's time seconds back, the last flip's vblank that far ahead: a shown game ran no pass again).

usage: state_pacing_test.py BLOOMOO PACKED_DATA [GAME [SCENE]]
exits 77 (skipped) when the game is not packed there. ctest runs it as state_pacing.
"""
import atexit
import os
import shutil
import subprocess
import sys
import tempfile


def pacing(log):
    return [r for r in log.split("\n") if r.startswith("state: pacing ")]


def main():
    if len(sys.argv) < 3 or sys.argv[1] in ("-h", "--help"):
        print(__doc__)
        return 0 if len(sys.argv) > 1 and sys.argv[1] in ("-h", "--help") else 2
    exe, data = sys.argv[1], sys.argv[2]
    game = sys.argv[3] if len(sys.argv) > 3 else "rikn"
    scene = sys.argv[4] if len(sys.argv) > 4 else "-"
    if not os.path.isdir(os.path.join(data, game)):
        print(f"{game} is not packed in {data}, skipped")
        return 77
    tmp = tempfile.mkdtemp(prefix="state-pacing-")
    # removed when the test ends, passed or failed; BLOOMOO_KEEP_TMP=1 keeps it
    if os.environ.get("BLOOMOO_KEEP_TMP") != "1":
        atexit.register(shutil.rmtree, tmp, True)
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_VIDEO_DRIVER="dummy", SDL_AUDIODRIVER="dummy", SDL_AUDIO_DRIVER="dummy",
               BLOOMOO_FIXEDRANDOM="1", BLOOMOO_SETTINGS=os.path.join(tmp, "settings.ini"))
    common = [exe, "--data", data, "--game", game]
    flipped = asked = 0
    points = [(at, scene, "") for at in (90, 131, 177, 240)]
    if game == "rikn":
        points += [(at, "MENUSLOTY", "50:goto:MAPA") for at in (50, 51)]
    for n, (at, sc, events) in enumerate(points):
        state = os.path.join(tmp, f"s{n}.zip")
        a = subprocess.run(common + (["--scene", sc] if sc != "-" else []) + (["--events", events] if events else []) + ["--save", os.path.join(tmp, f"a{n}"), "--state-save", state, "--at-frame", str(at),
                                     "--state-keep-saves", os.path.join(tmp, f"b{n}"), "--frames", str(at + 60)],
                           env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors="replace")
        saved = pacing(a.stderr)
        if a.returncode != 0 or len(saved) != 1 or not os.path.exists(state):
            print(f"save at {at}: exit {a.returncode}, {len(saved)} pacing lines")
            print("\n".join(r for r in a.stderr.split("\n") if r.startswith("state:")))
            return 1
        b = subprocess.run(common + ["--save", os.path.join(tmp, f"b{n}"), "--state-load", state, "--frames", "0"],
                           env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors="replace")
        loaded = pacing(b.stderr)
        if b.returncode != 0 or len(loaded) != 1:
            print(f"load of {at}: exit {b.returncode}, {len(loaded)} pacing lines")
            print("\n".join(r for r in b.stderr.split("\n") if r.startswith("state:")))
            return 1
        print(f"at {at}: saved  {saved[0]}\n        loaded {loaded[0]}")
        if saved != loaded:
            print("FAIL the loaded game's pacing is not the saving game's")
            return 1
        flipped += " flip 0" not in saved[0]
        asked += "state: the save asked the vblank for its pass" in a.stderr
    # a state handed on between the two kinds of run: saved on the fixed clock (--headless), loaded and saved again by
    # a shown game, loaded and saved again on the fixed clock. each load goes on at the pacing of the save before it
    chain = [(True, 120), (False, 200), (True, 260)]
    state, before, keep = None, None, None
    for n, (headless, at) in enumerate(chain + [(False, None)]):
        kind = "fixed clock" if headless else "shown"
        args = common + (["--headless"] if headless else []) + ["--save", keep or os.path.join(tmp, "c0")]
        if state:
            args += ["--state-load", state]
        elif scene != "-":
            args += ["--scene", scene]
        if at is None:
            args += ["--frames", "0"]
        else:
            nxt, keep = os.path.join(tmp, f"c{n}.zip"), os.path.join(tmp, f"c{n + 1}")
            args += ["--state-save", nxt, "--at-frame", str(at), "--state-keep-saves", keep, "--frames", str(at + 20)]
        r = subprocess.run(args, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors="replace")
        lines = pacing(r.stderr)
        want = (1 if state else 0) + (0 if at is None else 1)
        if r.returncode != 0 or len(lines) != want:
            print(f"chain {n} ({kind}): exit {r.returncode}, {len(lines)} pacing lines, wanted {want}")
            print("\n".join(x for x in r.stderr.split("\n") if x.startswith("state:")))
            return 1
        if state:
            print(f"chain {n} ({kind}): saved  {before}\n                loaded {lines[0]}")
            if lines[0] != before:
                print(f"FAIL a {kind} run loaded another pacing than the run before it saved")
                return 1
        if at is not None:
            state, before = nxt, lines[-1]
    # a game that never flipped in these runs paces nothing: the check would say nothing
    if not flipped:
        print("FAIL no save point had a flip behind it")
        return 1
    if game == "rikn" and not asked:
        print("FAIL no save point where the save asked the vblank itself")
        return 1
    print(f"state pacing: ok, {len(points)} save points, {asked} where the save asked the vblank itself")
    return 0


if __name__ == "__main__":
    sys.exit(main())
