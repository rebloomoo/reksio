#include <sys/wait.h>
#include <unistd.h>
#include <cstring>
#include <functional>
#include <limits>
#include "objects/behaviour.h"
#include "script/xstring.h"
// edge cases pinned against the dll behaviour noted next to each check
#include <doctest.h>

#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/variable.h"
#include "platform/games.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <cmath>

using namespace bloomoo;
using namespace bloomoo::script;
using objects::Container;
using objects::Variable;

namespace {
struct Env {
    Container c{nullptr, "S", objects::TScene};
    Ctx ctx;
    Env() { ctx.cont = &c; }
    Variable* var(const std::string& n, Value v) {
        auto p = std::make_unique<Variable>(&c, n, v.type);
        p->setRaw(v);
        return static_cast<Variable*>(c.adopt(std::move(p)));
    }
    Value run(const std::string& s) { return runText(s, ctx); }
};
}

TEST_CASE("integer arithmetic wraps like 32 bit x86") {
    Env e;
    e.var("M", Value::ofInt(2147483647));
    CHECK(e.run("[M+1]").i == (int)0x80000000);
    CHECK(e.run("[0-M]").i == -2147483647);
    CHECK(e.run("[M*2]").i == -2);
    e.run("M^INC()");
    CHECK(e.c.getObject("M")->value().i == (int)0x80000000);
}

TEST_CASE("double formatting edge cases (_fcvt, 5 digits)") {
    CHECK(doubleToString(123.456) == "123.45600");
    CHECK(doubleToString(-0.5) == "-0.50000");
    CHECK(doubleToString(0.000004) == "0");
    CHECK(doubleToString(0.000005) == "0.00001");
    CHECK(doubleToString(0.999999) == "1.00000");
    CHECK(doubleToString(-0.0) == "0");
    CHECK(Value::ofDbl(3.0).toStr() == "3.00000");
}

TEST_CASE("double to int conversion rounds half away from zero") {
    CHECK(Value::ofDbl(0.5).toInt() == 1);
    CHECK(Value::ofDbl(-0.5).toInt() == -1);
    CHECK(Value::ofDbl(1.4999).toInt() == 1);
    CHECK(Value::ofDbl(-1.5).toInt() == -2);
}

TEST_CASE("string conversions use atoi/atof and an exact TRUE") {
    CHECK(Value::ofStr("").toInt() == 0);
    CHECK(Value::ofStr("  42x").toInt() == 42);
    CHECK(Value::ofStr("-3.9").toInt() == -3);
    CHECK(Value::ofStr("tRuE").toBool());
    CHECK(!Value::ofStr("TRUE ").toBool());
    CHECK(Value::ofStr("1").toBool() == false);
    CHECK(Value::ofStr("2.5e1").toDbl() == 25.0);
}

TEST_CASE("polish letters follow CXString::Upper/Lower") {
    CHECK(upper("\xb9\xe6\xea\xb3\xf1\xf3\x9c\x9f\xbf") == "\xa5\xc6\xca\xa3\xd1\xd3\x8c\x8f\xaf");
    CHECK(lower("\xa5\xc6\xca\xa3\xd1\xd3\x8c\x8f\xaf") == "\xb9\xe6\xea\xb3\xf1\xf3\x9c\x9f\xbf");
    CHECK(upper("\xe4\xfc") == "\xe4\xfc");  // other high bytes untouched
    CHECK(Value::ofStr("\xb3\xf3\x64\xbf").equals(Value::ofStr("\xa3\xd3\x44\xaf")));
}

TEST_CASE("string comparisons are byte wise for compare, case blind for equals") {
    CHECK(Value::ofStr("a").compare(Value::ofStr("B")) > 0);
    CHECK(Value::ofStr("\xb9").compare(Value::ofStr("a")) > 0);  // unsigned bytes
    CHECK(Value::ofStr("ABC").equals(Value::ofStr("abc")));
}

