"""the round trip's small game for the graphics objects (g2 graphics; tools/stateroundtrip.py --fixture g2):
animations in the middle of their events, two ANIMOs on one player, clones made and played at run time, PLAYRAND,
a reversed event, pictures sharing a CImage, a picture flipped and drawn onto, priorities changed among equals.
everything is driven by timers, so each save point finds another part of it under way."""
import argparse
import os
import struct
import sys


def event(name, images, loop_end):
    """an event record (0x43 bytes) with its image indexes and frame refs, each frame named and moved a little"""
    rec = bytearray(0x43)
    rec[0:len(name)] = name.encode()
    struct.pack_into("<H", rec, 0x20, len(images))
    struct.pack_into("<H", rec, 0x28, loop_end)
    out = bytes(rec) + b"".join(struct.pack("<H", i) for i in images)
    for k in range(len(images)):
        fname = (name + str(k)).encode() + b"\0"
        out += struct.pack("<IIhhIIIBBI", 1, 0, 3 * k, k, 0, 0, 0, 0xFF, 0, 0) + struct.pack("<I", len(fname)) + fname
    return out


def ann(frames, w, h, fps, events):
    """an NVP animation (CAnimo::Save3's layout, formats/ann.cpp animoSave3): frames of one colour each, no alpha"""
    s = bytearray(b"NVP\0") + struct.pack("<HHH", frames, 16, len(events))
    s += bytes(0x17 - len(s)) + struct.pack("<IIBH", fps, 0, 0xFF, 0)
    s += bytes(0x2C - len(s)) + struct.pack("<I", 0) + struct.pack("<I", 0)
    for e in events:
        s += e
    for i in range(frames):
        head = struct.pack("<HHHHHIH", w, h, 10 * i, 5, 0, w * h * 2, 0)
        s += head + bytes(0x34 - len(head))
    for i in range(frames):
        for k in range(w * h):
            edge = k < w or k >= w * (h - 1) or k % w in (0, w - 1)
            s += struct.pack("<H", 0x0000 if edge else (0x1863 * (i + 3)) & 0xFFFF)
    return bytes(s)


