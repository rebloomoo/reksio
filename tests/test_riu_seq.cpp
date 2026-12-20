// riu's seq group (engine/game_seq_riu.cpp, objects/sequence_riu_risp.cpp, engine/sound_riu_risp.cpp, objects/sound_riu.cpp):
// riu is not a game that runs yet, so a riu row is made here from riwc's with applyRiuSeq on it and put in place for
// a case (engine::swapGame). each case checks the riu path against RiU-piklib71/PIKLIB71.dll; the other games keep
// their own (their tests, test_cov_media.cpp's SEQUENCE / SOUND cases, run on their rows)
#include <doctest.h>

#include "audio/pcm.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/game_seq_riu.h"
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
engine::GameProfile riuRow() {
    engine::GameProfile g = engine::gameRiwc;
    g.key = "riu";
    engine::applyRiuSeq(g);
    g.runnerLacks = engine::runnerLacksRiuSeq;
    return g;
}

struct RiuGame {
    engine::GameProfile row = riuRow();
    const engine::GameProfile* was = engine::swapGame(&row);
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
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_riu_seq";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("t");
}

std::shared_ptr<engine::AnnData> talkAnn() {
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
    ev("GADA_START", 1);
    ev("GADA_1", 2);
    ev("GADA_STOP", 1);
    return d;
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
    objects::Animo* animo(const char* n) {
        auto a = std::make_unique<objects::Animo>(&scene, nullptr);
        a->setName(n);
        auto* an = static_cast<objects::Animo*>(scene.adopt(std::move(a)));
        an->attachPlayer(talkAnn());
        an->fps = 10;
        an->visible = true;
        eng.anims().add(an);
        return an;
    }
};

// a parameter group TEST over two SIMPLE wavs (A 100 ms, B 300 ms)
struct Simple {
    Env e;
    Simple() {
        fresh();
        platform::vfs().put("wavs/a.wav", wav(100));
        platform::vfs().put("wavs/b.wav", wav(300));
        platform::vfs().put("t/test.seq",
                            "NAME = TEST\r\nTEST:TYPE = SEQUENCE\r\nTEST:MODE = PARAMETER\r\n"
                            "TEST:SEQEVENT:FIRST = 1\r\nTEST:SEQEVENT:SECOND = 2\r\n\r\n"
                            "NAME = A\r\nA:FILENAME = A.WAV\r\nA:TYPE = SIMPLE\r\nA:ADD TEST\r\n\r\n"
                            "NAME = B\r\nB:FILENAME = B.WAV\r\nB:TYPE = SIMPLE\r\nB:ADD TEST\r\n");
        e.load({"OBJECT=SQ", "SQ:TYPE=SEQUENCE", "SQ:FILENAME=$T\\TEST.SEQ", e.sig("SQ", "ONSTARTED", "<"),
                e.sig("SQ", "ONFINISHED", ">"), e.sig("SQ", "ONSTARTED^FIRST", "f"),
                e.sig("SQ", "ONFINISHED^FIRST", "F")});
    }
    objects::Sequence* sq() { return static_cast<objects::Sequence*>(e.scene.getObject("SQ")); }
};
}

TEST_CASE("riu seq: applyRiuSeq's values, the other rows keep theirs") {
    const engine::GameProfile g = riuRow();
    CHECK(g.seqOps);
    CHECK(g.soundOps);
    CHECK(g.soundObjOps);
    CHECK(g.seqPanDivisor == 400);
    CHECK(g.soundPanDivisor == 400);
    CHECK(g.soundLoadNoResult);
    for (const engine::GameProfile* o : {&engine::gameRiwc, &engine::ricRow()}) {
        CHECK_FALSE(o->seqOps);
        CHECK_FALSE(o->soundOps);
        CHECK_FALSE(o->soundObjOps);
    }
    CHECK(engine::gameRiwc.soundPanDivisor == 1600);
}

TEST_CASE("riu seq: prepareMthHashSet of the sequence and sound runners (0x1006a860, 0x1006bb20)") {
    CHECK(engine::runnerLacksRiuSeq(objects::TSequence, "GETEVENTNAME"));
    CHECK(engine::runnerLacksRiuSeq(objects::TSequence, "GETPLAYING"));
    CHECK_FALSE(engine::runnerLacksRiuSeq(objects::TSequence, "ISPLAYING"));
    CHECK(engine::runnerLacksRiuSeq(objects::TSound, "ISPLAYING"));
    CHECK_FALSE(engine::runnerLacksRiuSeq(objects::TSound, "PLAY"));
    CHECK_FALSE(engine::runnerLacksRiuSeq(objects::TAnimo, "ISPLAYING"));
}

