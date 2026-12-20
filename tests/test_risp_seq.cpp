// risp's seq group (engine/game_seq_risp.cpp, objects/sequence_risp.cpp, objects/sound_risp.cpp, the risp-seq fields
// read in objects/sequence.cpp, objects/sequence_riu_risp.cpp, objects/sound.cpp and engine/music.cpp): each case
// runs on risp's row (engine::swapGame) and checks it against RiSP-piklib61/PIKLib61.dll; riu's and the other rows
// keep theirs
#include <doctest.h>

#include "audio/pcm.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/music.h"
#include "engine/sound.h"
#include "formats/ann.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "objects/object.h"
#include "objects/sequence.h"
#include "objects/sound.h"
#include "objects/variable.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <filesystem>

using namespace bloomoo;
using objects::Container;

namespace {

struct RispGame {
    const engine::GameProfile* was = engine::swapGame(&engine::rispRow());
    ~RispGame() { engine::swapGame(was); }
};

struct RiuGame {
    const engine::GameProfile* was = engine::swapGame(&engine::riuRow());
    ~RiuGame() { engine::swapGame(was); }
};

std::string wav(int ms, int rate = 22050) {
    int frames = rate * ms / 1000;
    std::string d = "RIFF";
    auto put32 = [&](uint32_t v) {
        for (int i = 0; i < 4; i++) d += (char)((v >> (8 * i)) & 0xff);
    };
    auto put16 = [&](uint16_t v) {
        d += (char)(v & 0xff);
        d += (char)(v >> 8);
    };
    put32(36 + frames * 2);
    d += "WAVEfmt ";
    put32(16);
    put16(1);
    put16(1);
    put32(rate);
    put32(rate * 2);
    put16(2);
    put16(16);
    d += "data";
    put32(frames * 2);
    d.append((size_t)frames * 2, '\0');
    return d;
}

void fresh() {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_risp_seq";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("t");
}

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::Variable* log;
    Env() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto lv = std::make_unique<objects::Variable>(&scene, "LOG", script::VType::Str);
        log = static_cast<objects::Variable*>(scene.adopt(std::move(lv)));
    }
    void load(const std::vector<std::string>& lines) {
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    void tick(int ms) {
        clk.t += ms;
        eng.timers().poll();
        eng.anims().domodal();
        eng.sounds().domodal();
    }
    std::string logged() const { return log->value().s; }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    std::string sig(const std::string& obj, const std::string& s, const std::string& mark) {
        return obj + ":" + s + "={LOG^SET([LOG+\"" + mark + "\"]);}";
    }
};

// RiSP's own spelling: lower case names and properties, upper case types, mixed case values
const char* const kTestSeq =
    "name = test\r\ntest:type = SEQUENCE\r\ntest:mode = parameter\r\n"
    "test:seqevent:FIRST = 1\r\ntest:seqevent:second = 2\r\n\r\n"
    "name = A\r\na:filename = a.wav\r\na:type = SIMPLE\r\na:add test\r\n\r\n"
    "name = b\r\nb:filename = b.wav\r\nb:type = simple\r\nb:add TEST\r\n";

struct Simple {
    Env e;
    explicit Simple(const std::string& seq = kTestSeq) {
        fresh();
        platform::vfs().put("wavs/a.wav", wav(100));
        platform::vfs().put("wavs/b.wav", wav(300));
        platform::vfs().put("test.seq", seq);
        e.load({"OBJECT=SQ", "SQ:TYPE=SEQUENCE", "SQ:FILENAME=TEST.SEQ", e.sig("SQ", "ONSTARTED", "<"),
                e.sig("SQ", "ONFINISHED", ">"), e.sig("SQ", "ONSTARTED^FIRST", "f"),
                e.sig("SQ", "ONFINISHED^FIRST", "F")});
    }
    objects::Sequence* sq() { return static_cast<objects::Sequence*>(e.scene.getObject("SQ")); }
    objects::SeqGroup* root() { return static_cast<objects::SeqGroup*>(sq()->root()); }
};

// rate 1000 mono: the ring is 1200 frames
std::shared_ptr<audio::Pcm> rampPcm(int frames) {
    auto p = std::make_shared<audio::Pcm>();
    p->rate = 1000;
    for (int i = 0; i < frames; i++) p->samples.push_back((int16_t)i);
    return p;
}

}

TEST_CASE("risp seq: applyRispSeq's values, riu's and the other rows keep theirs") {
    const engine::GameProfile& g = engine::rispRow();
    CHECK(g.seqOps);
    CHECK(g.seqOps != engine::riuRow().seqOps);
    CHECK(g.soundOps == engine::riuRow().soundOps);
    CHECK(g.soundObjOps);
    CHECK(g.soundObjOps != engine::riuRow().soundObjOps);
    CHECK(g.musicNoLoopSignal);
    CHECK(g.seqLoaderRisp);
    CHECK(g.seqNoAccure);
    CHECK(g.seqEventClears);
    for (const engine::GameProfile* o : {&engine::gameRiwc, &engine::ricRow(), &engine::riuRow()}) {
        CHECK_FALSE(o->musicNoLoopSignal);
        CHECK_FALSE(o->seqLoaderRisp);
        CHECK_FALSE(o->seqNoAccure);
        CHECK_FALSE(o->seqEventClears);
    }
}

