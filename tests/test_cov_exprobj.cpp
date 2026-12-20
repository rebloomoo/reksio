// EXPRESSION: CMC_Expression(container, element) N 0x1005a100
// (conditions, expressions and filters, Difference 11), built from the listings
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <functional>

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/archive.h"
#include "objects/behaviour.h"
#include "objects/condition.h"
#include "objects/container.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace {

bool strictStops(const std::function<void()>& fn) {
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st);
}

struct ExprScene {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::ExpressionObject* e = nullptr;
    explicit ExprScene(const std::string& op, std::vector<std::string> extra = {}) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        std::vector<std::string> l = {"OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=3", "OBJECT=V", "V:TYPE=INTEGER",
                                      "V:VALUE=0", "OBJECT=E", "E:TYPE=EXPRESSION", "E:OPERAND1=A",
                                      "E:OPERATOR=" + op, "E:OPERAND2=2"};
        l.insert(l.end(), extra.begin(), extra.end());
        auto file = std::make_shared<script::CnvFile>(script::parseCnvLines(l));
        eng.initObjects(eng.createObjects(&scene, file));
        e = static_cast<objects::ExpressionObject*>(scene.getObject("E"));
        REQUIRE(e);
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    int v() { return scene.getObject("V")->value().toInt(); }
};

}  // namespace

TEST_CASE("difference 11: CMC_Expression(container, element) N 0x1005a100 is a named variable of OPERAND1 OPERATOR OPERAND2") {
    ExprScene s("ADD");
    CHECK(s.e->type() == objects::TExpression);
    CHECK(s.e->isVariable());
    CHECK(s.e->still);
    CHECK(s.e->opCode == script::OpAdd);
    CHECK(s.e->signalNames() ==
          std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL", "ONCHANGED", "ONBRUTALCHANGED", "ONNETCHANGE"});
    // read as a value: calculate, the operands bound at init
    s.run("V^SET(E)");
    CHECK(s.v() == 5);
    s.run("A^SET(10)");
    s.run("V^SET(E)");
    CHECK(s.v() == 12);
    CHECK(ExprScene("+").e->opCode == script::OpAdd);
    CHECK(ExprScene("SUB").e->opCode == script::OpSub);
    CHECK(ExprScene("-").e->opCode == script::OpSub);
    CHECK(ExprScene("MUL").e->opCode == script::OpMul);
    CHECK(ExprScene("@").e->opCode == script::OpDiv);
    CHECK(ExprScene("DIV").e->opCode == script::OpDiv);
    CHECK(ExprScene("%").e->opCode == script::OpMod);
    CHECK(ExprScene("MOD").e->opCode == script::OpMod);
    ExprScene mul("*");
    mul.run("V^SET(E)");
    CHECK(mul.v() == 6);
}

TEST_CASE("difference 11: resolveOp N 0x10059da0 answers an unknown operator with the CXString's vtable pointer, per game") {
    const std::string was = engine::game().key;
    engine::setGame("rikn");
    CHECK(ExprScene("add").e->opCode == (int)0x101917d0);
    CHECK(ExprScene("PLUS").e->opCode == (int)0x101917d0);
    engine::setGame("rikwa");
    CHECK(ExprScene("add").e->opCode == (int)0x101917d8);
    engine::setGame(was);
}

TEST_CASE("difference 11: CMC_Variable_Runner on a type 0xc receiver: the RET slots, calculate, no 0xc arm") {
    ExprScene s("ADD");
    // vt 0xa0 set, 0xac inc, 0xa4 clear: RETs, the value is still the sum
    s.run("E^SET(9)");
    s.run("E^INC()");
    s.run("E^CLEAR()");
    s.run("E^SWITCH(1,2)");
    s.run("E^RESETINI()");
    s.run("V^SET(E)");
    CHECK(s.v() == 5);
    // add: calculate(arg, 1) of the result, returned, not kept
    CHECK(s.run("E^ADD(4)").toInt() == 9);
    s.run("V^SET(E)");
    CHECK(s.v() == 5);
    CHECK(s.run("E^GET()").toInt() == 5);
    CHECK(s.run("E^ISUPPERLETTER(0)").b == false);
    CHECK(s.run("E^LOWER()").isNull());
    CHECK(s.run("E^LENGTH()").isNull());
    // the CMC_Integer / CMC_Double arms read and overwrite +0x50, the result pointer
    CHECK(strictStops([] { ExprScene("ADD").run("E^ABS(1)"); }));
    CHECK(strictStops([] { ExprScene("ADD").run("E^SINUS(1)"); }));
    CHECK(strictStops([] { ExprScene("ADD").run("E^ADD()"); }));
}

TEST_CASE("difference 11: the EXPRESSION's serialize is CMC_Variable's N 0x1009a7a0: the TOINI and NETNOTIFY bytes") {
    ExprScene s("ADD", {"E:NETNOTIFY=TRUE"});
    CHECK(!s.e->toIni);
    CHECK(s.e->netNotify);
    objects::XArchive ar;
    s.e->archive(ar);
    objects::XArchive want;
    want.putString("E");
    want.putInt(0);
    want.putBool(0);
    want.putBool(1);
    CHECK(ar.data == want.data);
}