TEST_CASE("riu seq: no ONSTARTED, a child's end moves nothing, next stops the group with ONFINISHED^<event> (0x1008d080, 0x1008ddc0, 0x1008d540, 0x1006a080)") {
    RiuGame g;
    Simple s;
    REQUIRE(s.sq()->root());
    s.e.run("SQ^PLAY(\"FIRST\")");
    CHECK(s.e.logged() == "");  // play has no notify 1
    CHECK(s.e.run("SQ^ISPLAYING()").b);
    // the wav ends (100 ms); the group goes only on the animation manager's next, which stops it with notify 3
    for (int i = 0; i < 20 && s.e.run("SQ^ISPLAYING()").b; i++) s.e.tick(50);
    CHECK_FALSE(s.e.run("SQ^ISPLAYING()").b);
    CHECK(s.e.logged() == "F");  // ONFINISHED^FIRST found: no plain ONFINISHED
    // an event with no handler of its own: the plain ONFINISHED
    s.e.run("SQ^PLAY(\"SECOND\")");
    for (int i = 0; i < 20 && s.e.run("SQ^ISPLAYING()").b; i++) s.e.tick(50);
    CHECK(s.e.logged() == "F>");
}

TEST_CASE("riu seq: STOP with no isPlaying test, TRUE notifies at once (0x1006a4f0, 0x1008d3e0)") {
    RiuGame g;
    Simple s;
    s.e.run("SQ^PLAY(\"FIRST\")");
    s.e.run("SQ^STOP()");
    CHECK(s.e.logged() == "F");
    CHECK_FALSE(s.e.run("SQ^ISPLAYING()").b);
    // stopped already: the group's own playing test leaves it
    s.e.run("SQ^STOP()");
    CHECK(s.e.logged() == "F");
    s.e.run("SQ^PLAY(\"FIRST\")");
    s.e.run("SQ^STOP(FALSE)");
    CHECK(s.e.logged() == "F");
}

TEST_CASE("riu seq: the runner has no GETEVENTNAME / GETPLAYING, getSequence does not load (0x10069c40)") {
    RiuGame g;
    Simple s;
    s.e.run("SQ^PLAY(\"FIRST\")");
    CHECK(s.e.run("SQ^GETEVENTNAME()").type != script::VType::Str);
    CHECK(s.e.run("SQ^GETPLAYING()").type != script::VType::Str);
}

TEST_CASE("riu seq: a random group plays only while stopped, so a root one played by event never starts (0x1008d080 mode 2, 0x10086890)") {
    RiuGame g;
    fresh();
    Env e;
    platform::vfs().put("wavs/a.wav", wav(300));
    platform::vfs().put("t/r.seq",
                        "NAME = R\r\nR:TYPE = SEQUENCE\r\nR:MODE = RANDOM\r\nR:SEQEVENT:GO = 1\r\n\r\n"
                        "NAME = A\r\nA:FILENAME = A.WAV\r\nA:TYPE = SIMPLE\r\nA:ADD R\r\n");
    platform::vfs().put("t/p.seq",
                        "NAME = P\r\nP:TYPE = SEQUENCE\r\nP:MODE = SEQUENCE\r\nP:SEQEVENT:GO = 1\r\n\r\n"
                        "NAME = Q\r\nQ:TYPE = SEQUENCE\r\nQ:MODE = RANDOM\r\nQ:ADD P\r\n\r\n"
                        "NAME = A\r\nA:FILENAME = A.WAV\r\nA:TYPE = SIMPLE\r\nA:ADD Q\r\n");
    e.load({"OBJECT=SQ", "SQ:TYPE=SEQUENCE", "SQ:FILENAME=$T\\R.SEQ", "OBJECT=SP", "SP:TYPE=SEQUENCE",
            "SP:FILENAME=$T\\P.SEQ"});
    auto* r = static_cast<objects::SeqGroup*>(static_cast<objects::Sequence*>(e.scene.getObject("SQ"))->root());
    REQUIRE(r);
    uint64_t d0 = objects::crtDraws();
    // play(CXString) sets +0x18 bit 0 before play: the random root is already "playing"
    e.run("SQ^PLAY(\"GO\")");
    CHECK(objects::crtDraws() == d0);
    CHECK(r->current == -1);
    // a random child started by its parent's play (vt 0x2c) draws
    e.run("SP^PLAY(\"GO\")");
    CHECK(objects::crtDraws() == d0 + 1);
    auto* q = static_cast<objects::SeqGroup*>(
        static_cast<objects::SeqGroup*>(static_cast<objects::Sequence*>(e.scene.getObject("SP"))->root())->children[0]);
    CHECK(q->counter == 1);
    CHECK(q->isPlaying());
}