TEST_CASE("risp seq: the loader folds names to lower case, reads lower case properties (CMultimediaSequenceCreator::load 0x10044ec0)") {
    RispGame g;
    Simple s;
    REQUIRE(s.root());
    CHECK(s.root()->mode == 3);
    REQUIRE(s.root()->children.size() == 2);
    // the event name is found case blind (0x10047f70 upper cases both)
    s.e.run("SQ^PLAY(\"first\")");
    CHECK(s.root()->current == 0);
}

TEST_CASE("risp seq: an upper case property or mode is not taken, true / false are lower case (0x10044ec0, setMode 0x1005c600)") {
    RispGame g;
    Simple s("name = test\r\ntest:TYPE = SEQUENCE\r\n\r\nname = t2\r\nt2:type = SEQUENCE\r\nt2:mode = RANDOM\r\n");
    // no root: TYPE is no property of risp's
    CHECK(s.sq()->root() == nullptr);
}

TEST_CASE("risp seq: the read stops at a line equal to the one before (two blank lines, krokodyl11.seq)") {
    RispGame g;
    Simple s("name = test\r\ntest:type = SEQUENCE\r\ntest:mode = sequence\r\n\r\n"
             "name = a\r\na:filename = a.wav\r\na:type = SIMPLE\r\na:add test\r\n\r\n\r\n"
             "name = b\r\nb:filename = b.wav\r\nb:type = SIMPLE\r\nb:add test\r\n");
    REQUIRE(s.root());
    CHECK(s.root()->children.size() == 1);
    // riu's loader reads on (its names upper case)
    RiuGame r;
    Simple u("NAME = TEST\r\nTEST:TYPE = SEQUENCE\r\nTEST:MODE = SEQUENCE\r\n\r\n"
             "NAME = A\r\nA:FILENAME = A.WAV\r\nA:TYPE = SIMPLE\r\nA:ADD TEST\r\n\r\n\r\n"
             "NAME = B\r\nB:FILENAME = B.WAV\r\nB:TYPE = SIMPLE\r\nB:ADD TEST\r\n");
    REQUIRE(u.root());
    CHECK(u.root()->children.size() == 2);
}

TEST_CASE("risp seq: getLastPlayedEvent empties the event, a second finish is the plain ONFINISHED (0x10047b80, 0x1003bdf0)") {
    RispGame g;
    Simple s;
    s.e.run("SQ^PLAY(\"FIRST\")");
    CHECK(s.e.logged() == "");  // no notify 1 from a group
    s.e.run("SQ^STOP()");
    CHECK(s.e.logged() == "F");
    s.root()->notify(3);
    CHECK(s.e.logged() == "F>");
    // riu keeps it
    RiuGame r;
    Simple u("NAME = TEST\r\nTEST:TYPE = SEQUENCE\r\nTEST:MODE = PARAMETER\r\nTEST:SEQEVENT:FIRST = 1\r\n\r\n"
             "NAME = A\r\nA:FILENAME = A.WAV\r\nA:TYPE = SIMPLE\r\nA:ADD TEST\r\n");
    u.e.run("SQ^PLAY(\"FIRST\")");
    u.e.run("SQ^STOP()");
    u.root()->notify(3);
    CHECK(u.e.logged() == "FF");
}

TEST_CASE("risp seq: STOP is stop(TRUE) whatever the argument, no SETVOLUME in the runner (0x1003bf90)") {
    RispGame g;
    Simple s;
    s.e.run("SQ^PLAY(\"FIRST\")");
    s.e.run("SQ^STOP(FALSE)");
    CHECK(s.e.logged() == "F");
    CHECK_FALSE(s.e.run("SQ^ISPLAYING()").b);
    s.e.run("SQ^SETVOLUME(400)");
    CHECK(s.root()->volumeCb == 0);
}

TEST_CASE("risp seq: a group starts its child with no accure (0x1004df50)") {
    RispGame g;
    Simple s;
    s.root()->volumeCb = -500;
    s.e.run("SQ^PLAY(\"FIRST\")");
    CHECK(s.root()->children[0]->volumeCb == 0);
    RiuGame r;
    Simple u("NAME = TEST\r\nTEST:TYPE = SEQUENCE\r\nTEST:MODE = PARAMETER\r\nTEST:SEQEVENT:FIRST = 1\r\n\r\n"
             "NAME = A\r\nA:FILENAME = A.WAV\r\nA:TYPE = SIMPLE\r\nA:ADD TEST\r\n");
    u.root()->volumeCb = -500;
    u.e.run("SQ^PLAY(\"FIRST\")");
    CHECK(u.root()->children[0]->volumeCb == -500);
}

