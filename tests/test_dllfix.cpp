// dllfix: the dummy runner's @RETURN (riwc 0x10069d30 = ric 0x10064ab0, N's code: getParameterString) and riwc's
// @LOOP 0x1006a680 (ric's put-back of an old _I_, N's step read once at 0x1006a873); rikwa's operator+=(CXString&)
// W 0x100fd130 behind CXString::replaceOnce W 0x100ff2b0
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/container.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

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

TEST_CASE("dllfix @RETURN riwc 0x10069d30 = ric 0x10064ab0 = N 0x10054d20: getParameterString, a STRING __RETURN__") {
    const std::vector<std::string> l = {"OBJECT=N",  "N:TYPE=INTEGER",    "N:VALUE=7",          "OBJECT=F",
                                        "F:TYPE=BOOL", "F:VALUE=TRUE",    "OBJECT=B",           "B:TYPE=BEHAVIOUR",
                                        "B:CODE={@RETURN(N);}", "OBJECT=C", "C:TYPE=BEHAVIOUR", "C:CODE={@RETURN(F);}"};
    for (const engine::GameProfile* g : {&engine::gameRiwc, &engine::gameRic, &engine::gameRikn}) {
        Scope s(*g);
        Env e(l);
        script::Value v = e.run("B^RUN()");
        CHECK(v.type == script::VType::Str);
        CHECK(v.toStr() == "7");
        v = e.run("C^RUN()");
        CHECK(v.type == script::VType::Str);
        CHECK(v.toStr() == "TRUE");
        auto* r = dynamic_cast<objects::Variable*>(e.scene.getObject("__RETURN__"));
        REQUIRE(r);
        CHECK(r->value().type == script::VType::Str);
    }
}

TEST_CASE("dllfix riwc @LOOP 0x1006a680: the step read once before the loop (ric 0x10065400 reads it after each run)") {
    const std::vector<std::string> l = {"OBJECT=STEP", "STEP:TYPE=INTEGER", "STEP:VALUE=1",
                                        "OBJECT=CNT", "CNT:TYPE=INTEGER", "CNT:VALUE=0",
                                        "OBJECT=BODY", "BODY:TYPE=BEHAVIOUR", "BODY:CODE={CNT^ADD(1);STEP^MUL(2);}",
                                        "OBJECT=L", "L:TYPE=BEHAVIOUR", "L:CODE={@LOOP(\"BODY\",0,10,STEP);}"};
    for (auto [g, n] : {std::pair{&engine::gameRiwc, 10}, std::pair{&engine::gameRic, 3}, std::pair{&engine::gameRikn, 10}}) {
        Scope s(*g);
        Env e(l);
        e.run("L^RUN()");
        CHECK(e.run("CNT^GET()").toInt() == n);
    }
}

TEST_CASE("dllfix rikwa operator+= W 0x100fd130: strcat, so behind a padding NUL the text is seen (N 0x100fc8e0 not)") {
    {
        Scope s(engine::gameRikwa);
        script::XStr a{"a", 2, 0x20};
        script::xAppend(a, script::xOf("b"));
        CHECK(a.text == "ab");
        CHECK(a.len == 3);
        CHECK(a.cap == 0x20);
        script::XStr big = script::xOf(std::string(0x1f, 'x'));
        const int cap = big.cap;
        script::xAppend(big, script::xOf(std::string(cap, 'y')));
        CHECK(big.len == 0x1f + cap);
        CHECK(big.cap == 0x1f + cap + 0x20);
        CHECK(big.text == std::string(0x1f, 'x') + std::string(cap, 'y'));
        // replaceOnce W 0x100ff2b0: N's steps
        script::XStr r = script::xOf("abcabc");
        script::xReplaceOnce(r, script::xOf("bc"), script::xOf("X"), 1);
        CHECK(r.text == "Xabc");
    }
    {
        Scope s(engine::gameRikn);
        script::XStr a{"a", 2, 0x20};
        script::xAppend(a, script::xOf("b"));
        CHECK(a.text == "a");
        CHECK(a.len == 3);
    }
}