TEST_CASE("riu sound: PAUSE is Stop (ONFINISHED on the next pass), RESUME plays from 0 with ONSTARTED, no ONRESUMED (0x10091ca0, 0x10091cb0)") {
    RiuGame g;
    fresh();
    Env e;
    platform::vfs().put("wavs/beep.wav", wav(300));
    e.load({"OBJECT=SND", "SND:TYPE=SOUND", "SND:FILENAME=BEEP.WAV", e.sig("SND", "ONSTARTED", "s"),
            e.sig("SND", "ONFINISHED", "f")});
    auto* snd = static_cast<objects::Sound*>(e.scene.getObject("SND"));
    CHECK(snd->signalNames() == std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL", "ONSTARTED", "ONFINISHED"});
    e.run("SND^PLAY()");
    CHECK(e.logged() == "s");
    e.tick(100);
    e.run("SND^PAUSE()");
    CHECK_FALSE(snd->player()->isPaused());
    e.tick(10);
    CHECK(e.logged() == "sf");
    e.run("SND^RESUME()");
    CHECK(e.logged() == "sfs");
    // from 0: 300 ms more
    e.tick(250);
    CHECK(e.logged() == "sfs");
    e.tick(100);
    CHECK(e.logged() == "sfsf");
    // no ISPLAYING in the runner
    CHECK(e.run("SND^ISPLAYING()").type != script::VType::Bool);
}

TEST_CASE("riu sound: STOP(FALSE) keeps the next finish silent, PLAY does not set the flag again (0x10091c80, 0x10091ab0, 0x10091c50)") {
    RiuGame g;
    fresh();
    Env e;
    platform::vfs().put("wavs/beep.wav", wav(100));
    e.load({"OBJECT=SND", "SND:TYPE=SOUND", "SND:FILENAME=BEEP.WAV", e.sig("SND", "ONFINISHED", "f")});
    e.run("SND^PLAY()");
    e.run("SND^STOP(FALSE)");
    e.run("SND^PLAY()");
    e.tick(200);
    CHECK(e.logged() == "");
    e.run("SND^PLAY()");
    e.tick(200);
    CHECK(e.logged() == "f");
}

TEST_CASE("riu sound: done deletes the CSound4 with no ONDONE (CMC_Sound::done 0x1006b7a0)") {
    RiuGame g;
    fresh();
    Env e;
    platform::vfs().put("wavs/beep.wav", wav(100));
    e.load({"OBJECT=SND", "SND:TYPE=SOUND", "SND:FILENAME=BEEP.WAV", e.sig("SND", "ONDONE", "d")});
    auto* snd = static_cast<objects::Sound*>(e.scene.getObject("SND"));
    snd->done();
    CHECK(e.logged() == "");
    CHECK(snd->player() == nullptr);
}

TEST_CASE("riu seq: a speaking node takes over its animation's notifiers, the scene ANIMO hears no more (0x10092a40)") {
    RiuGame g;
    fresh();
    Env e;
    platform::vfs().put("wavs/talk1.wav", wav(300));
    platform::vfs().put("t/talk.seq", "NAME = TALK\r\nTALK:TYPE = SEQUENCE\r\nTALK:MODE = SEQUENCE\r\nTALK:SEQEVENT:GO = 1\r\n\r\n"
                                      "NAME = A\r\nA:TYPE = SPEAKING\r\nA:ANIMOFN = AN\r\nA:PREFIX = GADA\r\n"
                                      "A:WAVFN = TALK1\r\nA:STARTING = FALSE\r\nA:ENDING = FALSE\r\nA:ADD TALK\r\n");
    auto* an = e.animo("AN");
    e.load({"OBJECT=SQ", "SQ:TYPE=SEQUENCE", "SQ:FILENAME=$T\\TALK.SEQ"});
    an->addObserver(&e, [&](int code) {
        if (code == 3) e.log->set(script::Value::ofStr(e.logged() + "x"));
    });
    e.run("SQ^PLAY(\"GO\")");
    for (int i = 0; i < 40; i++) e.tick(50);
    // the observer added before was dropped by setNotifier
    CHECK(e.logged().find('x') == std::string::npos);
}

TEST_CASE("riu seq: the resources' remove has no use count and deletes nothing (CResourcesManager::remove 0x1008cb30)") {
    RiuGame g;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto& ur = objects::unitResources(eng);
    auto p = std::make_shared<int>(1);
    ur.add("x.wav", 'S', p);
    CHECK(ur.get("X.WAV", 'S'));
    CHECK_FALSE(ur.remove(p.get()));
    CHECK_FALSE(ur.contains(p.get()));
    // an empty name is not listed (add 0x1008c9c0)
    ur.add("", 'S', p);
    CHECK_FALSE(ur.contains(p.get()));
}

TEST_CASE("riu seq: the other games keep their remove counts and ONSTARTED") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto& ur = objects::unitResources(eng);
    auto p = std::make_shared<int>(1);
    ur.add("y.wav", 'S', p);
    ur.get("y.wav", 'S');
    CHECK_FALSE(ur.remove(p.get()));
    CHECK(ur.contains(p.get()));
    CHECK(ur.remove(p.get()));
    Simple s;
    s.e.run("SQ^PLAY(\"FIRST\")");
    CHECK(s.e.logged().find('<') != std::string::npos);
}

