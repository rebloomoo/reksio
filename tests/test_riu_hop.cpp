// riu's tail hop (objects/behaviour_riu_risp.cpp): a RUN / RUNC on a behaviour's last line, forced on from depth 0,
// must do what the plain calls do (PIKLIB71's run 0x1003e4c0 -> runLine 0x1003e6d0 -> the runner -> runC 0x10040380
// -> run, one inside the other), with the stack of a few behaviours. PODKOPY's reset runs one behaviour per cell
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/game_scene_riu.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <memory>
#include <string>
#include <vector>

using namespace bloomoo;
using objects::Behaviour;

namespace {
const engine::GameProfile& riuRow() {
    static const engine::GameProfile g = [] {
        engine::GameProfile p = engine::gameRiwc;
        p.key = "riu";
        engine::applyRiuScene(p);
        return p;
    }();
    return g;
}

struct HopFrom {
    explicit HopFrom(int d) { Behaviour::setHopFrom(d); }
    ~HopFrom() { Behaviour::setHopFrom(-1); }
};

struct Run {
    std::string log;
    int deepestFrames = 0;
    std::string ret;
};

// LOG and the scene's __RETURN__ after the behaviour ENTRY ran, and how many behaviour frames were inside each other
Run run(std::vector<std::string> lines, int hopFrom) {
    const engine::GameProfile* was = engine::swapGame(&riuRow());
    Run out;
    {
        HopFrom hop(hopFrom);
        engine::ManualClock clk;
        engine::Engine eng(&clk);
        objects::Container scene(nullptr, "S", objects::TScene);
        scene.setEngine(&eng);
        lines.insert(lines.end(), {"OBJECT=LOG", "LOG:TYPE=STRING"});
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
        Behaviour::resetDeepest();
        dynamic_cast<Behaviour*>(scene.getObject("ENTRY"))->run(nullptr, nullptr, false);
        out.log = scene.getObject("LOG")->value().toStr();
        out.deepestFrames = Behaviour::deepestFrames();
        if (objects::Object* r = scene.getObject("__RETURN__")) out.ret = r->value().toStr();
    }
    engine::swapGame(was);
    return out;
}

void same(const std::vector<std::string>& lines, const std::string& log) {
    for (int hop : {-1, 0, 1, 2, 8}) {
        CAPTURE(hop);
        CHECK(run(lines, hop).log == log);
    }
}
}

TEST_CASE("riu hop: PODKOPY's board loop, a RUNC of itself as its last line, one round per cell") {
    // BEH_LEVEL_FIELDS_RESTART_LOOP's shape: a condition on the counter, a RUNC in the middle, the counter's INC, the
    // RUNC of itself last
    std::vector<std::string> s = {
        "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0", "OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=220",
        "OBJECT=K", "K:TYPE=CONDITION", "K:OPERAND1=I", "K:OPERATOR=LESS", "K:OPERAND2=N",
        "OBJECT=E", "E:TYPE=CONDITION", "E:OPERAND1=I", "E:OPERATOR=EQUAL", "E:OPERAND2=7",
        "OBJECT=CELL", "CELL:TYPE=BEHAVIOUR", "CELL:CONDITION=E", "CELL:CODE={LOG^SET([LOG+\"e\"]);}",
        "OBJECT=LOOP", "LOOP:TYPE=BEHAVIOUR", "LOOP:CONDITION=K",
        "LOOP:CODE={LOG^SET([LOG+\"c\"]);CELL^RUNC();I^INC();LOOP^RUNC();}",
        "OBJECT=ENTRY", "ENTRY:TYPE=BEHAVIOUR", "ENTRY:CODE={I^SET(0);LOOP^RUNC();LOG^SET([LOG+\"x\"]);}",
    };
    std::string want;
    for (int i = 0; i < 220; i++) want += i == 7 ? "ce" : "c";
    want += "x";
    Run plain = run(s, -1), hopped = run(s, 0), web = run(s, 8);
    CHECK(plain.log == want);
    CHECK(hopped.log == want);
    CHECK(web.log == want);
    // ENTRY and 221 rounds (the last one's condition fails) inside each other without the hop
    CHECK(plain.deepestFrames == 222);
    // ENTRY, the first round, the one landed in its loop and its CELL
    CHECK(hopped.deepestFrames == 4);
    CHECK(web.deepestFrames <= 11);
}

