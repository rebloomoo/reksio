#!/usr/bin/env python3
"""the physics fixture of tools/stateroundtrip.py (--fixture ode, run as riwc): a WORLD on Sekai and ode. its .sek
is a trimesh floor; the scene's scripts add boxes and spheres that fall on it, a static box, a hinge between two
bodies, forces from a timer, and a body that is removed and added again (the lists' orders become history, the
floor keeps a cache entry of a geom that is gone). every body moves a picture through LINK, so the pixels follow
the simulation."""
import argparse
import os
import struct
import sys


def sek(y, x0, x1, z0, z1):
    """a version 2 .sek of one object chunk: a static trimesh, a floor at Sekai's y, both windings"""
    quad = [((x0, y, z0), (x1, y, z0), (x1, y, z1)), ((x0, y, z0), (x1, y, z1), (x0, y, z1))]
    tris = quad + [(c, b, a) for a, b, c in quad]
    body = struct.pack("<II", 900, len(tris))
    for tri in tris:
        body += b"M\0"
        for v in tri:
            body += struct.pack("<3f", *v) + bytes(20)
    return b"SEKAI81080701915002" + struct.pack("<i", 1) + struct.pack("<ii", 1, len(body)) + body


def write_fixture(root, pik, lines):
    dane = os.path.join(root, "dane")
    scene = os.path.join(dane, "app", "ep", "first")
    os.makedirs(scene)
    with open(os.path.join(dane, "application.def"), "w", newline="") as f:
        f.write(lines(
            "OBJECT=STATEAPP", "STATEAPP:TYPE=APPLICATION", "STATEAPP:PATH=app", "STATEAPP:EPISODES=EP", "STATEAPP:STARTWITH=EP",
            "OBJECT=EP", "EP:TYPE=EPISODE", "EP:PATH=app\\ep", "EP:SCENES=FIRST", "EP:STARTWITH=FIRST",
            "OBJECT=FIRST", "FIRST:TYPE=SCENE", "FIRST:PATH=app\\ep\\first", "FIRST:DLLS=WORLD"))
    with open(os.path.join(dane, "app", "stateapp.cnv"), "w", newline="") as f:
        f.write(lines("OBJECT=GCOUNT", "GCOUNT:TYPE=INTEGER", "GCOUNT:VALUE=0"))
    with open(os.path.join(dane, "app", "ep", "ep.cnv"), "w", newline="") as f:
        f.write(lines("OBJECT=EPTICKS", "EPTICKS:TYPE=INTEGER", "EPTICKS:VALUE=0"))
    rows = ["OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=0", "OBJECT=HITS", "HITS:TYPE=INTEGER", "HITS:VALUE=0",
            "OBJECT=W", "W:TYPE=WORLD", "W:FILENAME=FLOOR.SEK"]
    for i in range(1, 7):
        rows += ["OBJECT=IMG%d" % i, "IMG%d:TYPE=IMAGE" % i, "IMG%d:FILENAME=BOX%d.IMG" % (i, i), "IMG%d:VISIBLE=TRUE" % i,
                 "IMG%d:TOCANVAS=TRUE" % i, "IMG%d:PRIORITY=%d" % (i, i), "IMG%d:ONSIGNAL^ANY={HITS^ADD(1);}" % i]
    rows += [
        # id, mass, mu, friction, bounce, bounce velocity, max velocity, dynamic, type (0 box, 2 sphere), size
        "OBJECT=BBOX", "BBOX:TYPE=BEHAVIOUR",
        "BBOX:CODE={W^ADDBODY($1,1.0,0.5,0.5,0.3,0.1,400.0,1,0,24,24,24);W^SETPOSITION($1,$3,$4,0);W^LINK($1,$2);}",
        "OBJECT=BBALL", "BBALL:TYPE=BEHAVIOUR",
        "BBALL:CODE={W^ADDBODY($1,1.0,0.5,0.5,0.6,0.1,400.0,1,2,12,12,12);W^SETPOSITION($1,$3,$4,0);W^LINK($1,$2);}",
        "OBJECT=BMOVE", "BMOVE:TYPE=BEHAVIOUR", "BMOVE:CODE={W^MOVEOBJECTS();}",
        "OBJECT=BPUSH", "BPUSH:TYPE=BEHAVIOUR", "BPUSH:CODE={N^ADD(1);W^ADDFORCE(1,3000,9000,0);W^ADDFORCE(4,-2500,7000,0);}",
        # the ball goes and comes back under its id: last in Sekai's list, first in ode's
        "OBJECT=BSWAP", "BSWAP:TYPE=BEHAVIOUR",
        "BSWAP:CODE={W^REMOVEOBJECT(5);BBALL^RUN(5,\"IMG5\",420,60);W^SETVELOCITY(5,-40,0,0);}",
        "OBJECT=T", "T:TYPE=TIMER", "T:ELAPSE=20", "T:ONTICK=BMOVE",
        "OBJECT=T2", "T2:TYPE=TIMER", "T2:ELAPSE=1300", "T2:ONTICK=BPUSH",
        "OBJECT=T3", "T3:TYPE=TIMER", "T3:ELAPSE=2300", "T3:ONTICK=BSWAP",
        "OBJECT=__INIT__", "__INIT__:TYPE=BEHAVIOUR",
        "__INIT__:CODE={W^SETGRAVITY(0,-100,0);BBOX^RUN(1,\"IMG1\",200,100);BBOX^RUN(2,\"IMG2\",230,40);"
        "BBALL^RUN(3,\"IMG3\",500,80);BBALL^RUN(4,\"IMG4\",510,20);BBALL^RUN(5,\"IMG5\",420,60);"
        "W^ADDBODY(6,1.0,0.5,0.5,0.3,0.1,400.0,0,0,24,60,24);W^SETPOSITION(6,640,470,0);W^LINK(6,\"IMG6\");"
        "W^JOIN(1,2,215,70,0,0,-180,180,0,1,0);W^SETVELOCITY(3,120,0,0);W^START();}"]
    with open(os.path.join(scene, "first.cnv"), "w", newline="") as f:
        f.write(lines(*rows))
    # the floor at screen y 500 (Sekai's y is 300 - screen y)
    with open(os.path.join(scene, "floor.sek"), "wb") as f:
        f.write(sek(-200.0, -900.0, 900.0, -200.0, 200.0))
    for i, color in enumerate((0xF800, 0x07E0, 0x001F, 0xFFE0, 0xF81F, 0x07FF), 1):
        with open(os.path.join(scene, "box%d.img" % i), "wb") as f:
            f.write(pik(24, 24, color))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("dir", help="the folder the game is written into (bloomoo --data DIR --game riwc)")
    a = ap.parse_args()
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import stateroundtrip
    write_fixture(a.dir, stateroundtrip.pik, stateroundtrip.lines)


if __name__ == "__main__":
    main()