TEST_CASE("risp sound: the runner takes PLAY STOP PAUSE RESUME LOAD, STOP is stop(TRUE), no ISPLAYING (0x1003c880)") {
    RispGame g;
    fresh();
    Env e;
    platform::vfs().put("wavs/beep.wav", wav(100));
    e.load({"OBJECT=SND", "SND:TYPE=SOUND", "SND:FILENAME=BEEP.WAV", e.sig("SND", "ONSTARTED", "s"),
            e.sig("SND", "ONFINISHED", "f")});
    auto* snd = static_cast<objects::Sound*>(e.scene.getObject("SND"));
    CHECK(snd->signalNames() == std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL", "ONSTARTED", "ONFINISHED"});
    e.run("SND^PLAY()");
    CHECK(e.logged() == "S");
    CHECK(e.run("SND^ISPLAYING()").type != script::VType::Bool);
    // riu's STOP(FALSE) keeps the next finish silent; risp's runner stops with TRUE
    e.run("SND^STOP(FALSE)");
    e.run("SND^PLAY()");
    e.tick(200);
    CHECK(e.logged() == "SSF");
    CHECK(e.run("SND^LOAD(\"BEEP.WAV\")").type != script::VType::Bool);
}

TEST_CASE("risp sound: done is CMC_Object::done, ONDONE and the CSound4 kept (vt 0x24 0x10036f00)") {
    RispGame g;
    fresh();
    Env e;
    platform::vfs().put("wavs/beep.wav", wav(100));
    e.load({"OBJECT=SND", "SND:TYPE=SOUND", "SND:FILENAME=BEEP.WAV", e.sig("SND", "ONDONE", "d")});
    auto* snd = static_cast<objects::Sound*>(e.scene.getObject("SND"));
    snd->done();
    CHECK(e.logged() == "D");
    CHECK(snd->player() != nullptr);
}

TEST_CASE("risp music: the timer callback rewinds a looping stream and signals nothing (0x100506a0)") {
    engine::ManualClock clk;
    {
        RispGame g;
        engine::MusicStream m(rampPcm(1500), clk, nullptr);
        m.play(true);
        CHECK_FALSE(m.tick(1100));
        CHECK(m.ring()[0] == 0);
        CHECK(m.sourcePos() == 1100);
    }
    engine::MusicStream m(rampPcm(1500), clk, nullptr);
    m.play(true);
    CHECK(m.tick(1100));
}

namespace {
// pixel.ann's talk events as RiSP names them (lower case)
std::shared_ptr<engine::AnnData> pixelAnn() {
    auto d = std::make_shared<engine::AnnData>();
    formats::AnnImage im;
    im.w = im.h = 1;
    d->file.images.push_back(im);
    auto ev = [&](const char* name, int frames) {
        formats::AnnEvent e;
        e.name = name;
        e.raw.assign(0x43, 0);
        e.raw[0x20] = (uint8_t)frames;
        e.raw[0x36] = 0xff;
        for (int i = 0; i < frames; i++) {
            e.imageIndex.push_back(0);
            formats::AnnFrameRef r;
            e.frames.push_back(r);
        }
        d->file.events.push_back(e);
    };
    ev("gada_start", 1);
    ev("gada_1", 2);
    ev("gada_stop", 1);
    return d;
}
}

TEST_CASE("risp seq: a speaking node takes its animation from the resources alone, talks with gada_1 only (0x10052840, 0x10052460)") {
    RispGame g;
    fresh();
    Env e;
    platform::vfs().put("wavs/talk1.wav", wav(300));
    platform::vfs().put("talk.seq", "name = talk\r\ntalk:type = SEQUENCE\r\ntalk:mode = sequence\r\ntalk:seqevent:go = 1\r\n\r\n"
                                      "name = a\r\na:type = SPEAKING\r\na:animofn = pixel.ann\r\na:prefix = gada\r\n"
                                      "a:wavfn = talk1.wav\r\na:starting = false\r\na:ending = false\r\na:add talk\r\n");
    auto an = std::make_shared<objects::Animo>(&e.scene, nullptr);
    an->setName("PIXEL.ANN");
    an->attachPlayer(pixelAnn());
    an->fps = 10;
    an->visible = true;
    objects::unitResources(e.eng).add("PIXEL.ANN", 'A', an);
    e.load({"OBJECT=SQ", "SQ:TYPE=SEQUENCE", "SQ:FILENAME=TALK.SEQ"});
    REQUIRE(static_cast<objects::Sequence*>(e.scene.getObject("SQ"))->root());
    for (int round = 0; round < 8; round++) {
        e.run("SQ^PLAY(\"GO\")");
        CHECK(an->eventName(-1) == "gada_1");
        e.run("SQ^STOP()");
    }
}
