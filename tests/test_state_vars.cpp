// a save state end to end in one process (engine/state/savestate.h): a small game of variables, a picture and a
// timer saved in one runtime and started from the state in another; what the load refuses once the game is there
#include <doctest.h>

#include "state_game.h"

#include "engine/runtime.h"
#include "engine/state/savestate.h"
#include "objects/image.h"
#include "objects/timer.h"
#include "objects/variable.h"
#include "platform/savezip.h"
#include "platform/vfs.h"
#include "script/interp.h"

#include <filesystem>
#include <fstream>

using namespace bloomoo;
using namespace bloomoo::engine::state;

namespace {
using namespace statetest;

struct VarsGame : Game {
    VarsGame()
        : Game("OBJECT=N\nN:TYPE=INTEGER\nN:VALUE=1\nOBJECT=S\nS:TYPE=STRING\nS:VALUE=abc\nOBJECT=B\nB:TYPE=BOOL\nB:VALUE=FALSE\n"
               "OBJECT=D\nD:TYPE=DOUBLE\nD:VALUE=0.5\nOBJECT=T\nT:TYPE=TIMER\nT:ELAPSE=100\nT:ONTICK={N^ADD(10);}\n"
               "OBJECT=__INIT__\n__INIT__:TYPE=BEHAVIOUR\n__INIT__:CODE={N^SET(50);}\n") {}
};

// side a: started, gone to SC (its __INIT__ runs), changed by scripts and by time
std::string savedGame(Side& a) {
    REQUIRE(a.rt.boot());
    a.rt.currentEpisode()->gotoScene("SC");
    a.pass(17);
    REQUIRE(a.rt.currentScene()->name() == "SC");
    a.run("S^SET(\"zażółć\")");
    a.run("B^SET(TRUE)");
    a.run("D^SET(0.1)");
    a.run("D^ADD(0.2)");
    a.run("G^SET(77)");
    for (int i = 0; i < 9; i++) a.pass(17);  // 153 ms in the scene: the timer ticked once, 53 ms into its second
    a.host.frame = 10;
    a.host.fixedClock = a.clk.t;
    a.host.headless = true;
    settle(5000);
    SaveCtx c(a.rt, a.host);
    Saved s;
    bool ok = save(c, s);
    INFO(c.why.text);
    REQUIRE(ok);
    CHECK(s.rawSize > s.zip.size());
    return s.zip;
}
}

TEST_CASE("save state: variables of the four kinds, the scene and a timer's phase come back in a new runtime") {
    VarsGame game;
    Side a;
    std::string zip = savedGame(a);
    CHECK(a.var("N")->value().i == 60);

    Opened st;
    Refusal why;
    REQUIRE(open(zip, engine::game().key, st, why));
    CHECK(st.scene == "SC");
    CHECK(st.episode == "EP");
    Side b;
    LoadCtx c(b.rt, b.host);
    bool ok = start(c, "dane/application.def", st);
    INFO(c.why.text);
    REQUIRE(ok);
    // the saved scene, not STARTWITH's; its __INIT__ did not run again (N would be 50)
    REQUIRE(b.rt.currentScene());
    CHECK(b.rt.currentScene()->name() == "SC");
    CHECK(b.var("N")->value().i == 60);
    CHECK(b.var("S")->value().s == "zażółć");
    CHECK(b.var("S")->value().xcap == a.var("S")->value().xcap);
    CHECK(b.var("B")->value().b == 1);
    double da = a.var("D")->value().d, db = b.var("D")->value().d;
    CHECK(std::memcmp(&da, &db, 8) == 0);
    CHECK(static_cast<objects::Variable*>(b.rt.app()->getObject("G"))->value().i == 77);
    CHECK(b.rt.passCount == a.rt.passCount);
    CHECK(b.host.frame == 10);
    CHECK(b.host.fixedClock == a.clk.t);
    // the history a GOTO left
    CHECK(b.rt.currentEpisode()->history.size() == a.rt.currentEpisode()->history.size());
    // both go on the same: the timer's second tick comes 47 ms on, in both
    b.clk.t = b.host.fixedClock;
    for (int i = 0; i < 2; i++) {
        a.pass(17), b.pass(17);
        CHECK(b.var("N")->value().i == 60);
    }
    a.pass(17), b.pass(17);
    CHECK(a.var("N")->value().i == 70);
    CHECK(b.var("N")->value().i == 70);
    // a state of the loaded game is the state of the one that never stopped
    a.host.frame = b.host.frame = 13;
    a.host.fixedClock = b.host.fixedClock = a.clk.t;
    settle(5000);
    SaveCtx ca(a.rt, a.host), cb(b.rt, b.host);
    Saved sa, sb;
    REQUIRE(save(ca, sa));
    REQUIRE(save(cb, sb));
    File fa, fb;
    Refusal w;
    REQUIRE(readZip(sa.zip, "", fa, w));
    REQUIRE(readZip(sb.zip, "", fb, w));
    REQUIRE(fa.sections.size() == fb.sections.size());
    for (size_t i = 0; i < fa.sections.size(); i++) {
        INFO(tagName(fa.sections[i].tag));
        CHECK(fa.sections[i].data == fb.sections[i].data);
    }
}

