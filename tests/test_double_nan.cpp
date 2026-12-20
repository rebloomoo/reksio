// CMC_Double's NaN tests per game and CMC_Bool::restore's default byte. rikn / rikwa test C3 and C2 after FCOMP (a NaN
// is unequal), riwc / ric / riu / risp C3 alone (a NaN is equal): setValue rikn 0x10052f10, rikwa 0x10053390, riwc
// 0x10067800, ric 0x100625d0, riu 0x10048c90, risp 0x1002fbd0; convert rikn 0x10052db0, rikwa 0x10053230, riwc
// 0x100674c0, ric 0x100622e0, riu 0x10048970, risp 0x1002f820; swap rikn 0x10053560, rikwa 0x100539e0, riwc 0x10067680,
// ric 0x10062490, riu 0x10048b20, risp 0x1002fa70. CMC_Bool::restore rikn 0x100461e0, rikwa 0x10046630, riwc 0x1007de70,
// ric 0x10078e10, riu 0x100414b0
#include <doctest.h>

#include <cmath>
#include <cstdint>
#include <cstring>

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/structure.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;
using objects::Variable;
using script::Value;
using script::VType;

namespace {
struct AsGame {
    const engine::GameProfile* was;
    explicit AsGame(const engine::GameProfile& g) : was(engine::swapGame(&g)) {}
    ~AsGame() { engine::swapGame(was); }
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
    Variable& var(const std::string& n) { return *dynamic_cast<Variable*>(scene.getObject(n)); }
    void call(const std::string& n, const std::string& m, script::Args a) { scene.getObject(n)->call(ctx, m, a); }
    int intOf(const std::string& n) { return var(n).value().i; }
};

std::vector<std::string> doubleScene() {
    return {"OBJECT=D", "D:TYPE=DOUBLE", "D:VALUE=1", "D:ONBRUTALCHANGED=B", "D:ONCHANGED=C", "OBJECT=NB",
            "NB:TYPE=INTEGER", "NB:VALUE=0", "OBJECT=NC", "NC:TYPE=INTEGER", "NC:VALUE=0", "OBJECT=B",
            "B:TYPE=BEHAVIOUR", "B:CODE={NB^INC();}", "OBJECT=C", "C:TYPE=BEHAVIOUR", "C:CODE={NC^INC();}",
            "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=7"};
}

uint64_t bitsOf(double d) {
    uint64_t u;
    std::memcpy(&u, &d, 8);
    return u;
}
double ofBits(uint64_t u) {
    double d;
    std::memcpy(&d, &u, 8);
    return d;
}

const engine::GameProfile* const kNanUnequal[] = {&engine::gameRikn, &engine::gameRikwa};
const engine::GameProfile* nanEqual(int i) {
    switch (i) {
    case 0: return &engine::gameRiwc;
    case 1: return &engine::ricRow();
    case 2: return &engine::riuRow();
    default: return &engine::rispRow();
    }
}
}

TEST_CASE("CMC_Double::convert to BOOL: a NaN is TRUE in rikn 0x10052db0 / rikwa 0x10053230, FALSE in the C3 games") {
    const Value nan = Value::ofDbl(std::nan(""));
    for (const engine::GameProfile* g : kNanUnequal) {
        AsGame as(*g);
        CHECK_FALSE(g->doubleC3Only);
        CHECK(nan.convert(VType::Bool).b);
        CHECK_FALSE(Value::ofDbl(0.0).convert(VType::Bool).b);
        CHECK(Value::ofDbl(-2.5).convert(VType::Bool).b);
    }
    // riwc 0x100674c0, ric 0x100622e0, riu 0x10048970, risp 0x1002f820: FCOMP 0.0, TEST AH,0x40 (C3) gives FALSE
    for (int i = 0; i < 4; i++) {
        AsGame as(*nanEqual(i));
        CHECK(engine::game().doubleC3Only);
        CHECK_FALSE(nan.convert(VType::Bool).b);
        CHECK_FALSE(Value::ofDbl(0.0).convert(VType::Bool).b);
        CHECK_FALSE(Value::ofDbl(-0.0).convert(VType::Bool).b);
        CHECK(Value::ofDbl(-2.5).convert(VType::Bool).b);
    }
}

TEST_CASE("CMC_Double::setValue: onChange(isnan) and fld quieting in rikn / rikwa, onChange(0) and raw bits in the rest") {
    const double snan = ofBits(0x7ff0000000000001ull);
    for (const engine::GameProfile* g : kNanUnequal) {
        AsGame as(*g);
        Env e(doubleScene());
        // rikn 0x10052f10 / rikwa 0x10053390: fld / fst quiets it, FUCOMPP of x with itself: unordered pushes 1
        e.var("D").writeDbl(snan);
        CHECK(bitsOf(e.var("D").value().d) == 0x7ff8000000000001ull);
        CHECK(e.intOf("NB") == 1);
        CHECK(e.intOf("NC") == 1);
        e.var("D").writeDbl(3.0);
        CHECK(e.intOf("NC") == 1);
    }
    for (int i = 0; i < 4; i++) {
        AsGame as(*nanEqual(i));
        Env e(doubleScene());
        // riwc 0x10067800 / ric 0x100625d0 / riu 0x10048c90 / risp 0x1002fbd0: the two dwords moved as they are, then
        // always onChange(0): ONBRUTALCHANGED, no ONCHANGED
        e.var("D").writeDbl(snan);
        CHECK(bitsOf(e.var("D").value().d) == 0x7ff0000000000001ull);
        CHECK(e.intOf("NB") == 1);
        CHECK(e.intOf("NC") == 0);
        e.var("D").writeDbl(3.0);
        CHECK(e.intOf("NB") == 2);
        CHECK(e.intOf("NC") == 0);
    }
}

