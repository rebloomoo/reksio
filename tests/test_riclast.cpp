// riclast: the last open exports of ric, all read same against their twins. the cases run
// the shared code under ric's row (engine::gameRic) and under rikn's / riwc's, and check they agree with PIKLIB8:
// CMC_BasicCondition_Runner::run 0x1004a9d0 (check 0x1004a900, breakMth 0x1004a960 inlined), CStringArray::removeAll
// 0x100d6190 / ~CStringArray 0x100d5f70, CTextFormatCode(int, int, CXString) 0x100dbc20. ~CMElements 0x100b9a90 has
// nothing to run: the port keeps every parsed file (script/cnv.h)
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/stringarray.h"
#include "objects/container.h"
#include "objects/misc.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

using namespace bloomoo;
using objects::Container;

namespace {

struct Scope {
    const engine::GameProfile* was;
    explicit Scope(const engine::GameProfile& g) : was(engine::swapGame(&g)) {}
    ~Scope() { engine::swapGame(was); }
};

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit Env(const std::vector<std::string>& lines) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    std::string log() { return run("LOG^GET()").s; }
};

// the three method ids of run 0x1004a9d0: 1 CHECK (a pooled bool of vt 0x8c's answer), 2 BREAK (-1 when it holds),
// 3 ONE_BREAK (-2 when it holds); the optional bool argument (true without one) goes to vt 0x8c
void conditionCase() {
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=1",
           "OBJECT=C", "C:TYPE=CONDITION", "C:OPERAND1=A", "C:OPERAND2=1",
           "OBJECT=B1", "B1:TYPE=BEHAVIOUR", "B1:CODE={LOG^SET([LOG+\"1\"]);C^BREAK();LOG^SET([LOG+\"2\"]);}",
           "OBJECT=O1", "O1:TYPE=BEHAVIOUR", "O1:CODE={B1^RUN();LOG^SET([LOG+\"o\"]);}",
           "OBJECT=B2", "B2:TYPE=BEHAVIOUR", "B2:CODE={LOG^SET([LOG+\"1\"]);C^ONE_BREAK();LOG^SET([LOG+\"2\"]);}",
           "OBJECT=O2", "O2:TYPE=BEHAVIOUR", "O2:CODE={B2^RUN();LOG^SET([LOG+\"o\"]);}"});
    CHECK(e.run("C^CHECK()").b);
    CHECK(e.run("C^CHECK(FALSE)").b);
    e.run("O1^RUN()");
    CHECK(e.log() == "1");
    e.run("LOG^SET(\"\")");
    e.run("O2^RUN()");
    CHECK(e.log() == "1o");
    e.run("A^SET(0)");
    CHECK_FALSE(e.run("C^CHECK()").b);
    e.run("LOG^SET(\"\")");
    e.run("O1^RUN()");
    e.run("O2^RUN()");
    CHECK(e.log() == "12o12o");
}

struct Line : objects::TextLine {
    using objects::TextLine::addCode;
};

// CTextFormatCode(bpp, mode, text) 0x100dbc20 = WC 0x100e43e0: mode 5 skips the first "," token, then width (+0x2c),
// name (+0x30), text (+0x18), each only while hasMoreTokens; mode 6 one number, or r,g,b packed 565 (555 at 15 bit)
void textCodeCase() {
    Line l;
    l.addCode(5, "E,12,NAME,TXT", nullptr);
    l.addCode(5, "E,7", nullptr);
    l.addCode(6, "1234", nullptr);
    l.addCode(6, "255,0,0", nullptr);
    int d15 = 15;
    l.depth = &d15;
    l.addCode(6, "255,0,0", nullptr);
    REQUIRE(l.codes.size() == 5);
    CHECK(l.codes[0].mode == 5);
    CHECK(l.codes[0].width == 12);
    CHECK(l.codes[0].name == "NAME");
    CHECK(l.codes[0].text == "TXT");
    CHECK(l.codes[1].width == 7);
    CHECK(l.codes[1].name == "");
    CHECK(l.codes[1].text == "");
    CHECK(l.codes[2].color == 1234);
    CHECK(l.codes[3].color == (int)(int16_t)0xf800);
    CHECK(l.codes[4].color == 0x7c00);
}

// removeAll 0x100d6190: every string deleted, then CXArray::removeAll (ric's vt 0x50 = N's 0x54); ~CStringArray
// 0x100d5f70 the same loop inlined, then the CXArray deleted
void stringArrayCase() {
    auto a = std::make_unique<engine::StringArray>(false);
    a->add("a");
    a->add("b");
    a->removeAll();
    CHECK(a->getSize() == 0);
    a->add("c");
    CHECK(a->getSize() == 1);
    a.reset();
}

}

TEST_CASE("riclast: CMC_BasicCondition_Runner::run 0x1004a9d0 under ric, rikn and riwc") {
    {
        Scope s(engine::gameRic);
        conditionCase();
    }
    {
        Scope s(engine::gameRiwc);
        conditionCase();
    }
    {
        Scope s(engine::gameRikn);
        conditionCase();
    }
}

TEST_CASE("riclast: CTextFormatCode(int, int, CXString) 0x100dbc20 under ric, rikn and riwc") {
    {
        Scope s(engine::gameRic);
        textCodeCase();
    }
    {
        Scope s(engine::gameRiwc);
        textCodeCase();
    }
    {
        Scope s(engine::gameRikn);
        textCodeCase();
    }
}

TEST_CASE("riclast: CStringArray::removeAll 0x100d6190 / ~CStringArray 0x100d5f70") {
    Scope s(engine::gameRic);
    stringArrayCase();
}
