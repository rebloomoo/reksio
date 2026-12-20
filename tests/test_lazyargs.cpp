// a "[...]" argument is calculated each time a runner reads it (script::Args): CMC_Runner::getParameter rikn
// 0x1007e540, rikwa 0x1007e9d0, riwc 0x10099290, ric 0x100913b0 calculate an expression on every read; riu 0x10061c40
// and risp 0x10038190 hand the slot back as it is, riu's typed getters (0x10061c60..0x10061d20) writing their
// converted value into the slot, risp's (0x100381b0..0x10038210) converting it every time
#include <doctest.h>

#include <memory>

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/container.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;
using script::Value;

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
    Value run(const std::string& s) { return script::runText(s, ctx); }
    int geti(const std::string& n) { return scene.getObject(n)->value().toInt(); }
};

const engine::GameProfile* const kCalcGames[] = {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc, &engine::gameRic};

// a lazy value whose calculation counts itself and gives the count
Value counting(int& n) {
    Value v;
    auto lz = std::make_shared<script::LazyExpr>();
    lz->riu = [&n] { return Value::ofInt(++n); };
    v.lazy = lz;
    return v;
}

}  // namespace

TEST_CASE("lazy args: getParameter calculates on every read in rikn, rikwa, riwc, ric; riu and risp hand the slot back") {
    for (const engine::GameProfile* g : kCalcGames) {
        Scope s(*g);
        int n = 0;
        script::Args a{counting(n)};
        // nothing is calculated before a read
        CHECK(n == 0);
        CHECK(a[0].get().i == 1);
        CHECK(a[0].toInt() == 2);
        CHECK(a[0].toStr() == "3");
        CHECK(n == 3);
        // the slot keeps the expression
        CHECK(a.slot(0).lazy);
    }
    {
        // riu: getParameter is the slot; the first typed read calculates and puts its result into the slot
        Scope s(engine::gameRiu);
        int n = 0;
        script::Args a{counting(n)};
        CHECK(a[0].get().lazy);
        CHECK(n == 0);
        CHECK(a[0].toInt() == 1);
        CHECK(a[0].get().type == script::VType::Int);
        // the INTEGER now in the slot converted to a STRING: no calculation, and the STRING takes the slot
        CHECK(a[0].toStr() == "1");
        CHECK(a[0].get().type == script::VType::Str);
        CHECK(n == 1);
        // a plain slot converted to another type is replaced too, one of its own type is not
        script::Args b{Value::ofStr("7"), Value::ofInt(3)};
        CHECK(b[0].toInt() == 7);
        CHECK(b.slot(0).type == script::VType::Int);
        CHECK(b[1].toInt() == 3);
        CHECK(b.slot(1).type == script::VType::Int);
    }
    {
        // risp: getParameter is the slot; every typed read calculates, nothing is kept
        Scope s(engine::gameRisp);
        int n = 0;
        script::Args a{counting(n)};
        CHECK(a[0].get().lazy);
        CHECK(a[0].toInt() == 1);
        CHECK(a[0].toInt() == 2);
        CHECK(a.slot(0).lazy);
        script::Args b{Value::ofStr("7")};
        CHECK(b[0].toInt() == 7);
        CHECK(b.slot(0).type == script::VType::Str);
    }
}

TEST_CASE("lazy args: an argument the runner never reads is never calculated (rikn, rikwa, riwc, ric)") {
    objects::strictMode() = false;
    for (const engine::GameProfile* g : kCalcGames) {
        Scope s(*g);
        Env e({"OBJECT=CNT", "CNT:TYPE=INTEGER", "CNT:VALUE=0", "OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=5"});
        // INC reads no argument (run case 4)
        e.run("V^INC([CNT^ADD(1)])");
        CHECK(e.geti("V") == 6);
        CHECK(e.geti("CNT") == 0);
        // a surplus argument of SET is not read either
        e.run("V^SET(9,[CNT^ADD(1)])");
        CHECK(e.geti("V") == 9);
        CHECK(e.geti("CNT") == 0);
    }
}

TEST_CASE("lazy args: ARRAY ADDAT reads its value twice (getParameterDouble then getParameter: rikn 0x1003ce80 / 0x1003ce98, riwc 0x1004bd0b / 0x1004bd20, ric 0x1004623b / 0x10046250)") {
    objects::strictMode() = false;
    for (const engine::GameProfile* g : kCalcGames) {
        Scope s(*g);
        Env e({"OBJECT=CNT", "CNT:TYPE=INTEGER", "CNT:VALUE=0", "OBJECT=ARR", "ARR:TYPE=ARRAY"});
        e.run("ARR^ADD(10)");
        e.run("ARR^ADDAT(0,[CNT^ADD(1)])");
        // calculated twice: the element gets the second read's value
        CHECK(e.geti("CNT") == 2);
        CHECK(e.run("ARR^GET(0)").toInt() == 12);
    }
}