TEST_CASE("CMC_Double::swap: one onChange; a NaN unequal in rikn / rikwa, equal in riwc / ric / riu / risp") {
    const double nan = std::nan("");
    for (const engine::GameProfile* g : kNanUnequal) {
        AsGame as(*g);
        Env e(doubleScene());
        // rikn 0x10053560: equal takes the second
        e.var("D").setRaw(Value::ofDbl(1.0));
        e.call("D", "SWITCH", {Value::ofDbl(1.0), Value::ofDbl(5.0)});
        CHECK(e.var("D").value().d == 5.0);
        CHECK(e.intOf("NB") == 1);
        CHECK(e.intOf("NC") == 1);
        // a NaN first parameter is unequal (JP): kept, and new != old is a change
        e.call("D", "SWITCH", {Value::ofDbl(nan), Value::ofDbl(7.0)});
        CHECK(std::isnan(e.var("D").value().d));
        CHECK(e.intOf("NC") == 2);
        // a NaN value: 3 is unequal, taken, a change
        e.call("D", "SWITCH", {Value::ofDbl(3.0), Value::ofDbl(4.0)});
        CHECK(e.var("D").value().d == 3.0);
        CHECK(e.intOf("NC") == 3);
    }
    for (int i = 0; i < 4; i++) {
        AsGame as(*nanEqual(i));
        Env e(doubleScene());
        // riwc 0x10067680 / ric 0x10062490 / riu 0x10048b20 / risp 0x1002fa70: equal takes the second, one onChange(1)
        e.var("D").setRaw(Value::ofDbl(1.0));
        e.call("D", "SWITCH", {Value::ofDbl(1.0), Value::ofDbl(5.0)});
        CHECK(e.var("D").value().d == 5.0);
        CHECK(e.intOf("NB") == 1);
        CHECK(e.intOf("NC") == 1);
        // the same value back: onChange(0) once
        e.call("D", "SWITCH", {Value::ofDbl(2.0), Value::ofDbl(5.0)});
        CHECK(e.var("D").value().d == 2.0);
        CHECK(e.intOf("NB") == 2);
        CHECK(e.intOf("NC") == 2);
        e.call("D", "SWITCH", {Value::ofDbl(2.0), Value::ofDbl(2.0)});
        CHECK(e.intOf("NB") == 3);
        CHECK(e.intOf("NC") == 2);
        // a NaN first parameter sets C3: the second taken
        e.call("D", "SWITCH", {Value::ofDbl(nan), Value::ofDbl(7.0)});
        CHECK(e.var("D").value().d == 7.0);
        CHECK(e.intOf("NC") == 3);
        // a NaN taken: old FCOMP new unordered, onChange(0)
        e.call("D", "SWITCH", {Value::ofDbl(7.0), Value::ofDbl(nan)});
        CHECK(std::isnan(e.var("D").value().d));
        CHECK(e.intOf("NB") == 5);
        CHECK(e.intOf("NC") == 3);
        // a NaN value: 3 FCOMP NaN sets C3, the second taken, and no change
        e.call("D", "SWITCH", {Value::ofDbl(3.0), Value::ofDbl(4.0)});
        CHECK(e.var("D").value().d == 4.0);
        CHECK(e.intOf("NB") == 6);
        CHECK(e.intOf("NC") == 3);
    }
}

TEST_CASE("CMC_Double::swap: getValue reads a variable parameter's +0x50 raw, whatever its type") {
    for (int i = 0; i < 6; i++) {
        AsGame as(i < 2 ? *kNanUnequal[i] : *nanEqual(i - 2));
        Env e(doubleScene());
        Value p = e.var("I").value();
        p.var = &e.var("I");
        // INTEGER 7 (+0x50) and its default (+0x54): the double of those bits
        const uint64_t raw = 7u | (uint64_t)(uint32_t)e.var("I").def_.i << 32;
        e.call("D", "SWITCH", {p, Value::ofDbl(5.0)});
        CHECK(bitsOf(e.var("D").value().d) == raw);
    }
}

namespace {
void put32(std::string& d, uint32_t v) {
    for (int i = 0; i < 4; i++) d.push_back((char)(v >> (8 * i)));
}
}

TEST_CASE("CMC_Bool::restore riwc 0x1007de70: >> int over +0x50 sets the default byte +0x51 too") {
    for (int i = 0; i < 5; i++) {
        AsGame as(i < 2 ? *kNanUnequal[i] : *nanEqual(i - 2));
        objects::Structure s(nullptr, "S", "B<BOOL>,N<INTEGER>");
        REQUIRE(s.fields.size() == 2);
        Variable& b = *s.fields[0].var;
        b.toIni = true;
        b.setDefault(Value::ofBool(true));
        // CMC_Structure::restore 0x100ad340: each field's restore (vt 0xd4), the value alone. a dword 1: value TRUE,
        // the default byte 0
        std::string d;
        put32(d, 1);
        put32(d, 9);
        size_t off = 0;
        s.restore(d, off);
        CHECK(off == 8);
        CHECK(b.value().b == 1);
        CHECK(b.def_.b == 0);
        CHECK(s.fields[1].var->value().i == 9);
        // RESETINI 0x10056b70: +0x51 into +0x50, now FALSE
        s.resetIniFields();
        CHECK(b.value().b == 0);
        // a dword 0x00000100: value 0, default 1
        std::string d2;
        put32(d2, 0x100);
        put32(d2, 4);
        off = 0;
        s.restore(d2, off);
        CHECK(b.value().b == 0);
        CHECK(b.def_.b == 1);
        s.resetIniFields();
        CHECK(b.value().b == 1);
    }
}