TEST_CASE("save state: a changed scene cnv loads with no word; the load refuses an unknown required part, a newer part and a cut part") {
    VarsGame game;
    Side a;
    std::string zip = savedGame(a);
    File f;
    Refusal w;
    REQUIRE(readZip(zip, "", f, w));
    Opened st;
    SUBCASE("the scene's cnv is not the one saved with (loads, no warning)") {
        // an object new in the cnv, one gone from it (D, which the state has), another one of another type now (B)
        std::string cnv = game.sceneCnv;
        cnv.replace(cnv.find("OBJECT=D\nD:TYPE=DOUBLE\nD:VALUE=0.5\n"), std::string("OBJECT=D\nD:TYPE=DOUBLE\nD:VALUE=0.5\n").size(), "");
        cnv.replace(cnv.find("B:TYPE=BOOL\nB:VALUE=FALSE"), std::string("B:TYPE=BOOL\nB:VALUE=FALSE").size(), "B:TYPE=INTEGER\nB:VALUE=4");
        game.sceneCnv = cnv + "OBJECT=NEW\nNEW:TYPE=INTEGER\nNEW:VALUE=5\n";
        game.write();
        REQUIRE(platform::vfs().mount(game.root.string()));
        Refusal why;
        REQUIRE(open(zip, engine::game().key, st, why));
        CHECK(!why);
        CHECK(st.dataChanged);
        Side b;
        LoadCtx c(b.rt, b.host);
        bool ok = start(c, "dane/application.def", st);
        INFO(c.why.text);
        REQUIRE(ok);
        CHECK(!c.why);
        CHECK(c.missing.empty());
        REQUIRE(b.rt.currentScene());
        CHECK(b.rt.currentScene()->name() == "SC");
        // what both have: the state's
        REQUIRE(b.var("N"));
        REQUIRE(b.var("S"));
        CHECK(b.var("N")->value().i == 60);
        CHECK(b.var("S")->value().s == "zażółć");
        REQUIRE(b.rt.app()->getObject("G"));
        CHECK(static_cast<objects::Variable*>(b.rt.app()->getObject("G"))->value().i == 77);
        // the new one and the one of another type: as the changed cnv makes them
        REQUIRE(b.var("NEW"));
        CHECK(b.var("NEW")->value().i == 5);
        REQUIRE(b.var("B"));
        CHECK(b.var("B")->value().i == 4);
        // the gone one is a type with a maker: made again from the state's record, as one a script made would be
        REQUIRE(b.var("D"));
        double da = a.var("D")->value().d, db = b.var("D")->value().d;
        CHECK(std::memcmp(&da, &db, 8) == 0);
        // it runs on: the timer ticks as the state had it
        b.clk.t = b.host.fixedClock;
        for (int i = 0; i < 3; i++) b.pass(17);
        CHECK(b.var("N")->value().i == 70);
    }
    SUBCASE("a required part this build does not know; an optional one is passed over") {
        Section x;
        x.tag = tagOf("XXXX");
        x.data = {1, 2, 3};
        f.sections.push_back(x);
        Refusal why;
        CHECK_FALSE(open(packZip(f), engine::game().key, st, why));
        CHECK(why.kind == Refusal::UnknownSection);
        CHECK(why.text == "this state has a part this build does not know (XXXX)");
        f.sections.back().optional = true;
        Refusal none;
        CHECK(open(packZip(f), engine::game().key, st, none));
    }
    SUBCASE("a part of a newer version") {
        for (auto& s : f.sections)
            if (s.tag == kVars) s.version = 99;
        Refusal why;
        CHECK_FALSE(open(packZip(f), engine::game().key, st, why));
        CHECK(why.kind == Refusal::Newer);
        CHECK(why.text.find("VARS part is of version 99") != std::string::npos);
    }
    SUBCASE("a required part missing") {
        std::erase_if(f.sections, [](const Section& s) { return s.tag == kRand; });
        Refusal why;
        CHECK_FALSE(open(packZip(f), engine::game().key, st, why));
        CHECK(why.kind == Refusal::Corrupt);
    }
    SUBCASE("a part cut inside: found when it is read, the load ends with it") {
        for (auto& s : f.sections)
            if (s.tag == kVars) s.data.resize(s.data.size() - 5);
        Refusal why;
        REQUIRE(open(packZip(f), engine::game().key, st, why));
        Side b;
        LoadCtx c(b.rt, b.host);
        CHECK_FALSE(start(c, "dane/application.def", st));
        CHECK(c.why.kind == Refusal::Corrupt);
    }
    SUBCASE("a scene the game no longer has") {
        Refusal why;
        REQUIRE(open(zip, engine::game().key, st, why));
        st.scene = "GONE";
        Side b;
        LoadCtx c(b.rt, b.host);
        CHECK_FALSE(start(c, "dane/application.def", st));
        CHECK(c.why.kind == Refusal::GameChanged);
    }
}

