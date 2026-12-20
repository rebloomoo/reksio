#!/usr/bin/env python3
"""the save state round trip: save, go on, load in a new process, go on, compare.

  side A  runs to frame P with the recorded input, saves the state S there and runs on N frames
  side B  a new process (--bin2: another build) starts from S and runs the same N frames with the same input
  both write the full trace (BLOOMOO_TRACE, DLLTRACE, SIGNALS, TRACERAND, TRACEAPOS and TRACEHASH: the clock and
  the picture's hash after every frame) and a png every --shot-every frames. everything after the save has to be
  the same byte for byte; the first line or picture that is not is printed.

exit codes: 0 the same, 1 a difference, 3 something alive has no serializer yet (each is listed), 4 any other
refusal or a run that failed.

examples:
  tools/stateroundtrip.py --bin build/mac/bloomoo --fixture
  tools/stateroundtrip.py --bin build/mac/bloomoo --fixture sound --at 200
  tools/stateroundtrip.py --bin build/mac/bloomoo --data build/mac/data --game rikn --scene MAPA --at 300 --frames 1200
  tools/stateroundtrip.py --bin build/mac/bloomoo --bin2 build/mac-O0/bloomoo --fixture --at 150
  tools/stateroundtrip.py --bin build/mac/bloomoo --fixture graphics --at 400
  tools/stateroundtrip.py --bin build/mac/bloomoo --fixture types --at 400
  tools/stateroundtrip.py --bin build/mac/bloomoo --fixture newton --at 240
  tools/stateroundtrip.py --bin build/mac/bloomoo --fixture ode --at 130
  tools/stateroundtrip.py --bin build/mac/bloomoo --data build/mac/data --game rikn --scene MAPA --at 1200 --frames 3000 --pass-step
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile

TRACE_ENV = {
    "BLOOMOO_TRACE": "1",
    "BLOOMOO_DLLTRACE": "1",
    "BLOOMOO_SIGNALS": "1",
    "BLOOMOO_TRACERAND": "1",
    "BLOOMOO_TRACEAPOS": "1",
    "BLOOMOO_TRACEHASH": "1",
    # the physics after every step (rikwa: a line per Inertia body; riwc, ric: the simulation after each MOVEOBJECTS)
    "BLOOMOO_TRACEPHYS": "1",
    # the counter half of CXRandom is the machine's: a replay needs the fixed one (as the wine trace diffs do)
    "BLOOMOO_FIXEDRANDOM": "1",
    "SDL_AUDIO_DRIVER": "dummy",
    "SDL_VIDEO_DRIVER": "dummy",
}


def pik(w, h, color, alpha=False):
    """a 16 bit PIK picture of one colour with a darker frame (CImage::Load's header, formats/image.cpp); alpha:
    with a full alpha plane (what a monitored contact is tested on)"""
    px = bytearray()
    for y in range(h):
        for x in range(w):
            edge = x in (0, w - 1) or y in (0, h - 1)
            px += struct.pack("<H", 0x0000 if edge else color)
    if alpha:
        return b"PIK\0" + struct.pack("<iiiIiiIii", w, h, 16, len(px), 0, 0, w * h, 0, 0) + bytes(px) + bytes([255] * (w * h))
    return b"PIK\0" + struct.pack("<iiiIiiIii", w, h, 16, 0, 0, 0, 0, 0, 0) + bytes(px)


def lines(*rows):
    return "\r\n".join(rows) + "\r\n"


def write_g1a(scene):
    """g1a collections: an array, a multiarray, a structure, a database walked by its cursor, a group walked by its
    marker, a vector, both queues and an expression; a timer steps them all and a picture goes where they say"""
    with open(os.path.join(scene, "coll.cnv"), "w", newline="") as f:
        f.write(lines(
            "OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=0",
            "OBJECT=X", "X:TYPE=INTEGER", "X:VALUE=0",
            "OBJECT=Y", "Y:TYPE=INTEGER", "Y:VALUE=0",
            "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0",
            "OBJECT=S", "S:TYPE=STRING", "S:VALUE=",
            "OBJECT=R", "R:TYPE=STRING", "R:VALUE=",
            "OBJECT=ARR", "ARR:TYPE=ARRAY",
            "OBJECT=MA", "MA:TYPE=MULTIARRAY", "MA:DIMENSIONS=2",
            "OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=NAME<STRING>,VAL<INTEGER>",
            "OBJECT=DB", "DB:TYPE=DATABASE", "DB:MODEL=ST",
            "OBJECT=GR", "GR:TYPE=GROUP",
            "OBJECT=VEC", "VEC:TYPE=VECTOR", "VEC:SIZE=3", "VEC:VALUE=1,2,3",
            "OBJECT=Q", "Q:TYPE=FIFO",
            "OBJECT=L", "L:TYPE=LIFO",
            "OBJECT=EX", "EX:TYPE=EXPRESSION", "EX:OPERAND1=N", "EX:OPERAND2=3", "EX:OPERATOR=MUL",
            "OBJECT=IMG", "IMG:TYPE=IMAGE", "IMG:FILENAME=BOX.IMG", "IMG:VISIBLE=TRUE", "IMG:TOCANVAS=TRUE", "IMG:PRIORITY=5",
            "OBJECT=IMG2", "IMG2:TYPE=IMAGE", "IMG2:FILENAME=BOX2.IMG", "IMG2:VISIBLE=TRUE", "IMG2:TOCANVAS=TRUE", "IMG2:PRIORITY=3",
            "OBJECT=BSTEP", "BSTEP:TYPE=BEHAVIOUR",
            "BSTEP:CODE={N^INC();ARR^ADD(N);MA^SET(N,1,N);DB^NEXT();S^SET(DB_CURSOR|NAME);I^SET(DB_CURSOR|VAL);I^ADD(N);"
            "DB_CURSOR^SETFIELD(\"VAL\",I);GR^NEXT();R^SET(GR^GETNAMEATMARKER());Q^PUSH(I,S);L^PUSH(R);VEC^SET(1,N);"
            "X^SET(I);X^ADD(S^LENGTH());X^ADD(ARR^GETSIZE());X^MUL(7);X^MOD(700);Y^SET(EX^GET());Y^ADD(R^LENGTH());"
            "Y^ADD(MA^GET(N,1));Y^ADD(VEC^GET(1));Y^MOD(500);IMG^SETPOSITION(X,Y);}",
            "OBJECT=BPOP", "BPOP:TYPE=BEHAVIOUR",
            "BPOP:CODE={ST^SET(\"DB_CURSOR\");R^SET(Q^POP());S^SET(L^POP());ARR^REMOVEAT(0);I^SET(DB^FIND(\"NAME\",\"cid\",0));"
            "X^SET(ST|VAL);X^ADD(R);X^ADD(ARR^GET(0));X^ADD(S^LENGTH());X^MOD(600);Y^SET(DB_CURSOR|VAL);Y^ADD(I);Y^MOD(400);"
            "IMG2^SETPOSITION(X,Y);}",
            "OBJECT=T", "T:TYPE=TIMER", "T:ELAPSE=70", "T:ONTICK=BSTEP",
            "OBJECT=T2", "T2:TYPE=TIMER", "T2:ELAPSE=333", "T2:ONTICK=BPOP",
            "OBJECT=__INIT__", "__INIT__:TYPE=BEHAVIOUR",
            "__INIT__:CODE={DB^LOAD(\"ROWS.DTA\");GR^ADD(\"N\",\"S\",\"ARR\",\"GCOUNT\");Q^PUSH(5,\"first\");ARR^ADD(40,\"x\",2.5);}"))
    with open(os.path.join(scene, "rows.dta"), "w", newline="") as f:
        f.write(lines("ala|1", "bobek|2", "cid|3", "danuta|4", "e|5"))
    with open(os.path.join(scene, "box.img"), "wb") as f:
        f.write(pik(48, 32, 0xF800))
    with open(os.path.join(scene, "box2.img"), "wb") as f:
        f.write(pik(120, 90, 0x07FF))


def object_model_rows():
    """g1b object model: the scene OBJECTS (--fixture objects). everything a script makes and removes after the start, driven
    by a timer's step count so every save point is in the middle of some of it: clones, a removed object, a class
    instance with its own variable, a handler attached in ONINIT and one attached later, {...} arguments parsed again
    with parameters, a RUNONTIMER under way and then retired in the public trash"""
    def at(step, code):
        return f'@IF("STEP","_","{step}","{{{code}}}","");'
    step = ("STEP^INC();BP^RUN(STEP);" + at(3, "N^CLONE(2);N_2^SET(9);") + at(5, 'OBJECTS^REMOVE("GONE");') + at(6, 'CL^NEW("INST");') +
            at(8, "INST^BUMP(STEP);X^SET(BR^RUN());") + at(10, 'S^SET(@RUNONTIMER(150,4,"BX","BFIN"));') +
            at(12, 'T2^ADDBEHAVIOUR("ONTICK","BX");') + at(16, 'N^CLONE(1);CL^NEW("TWO");CL^DELETE("INST");') +
            at(22, 'T2^REMOVEBEHAVIOUR("ONTICK");N_1^ADD(OUT);') + "IMG^SETPOSITION(OUT,STEP);IMG2^SETPOSITION(N_2,X);")
    return [
        "OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=1",
        "OBJECT=X", "X:TYPE=INTEGER", "X:VALUE=0",
        "OBJECT=STEP", "STEP:TYPE=INTEGER", "STEP:VALUE=0",
        "OBJECT=OUT", "OUT:TYPE=INTEGER", "OUT:VALUE=0",
        "OBJECT=GONE", "GONE:TYPE=INTEGER", "GONE:VALUE=4",
        "OBJECT=S", "S:TYPE=STRING", "S:VALUE=",
        "OBJECT=IMG", "IMG:TYPE=IMAGE", "IMG:FILENAME=BOX.IMG", "IMG:VISIBLE=TRUE", "IMG:TOCANVAS=TRUE", "IMG:PRIORITY=5",
        "OBJECT=IMG2", "IMG2:TYPE=IMAGE", "IMG2:FILENAME=BOX2.IMG", "IMG2:VISIBLE=TRUE", "IMG2:TOCANVAS=TRUE", "IMG2:PRIORITY=3",
        "OBJECT=BX", "BX:TYPE=BEHAVIOUR", "BX:CODE={OUT^ADD(1);}",
        "OBJECT=BFIN", "BFIN:TYPE=BEHAVIOUR", "BFIN:CODE={OUT^ADD(100);}",
        "OBJECT=BP", "BP:TYPE=BEHAVIOUR", 'BP:CODE={@IF("1\'1",{OUT^ADD($1);@IF("1\'1",{X^ADD($1);},"");},"");}',
        "OBJECT=BR", "BR:TYPE=BEHAVIOUR", "BR:CODE={@RETURN(5);}",
        "OBJECT=BSTEP", "BSTEP:TYPE=BEHAVIOUR", "BSTEP:CODE={" + step + "}",
        "OBJECT=CL", "CL:TYPE=CLASS", "CL:DEF=tc.class", "CL:BASE=",
        "OBJECT=T", "T:TYPE=TIMER", "T:ELAPSE=70", "T:ONTICK=BSTEP",
        "OBJECT=T2", "T2:TYPE=TIMER", "T2:ELAPSE=110",
        "OBJECT=T3", "T3:TYPE=TIMER", "T3:ELAPSE=90", 'T3:ONINIT={T3^ADDBEHAVIOUR("ONTICK","BX");}',
        "OBJECT=__INIT__", "__INIT__:TYPE=BEHAVIOUR", "__INIT__:CODE={N^SET(7);IMG2^SETPOSITION(300,200);}"]


def write_g1b(scene):
    root = os.path.normpath(os.path.join(scene, "..", "..", "..", ".."))
    os.makedirs(os.path.join(root, "common", "classes"))
    with open(os.path.join(root, "common", "classes", "tc.class"), "w", newline="") as f:
        f.write(lines(
            "OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=1",
            "OBJECT=CONSTRUCTOR", "CONSTRUCTOR:TYPE=BEHAVIOUR", "CONSTRUCTOR:CODE={V^SET(7);}",
            "OBJECT=BUMP", "BUMP:TYPE=BEHAVIOUR", 'BUMP:CODE={@IF("1\'1",{V^ADD($1);OUT^ADD(V);},"");}'))
    with open(os.path.join(scene, "objects.cnv"), "w", newline="") as f:
        f.write(lines(*object_model_rows()))
    with open(os.path.join(scene, "box.img"), "wb") as f:
        f.write(pik(48, 32, 0xF800))
    with open(os.path.join(scene, "box2.img"), "wb") as f:
        f.write(pik(120, 90, 0x07FF))


# the fixture's other scenes, one per group of types: --fixture NAME (lower case) goes to it instead of FIRST
FIXTURE_SCENES = {
    "COLL": write_g1a,     # g1a collections
    "OBJECTS": write_g1b,  # g1b object model
}


# the fixtures that are games of their own, each in its file: g3 sound, g2 graphics, w1 types, w2 newton (run as
# rikwa), w3 ode (run as riwc)
FIXTURE_FILES = {"sound": "statefixture_sound", "graphics": "statefixture_g2", "types": "statefixture_types", "newton": "statefixture_newton",
                 "ode": "statefixture_ode"}
# the game such a fixture runs as, when it is not the default one
FIXTURE_GAMES = {"newton": "rikwa", "ode": "riwc"}


def write_fixture(root, goto="FIRST"):
    """a game of our own, small enough for the first serializers: variables of the four kinds, two still pictures,
    two timers and their behaviours, in the second scene the game enters. a timer moves a picture by the crt's rand, another flips a bool and a priority"""
    dane = os.path.join(root, "dane")
    scene = os.path.join(dane, "app", "ep", "first")
    os.makedirs(scene)
    with open(os.path.join(dane, "application.def"), "w", newline="") as f:
        f.write(lines(
            "OBJECT=STATEAPP", "STATEAPP:TYPE=APPLICATION", "STATEAPP:PATH=app", "STATEAPP:EPISODES=EP", "STATEAPP:STARTWITH=EP",
            "OBJECT=EP", "EP:TYPE=EPISODE", "EP:PATH=app\\ep", "EP:SCENES=" + ",".join(["START", "FIRST", "UI"] + list(FIXTURE_SCENES)), "EP:STARTWITH=START",
            "OBJECT=START", "START:TYPE=SCENE", "START:PATH=app\\ep\\start",
            "OBJECT=FIRST", "FIRST:TYPE=SCENE", "FIRST:PATH=app\\ep\\first",
            "OBJECT=UI", "UI:TYPE=SCENE", "UI:PATH=app\\ep\\ui",
            *[row for name in FIXTURE_SCENES for row in ("OBJECT=" + name, name + ":TYPE=SCENE", name + ":PATH=app\\ep\\" + name.lower())]))
    for name, write in FIXTURE_SCENES.items():
        os.makedirs(os.path.join(dane, "app", "ep", name.lower()))
        write(os.path.join(dane, "app", "ep", name.lower()))
    # the game starts in START, which goes on to FIRST: the state is of a scene that is not the first one
    os.makedirs(os.path.join(dane, "app", "ep", "start"))
    with open(os.path.join(dane, "app", "ep", "start", "start.cnv"), "w", newline="") as f:
        f.write(lines(
            "OBJECT=SEEN", "SEEN:TYPE=INTEGER", "SEEN:VALUE=1",
            "OBJECT=__INIT__", "__INIT__:TYPE=BEHAVIOUR", "__INIT__:CODE={GCOUNT^SET(1000);EP^GOTO(\"" + goto + "\");}"))
    with open(os.path.join(dane, "app", "stateapp.cnv"), "w", newline="") as f:
        f.write(lines(
            "OBJECT=GCOUNT", "GCOUNT:TYPE=INTEGER", "GCOUNT:VALUE=0",
            "OBJECT=GNAME", "GNAME:TYPE=STRING", "GNAME:VALUE=start"))
    with open(os.path.join(dane, "app", "ep", "ep.cnv"), "w", newline="") as f:
        f.write(lines("OBJECT=EPTICKS", "EPTICKS:TYPE=INTEGER", "EPTICKS:VALUE=0"))
    with open(os.path.join(scene, "first.cnv"), "w", newline="") as f:
        f.write(lines(
            "OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=0",
            "OBJECT=X", "X:TYPE=INTEGER", "X:VALUE=0",
            "OBJECT=Y", "Y:TYPE=INTEGER", "Y:VALUE=0",
            "OBJECT=D", "D:TYPE=DOUBLE", "D:VALUE=0.5",
            "OBJECT=FLAG", "FLAG:TYPE=BOOL", "FLAG:VALUE=FALSE",
            "OBJECT=S", "S:TYPE=STRING", "S:VALUE=",
            "OBJECT=IMG", "IMG:TYPE=IMAGE", "IMG:FILENAME=BOX.IMG", "IMG:VISIBLE=TRUE", "IMG:TOCANVAS=TRUE", "IMG:PRIORITY=5",
            "OBJECT=IMG2", "IMG2:TYPE=IMAGE", "IMG2:FILENAME=BOX2.IMG", "IMG2:VISIBLE=TRUE", "IMG2:TOCANVAS=TRUE", "IMG2:PRIORITY=3",
            "OBJECT=BMOVE", "BMOVE:TYPE=BEHAVIOUR",
            "BMOVE:CODE={N^INC();EPTICKS^ADD(2);X^SET(RANDOM^GET(700));Y^SET(RANDOM^GET(500));IMG^SETPOSITION(X,Y);"
            "D^MUL(1.01);S^ADD(\"a\");GCOUNT^ADD(3);}",
            "OBJECT=BFLIP", "BFLIP:TYPE=BEHAVIOUR",
            "BFLIP:CODE={FLAG^SWITCH(TRUE,FALSE);IMG2^MOVE(7,3);IMG2^SETOPACITY(N);GNAME^SET(S);}",
            "OBJECT=T", "T:TYPE=TIMER", "T:ELAPSE=70", "T:ONTICK=BMOVE",
            "OBJECT=T2", "T2:TYPE=TIMER", "T2:ELAPSE=333", "T2:ONTICK=BFLIP", "T2:ONTICK^3={IMG2^SETPRIORITY(9);IMG2^HIDE();}",
            "T2:ONTICK^5={IMG2^SHOW();}",
            "OBJECT=__INIT__", "__INIT__:TYPE=BEHAVIOUR", "__INIT__:CODE={N^SET(7);IMG2^SETPOSITION(300,200);S^SET(\"init\");}"))
    with open(os.path.join(scene, "box.img"), "wb") as f:
        f.write(pik(48, 32, 0xF800))
    with open(os.path.join(scene, "box2.img"), "wb") as f:
        f.write(pik(120, 90, 0x07FF))
    write_fixture_ui(dane)


# g4 input ui: the scene UI of the fixture (--fixture ui: started in it, with UI_EVENTS as the input)
UI_EVENTS = ("60:move:110,110;80:down;120:up;130:move:20,310;135:down;136:up;145:key:38;190:keyup:38;"
             "200:move:510,110;205:down;206:up;215:move:515,112;240:move:700,500;250:move:512,111;"
             "260:move:310,110;270:down;280:move:330,140;330:move:400,200;340:up")


def fnt(letters, cw, h, color):
    """a .fnt (CSimpleFont6::Load): every letter a full cell of one colour, no kerning"""
    n, w = len(letters), cw * len(letters)
    return (b"FNT\0" + struct.pack("<iiii", w, h, 16, n) + letters.encode() + bytes(n * n) + bytes(n) + bytes([1] * n) +
            struct.pack("<H", color) * (w * h) + bytes([255] * (w * h)))


def write_fixture_ui(dane):
    """buttons over pictures (one draggable), a picture as a button, a text and its font, an edit box with a
    cursor, a dialog, two pictures whose contact is monitored (a timer moves one through the other), and in the
    application the mouse, the keyboard and the canvas observer. UI_EVENTS holds a button down over frame 100,
    types into the edit box with the key held over 160 (the pictures touch from 110 to 250), clicks the picture
    button and stays on it over 230, drags over 300: the frames to save at. (the drag comes last: a drop leaves
    the canvas in another order than the start's, which is the canvas's part)"""
    scene = os.path.join(dane, "app", "ep", "ui")
    os.makedirs(scene)
    rows = []
    for n in ("NF", "NO", "NC", "NA", "ND", "NE", "NH", "NHO", "NHC", "NCOL", "NFIN", "NK", "NU", "NM"):
        rows += ["OBJECT=" + n, n + ":TYPE=INTEGER", n + ":VALUE=0"]

    def image(name, color, visible, *more):
        with open(os.path.join(scene, name.lower() + ".img"), "wb") as f:
            f.write(pik(40, 30, color, alpha=True))
        rows.extend(["OBJECT=" + name, name + ":TYPE=IMAGE", name + ":FILENAME=" + name + ".IMG", name + ":TOCANVAS=TRUE",
                     name + ":VISIBLE=" + ("TRUE" if visible else "FALSE"), name + ":PRIORITY=3"] + list(more))

    image("BS", 0xF800, True)
    image("BM", 0xFFE0, False)
    image("BC", 0x07E0, False)
    image("DRG", 0x001F, True)
    image("CUR", 0xFFFF, False)
    image("HOT", 0xF81F, True, "HOT:ASBUTTON=TRUE", "HOT:ONFOCUSON={NH^INC();}", "HOT:ONFOCUSOFF={NHO^INC();}", "HOT:ONCLICK={NHC^INC();}")
    image("C1", 0x8410, True, "C1:MONITORCOLLISIONALPHA=TRUE", "C1:ONCOLLISION={NCOL^INC();}", "C1:ONCOLLISIONFINISHED={NFIN^INC();}")
    image("C2", 0x4208, True, "C2:MONITORCOLLISIONALPHA=TRUE")
    with open(os.path.join(scene, "a.fnt"), "wb") as f:
        f.write(fnt("abl", 5, 6, 0xFFFF))
    rows += [
        "OBJECT=F", "F:TYPE=FONT", "F:DEF_T_STANDARD_10=a.fnt",
        "OBJECT=T", "T:TYPE=TEXT", "T:FONT=F", "T:TEXT=ab ba lab", "T:RECT=10,10,200,60", "T:TOCANVAS=TRUE", "T:VISIBLE=TRUE", "T:PRIORITY=4",
        "OBJECT=B1", "B1:TYPE=BUTTON", "B1:GFXSTANDARD=BS", "B1:GFXONMOVE=BM", "B1:GFXONCLICK=BC", "B1:ENABLE=TRUE",
        "B1:ONFOCUSON={NF^INC();}", "B1:ONFOCUSOFF={NO^INC();}", "B1:ONCLICKED={NC^INC();}", "B1:ONACTION={NA^INC();T^SETTEXT(\"lab ab ba\");}",
        "OBJECT=B2", "B2:TYPE=BUTTON", "B2:GFXSTANDARD=DRG", "B2:DRAGGABLE=TRUE", "B2:DRAG=DRG", "B2:ENABLE=TRUE",
        "B2:ONSTARTDRAGGING={ND^INC();}", "B2:ONENDDRAGGING={NE^INC();B2^ENABLE();}",
        "OBJECT=E", "E:TYPE=EDITBOX", "E:FONT=F", "E:RECT=10,300,200,330", "E:TEXT=ab", "E:CURSOR=CUR", "E:PRIORITY=5",
        "OBJECT=DLG", "DLG:TYPE=DIALOG",
        "OBJECT=MOUSE", "MOUSE:TYPE=MOUSE", "MOUSE:ONCLICK={NM^INC();}",
        "OBJECT=KEYBOARD", "KEYBOARD:TYPE=KEYBOARD", "KEYBOARD:ONKEYDOWN={NK^INC();T^MOVE(1,0);}", "KEYBOARD:ONKEYUP={NU^INC();}",
        "OBJECT=BSTEP", "BSTEP:TYPE=BEHAVIOUR", "BSTEP:CODE={C1^MOVE(3,0);}",
        "OBJECT=TC", "TC:TYPE=TIMER", "TC:ELAPSE=90", "TC:ONTICK=BSTEP",
        "OBJECT=__INIT__", "__INIT__:TYPE=BEHAVIOUR",
        "__INIT__:CODE={BS^SETPOSITION(100,100);BM^SETPOSITION(100,100);BC^SETPOSITION(100,100);DRG^SETPOSITION(300,100);"
        "HOT^SETPOSITION(500,100);C1^SETPOSITION(100,450);C2^SETPOSITION(200,450);B1^SETRECT(\"BS\");}"]
    with open(os.path.join(scene, "ui.cnv"), "w", newline="") as f:
        f.write(lines(*rows))
    with open(os.path.join(dane, "app", "stateapp.cnv"), "a", newline="") as f:
        f.write(lines("OBJECT=MOUSE", "MOUSE:TYPE=MOUSE", "OBJECT=KEYBOARD", "KEYBOARD:TYPE=KEYBOARD",
                      "OBJECT=CANVASOBSERVER", "CANVASOBSERVER:TYPE=CANVAS_OBSERVER"))


def run(cmd, env, log):
    with open(log, "wb") as f:
        return subprocess.run(cmd, env=env, stdout=subprocess.DEVNULL, stderr=f).returncode


def after(log, mark):
    """the trace lines after the state's mark, without the state's own lines"""
    with open(log, "rb") as f:
        rows = f.read().split(b"\n")
    at = next((i for i, r in enumerate(rows) if r.startswith(mark)), None)
    if at is None:
        return None
    # (the loop's own note of a picture that stood still for 1200 frames counts the process's frames, not the game's;
    # "no object X for ^M" and "unhandled M" are written once a process for each name: side A may have written one
    # before the save that side B, a new process, writes after it. notes of the trace, no state; once_differs compares
    # them as sets)
    return [r for r in rows[at + 1:] if not r.startswith((b"state:", b"still picture for ", b"no object ", b"unhandled "))]


ONCE = (b"no object ", b"unhandled ")


def once_notes(log, mark):
    """the notes a process writes once for each name: (those before the state's mark, those after it)"""
    with open(log, "rb") as f:
        rows = f.read().split(b"\n")
    at = next((i for i, r in enumerate(rows) if r.startswith(mark)), 0)
    return {r for r in rows[:at] if r.startswith(ONCE)}, {r for r in rows[at + 1:] if r.startswith(ONCE)}


def once_differs(out):
    """the once-a-process notes as sets. side B is a new process: after its load it says every name that goes missing
    from there on, side A only those it had not said before its save. so A's after the save are all B's, and B's are
    all A's of its whole run; a name outside that is a real difference in what the two sides find missing"""
    a_before, a_after = once_notes(os.path.join(out, "a.log"), b"state: saved")
    _, b_after = once_notes(os.path.join(out, "b.log"), b"state: loaded")
    only_a = sorted(a_after - b_after)
    only_b = sorted(b_after - a_before - a_after)
    for r in only_a[:5]:
        print("a note only side A has after the state: " + r.decode("latin-1"))
    for r in only_b[:5]:
        print("a note only side B has: " + r.decode("latin-1"))
    return bool(only_a or only_b)


def report_refusal(log, what):
    with open(log, "rb") as f:
        rows = [r.decode("latin-1") for r in f.read().split(b"\n") if r.startswith(b"state:")]
    for r in rows:
        print(f"{what}: {r}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--bin", required=True, help="the bloomoo binary of side A")
    ap.add_argument("--bin2", help="the binary of side B (default: --bin): another build of the same source or a later one")
    ap.add_argument("--data", help="the packed data or a game folder")
    ap.add_argument("--game", default="rikn")
    ap.add_argument("--scene", help="side A starts in that scene (--scene)")
    ap.add_argument("--events", default="", help="the recorded input, bloomoo's --events (frames count from the start)")
    ap.add_argument("--at", type=int, default=150, help="P: the frame the state is saved at")
    ap.add_argument("--frames", type=int, default=1200, help="N: the frames run after the save (1200: 20 s)")
    ap.add_argument("--shot-every", type=int, default=60)
    ap.add_argument("--out", help="where the state, the logs and the pictures go (default: a temp folder, removed when the same)")
    ap.add_argument("--fixture", nargs="?", const="base", choices=["base"] + [n.lower() for n in FIXTURE_SCENES] + ["ui"] + list(FIXTURE_FILES),
                    help="run a small game of our own instead of --data. base (the default): this script's game in its scene FIRST; "
                    "coll, objects: the same game in a group of types' scene; ui: its scene UI with the recorded input UI_EVENTS; "
                    "any other name: the game of its own file, statefixture_<name>.py (FIXTURE_FILES; newton runs as rikwa, ode as riwc)")
    ap.add_argument("--pass-step", action="store_true", help="both sides run the page's stepped run (bloomoo's --pass-step): --at, --frames "
                    "and --events count passes, the hash lines are per pass; no pictures (w4 web)")
    ap.add_argument("--keep", action="store_true", help="keep --out also when both sides are the same")
    ap.add_argument("--saves", "--save-from", dest="saves", help="a save folder side A starts with (a copy of it): what an earlier game left, for a scene "
                    "that reads it (riwc's and ric's arcade rooms want their room's table)")
    a = ap.parse_args()

    out = a.out or tempfile.mkdtemp(prefix="stateroundtrip-")
    if a.out:
        shutil.rmtree(out, ignore_errors=True)
        os.makedirs(out)
    data = a.data
    if a.fixture:
        data = os.path.join(out, "fixture")
        if a.fixture in FIXTURE_FILES:
            sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
            game = __import__(FIXTURE_FILES[a.fixture])
            game.write_fixture(data, pik, lines)
            a.game = FIXTURE_GAMES.get(a.fixture, a.game)
        else:
            write_fixture(data, a.fixture.upper() if a.fixture.upper() in FIXTURE_SCENES else "FIRST")
        if a.fixture == "ui":
            a.scene = a.scene or "UI"
            a.events = a.events or UI_EVENTS
    if not data:
        ap.error("--data or --fixture")
    env = dict(os.environ, **TRACE_ENV)
    state = os.path.join(out, "state.zip")
    total = a.at + a.frames + 1
    common = ["--data", data, "--game", a.game, "--headless"] + (["--pass-step", str(total)] if a.pass_step else ["--frames", str(total)])
    if a.events:
        common += ["--events", a.events]
    for side in "AB":
        os.makedirs(os.path.join(out, "shots" + side))
    if a.saves:
        shutil.copytree(a.saves, os.path.join(out, "saveA"))
    cmd = [a.bin] + common + ["--save", os.path.join(out, "saveA"), "--state-save", state, "--at-frame", str(a.at),
                              "--state-keep-saves", os.path.join(out, "saveB"), "--shotevery", str(a.shot_every), os.path.join(out, "shotsA")]
    if a.scene:
        cmd += ["--scene", a.scene]
    code = run(cmd, env, os.path.join(out, "a.log"))
    if code in (3, 4) or not os.path.exists(state):
        report_refusal(os.path.join(out, "a.log"), "save")
        print(f"side A ended with {code}; logs in {out}")
        return code if code in (3, 4) else 4
    if code != 0:
        print(f"side A ended with {code}; logs in {out}")
        return 4

    cmd = [a.bin2 or a.bin] + common + ["--save", os.path.join(out, "saveB"), "--state-load", state,
                                         "--shotevery", str(a.shot_every), os.path.join(out, "shotsB")]
    code = run(cmd, env, os.path.join(out, "b.log"))
    if code != 0:
        report_refusal(os.path.join(out, "b.log"), "load")
        print(f"side B ended with {code}; logs in {out}")
        return code if code in (3, 4) else 4

    ta = after(os.path.join(out, "a.log"), b"state: saved")
    tb = after(os.path.join(out, "b.log"), b"state: loaded")
    if ta is None or tb is None:
        print(f"no state mark in a log; logs in {out}")
        return 4
    same = not once_differs(out)
    frame = b"-"
    for i in range(max(len(ta), len(tb))):
        la = ta[i] if i < len(ta) else b"<end>"
        lb = tb[i] if i < len(tb) else b"<end>"
        if la.startswith(b"hash "):
            frame = la
        if la != lb:
            print(f"trace differs at line {i + 1} after the state (last frame the same: {frame.decode('latin-1')})")
            print("  A: " + la.decode("latin-1"))
            print("  B: " + lb.decode("latin-1"))
            same = False
            break
    shots = 0
    for name in sorted(os.listdir(os.path.join(out, "shotsA")), key=lambda n: int(n.split(".")[0])):
        if int(name.split(".")[0]) <= a.at:
            continue
        pa, pb = os.path.join(out, "shotsA", name), os.path.join(out, "shotsB", name)
        shots += 1
        if not os.path.exists(pb) or open(pa, "rb").read() != open(pb, "rb").read():
            print(f"picture differs at frame {name}: {pa} {pb}")
            same = False
            break
    hashes = sum(1 for r in ta if r.startswith(b"hash "))
    with open(os.path.join(out, "a.log"), "rb") as f:
        sizes = next((r.decode() for r in f.read().split(b"\n") if r.startswith(b"state: sizes")), "")
    print(f"{'the same' if same else 'DIFFERENT'}: {len(ta)} trace lines, {hashes} frames, {shots} pictures after frame {a.at}; {sizes}")
    if same and not a.out and not a.keep:
        shutil.rmtree(out, ignore_errors=True)
    else:
        print(f"logs in {out}")
    return 0 if same else 1


if __name__ == "__main__":
    sys.exit(main())