TEST_CASE("string calculate: invalid op gives empty, - * @ % keep the left side") {
    CHECK(Value::ofStr("X").calculate(Value::ofInt(1), 9).s == "");
    CHECK(Value::ofStr("X").calculate(Value::ofInt(1), OpMul).s == "X");
    CHECK(Value::ofStr("X").calculate(Value::ofStr("Y"), OpAdd).s == "XY");
}

TEST_CASE("double modulo truncates both sides first") {
    CHECK(Value::ofDbl(7.9).calculate(Value::ofDbl(2.9), OpMod).d == 1.0);
    CHECK(Value::ofDbl(-7.9).calculate(Value::ofDbl(2.0), OpMod).d == -1.0);
}

TEST_CASE("bool calculate: + is and, * is or") {
    CHECK(!Value::ofBool(true).calculate(Value::ofBool(false), OpAdd).b);
    CHECK(Value::ofBool(true).calculate(Value::ofBool(false), OpMul).b);
    CHECK(Value::ofBool(true).calculate(Value::ofBool(false), OpSub).b);
}

TEST_CASE("string GET forms") {
    Env e;
    e.var("S", Value::ofStr("HELLO"));
    CHECK(e.run("S^GET()").s == "HELLO");
    CHECK(e.run("S^GET(1)").s == "E");
    CHECK(e.run("S^GET(1,-1)").s == "ELLO");
    CHECK(e.run("S^GET(3,10)").s == "LO");
    CHECK(e.run("S^FIND(\"L\",3)").i == 3);
    CHECK(e.run("S^FIND(\"Z\")").i == -1);
}

TEST_CASE("CUT with zero or overlong length keeps the tail") {
    Env e;
    auto* s = e.var("S", Value::ofStr("ABCDEF"));
    e.run("S^CUT(2,0)");
    CHECK(s->value().s == "CDEF");
    e.run("S^CUT(1,99)");
    CHECK(s->value().s == "DEF");
}

TEST_CASE("REPLACEAT past the end leaves the string, REPLACE swaps every match") {
    Env e;
    auto* s = e.var("S", Value::ofStr("AB"));
    e.run("S^REPLACEAT(5,\"X\")");
    CHECK(s->value().s == "AB");
    e.run("S^REPLACEAT(1,\"XYZ\")");
    CHECK(s->value().s == "AXYZ");
    e.run("S^REPLACE(\"Z\",\"ZZ\")");
    CHECK(s->value().s == "AXYZZ");
}

TEST_CASE("ABS, AND, NOT write their result into the variable") {
    Env e;
    auto* i = e.var("I", Value::ofInt(5));
    CHECK(e.run("I^ABS(-9)").i == 9);
    CHECK(i->value().i == 9);
    e.run("I^AND(12)");
    CHECK(i->value().i == 8);
    e.run("I^NOT()");
    CHECK(i->value().i == ~8);
    auto* s = e.var("T", Value::ofStr("ABC"));
    e.run("T^NOT()");
    CHECK(s->value().s == "CBA");
}

TEST_CASE("SINUS/COSINUS use float degrees") {
    Env e;
    auto* d = e.var("D", Value::ofDbl(0));
    e.run("D^SINUS(30)");
    CHECK(d->value().d == (double)(float)0.5);
    e.run("D^COSINUS(90)");
    CHECK(std::fabs(d->value().d) < 1e-6);
}

TEST_CASE("odd argument counts") {
    Env e;
    auto* i = e.var("I", Value::ofInt(5));
    e.run("I^SET()");  // nothing to set
    CHECK(i->value().i == 5);
    e.run("I^ADD()");
    CHECK(i->value().i == 5);
    // empty pieces between commas are skipped, so this is CLAMP(1,3)
    e.run("I^CLAMP(1,,3)");
    CHECK(i->value().i == 3);
}

TEST_CASE("unknown methods and objects are silent") {
    Env e;
    CHECK(e.run("NOPE^SET(1)").isNull());
    e.var("I", Value::ofInt(1));
    CHECK(e.run("I^NOSUCHMETHOD()").isNull());
}

