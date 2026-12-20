#!/usr/bin/env python3
"""the physics fixture of tools/stateroundtrip.py (--fixture newton, a rikwa game): an INERTIA object whose world
comes from a .ine file (a wall, a floor, a ball) and from script calls a timer makes as it counts: balls and a box
made, linked to pictures, pushed, deleted and made again under a freed id, damping, material and gravity changed.
a ball's transform and collision signals move counters and a picture, so the trace and the pixels follow the
bodies; BLOOMOO_TRACEPHYS adds every body's floats at every step."""
import argparse
import os
import struct
import sys


def ine():
    """WORLD.INE as Inertia.dll 0x1000a910 reads it: id, type, a skipped word, material, x, y, rotation, then a
    box's (1) or sphere's (2) mass and sizes, or a wall's (7) points"""
    def head(i, kind, material, x, y, rot=0.0):
        return struct.pack("<iiiifff", i, kind, 0, material, x, y, rot)
    wall = [(40, 560), (760, 560), (760, 40), (40, 40), (40, 560)]
    return (b"INE1" + struct.pack("<I", 4) +
            head(0, 7, 0, 0, 0) + struct.pack("<I", len(wall)) + b"".join(struct.pack("<ff", *p) for p in wall) +
            head(1, 1, 7, 400, 500) + struct.pack("<ffff", 0, 500, 20, 20) +
            head(2, 2, 0, 300, 100) + struct.pack("<ffff", 2, 20, 20, 20) +
            head(3, 1, 0, 330, 300, 0.3) + struct.pack("<ffff", 3, 60, 30, 20))


