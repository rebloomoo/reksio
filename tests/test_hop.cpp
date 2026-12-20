// the tail hop: forced on from depth 0 a script must do exactly what the plain calls do
#include <doctest.h>

#include "engine/engine.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "script/cnv.h"
#include "engine/game.h"
#include "engine/runtime.h"
#include "engine/scene.h"
#include "platform/vfs.h"
#include "script/interp.h"

#include <filesystem>

#include <memory>
#include <string>
#include <vector>

using namespace bloomoo;
using objects::Behaviour;

namespace {
struct HopFrom {
    explicit HopFrom(int d) { Behaviour::setHopFrom(d); }
    ~HopFrom() { Behaviour::setHopFrom(-1); }
};

// what the script left in LOG, the entry run from the top
std::string run(const std::vector<std::string>& lines, const std::string& entry, int hopFrom) {
    HopFrom hop(hopFrom);
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    objects::Container scene(nullptr, "S", objects::TScene);
    auto all = lines;
    all.insert(all.end(), {"OBJECT=LOG", "LOG:TYPE=STRING"});
    auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(all));
    eng.initObjects(eng.createObjects(&scene, f));
    script::Ctx ctx;
    ctx.cont = &scene;
    script::runText(entry, ctx);
    return scene.getObject("LOG")->value().s;
}

void same(const std::vector<std::string>& lines, const std::string& entry, const std::string& expected) {
    CHECK(run(lines, entry, -1) == expected);
    CHECK(run(lines, entry, 0) == expected);
    CHECK(run(lines, entry, 1) == expected);
}
}

TEST_CASE("hop: the cutscene's cycle ends in the same order, and hops") {
    std::vector<std::string> s = {
        "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0",
        "OBJECT=ACT", "ACT:TYPE=STRING", "ACT:ONBRUTALCHANGED={LOG^SET([LOG+\"s\"]);NEXT^RUN();}",
        "OBJECT=NEXT", "NEXT:TYPE=BEHAVIOUR", "NEXT:CODE={I^INC();@IF(\"I\",\"<\",\"4\",\"B\",\"\");}",
        "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={LOG^SET([LOG+\"b\"]);ACT^SET(\"X\");}",
    };
    same(s, "NEXT^RUN()", "bsbsbs");
    int before = Behaviour::hops();
    CHECK(run(s, "NEXT^RUN()", 0) == "bsbsbs");
    CHECK(Behaviour::hops() > before);
}

TEST_CASE("hop: what comes after a call still comes after it") {
    same({"OBJECT=A", "A:TYPE=BEHAVIOUR", "A:CODE={B^RUN();LOG^SET([LOG+\"a\"]);}",
          "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={C^RUN();}",
          "OBJECT=C", "C:TYPE=BEHAVIOUR", "C:CODE={LOG^SET([LOG+\"c\"]);}"},
         "A^RUN()", "ca");
}

TEST_CASE("hop: a break in the tail stops the caller of a RUN, a signal swallows it") {
    std::vector<std::string> b = {
        "OBJECT=TOP", "TOP:TYPE=BEHAVIOUR", "TOP:CODE={A^RUN();LOG^SET([LOG+\"t\"]);}",
        "OBJECT=A", "A:TYPE=BEHAVIOUR", "A:CODE={B^RUN();}",
        "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={LOG^SET([LOG+\"b\"]);@BREAK();}",
    };
    same(b, "TOP^RUN()", "b");
    same({"OBJECT=V", "V:TYPE=STRING", "V:ONBRUTALCHANGED={B^RUN();}",
          "OBJECT=TOP", "TOP:TYPE=BEHAVIOUR", "TOP:CODE={A^RUN();LOG^SET([LOG+\"t\"]);}",
          "OBJECT=A", "A:TYPE=BEHAVIOUR", "A:CODE={V^SET(\"X\");}",
          "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={LOG^SET([LOG+\"b\"]);@BREAK();}"},
         "TOP^RUN()", "bt");
}

TEST_CASE("hop: the signals of one change in their order, every handler") {
    // specific brutal, then the plain one with its value; both end in a RUN
    same({"OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=0",
          "V:ONBRUTALCHANGED^1={B1^RUN();}", "V:ONBRUTALCHANGED={LOG^SET([LOG+\"no\"]);}",
          "V:ONCHANGED^1={B2^RUN();}",
          "OBJECT=B1", "B1:TYPE=BEHAVIOUR", "B1:CODE={LOG^SET([LOG+\"1\"]);}",
          "OBJECT=B2", "B2:TYPE=BEHAVIOUR", "B2:CODE={LOG^SET([LOG+\"2\"]);}",
          "OBJECT=TOP", "TOP:TYPE=BEHAVIOUR", "TOP:CODE={V^SET(1);}"},
         "TOP^RUN()", "12");
}