TEST_CASE("a statement without ';' at the end of a code block is ignored") {
    Env e;
    auto* i = e.var("I", Value::ofInt(0));
    auto b = std::make_unique<objects::Behaviour>(&e.c, "B", "{I^INC();I^INC()}");
    b->init();
    b->run(nullptr, nullptr, false);
    CHECK(i->value().i == 1);
}

TEST_CASE("@IF with both && and || splits on && and stops on true") {
    Env e;
    auto* hit = e.var("HIT", Value::ofInt(0));
    e.var("A", Value::ofInt(1));
    auto y = std::make_unique<objects::Behaviour>(&e.c, "Y", "{HIT^INC();}");
    y->init();
    e.c.adopt(std::move(y));
    // parts: "A'1" and "A'2||A'1"; the first is true and ends the scan as an or
    e.run("@IF(\"A'1&&A'2||A'1\",\"Y\",\"\")");
    CHECK(hit->value().i == 1);
}

// runs fn in a child with strict mode on; true when it aborted (strictCrash)
static bool strictStops(const std::function<void()>& fn) {
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st);
}

TEST_CASE("toString(double) of inf and nan is _fcvt's text (0x100fe500, msvcr80 $I10_OUTPUT, __fptostr)") {
    const double inf = std::numeric_limits<double>::infinity();
    auto bits = [](uint64_t u) { double d; std::memcpy(&d, &u, 8); return d; };
    CHECK(script::doubleToString(inf) == "1.#INF0");
    CHECK(script::doubleToString(-inf) == "-1.#INF0");
    CHECK(script::doubleToString(bits(0x7ff8000000000000ull)) == "1.#QNAN");
    // the x87's default nan
    CHECK(script::doubleToString(bits(0xfff8000000000000ull)) == "1.#IND0");
    CHECK(script::doubleToString(bits(0xfff8000000000001ull)) == "1.#QNAN");
    // a signalling one is quieted by the fld
    CHECK(script::doubleToString(bits(0xfff0000000000001ull)) == "1.#QNAN");
    CHECK(script::doubleToString(1.5) == "1.50000");
}

TEST_CASE("a BOOL through Integer::getValue is the whole dword, the byte survives (0x100684d0, 0x100684b0)") {
    Env e;
    auto* b = e.var("B", Value::ofBool(true));
    b->setDefault(Value::ofBool(true));
    CHECK(b->readInt() == 0x101);
    // not 0x1009b050: ~0x101 written back over value, default and padding
    CHECK(e.run("B^NOT()").i == (int)0xfffffefeu);
    CHECK(b->readInt() == (int)0xfffffefeu);
    CHECK(b->value().b == 0xfe);
    // convert 0x10045d00 and toString(bool) 0x100fe450 test against 1, swap 0x10045e30 against 0
    CHECK(b->value().toInt() == 0);
    CHECK(b->value().toDbl() == 0.0);
    CHECK(b->value().toStr() == "FALSE");
    CHECK(b->value().calculate(Value::ofBool(false), script::OpSub).b == 0xfe);
    CHECK(b->value().compare(Value::ofBool(true)) == -1);
    CHECK(e.run("B^AND(511)").i == 0xfe);
    CHECK(b->def_.b == 0);
    b->writeInt(0x34);
    b->writeDbl(1.0);
    CHECK(b->readDbl() == 1.0);
}