def write_fixture(root, pik, lines):
    dane = os.path.join(root, "dane")
    scene = os.path.join(dane, "app", "ep", "first")
    os.makedirs(scene)
    with open(os.path.join(dane, "application.def"), "w", newline="") as f:
        f.write(lines(
            "OBJECT=STATEAPP", "STATEAPP:TYPE=APPLICATION", "STATEAPP:PATH=app", "STATEAPP:EPISODES=EP", "STATEAPP:STARTWITH=EP",
            "OBJECT=EP", "EP:TYPE=EPISODE", "EP:PATH=app\\ep", "EP:SCENES=FIRST", "EP:STARTWITH=FIRST",
            "OBJECT=FIRST", "FIRST:TYPE=SCENE", "FIRST:PATH=app\\ep\\first", "FIRST:DLLS=INERTIA"))
    with open(os.path.join(dane, "app", "stateapp.cnv"), "w", newline="") as f:
        f.write(lines("OBJECT=GCOUNT", "GCOUNT:TYPE=INTEGER", "GCOUNT:VALUE=0"))
    with open(os.path.join(dane, "app", "ep", "ep.cnv"), "w", newline="") as f:
        f.write(lines("OBJECT=EPTICKS", "EPTICKS:TYPE=INTEGER", "EPTICKS:VALUE=0"))

    def at(step, name):
        return f'@IF("STEP","_","{step}","{name}","");'
    rows = []
    for n in ("STEP", "NT", "NC", "NG", "PX", "PY", "ID", "IB"):
        rows += ["OBJECT=" + n, n + ":TYPE=INTEGER", n + ":VALUE=0"]
    rows += ["OBJECT=SP", "SP:TYPE=DOUBLE", "SP:VALUE=0"]
    for i, color in enumerate((0xF800, 0x07E0, 0x001F, 0xFFE0), 1):
        name = "P%d" % i
        with open(os.path.join(scene, name.lower() + ".img"), "wb") as f:
            f.write(pik(20, 20, color))
        rows += ["OBJECT=" + name, name + ":TYPE=IMAGE", name + ":FILENAME=" + name + ".IMG", name + ":VISIBLE=TRUE",
                 name + ":TOCANVAS=TRUE", name + ":PRIORITY=%d" % (2 + i)]
    rows += [
        # the ball of the file: its handlers run inside a step, at the step's precision
        "P1:ONSIGNAL^TRANSFORM={NT^INC();PX^SET(EW^GETPOSITIONX(2));PY^SET(EW^GETPOSITIONY(2));SP^SET(EW^GETSPEED(2));}",
        "P1:ONSIGNAL^COLLISION={NC^INC();P4^MOVE(1,0);}",
        "P2:ONSIGNAL^TRANSFORM={NG^INC();}",
        "P2:ONSIGNAL^TRIGGER={GCOUNT^INC();}",
        "OBJECT=EW", "EW:TYPE=INERTIA",
        "OBJECT=BBALL", "BBALL:TYPE=BEHAVIOUR",
        "BBALL:CODE={ID^SET(EW^CREATESPHERE(2,10,10,10));EW^SETPOSITION(ID,310,60);EW^LINK(ID,\"P2\",TRUE,TRUE);}",
        "OBJECT=BBOX", "BBOX:TYPE=BEHAVIOUR",
        "BBOX:CODE={IB^SET(EW^CREATEBOX(3,40,30,20));EW^SETPOSITION(IB,290,20);EW^LINK(IB,\"P3\",TRUE,FALSE);}",
        "OBJECT=BDEL", "BDEL:TYPE=BEHAVIOUR", "BDEL:CODE={EW^DELETEBODY(ID);}",
        # the freed id and slot go to a ball of another kind, made while the others rest
        "OBJECT=BAGAIN", "BAGAIN:TYPE=BEHAVIOUR",
        "BAGAIN:CODE={ID^SET(EW^CREATESPHERE(1,10,10,10));EW^SETPOSITION(ID,500,80);EW^LINK(ID,\"P2\",TRUE,TRUE);"
        "EW^SETVELOCITY(ID,-2,0);EW^SETMATERIAL(ID,\"BOUNCY\");}",
        "OBJECT=BDAMP", "BDAMP:TYPE=BEHAVIOUR", "BDAMP:CODE={EW^SETLINEARDAMPING(2,0.5);EW^UNLINK(IB);EW^SETMATERIAL(ID,\"TRIGGER\");}",
        "OBJECT=BGRAV", "BGRAV:TYPE=BEHAVIOUR", "BGRAV:CODE={EW^SETGRAVITY(2,5);EW^SETMATERIAL(ID,\"DEFAULT\");}",
        "OBJECT=BBACK", "BBACK:TYPE=BEHAVIOUR", "BBACK:CODE={EW^SETGRAVITY(0,-9.81);EW^SETPOSITION(2,200,100);}",
        "OBJECT=BSTEP", "BSTEP:TYPE=BEHAVIOUR",
        "BSTEP:CODE={STEP^INC();EW^TICK();EW^ADDFORCE(2,3,0);" + at(10, "BBALL") + at(30, "BBOX") + at(60, "BDEL") +
        at(75, "BAGAIN") + at(120, "BDAMP") + at(200, "BGRAV") + at(260, "BBACK") + "}",
        "OBJECT=T", "T:TYPE=TIMER", "T:ELAPSE=30", "T:ONTICK=BSTEP",
        "OBJECT=__INIT__", "__INIT__:TYPE=BEHAVIOUR", "__INIT__:CODE={EW^LOAD(\"WORLD.INE\");EW^LINK(2,\"P1\",TRUE,TRUE);EW^RESETTIMER();}"]
    with open(os.path.join(scene, "first.cnv"), "w", newline="") as f:
        f.write(lines(*rows))
    with open(os.path.join(scene, "world.ine"), "wb") as f:
        f.write(ine())


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("dir", help="the folder the game is written into (bloomoo --game rikwa --data DIR)")
    a = ap.parse_args()
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import stateroundtrip
    write_fixture(a.dir, stateroundtrip.pik, stateroundtrip.lines)


if __name__ == "__main__":
    main()
