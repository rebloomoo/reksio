#!/usr/bin/env python3
"""the sound fixture of tools/stateroundtrip.py (--fixture sound): SOUND objects, one shared with a SEQUENCE's
node, a sequence of two wavs, the scene's music, all driven by timers, so a state taken at any frame is in the
middle of something that is heard. a sound's end moves a picture, so the pixels follow the sound too."""
import argparse
import os
import struct
import sys


def wav(ms, rate, seed):
    """a mono 16 bit wav whose samples go up and wrap, so each frame is told apart"""
    frames = rate * ms // 1000
    data = b"".join(struct.pack("<h", ((i * 7 + seed) % 20000) - 10000) for i in range(frames))
    return (b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 1, rate, rate * 2, 2, 16) +
            b"data" + struct.pack("<I", len(data)) + data)


def write_fixture(root, pik, lines):
    dane = os.path.join(root, "dane")
    scene = os.path.join(dane, "app", "ep", "first")
    os.makedirs(scene)
    os.makedirs(os.path.join(root, "wavs"))
    with open(os.path.join(dane, "application.def"), "w", newline="") as f:
        f.write(lines(
            "OBJECT=STATEAPP", "STATEAPP:TYPE=APPLICATION", "STATEAPP:PATH=app", "STATEAPP:EPISODES=EP", "STATEAPP:STARTWITH=EP",
            "OBJECT=EP", "EP:TYPE=EPISODE", "EP:PATH=app\\ep", "EP:SCENES=FIRST", "EP:STARTWITH=FIRST",
            "OBJECT=FIRST", "FIRST:TYPE=SCENE", "FIRST:PATH=app\\ep\\first", "FIRST:MUSIC=MUSIC.WAV"))
    with open(os.path.join(dane, "app", "stateapp.cnv"), "w", newline="") as f:
        f.write(lines("OBJECT=GCOUNT", "GCOUNT:TYPE=INTEGER", "GCOUNT:VALUE=0"))
    with open(os.path.join(dane, "app", "ep", "ep.cnv"), "w", newline="") as f:
        f.write(lines("OBJECT=EPTICKS", "EPTICKS:TYPE=INTEGER", "EPTICKS:VALUE=0"))
    with open(os.path.join(scene, "first.cnv"), "w", newline="") as f:
        f.write(lines(
            "OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=0",
            "OBJECT=M", "M:TYPE=INTEGER", "M:VALUE=0",
            "OBJECT=K", "K:TYPE=INTEGER", "K:VALUE=0",
            "OBJECT=IMG", "IMG:TYPE=IMAGE", "IMG:FILENAME=BOX.IMG", "IMG:VISIBLE=TRUE", "IMG:TOCANVAS=TRUE", "IMG:PRIORITY=5",
            # S1 is the CSound4 of the sequence's W1 too (the unit's resources)
            "OBJECT=S1", "S1:TYPE=SOUND", "S1:FILENAME=S.WAV", "S1:PRELOAD=TRUE",
            "S1:ONFINISHED={N^ADD(1);IMG^MOVE(5,2);}", "S1:ONSTARTED={N^ADD(1000);}",
            "OBJECT=S2", "S2:TYPE=SOUND", "S2:FILENAME=T.WAV", "S2:PRELOAD=TRUE", "S2:ONFINISHED={N^ADD(10);IMG^MOVE(0,3);}",
            "S2:ONRESUMED={N^ADD(100);}",
            "OBJECT=S3", "S3:TYPE=SOUND", "S3:FILENAME=U.WAV", "S3:FLUSHAFTERPLAYED=TRUE", "S3:ONFINISHED={GCOUNT^ADD(1);}",
            "OBJECT=SQ", "SQ:TYPE=SEQUENCE", "SQ:FILENAME=SQ.SEQ", "SQ:ONFINISHED={M^ADD(1);IMG^MOVE(-3,1);}",
            "SQ:ONFINISHED^W1={M^ADD(100);}", "SQ:ONSTARTED^W2={M^ADD(10000);}",
            "OBJECT=BPLAY", "BPLAY:TYPE=BEHAVIOUR", "BPLAY:CODE={S2^SETFREQ(9000);S2^PLAY();S3^SETVOLUME(700);S3^PLAY();}",
            "OBJECT=BSEQ", "BSEQ:TYPE=BEHAVIOUR", "BSEQ:CODE={SQ^PLAY(\"GO\");}",
            "OBJECT=BPAUSE", "BPAUSE:TYPE=BEHAVIOUR", "BPAUSE:CODE={K^INC();S2^PAUSE();}",
            "OBJECT=BRESUME", "BRESUME:TYPE=BEHAVIOUR", "BRESUME:CODE={S2^RESUME();S3^SETPAN(250);}",
            "OBJECT=T", "T:TYPE=TIMER", "T:ELAPSE=1300", "T:ONTICK=BPLAY",
            "OBJECT=T2", "T2:TYPE=TIMER", "T2:ELAPSE=2100", "T2:ONTICK=BSEQ",
            "OBJECT=T3", "T3:TYPE=TIMER", "T3:ELAPSE=1450", "T3:ONTICK=BPAUSE",
            "OBJECT=T4", "T4:TYPE=TIMER", "T4:ELAPSE=1700", "T4:ONTICK=BRESUME",
            "OBJECT=__INIT__", "__INIT__:TYPE=BEHAVIOUR", "__INIT__:CODE={S1^PLAY();}"))
    with open(os.path.join(scene, "sq.seq"), "w", newline="") as f:
        f.write("\n".join([
            "NAME = SQ", "SQ:TYPE = SEQUENCE", "SQ:MODE = SEQUENCE", "SQ:SEQEVENT:GO = 1",
            "NAME = W1", "W1:FILENAME = S.WAV", "W1:TYPE = SIMPLE", "W1:ADD = SQ",
            "NAME = W2", "W2:FILENAME = V.WAV", "W2:TYPE = SIMPLE", "W2:ADD = SQ"]) + "\n")
    with open(os.path.join(scene, "box.img"), "wb") as f:
        f.write(pik(48, 32, 0xF800))
    for name, ms, rate, seed in (("s.wav", 700, 22050, 5), ("t.wav", 900, 11025, 9), ("u.wav", 350, 44100, 3), ("v.wav", 500, 22050, 11)):
        with open(os.path.join(root, "wavs", name), "wb") as f:
            f.write(wav(ms, rate, seed))
    # the music: longer than its ring, so a run goes over a wrap
    with open(os.path.join(root, "music.wav"), "wb") as f:
        f.write(wav(2600, 22050, 1))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("dir", help="the folder the game is written into (bloomoo --data DIR)")
    a = ap.parse_args()
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import stateroundtrip
    write_fixture(a.dir, stateroundtrip.pik, stateroundtrip.lines)


if __name__ == "__main__":
    main()