TEST_CASE("string methods past the text: padding is real, foreign reads and overruns stop in strict mode") {
    Env e;
    auto* s = e.var("S", Value::ofStr("ABC"));
    // Mid pads: +4 is the count, the text ends at the NUL
    auto g = e.run("S^GET(1,10)");
    CHECK(g.s == "BC");
    CHECK(g.padLen == 8);
    // Left pads inside the capacity of 0x20. Right(2) in place goes behind the NUL, not seen
    e.run("S^SUB(5,-3)");
    CHECK(s->value().s == "ABC");
    CHECK(e.run("S^LENGTH()").i == 6);
    s->set(Value::ofStr("ABC"));
    CHECK(e.run("S^LENGTH()").i == 3);
    // count 0 reads nothing, whatever the start
    CHECK(e.run("S^GET(99,0)").s == "");
    // an empty needle comes back at its start unread
    CHECK(e.run("S^FIND(\"\",99)").i == 99);
    CHECK(e.run("S^FIND(\"\",-3)").i == -3);
    // a padded sum that grows is strcpy then strcat, and the text is seen
    const auto x = script::xConcat(script::XStr{"AB", 5, 0x20}, script::xOf(std::string(40, 'C')));
    CHECK(x.text == "AB" + std::string(40, 'C'));
    CHECK(x.len == 45);
    CHECK(x.cap == 45 + 0x20);
    const auto y = script::xConcat(script::XStr{"AB", 5, 0x20}, script::xOf(std::string("CD")));
    CHECK(y.text == "AB");
    CHECK(y.len == 7);
    // the guards
    CHECK(e.run("S^FIND(\"A\",99)").i == -1);
    CHECK(strictStops([&] { e.run("S^FIND(\"A\",99)"); }));
    CHECK(strictStops([&] { e.run("S^GET(-1,2)"); }));
    CHECK(strictStops([&] { e.run("S^GET(2,-1000)"); }));
    CHECK(strictStops([&] { e.run("S^GET(1,40)"); }));
    // past the NUL inside the 0x20 block the read goes on (xright, test_xright.cpp); from the block's end it stops
    CHECK(strictStops([&] { e.run("S^GET(40)"); }));
    CHECK(strictStops([&] { e.run("S^SUB(-1,1)"); }));
    CHECK(strictStops([&] { e.run("S^SUB(1,40)"); }));
    CHECK(strictStops([&] { e.run("S^CUT(40,1)"); }));
    CHECK(strictStops([&] { e.run("S^CUT(-1,1)"); }));
    CHECK(strictStops([&] { e.run("S^REPLACEAT(-1,\"X\")"); }));
    CHECK(strictStops([&] { e.run("S^INSERTAT(40,\"X\")"); }));
    CHECK(strictStops([&] { e.run("S^ISUPPERLETTER(40)"); }));
    CHECK_FALSE(strictStops([&] { e.run("S^GET(1,10)"); }));
    CHECK_FALSE(strictStops([&] { e.run("S^FIND(\"\",99)"); }));
    CHECK_FALSE(strictStops([&] { e.run("S^CUT(1,99)"); }));
    // a long string's capacity: the stay in the block is by the capacity, which only moves up
    s->set(Value::ofStr(std::string(40, 'A')));
    s->set(Value::ofStr("B"));
    CHECK(e.run("S^GET(0,50)").padLen == 49);
    CHECK(strictStops([&] { e.run("S^GET(0,72)"); }));
}