TEST_CASE("lazy args: an expression reading what the runner changed before it reads it (STRUCTURE SET rikn 0x10091760)") {
    objects::strictMode() = false;
    for (const engine::GameProfile* g : kCalcGames) {
        Scope s(*g);
        Env e({"OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=A<INTEGER>,B<INTEGER>"});
        // field 0 is set from the first argument before the second is read: [ST|A+1] sees A = 1 then
        e.run("ST^SET([ST|A+1],[ST|A+1])");
        CHECK(e.run("ST^GETFIELD(\"A\")").toInt() == 1);
        CHECK(e.run("ST^GETFIELD(\"B\")").toInt() == 2);
    }
}

TEST_CASE("lazy args: the order the runner reads them (MULTIARRAY SET reads the value first: rikn 0x1007066b, riwc 0x100869ae, ric 0x1007f79e)") {
    objects::strictMode() = false;
    for (const engine::GameProfile* g : kCalcGames) {
        Scope s(*g);
        Env e({"OBJECT=CNT", "CNT:TYPE=INTEGER", "CNT:VALUE=0", "OBJECT=M", "M:TYPE=MULTIARRAY", "M:DIMENSIONS=2"});
        // the value (the last) is read first and gets 1, then the coordinates 2 and 3
        e.run("M^SET([CNT^ADD(1)],[CNT^ADD(1)],[CNT^ADD(1)])");
        CHECK(e.geti("CNT") == 3);
        CHECK(e.run("M^GET(2,3)").toInt() == 1);
    }
}

TEST_CASE("lazy args: a GROUP hands its vector to every member, each member's read calculates again") {
    objects::strictMode() = false;
    for (const engine::GameProfile* g : kCalcGames) {
        Scope s(*g);
        Env e({"OBJECT=CNT", "CNT:TYPE=INTEGER", "CNT:VALUE=0", "OBJECT=I1", "I1:TYPE=INTEGER", "OBJECT=I2",
               "I2:TYPE=INTEGER", "OBJECT=G", "G:TYPE=GROUP"});
        e.run("G^ADD(\"I1\",\"I2\")");
        e.run("G^SET([CNT^ADD(1)])");
        CHECK(e.geti("I1") == 1);
        CHECK(e.geti("I2") == 2);
        CHECK(e.geti("CNT") == 2);
    }
}

TEST_CASE("lazy args: @LOOP reads its four arguments once, before anything runs (rikn 0x10055725..0x10055755)") {
    objects::strictMode() = false;
    for (const engine::GameProfile* g : kCalcGames) {
        Scope s(*g);
        Env e({"OBJECT=CNT", "CNT:TYPE=INTEGER", "CNT:VALUE=0", "OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=0",
               "OBJECT=BODY", "BODY:TYPE=BEHAVIOUR", "BODY:CODE={N^ADD(1);}"});
        // the count is an expression: calculated once, not per round
        e.run("@LOOP(\"BODY\",0,[CNT^ADD(3)],1)");
        CHECK(e.geti("CNT") == 3);
        CHECK(e.geti("N") == 3);
    }
}

TEST_CASE("lazy args: a condition's \"[...]\" side is calculated by the compare, never by the type test (rikn 0x100422e0 / 0x1004fe80)") {
    objects::strictMode() = false;
    for (const engine::GameProfile* g : kCalcGames) {
        Scope s(*g);
        Env e({"OBJECT=CNT", "CNT:TYPE=INTEGER", "CNT:VALUE=0"});
        script::Ctx c = e.ctx;
        CHECK(script::conditionValid("[CNT^ADD(1)]", "_", "1", c));
        CHECK(e.geti("CNT") == 1);
        // op 7 looks the left text up as an object name: no calculation
        CHECK_FALSE(script::conditionValid("[CNT^ADD(1)]", "?", "INTEGER", c));
        CHECK(e.geti("CNT") == 1);
    }
}

TEST_CASE("lazy args: SWITCH reads the slots raw (rikn 0x1009ab10): an expression is a strict stop, calculated once under the guards") {
    objects::strictMode() = false;
    Scope s(engine::gameRikn);
    Env e({"OBJECT=CNT", "CNT:TYPE=INTEGER", "CNT:VALUE=0", "OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=1"});
    e.run("V^SWITCH([CNT^ADD(1)],7)");
    CHECK(e.geti("CNT") == 1);
    CHECK(e.geti("V") == 7);
}