TEST_CASE("save state: what has no serializer yet refuses the save and is listed, every one") {
    VarsGame game;
    // (an INTERNET: the one script type left with no serializer)
    game.sceneCnv += "OBJECT=AR\nAR:TYPE=INTERNET\nOBJECT=AR2\nAR2:TYPE=INTERNET\n";
    game.write();
    REQUIRE(platform::vfs().mount(game.root.string()));
    Side a;
    REQUIRE(a.rt.boot());
    a.rt.currentEpisode()->gotoScene("SC");
    a.pass(17);
    settle(5000);
    SaveCtx c(a.rt, a.host);
    Saved s;
    CHECK_FALSE(save(c, s));
    CHECK(c.why.kind == Refusal::NotSerialized);
    CHECK(c.why.text == "not yet serialized: 2027: APP/EP/SC/AR");
    REQUIRE(c.missing.size() == 2);
    CHECK(c.missing[1] == "2027: APP/EP/SC/AR2");
    CHECK(s.zip.empty());
}

TEST_CASE("save state: an object a script made after the start is made again by the load, not lost") {
    VarsGame game;
    Side a;
    REQUIRE(a.rt.boot());
    a.rt.currentEpisode()->gotoScene("SC");
    a.pass(17);
    a.run("N^CLONE(1)");
    settle(5000);
    SaveCtx c(a.rt, a.host);
    Saved s;
    REQUIRE(save(c, s));
    Opened st;
    Refusal why;
    REQUIRE(open(s.zip, engine::game().key, st, why));
    Side b;
    LoadCtx lc(b.rt, b.host);
    bool ok = start(lc, "dane/application.def", st);
    INFO(lc.why.text);
    REQUIRE(ok);
    REQUIRE(b.var("N_1"));
    CHECK(b.var("N_1")->isClone);
    CHECK(b.var("N")->cloneCount == 1);
}

TEST_CASE("save state: a file the game wrote into the save folder over the data's is no changed game data") {
    // (ric's SERVER^SAVE("$COMMON\PAGE.IMG") after a state was saved: the state's ref is the data's, the file now the
    // save folder's. the saves are never rolled back, so the load takes it as it is, the data unchanged)
    VarsGame game;
    REQUIRE(platform::vfs().mount(game.root.string()));
    std::ofstream(game.root / "page.img", std::ios::binary) << "the data's picture";
    REQUIRE(platform::vfs().mount(game.root.string()));
    FileRef data = refOf("PAGE.IMG");
    CHECK(!data.overlay);
    CHECK(data.size == 18);
    CHECK(sameRef(data));
    REQUIRE(platform::vfs().write("page.img", "the picture the game saved over it"));
    FileRef now = refOf("page.img");
    CHECK(now.overlay);
    CHECK(sameRef(data));
    CHECK(sameRef(now));
    // another file of the data is changed data
    std::ofstream(game.root / "other.img", std::ios::binary) << "one";
    REQUIRE(platform::vfs().mount(game.root.string()));
    FileRef other = refOf("other.img");
    std::ofstream(game.root / "other.img", std::ios::binary) << "two!";
    REQUIRE(platform::vfs().mount(game.root.string()));
    CHECK(!sameRef(other));
    platform::vfs().remove("page.img");
}
