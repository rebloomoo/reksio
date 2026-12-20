"""the round trip's small game for the remaining object types (w1 types; tools/stateroundtrip.py --fixture types):
a PATTERN whose cells come and go, a SCROLL, a PATH walked by a PATH filter, FADEIN, WAVING and WATER filters on a
picture and an animation, a VIRTUALGRAPHICSOBJECT with a source and a mask, a GRBUFFER stamping the scene's
background and a CANVAS, a CANVAS with a layer and children that is hidden part of the time, a MOVIE that only holds
its fields, a PASTE into the background, objects made by CREATEOBJECT and @CREATE. everything is driven by timers, so each save point finds another part of
it under way."""
import argparse
import os
import sys

from statefixture_g2 import ann, event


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

    def image(name, file, x, y, prio=2, visible="TRUE"):
        return ["OBJECT=" + name, name + ":TYPE=IMAGE", name + ":FILENAME=" + file, name + ":VISIBLE=" + visible, name + ":TOCANVAS=TRUE",
                name + ":PRIORITY=" + str(prio), "OBJECT=B" + name, "B" + name + ":TYPE=BEHAVIOUR",
                "B" + name + ":CODE={" + name + "^SETPOSITION(" + str(x) + "," + str(y) + ");}"]

    with open(os.path.join(scene, "first.cnv"), "w", newline="") as f:
        f.write(lines(
            "OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=0",
            "OBJECT=DONE", "DONE:TYPE=INTEGER", "DONE:VALUE=0",
            "OBJECT=H", "H:TYPE=INTEGER", "H:VALUE=0",
            "OBJECT=H2", "H2:TYPE=INTEGER", "H2:VALUE=0",
            "OBJECT=S", "S:TYPE=STRING", "S:VALUE=",
            "OBJECT=CANVASOBSERVER", "CANVASOBSERVER:TYPE=CANVAS_OBSERVER",
            # (pictures of one file share a CImage: each has its own)
            *image("I1", "P1.IMG", 20, 20), *image("I2", "P2.IMG", 90, 20), *image("I3", "P3.IMG", 150, 150),
            *image("I4", "P4.IMG", 300, 40), *image("I5", "P5.IMG", 420, 60), *image("I6", "P6.IMG", 560, 60),
            *image("I7", "P7.IMG", 10, 10, 2, "FALSE"), *image("I8", "P8.IMG", 0, 0, 2, "FALSE"),
            "OBJECT=AN", "AN:TYPE=ANIMO", "AN:FILENAME=WALK.ANN", "AN:TOCANVAS=TRUE", "AN:VISIBLE=TRUE", "AN:PRIORITY=4", "AN:FPS=12",
            # LAYERS=0 counts as one layer
            "OBJECT=PAT", "PAT:TYPE=PATTERN", "PAT:TOCANVAS=TRUE", "PAT:VISIBLE=TRUE", "PAT:PRIORITY=3", "PAT:LAYERS=0",
            "PAT:WIDTH=200", "PAT:HEIGHT=100", "PAT:GRIDX=50", "PAT:GRIDY=50",
            "OBJECT=PAT2", "PAT2:TYPE=PATTERN", "PAT2:TOCANVAS=TRUE", "PAT2:VISIBLE=TRUE", "PAT2:PRIORITY=3", "PAT2:LAYERS=2",
            "PAT2:WIDTH=96", "PAT2:HEIGHT=64", "PAT2:GRIDX=48", "PAT2:GRIDY=32", "PAT2:ONCLICK={DONE^ADD(1000);}",
            "OBJECT=SCR", "SCR:TYPE=SCROLL", "SCR:VIEWPORT=140,140,300,260",
            "OBJECT=V1", "V1:TYPE=VECTOR", "V1:SIZE=2", "V1:VALUE=40,10",
            "OBJECT=V2", "V2:TYPE=VECTOR", "V2:SIZE=2", "V2:VALUE=-20,60",
            "OBJECT=V3", "V3:TYPE=VECTOR", "V3:SIZE=2", "V3:VALUE=30,-30",
            "OBJECT=PTH", "PTH:TYPE=PATH", "PTH:NODES=V1,V2",
            "OBJECT=FP", "FP:TYPE=FILTER", "FP:ACTION=PATH", "FP:ONFINISHED={DONE^ADD(10);}",
            "OBJECT=FF", "FF:TYPE=FILTER", "FF:ACTION=FADEIN", "FF:ONFINISHED^AN={DONE^ADD(100);}", "FF:ONSTARTED={DONE^ADD(1);}",
            "OBJECT=FO", "FO:TYPE=FILTER", "FO:ACTION=FADEOUT",
            "OBJECT=FW", "FW:TYPE=FILTER", "FW:ACTION=WAVING",
            "OBJECT=FWA", "FWA:TYPE=FILTER", "FWA:ACTION=WATER",
            "OBJECT=VG", "VG:TYPE=VIRTUALGRAPHICSOBJECT", "VG:TOCANVAS=TRUE", "VG:VISIBLE=TRUE", "VG:PRIORITY=5",
            "OBJECT=VG2", "VG2:TYPE=VIRTUALGRAPHICSOBJECT", "VG2:TOCANVAS=TRUE", "VG2:VISIBLE=TRUE", "VG2:PRIORITY=5",
            "OBJECT=GB", "GB:TYPE=GRBUFFER", "GB:SOURCE=I1", "GB:DESTINY=BACKGROUND",
            "OBJECT=GB2", "GB2:TYPE=GRBUFFER", "GB2:SOURCE=I2", "GB2:DESTINY=CV",
            "OBJECT=CV", "CV:TYPE=CANVAS", "CV:WIDTH=160", "CV:HEIGHT=120", "CV:ALPHA=TRUE", "CV:BACKGROUND=TRUE", "CV:PRIORITY=6",
            "OBJECT=CV2", "CV2:TYPE=CANVAS", "CV2:WIDTH=64", "CV2:HEIGHT=48", "CV2:PRIORITY=6",
            "OBJECT=MV", "MV:TYPE=MOVIE", "MV:PRIORITY=1", "MV:POSITION=5,7",
            "OBJECT=BSTEP", "BSTEP:TYPE=BEHAVIOUR",
            "BSTEP:CODE={N^INC();EPTICKS^ADD(1);PAT^MOVE(1,0);CV2^MOVE(0,1);}",
            "OBJECT=T", "T:TYPE=TIMER", "T:ELAPSE=130", "T:ONTICK=BSTEP",
            # every part at its own time: 1 s apart, so the save points (2.5 s, 6.7 s, 15 s) are between them
            "OBJECT=T2", "T2:TYPE=TIMER", "T2:ELAPSE=1000",
            "T2:ONTICK^1={PAT^ADD(\"A\",0,0,\"I1\",7);PAT2^ADD(\"X\",1,1,\"I7\",3,1);SCR^ADD(\"I3\");FP^SETPROPERTY(\"PATHDEF\",\"PTH\");"
            "FP^LINK(\"I4\");FP^START(\"I4\");FF^SETPROPERTY(\"SPEED\",\"1.5\");FF^LINK(\"AN\");FF^START(\"AN\");CV^ADD(\"I7\",1);"
            "H^SET(GB^CREATE(600,400));GB^DRAW(H,TRUE);MV^SETLOOP(3,9);}",
            "T2:ONTICK^2={PAT^ADD(\"B\",2,1,\"I2\",9);SCR^SCROLLDOWN(15);FW^LINK(\"I5\");FW^START(\"I5\");VG^SETSOURCE(\"I3\");VG^SETPOSITION(400,300);"
            "CV^DRAW(\"I8\",20,20);CANVASOBSERVER^PASTE(\"I2\",700,500);MV^SETPOSITION(30,40);}",
            "T2:ONTICK^3={FWA^LINK(\"I6\");FWA^START(\"I6\");VG^SETMASK(\"I8\");VG2^SETSOURCE(\"I5\");VG2^SETMASK(\"AN\");VG2^SETPOSITION(500,400);"
            "H2^SET(GB2^CREATE(5,5));GB2^DRAW(H2,TRUE);PTH^ADD(\"V3\");PTH^SETPROPERTY(\"DENSITY\",\"2.5\");}",
            "T2:ONTICK^4={SCR^SCROLLRIGHT(25);PAT^SETGRID(40,40);CV^SETPOSITION(40,320);CV^SETOPACITY(180);FO^SETPROPERTY(\"SPEED\",\"4\");"
            "FO^LINK(\"I2\");FO^START(\"I2\");}",
            "T2:ONTICK^5={CV^HIDE();GB^UNDO(H,TRUE);H^SET(GB^CREATE(100,450,0,0,20,20));GB^DRAW(H,TRUE);SCR^MOVEVIEWPORT(10,10);}",
            "T2:ONTICK^6={PAT^REMOVE(\"A\");VG^SETCLIPPING(0,0,60,40);FW^STOP(\"I5\");FWA^SETPROPERTY(\"FACTOR\",\"2.2\");}",
            # objects of no element: CREATEOBJECT's VGO and button, @CREATE's bare ones
            "T2:ONTICK^7={FIRST^CREATEOBJECT(\"VGO\",\"CVG\");CVG^SETSOURCE(\"I4\");CVG^SETPOSITION(250,450);FIRST^CREATEOBJECT(\"BUTTON\",\"CB\");"
            "@CREATE(\"IMAGE\",\"CI\");@CREATE(\"ANIMO\",\"CA\");@CREATE(\"SOUND\",\"CS\");@CREATE(\"BUTTON\",\"CBB\");}",
            "T2:ONTICK^8={CV^SHOW();CV2^ADD(\"AN\",2);SCR^REMOVE(\"I3\");FP^UNLINK(\"I4\");FW^START(\"I5\");}",
            "T2:ONTICK^10={PAT2^REMOVE(1,1,1);VG^HIDE();GB2^FLUSH(H2,TRUE,TRUE);CV^CLEAR();FF^LINK(\"I1\");FF^START(\"I1\");}",
            "OBJECT=__INIT__", "__INIT__:TYPE=BEHAVIOUR",
            "__INIT__:CODE={AN^PLAY(\"RUN\");AN^SETPOSITION(40,480);BI1^RUN();BI2^RUN();BI3^RUN();BI4^RUN();BI5^RUN();BI6^RUN();BI7^RUN();"
            "PAT^SETPOSITION(20,330);PAT2^SETPOSITION(660,20);CV2^SETPOSITION(700,200);}"))
    with open(os.path.join(scene, "walk.ann"), "wb") as f:
        f.write(ann(4, 24, 16, 12, [event("RUN", [0, 1, 2], 2), event("ONCE", [3, 1], 0)]))
    pictures = [(48, 32, 0xF800, False), (48, 32, 0x07E0, False), (120, 90, 0x07FF, False), (40, 40, 0xF81F, False),
                (120, 90, 0xFFE0, False), (60, 44, 0x001F, True), (30, 20, 0xFFFF, False), (60, 44, 0x8410, True)]
    for i, (w, h, color, alpha) in enumerate(pictures):
        with open(os.path.join(scene, "p%d.img" % (i + 1)), "wb") as f:
            f.write(pik(w, h, color, alpha))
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