TEST_CASE("second reading: += per game, REPLACE on a padded string, stored length outside the text, fld of a signalling nan") {
    Env e;
    auto* s = e.var("S", Value::ofStr("ABC"));
    // RiKN 0x100fc8e0 puts it at +4, behind the NUL. RiKWA 0x100fd130 is strcat
    const platform::Game& was = platform::currentGame();
    const script::XStr pad{"AB", 5, 0x20};
    platform::setCurrentGame(*platform::findGame("rikn"));
    CHECK(script::xConcat(pad, script::xOf(std::string("CD"))).text == "AB");
    platform::setCurrentGame(*platform::findGame("rikwa"));
    const auto w = script::xConcat(pad, script::xOf(std::string("CD")));
    CHECK(w.text == "ABCD");
    CHECK(w.len == 7);
    CHECK(w.cap == 0x20);
    const auto w2 = script::xConcat(script::XStr{"AB", 5, 0x20}, script::xOf(std::string(40, 'C')));
    CHECK(w2.cap == 45 + 0x20);
    platform::setCurrentGame(was);
    // operator+ 0x100fdc10 from CMC_String::calculate 0x1008fb90: this, then the argument
    s->set(Value::ofStr("ABC"));
    CHECK(s->value().calculate(Value::ofStr("X"), script::OpAdd).s == "ABCX");
    // replace walks +4: the padding NULs go into the result as stored length
    const auto r = script::xReplace(pad, script::xOf(std::string("B")), script::xOf(std::string("YY")));
    CHECK(r.text == "AYY");
    CHECK(r.len == 6);
    // capacity of the result: chars double it at cap - 2, a string goes to sum + 0x20
    const auto c = script::xReplace(script::xOf(std::string(31, 'A')), script::xOf(std::string("B")), script::xOf(std::string()));
    CHECK(c.len == 31);
    CHECK(c.cap == 0x40);
    s->set(Value::ofStr("ABC"));
    e.run("S^SUB(5,-3)");
    CHECK(e.run("S^LENGTH()").i == 6);
    e.run("S^REPLACE(\"A\",\"Z\")");
    CHECK(s->value().s == "ZBC");
    CHECK(e.run("S^LENGTH()").i == 6);
    // past the terminator inside the block it goes on (xright); an empty from there never ends in the dll
    CHECK_FALSE(strictStops([&] { e.run("S^REPLACE(\"A\",\"Z\")"); }));
    CHECK(strictStops([&] { e.run("S^REPLACE(\"\",\"Z\")"); }));
    s->set(Value::ofStr("ABC"));
    CHECK_FALSE(strictStops([&] { e.run("S^REPLACE(\"\",\"Z\")"); }));
    e.run("S^REPLACE(\"\",\"Z\")");
    CHECK(s->value().s == "ABC");
    // GET(i) is one long by operator=(char), Mid's +4 is the count, wherever they read
    s->set(Value::ofStr("ABC"));
    CHECK(script::xOf(e.run("S^GET(9)")).len == 1);
    const auto m = script::xMid(script::xOf(std::string("ABC")), 5, 7);
    CHECK(m.len == 2);
    CHECK(m.text == "");
    // setValue and getValue through fld
    auto* d = e.var("D", Value::ofDbl(0.0));
    const uint64_t snan = 0x7ff0000000000001ull;
    double x;
    std::memcpy(&x, &snan, 8);
    d->writeDbl(x);
    double y = d->readDbl();
    uint64_t u;
    std::memcpy(&u, &y, 8);
    CHECK(u == 0x7ff8000000000001ull);
    // atoi 0x7814c40f holds at the limits, atof takes no hex, no inf or nan, and takes a D exponent
    CHECK(script::toNumber("3000000000") == 2147483647);
    CHECK(script::toNumber("-3000000000") == -2147483647 - 1);
    CHECK(script::toNumber(" 12x") == 12);
    CHECK(script::toDouble("0x10") == 0.0);
    CHECK(script::toDouble("inf") == 0.0);
    CHECK(script::toDouble("nan") == 0.0);
    CHECK(script::toDouble("1d2") == 100.0);
    CHECK(script::toDouble(" -1.5E1z") == -15.0);
    CHECK(script::toDouble("1+5") == 1.0);
    CHECK(script::toDouble("1e") == 1.0);
    // a variable clones: the value, default 0, a STRING's default is the value
    auto* i = e.var("I", Value::ofInt(7));
    i->setDefault(Value::ofInt(9));
    e.run("I^CLONE(1)");
    auto* ic = dynamic_cast<Variable*>(e.c.getObject("I_1"));
    REQUIRE(ic);
    CHECK(ic->value().i == 7);
    CHECK(ic->def_.i == 0);
    auto* st = e.var("T", Value::ofStr("Q"));
    st->setDefault(Value::ofStr("R"));
    e.run("T^CLONE(1)");
    auto* tc = dynamic_cast<Variable*>(e.c.getObject("T_1"));
    REQUIRE(tc);
    CHECK(tc->value().s == "Q");
    CHECK(tc->def_.s == "Q");
}