TEST_CASE("riu hop: what comes after a RUN still comes after it, __RETURN__ answers the caller") {
    same({"OBJECT=ENTRY", "ENTRY:TYPE=BEHAVIOUR", "ENTRY:CODE={A^RUN();LOG^SET([LOG+\"a\"]);}",
          "OBJECT=A", "A:TYPE=BEHAVIOUR", "A:CODE={LOG^SET([LOG+\"1\"]);B^RUN();}",
          "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={C^RUN();}",
          "OBJECT=C", "C:TYPE=BEHAVIOUR", "C:CODE={LOG^SET([LOG+\"c\"]);}"},
         "1ca");
    // A's RUN is nested in an argument (no last line of its own): the value is the __RETURN__ C left
    std::vector<std::string> r = {
        "OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=0",
        "OBJECT=ENTRY", "ENTRY:TYPE=BEHAVIOUR", "ENTRY:CODE={V^SET(A^RUN());LOG^SET(V);}",
        "OBJECT=A", "A:TYPE=BEHAVIOUR", "A:CODE={B^RUN();}",
        "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={C^RUN();}",
        "OBJECT=C", "C:TYPE=BEHAVIOUR", "C:CODE={@RETURN(5);}"};
    same(r, "5");
    for (int hop : {-1, 0}) CHECK(run(r, hop).ret == "5");
}

TEST_CASE("riu hop: parameters and RUNC's condition go with the hop, a break stays in its behaviour") {
    same({"OBJECT=ENTRY", "ENTRY:TYPE=BEHAVIOUR", "ENTRY:CODE={A^RUN(\"x\",\"y\");LOG^SET([LOG+\"e\"]);}",
          "OBJECT=A", "A:TYPE=BEHAVIOUR", "A:CODE={B^RUN($2);}",
          "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={LOG^SET([LOG+$1]);}"},
         "ye");
    same({"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=1",
          "OBJECT=K", "K:TYPE=CONDITION", "K:OPERAND1=I", "K:OPERATOR=EQUAL", "K:OPERAND2=0",
          "OBJECT=KT", "KT:TYPE=CONDITION", "KT:OPERAND1=I", "KT:OPERATOR=EQUAL", "KT:OPERAND2=1",
          "OBJECT=ENTRY", "ENTRY:TYPE=BEHAVIOUR", "ENTRY:CODE={A^RUN();A^RUNC();B^RUN();LOG^SET([LOG+\"e\"]);}",
          "OBJECT=A", "A:TYPE=BEHAVIOUR", "A:CONDITION=K", "A:CODE={LOG^SET([LOG+\"a\"]);}",
          "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={C^RUN();}",
          "OBJECT=C", "C:TYPE=BEHAVIOUR", "C:CODE={LOG^SET([LOG+\"c\"]);KT^BREAK(FALSE);LOG^SET([LOG+\"x\"]);}"},
         "ace");
}

TEST_CASE("riu hop: the depth a script reaches is the same, the guard's 400 included") {
    std::vector<std::string> s = {
        "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0",
        "OBJECT=ENTRY", "ENTRY:TYPE=BEHAVIOUR", "ENTRY:CODE={I^INC();LOG^SET(I);ENTRY^RUN();}",
    };
    Run plain = run(s, -1), hopped = run(s, 0);
    CHECK(plain.log == "401");
    CHECK(hopped.log == plain.log);
    CHECK(hopped.deepestFrames <= 3);
}
