// port-ric: ric's dummy runner (the @ names, RiC-Patched/PIKLIB8.dll) where it differs from rikn's: @LOOP 0x10065400
// reads its step variable after every run and puts an old _I_ back, prepareMthHashSet 0x10062bd0 has no FOR; and
// CMC_Vector's fsqrt. each case runs under ric's row and under rikn's. (@RETURN 0x10064ab0 is N's code:
// tests/test_dllfix.cpp)
#include <doctest.h>

#include <cmath>

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/container.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace {

struct Scope {
    const engine::GameProfile* was;
    explicit Scope(const engine::GameProfile& g) : was(engine::swapGame(&g)) {}
    ~Scope() { engine::swapGame(was); }
};

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit Env(const std::vector<std::string>& lines) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
};

}  // namespace

TEST_CASE("port-ric @LOOP 0x10065400: the step variable read again after every run") {
    // the body doubles STEP: ric adds the step it reads after each run, i 0, 2, 6 (then 14); rikn 0..9 by 1
    const std::vector<std::string> l = {"OBJECT=STEP", "STEP:TYPE=INTEGER", "STEP:VALUE=1",
                                        "OBJECT=CNT", "CNT:TYPE=INTEGER", "CNT:VALUE=0",
                                        "OBJECT=BODY", "BODY:TYPE=BEHAVIOUR", "BODY:CODE={CNT^ADD(1);STEP^MUL(2);}",
                                        "OBJECT=L", "L:TYPE=BEHAVIOUR", "L:CODE={@LOOP(\"BODY\",0,10,STEP);}"};
    {
        Scope s(engine::gameRic);
        Env e(l);
        e.run("L^RUN()");
        CHECK(e.run("CNT^GET()").toInt() == 3);
    }
    {
        Scope s(engine::gameRikn);
        Env e(l);
        e.run("L^RUN()");
        CHECK(e.run("CNT^GET()").toInt() == 10);
    }
}

TEST_CASE("port-ric @FOR: no such name in ric's dummy runner, nothing runs") {
    const std::vector<std::string> l = {"OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=0", "OBJECT=CNT", "CNT:TYPE=INTEGER",
                                        "CNT:VALUE=0", "OBJECT=BODY", "BODY:TYPE=BEHAVIOUR", "BODY:CODE={CNT^ADD(1);}",
                                        "OBJECT=L", "L:TYPE=BEHAVIOUR", "L:CODE={@FOR(V,\"BODY\",0,3,1);}"};
    {
        Scope s(engine::gameRic);
        Env e(l);
        e.run("L^RUN()");
        CHECK(e.run("CNT^GET()").toInt() == 0);
    }
    {
        Scope s(engine::gameRikn);
        Env e(l);
        e.run("L^RUN()");
        CHECK(e.run("CNT^GET()").toInt() == 3);
    }
}

TEST_CASE("port-ric CMC_Vector len 0x100b46e0 / normalize 0x100b4710: the fsqrt instruction") {
    const std::vector<std::string> l = {"OBJECT=V", "V:TYPE=VECTOR", "V:SIZE=2", "V:VALUE=3,4"};
    for (const engine::GameProfile* g : {&engine::gameRic, &engine::gameRikn}) {
        Scope s(*g);
        Env e(l);
        CHECK(e.run("V^LEN()").toDbl() == 5.0);
        e.run("V^NORMALIZE()");
        CHECK(e.run("V^GET(0)").toDbl() == 0.6);
    }
    CHECK(engine::gameRic.vectorFsqrt(2.0) == std::sqrt(2.0));
    const double n = engine::gameRic.vectorFsqrt(-1.0);
    CHECK(n != n);
}

TEST_CASE("port-ric FIFO POP 0x1008f810: an empty queue raises ONEMPTY, then pops (null), no \"NULL\"") {
    const std::vector<std::string> l = {"OBJECT=Q", "Q:TYPE=FIFO"};
    {
        Scope s(engine::gameRic);
        Env e(l);
        CHECK(e.run("Q^POP()").type == script::VType::None);
    }
    {
        Scope s(engine::gameRikn);
        Env e(l);
        CHECK(e.run("Q^POP()").toStr() == "NULL");
    }
}