def write_fixture(root, pik, lines):
    dane = os.path.join(root, "dane")
    scene = os.path.join(dane, "app", "ep", "first")
    os.makedirs(scene)
    os.makedirs(os.path.join(dane, "app", "ep", "start"))
    with open(os.path.join(dane, "application.def"), "w", newline="") as f:
        f.write(lines(
            "OBJECT=STATEAPP", "STATEAPP:TYPE=APPLICATION", "STATEAPP:PATH=app", "STATEAPP:EPISODES=EP", "STATEAPP:STARTWITH=EP",
            "OBJECT=EP", "EP:TYPE=EPISODE", "EP:PATH=app\\ep", "EP:SCENES=START,FIRST", "EP:STARTWITH=START",
            "OBJECT=START", "START:TYPE=SCENE", "START:PATH=app\\ep\\start",
            "OBJECT=FIRST", "FIRST:TYPE=SCENE", "FIRST:PATH=app\\ep\\first", "FIRST:BACKGROUND=BACK.IMG"))
    with open(os.path.join(dane, "app", "ep", "start", "start.cnv"), "w", newline="") as f:
        f.write(lines("OBJECT=__INIT__", "__INIT__:TYPE=BEHAVIOUR", "__INIT__:CODE={EP^GOTO(\"FIRST\");}"))
    with open(os.path.join(dane, "app", "stateapp.cnv"), "w", newline="") as f:
        f.write(lines("OBJECT=GCOUNT", "GCOUNT:TYPE=INTEGER", "GCOUNT:VALUE=0"))
    with open(os.path.join(dane, "app", "ep", "ep.cnv"), "w", newline="") as f:
        f.write(lines("OBJECT=EPTICKS", "EPTICKS:TYPE=INTEGER", "EPTICKS:VALUE=0"))
    with open(os.path.join(scene, "first.cnv"), "w", newline="") as f:
        f.write(lines(
            "OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=0",
            "OBJECT=DONE", "DONE:TYPE=INTEGER", "DONE:VALUE=0",
            "OBJECT=X", "X:TYPE=INTEGER", "X:VALUE=0",
            "OBJECT=Y", "Y:TYPE=INTEGER", "Y:VALUE=0",
            # AN and AN2 are of one file: one player. AN3 has its own, and gets clones
            "OBJECT=AN", "AN:TYPE=ANIMO", "AN:FILENAME=WALK.ANN", "AN:TOCANVAS=TRUE", "AN:VISIBLE=TRUE", "AN:PRIORITY=4", "AN:FPS=12",
            "AN:ONFINISHED^ONCE={DONE^ADD(1);AN^PLAY(\"RUN\");}", "AN:ONFRAMECHANGED={GCOUNT^ADD(1);}",
            "OBJECT=AN2", "AN2:TYPE=ANIMO", "AN2:FILENAME=WALK.ANN", "AN2:TOCANVAS=TRUE", "AN2:VISIBLE=TRUE", "AN2:PRIORITY=2",
            "OBJECT=AN3", "AN3:TYPE=ANIMO", "AN3:FILENAME=TURN.ANN", "AN3:TOCANVAS=TRUE", "AN3:VISIBLE=TRUE", "AN3:PRIORITY=2", "AN3:FPS=7",
            "AN3:ONFINISHED={DONE^ADD(100);}",
            "OBJECT=I1", "I1:TYPE=IMAGE", "I1:FILENAME=BOX.IMG", "I1:VISIBLE=TRUE", "I1:TOCANVAS=TRUE", "I1:PRIORITY=2",
            "OBJECT=I2", "I2:TYPE=IMAGE", "I2:FILENAME=BOX.IMG", "I2:VISIBLE=TRUE", "I2:TOCANVAS=TRUE", "I2:PRIORITY=2",
            "OBJECT=I3", "I3:TYPE=IMAGE", "I3:FILENAME=WIDE.IMG", "I3:VISIBLE=TRUE", "I3:TOCANVAS=TRUE", "I3:PRIORITY=3",
            "OBJECT=BSTEP", "BSTEP:TYPE=BEHAVIOUR",
            "BSTEP:CODE={N^INC();X^SET(RANDOM^GET(600));Y^SET(RANDOM^GET(400));I3^SETPOSITION(X,Y);AN3^MOVE(3,2);EPTICKS^ADD(1);}",
            "OBJECT=T", "T:TYPE=TIMER", "T:ELAPSE=130", "T:ONTICK=BSTEP",
            # every part at its own time: 1 s apart, so the save points (2.5 s, 6.7 s, 15 s) are between them
            "OBJECT=T2", "T2:TYPE=TIMER", "T2:ELAPSE=1000",
            "T2:ONTICK^1={AN^PLAY(\"ONCE\");I1^SETPRIORITY(2);}",
            "T2:ONTICK^2={AN3^CLONE(2);AN3_1^SETPOSITION(300,100);AN3_2^SETPOSITION(400,300);AN3_2^PLAY(\"RUN\");}",
            "T2:ONTICK^3={AN3^PLAYRAND(120,2,\"ONCE\");I3^FLIPH();}",
            "T2:ONTICK^4={AN3_1^PLAYREVERSE(\"ONCE\");I2^SETOPACITY(120);}",
            "T2:ONTICK^5={AN3_2^DRAWONTO(\"I3\");AN^PAUSE();}",
            "T2:ONTICK^6={AN^RESUME();AN3_1^SETPRIORITY(9);AN3_1^FLIPV();}",
            # AN and I1 load a file of their own while AN2 and I2 still hold their first player and CImage: the new
            # ones are no script object's
            "T2:ONTICK^7={AN^LOAD(\"SOLO.ANN\");AN^PLAY(\"RUN\");I1^LOAD(\"SOLO.IMG\");I1^SETPOSITION(500,60);}",
            "T2:ONTICK^8={I2^LOAD(\"WIDE.IMG\");AN2^HIDE();}",
            "T2:ONTICK^10={AN3^CLONE();AN3_3^SETFRAME(\"RUN\",1);AN3_3^SETOPACITY(90);}",
            "T2:ONTICK^12={AN2^LOAD(\"TURN.ANN\");AN2^SHOW();AN2^PLAY(\"RUN\");}",
            "OBJECT=__INIT__", "__INIT__:TYPE=BEHAVIOUR",
            "__INIT__:CODE={AN^PLAY(\"RUN\");AN3^SETPOSITION(120,200);AN3^PLAY(\"RUN\");I2^SETPOSITION(60,40);I3^SETPOSITION(200,150);}"))
    walk = [event("RUN", [0, 1, 2], 2), event("ONCE", [3, 1], 0)]
    with open(os.path.join(scene, "walk.ann"), "wb") as f:
        f.write(ann(4, 24, 16, 12, walk))
    turn = [event("RUN", [0, 1, 2, 3, 4], 4), event("ONCE", [4, 2, 0], 0)]
    with open(os.path.join(scene, "turn.ann"), "wb") as f:
        f.write(ann(5, 30, 20, 7, turn))
    with open(os.path.join(scene, "solo.ann"), "wb") as f:
        f.write(ann(3, 16, 16, 9, [event("RUN", [0, 1, 2], 2)]))
    with open(os.path.join(scene, "solo.img"), "wb") as f:
        f.write(pik(20, 20, 0xFFE0))
    with open(os.path.join(scene, "box.img"), "wb") as f:
        f.write(pik(48, 32, 0xF800))
    with open(os.path.join(scene, "wide.img"), "wb") as f:
        f.write(pik(120, 90, 0x07FF))
    with open(os.path.join(scene, "back.img"), "wb") as f:
        f.write(pik(800, 600, 0x2104))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("dir", help="the folder the game is written into (bloomoo --data DIR)")
    a = ap.parse_args()
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import stateroundtrip
    write_fixture(a.dir, stateroundtrip.pik, stateroundtrip.lines)


if __name__ == "__main__":
    main()