// ---- riu-seq-lw (riu's sequences) --------------------------

TEST_CASE("riu seq: get counts no use (CResourcesManager::get 0x1008cba0), the other games count") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto& ur = objects::unitResources(eng);
    auto p = std::make_shared<int>(1);
    ur.add("z.wav", 'S', p);
    {
        RiuGame g;
        CHECK(ur.get("Z.WAV", 'S') == p);
        ur.touch("z.wav");
        CHECK(ur.uses(p.get()) == 1);
    }
    CHECK(ur.get("Z.WAV", 'S') == p);
    CHECK(ur.uses(p.get()) == 2);
}

TEST_CASE("riu seq: CTreeSequence and CMultimediaTreeSequence (0x1009cf40, 0x10083670, 0x100837a0, 0x1009cf90, 0x10083b30, 0x10083de0)") {
    RiuGame g;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    scene.setEngine(&eng);
    objects::SeqMultimediaTreeRiu t(eng, &scene, &eng.anims());
    CHECK(t.word78 == 0);
    CHECK(t.word7c == 0);
    CHECK(t.type() == 7);
    CHECK(objects::SeqTreeRiu::addX(nullptr, &t) == nullptr);
    objects::SeqMultimediaTreeRiu child(eng, &scene, nullptr);
    // add: the record made and left, addX's 0 returned, the playable not taken as a child
    CHECK(t.add(nullptr, &child, 3) == nullptr);
    REQUIRE(t.leaked.size() == 1);
    CHECK(t.leaked[0].playable == &child);
    CHECK(t.leaked[0].event == 3);
    CHECK(t.children.empty());
    // addWAV: nothing made, 0 (outside strict mode the unwritten word is not called)
    CHECK(t.addWAV(nullptr, "X.WAV") == nullptr);
    // the copies are memberwise
    t.name = "T";
    t.parameter = "1";
    t.addChild(&child);
    t.word78 = 5;
    objects::SeqMultimediaTreeRiu c(t);
    CHECK(c.name == "T");
    CHECK(c.parameter == "1");
    CHECK(c.word78 == 5);
    REQUIRE(c.children.size() == 1);
    CHECK(c.children[0] == &child);
    objects::SeqMultimediaTreeRiu d(eng, &scene, nullptr);
    d = t;
    CHECK(d.name == "T");
    CHECK(d.children.size() == 1);
}

TEST_CASE("riu seq: CMultimediaSequenceCreator::create builds the tree by the children's names (0x10083420)") {
    RiuGame g;
    std::vector<std::unique_ptr<objects::SeqTreeRiu>> made;
    const std::map<std::string, std::vector<std::string>> elems = {
        {"ROOT", {"A", "NONE", "B"}}, {"A", {}}, {"B", {"A"}}};
    objects::SeqCreateRiuOps ops;
    ops.get = [&](const std::string& n) -> const void* {
        auto it = elems.find(n);
        return it == elems.end() ? nullptr : &it->second;
    };
    ops.createPlayable = [&](const void*) -> objects::SeqNode* {
        made.push_back(std::make_unique<objects::SeqTreeRiu>(nullptr));
        return made.back().get();
    };
    ops.childNames = [&](const void* e) { return *static_cast<const std::vector<std::string>*>(e); };
    CHECK(objects::seqCreateRiu(ops, "NONE") == nullptr);
    auto* root = static_cast<objects::SeqTreeRiu*>(objects::seqCreateRiu(ops, "ROOT"));
    REQUIRE(root);
    // ROOT, A, B and B's own A: each name makes a new playable
    CHECK(made.size() == 4);
    REQUIRE(root->children.size() == 2);
    CHECK(root->children[0]->parentsNo == 1);
    CHECK(root->children[1]->parentsNo == 1);
    CHECK(static_cast<objects::SeqTreeRiu*>(root->children[1])->children.size() == 1);
    CHECK(root->parentsNo == 0);
}

TEST_CASE("riu seq: CSimpleAnimation's stop only stops the animation (0x1008e3f0)") {
    fresh();
    Env e;
    objects::Animo* a = e.animo("AN");
    {
        RiuGame g;
        objects::SeqAnimoEvent n(a, 0);
        n.playingFlag = true;
        n.stop(false);
        CHECK(n.playingFlag);
        CHECK_FALSE(n.isPlaying());
    }
    objects::SeqAnimoEvent m(a, 0);
    m.playingFlag = true;
    m.stop(false);
    CHECK_FALSE(m.playingFlag);
}