TEST_CASE("hop: @INT temps stay until the end, $ in the code and parameters too") {
    same({"OBJECT=A", "A:TYPE=BEHAVIOUR", "A:CODE={@INT(\"TMP\",7);B^RUN();}",
          "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={LOG^SET([LOG+TMP]);}"},
         "A^RUN()", "7");
    same({"OBJECT=A", "A:TYPE=BEHAVIOUR", "A:CODE={B^RUN(\"x\",\"y\");}",
          "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={C^RUN($2);}",
          "OBJECT=C", "C:TYPE=BEHAVIOUR", "C:CODE={LOG^SET([LOG+$1]);}"},
         "A^RUN()", "y");
}

TEST_CASE("hop: the depth a script reaches is the same, the guard's 400 included") {
    std::vector<std::string> s = {
        "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0",
        "OBJECT=A", "A:TYPE=BEHAVIOUR", "A:CODE={I^INC();A^RUN();}",
    };
    auto count = [&](int hop) {
        HopFrom h(hop);
        engine::ManualClock clk;
        engine::Engine eng(&clk);
        objects::Container scene(nullptr, "S", objects::TScene);
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(s));
        eng.initObjects(eng.createObjects(&scene, f));
        script::Ctx ctx;
        ctx.cont = &scene;
        script::runText("A^RUN()", ctx);
        return scene.getObject("I")->value().toInt();
    };
    int plain = count(-1);
    CHECK(plain > 300);
    CHECK(count(0) == plain);
    CHECK(count(8) == plain);
}

TEST_CASE("hop: SET to ONCHANGED to SET, the walk around a heart in TARGOWISKO") {
    std::vector<std::string> s = {
        "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0", "OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=0",
        "I:ONCHANGED={LOG^SET([LOG+\"i\"]);J^SET([I+1]);}",
        "OBJECT=J", "J:TYPE=INTEGER", "J:VALUE=0",
        "J:ONCHANGED={N^INC();@IF(\"N\",\"<\",\"3\",\"B\",\"\");}",
        "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={LOG^SET([LOG+\"b\"]);I^SET(J);}",
    };
    same(s, "I^SET(1)", "ibibi");
    std::vector<std::string> self = {"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0", "OBJECT=TOP", "TOP:TYPE=BEHAVIOUR", "TOP:CODE={I^SET(1);}",
                                     "I:ONCHANGED={@IF(\"I\",\"<\",\"50\",\"B\",\"\");}", "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={I^SET([I+1]);}"};
    int before = Behaviour::hops();
    run(self, "TOP^RUN()", 0);
    CHECK(Behaviour::hops() - before >= 49);
}

#ifdef BLOOMOO_GAME_DIR
TEST_CASE("hop: TARGOWISKO in play stays shallow on the stack, its depth is what it was") {
    auto play = [](int hop, int& logical, int& frames) {
        HopFrom h(hop);
        REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
        auto save = std::filesystem::temp_directory_path() / "bloomoo_hop_targowisko";
        std::filesystem::remove_all(save);
        platform::vfs().setSaveDir(save.string());
        engine::ManualClock clk;
        engine::Runtime rt(&clk);
        rt.startScene = "TARGOWISKO";
        REQUIRE(rt.boot());
        Behaviour::resetDeepest();
        for (int i = 0; i < 3000; i++) {
            clk.t += 17;
            REQUIRE(rt.frame(true));
            // the arrows and the sword
            if (i > 200 && i % 30 == 0) rt.input().key(200 + (i / 30 % 4 == 0 ? 0 : i / 30 % 4 == 1 ? 8 : i / 30 % 4 == 2 ? 3 : 5), true);
            if (i > 200 && i % 30 == 20) rt.input().key(200 + (i / 30 % 4 == 0 ? 0 : i / 30 % 4 == 1 ? 8 : i / 30 % 4 == 2 ? 3 : 5), false);
        }
        logical = Behaviour::deepest();
        frames = Behaviour::deepestFrames();
        CHECK(rt.currentScene() != nullptr);
    };
    int l1, f1, l2, f2;
    play(-1, l1, f1);
    play(8, l2, f2);
    MESSAGE("logical ", l2, " frames ", f2);
    // two boots in one process draw different maps, hop or no hop: the equal traces are the
    // replay's, a process each
    CHECK(f1 == l1);
    // the heart's walk, 3 levels a field of 21, is what asks for depth here
    CHECK(l1 >= 40);
    CHECK(l2 >= 40);
    CHECK(f2 <= 20);
}
#endif
