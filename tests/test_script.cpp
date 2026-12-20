#include <doctest.h>

#include "engine/random.h"
#include "formats/textcoder.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace bloomoo;
using namespace bloomoo::script;
using objects::Container;
using objects::Variable;

static Variable* addVar(Container& c, const std::string& n, Value v) {
    auto p = std::make_unique<Variable>(&c, n, v.type);
    p->setRaw(v);
    return static_cast<Variable*>(c.adopt(std::move(p)));
}

static objects::Behaviour* addBeh(Container& c, const std::string& n, const std::string& code) {
    auto b = std::make_unique<objects::Behaviour>(&c, n, code);
    b->init();
    return static_cast<objects::Behaviour*>(c.adopt(std::move(b)));
}

static Value eval(Container& c, const std::string& line) {
    Ctx ctx;
    ctx.cont = &c;
    return runText(line, ctx);
}

TEST_CASE("cnv loader") {
    std::vector<std::string> lines = {
        "#comment",
        "OBJECT=FOO",
        "FOO:TYPE=INTEGER",
        "FOO:VALUE=12",
        "FOO:ONCHANGED^3={BAR^SET(1);}",
        "OBJECT=BAR",
        "BAR:TYPE=BOOL",
        "FOO:VALUE=99",
        "OBJECT=FOO",
        "GHOST:TYPE=STRING",
        "BAR:EMPTY",
        "BAR:EMPTY",
        "!stop",
        "BAR:AFTER=1",
    };
    auto f = parseCnvLines(lines);
    REQUIRE(f.elements.size() == 2);
    auto* foo = f.find("FOO");
    REQUIRE(foo);
    CHECK(foo->type() == "INTEGER");
    CHECK(foo->getInt("VALUE") == 12);  // first property wins
    CHECK(foo->get("ONCHANGED^3") == "{BAR^SET(1);}");
    auto* bar = f.find("BAR");
    CHECK(bar->props.size() == 2);  // TYPE + one EMPTY, AFTER is past '!'
    CHECK(!bar->has("AFTER"));
}

TEST_CASE("cnv values keep ':' and '=' joined with spaces") {
    auto f = parseCnvLines({"OBJECT=X", "X:CREATIONTIME=2004-01-26 11:45:35"});
    CHECK(f.find("X")->get("CREATIONTIME") == "2004-01-26 11 45 35");
}

TEST_CASE("getPropertyPointValue / getPointValue: (0, 0) without it, toNumber of the first two items") {
    // CMElement::getPropertyPointValue N 0x100da040, CMProperty::getPointValue N 0x100dc0c0
    auto f = parseCnvLines({"OBJECT=X", "X:POS=12,34,56", "X:BAD=7a 9", "X:ONE=5,9"});
    auto* x = f.find("X");
    CHECK(x->getPoint("POS") == std::pair<int, int>{12, 34});
    CHECK(x->getPoint("BAD") == std::pair<int, int>{7, 9});
    CHECK(x->getPoint("ONE") == std::pair<int, int>{5, 9});
    CHECK(x->getPoint("NONE") == std::pair<int, int>{0, 0});
}

#ifdef BLOOMOO_GAME_DIR
TEST_CASE("every cnv/class/def in the game parses") {
    namespace fs = std::filesystem;
    int n = 0, objs = 0;
    for (auto& e : fs::recursive_directory_iterator(BLOOMOO_GAME_DIR)) {
        auto ext = e.path().extension().string();
        for (auto& ch : ext) ch = (char)tolower(ch);
        if (ext != ".cnv" && ext != ".class" && ext != ".def") continue;
        std::ifstream in(e.path(), std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        auto f = parseCnv(ss.str());
        objs += (int)f.elements.size();
        for (auto& el : f.elements) CHECK_MESSAGE(!el->type().empty(), el->name);
        n++;
    }
    CHECK(n == 48);
    CHECK(objs > 7000);
}
#endif

TEST_CASE("code splitting strips spaces and drops an unterminated tail") {
    auto v = splitCode("A^B( 1 , 2 ); @IF(\"x y\",\"_\",\"1\",\"{C^D();E^F();}\",\"\");TAIL^X()");
    REQUIRE(v.size() == 2);
    CHECK(v[0] == "A^B(1,2)");
    CHECK(v[1] == "@IF(\"xy\",\"_\",\"1\",\"{C^D();E^F();}\",\"\")");
}

TEST_CASE("fillParams") {
    std::vector<std::string> p = {"ONE", "TWO"};
    CHECK(fillParams("X^SET($1)", &p) == "X^SET(ONE)");
    CHECK(fillParams("[$2+$3]", &p) == "[TWO+$3]");
    CHECK(fillParams("$1", nullptr) == "$1");
}

TEST_CASE("entry parsing") {
    auto e = parseEntry("OBJ^METHOD(1,\"a\",[X+1])", nullptr);
    CHECK(e.kind == Entry::Call);
    CHECK(e.target == "OBJ");
    CHECK(e.method == "METHOD");
    REQUIRE(e.args.size() == 3);
    CHECK(e.args[2].kind == Arg::Expr);
    auto b = parseEntry("@IF(\"A\",\"_\",\"1\",\"B\",\"\")", nullptr);
    CHECK(b.kind == Entry::Builtin);
    CHECK(b.target == "IF");
    CHECK(b.args.size() == 5);
    auto d = parseEntry("*[\"ANN\"+I]^PLAY(\"X\")", nullptr);
    CHECK(d.kind == Entry::Deref);
    CHECK(d.target == "[\"ANN\"+I]");
    CHECK(d.method == "PLAY");
    auto s = parseEntry("*S1^SHOW()", nullptr);
    CHECK(s.kind == Entry::Deref);
    CHECK(s.target == "S1");
    CHECK(s.method == "SHOW");
}

TEST_CASE("literals resolve like CMC_Variable::resolve") {
    CHECK(resolveLiteral("12").type == VType::Int);
    CHECK(resolveLiteral("-7").i == -7);
    CHECK(resolveLiteral("1.5").type == VType::Dbl);
    CHECK(resolveLiteral("0.25").d == 0.25);
    CHECK(resolveLiteral("012").type == VType::Str);  // leading zero not followed by '.'
    CHECK(resolveLiteral("TRUE").b);
    CHECK(resolveLiteral("\"abc\"").s == "abc");
    CHECK(resolveLiteral("NULL").s == "NULL");
}

TEST_CASE("double formatting follows _fcvt with 5 digits") {
    CHECK(doubleToString(1.5) == "1.50000");
    CHECK(doubleToString(0.25) == "0.25000");
    CHECK(doubleToString(0.001) == "0.00100");
    CHECK(doubleToString(-2.0) == "-2.00000");
    CHECK(doubleToString(0.0) == "0");
    CHECK(doubleToString(1e-7) == "0");
}

TEST_CASE("value conversions and arithmetic") {
    CHECK(Value::ofDbl(2.5).toInt() == 3);
    CHECK(Value::ofDbl(-2.5).toInt() == -3);
    CHECK(Value::ofDbl(2.49).toInt() == 2);
    CHECK(Value::ofStr("12abc").toInt() == 12);
    CHECK(Value::ofStr("true").toBool());
    CHECK(Value::ofBool(true).toStr() == "TRUE");
    CHECK(Value::ofInt(7).calculate(Value::ofInt(2), OpDiv).i == 3);
    CHECK(Value::ofInt(-7).calculate(Value::ofInt(2), OpMod).i == -1);
    CHECK(Value::ofStr("A").calculate(Value::ofInt(5), OpAdd).s == "A5");
    CHECK(Value::ofStr("A").calculate(Value::ofInt(5), OpSub).s == "A");
    CHECK(Value::ofStr("abc").equals(Value::ofStr("ABC")));
    CHECK(Value::ofStr("abc").compare(Value::ofStr("abd")) < 0);
}

TEST_CASE("expressions are evaluated left to right without precedence") {
    Container c(nullptr, "S", objects::TScene);
    addVar(c, "X", Value::ofInt(4));
    addVar(c, "SN", Value::ofStr("7"));
    CHECK(eval(c, "[2+3*4]").i == 20);
    CHECK(eval(c, "[X*X-1]").i == 15);
    CHECK(eval(c, "[[X*2]+1]").i == 9);
    CHECK(eval(c, "[17@5]").i == 3);
    CHECK(eval(c, "[17%5]").i == 2);
    CHECK(eval(c, "[\"ANN\"+X]").s == "ANN4");
    CHECK(eval(c, "[SN+1]").s == "71");
    CHECK(eval(c, "[1.5+1]").d == 2.5);
}

TEST_CASE("conditions") {
    Container c(nullptr, "S", objects::TScene);
    addVar(c, "I", Value::ofInt(5));
    addVar(c, "S", Value::ofStr("NULL"));
    Ctx ctx;
    ctx.cont = &c;
    CHECK(conditionValid("I", "_", "5", ctx));
    CHECK(conditionValid("I", "!_", "4", ctx));
    CHECK(conditionValid("I", ">", "-1", ctx));
    CHECK(!conditionValid("I", "<", "5", ctx));
    CHECK(conditionValid("I", "<_", "5", ctx));
    CHECK(conditionValid("I", ">_", "5", ctx));
    CHECK(conditionValid("S", "_", "\"null\"", ctx));
    CHECK(conditionValid("I<20", ctx));
    CHECK(conditionValid("I'5", ctx));
    CHECK(conditionValid("S!'X", ctx));
    CHECK(!conditionValid("I>5", ctx));
}

TEST_CASE("builtins: @IF, @INT locals, @LOOP, @RETURN, @BREAK") {
    Container c(nullptr, "S", objects::TScene);
    auto* hit = addVar(c, "HIT", Value::ofInt(0));
    auto* sum = addVar(c, "SUM", Value::ofInt(0));
    addBeh(c, "YES", "{HIT^SET(1);}");
    addBeh(c, "NO", "{HIT^SET(2);}");
    auto* b = addBeh(c, "B", "{@IF(\"SUM\",\"_\",\"0\",\"YES\",\"NO\");}");
    b->run(nullptr, nullptr, false);
    CHECK(hit->value().i == 1);

    auto* loop = addBeh(c, "L", "{@LOOP(\"{SUM^ADD(_I_);}\",1,4,1);}");
    loop->run(nullptr, nullptr, false);
    CHECK(sum->value().i == 1 + 2 + 3 + 4);
    CHECK(c.getObject("_I_") == nullptr);

    auto* tmp = addBeh(c, "T", "{@INT(\"LOCAL\",3);LOCAL^ADD(2);HIT^SET(LOCAL);}");
    tmp->run(nullptr, nullptr, false);
    CHECK(hit->value().i == 5);
    CHECK(c.getObject("LOCAL") == nullptr);

    addBeh(c, "R", "{@RETURN([HIT+1]);}");
    CHECK(eval(c, "R^RUN()").s == "6");

    auto* brk = addBeh(c, "BRK", "{HIT^SET(10);@BREAK();HIT^SET(11);}");
    CHECK(brk->run(nullptr, nullptr, false));
    CHECK(hit->value().i == 10);
}

TEST_CASE("@IF with && and || strings") {
    Container c(nullptr, "S", objects::TScene);
    auto* hit = addVar(c, "HIT", Value::ofInt(0));
    addVar(c, "A", Value::ofInt(3));
    addBeh(c, "YES", "{HIT^INC();}");
    auto* b = addBeh(c, "B", "{@IF(\"A>1&&A<5\",\"YES\",\"\");@IF(\"A<1||A>2\",\"YES\",\"\");@IF(\"A<1&&A>2\",\"YES\",\"\");}");
    b->run(nullptr, nullptr, false);
    CHECK(hit->value().i == 2);
}

TEST_CASE("behaviour params are textual") {
    Container c(nullptr, "S", objects::TScene);
    auto* x = addVar(c, "X", Value::ofStr(""));
    addBeh(c, "P", "{X^SET([$1+\"_\"+$2]);}");
    eval(c, "P^RUN(\"A\",3)");
    CHECK(x->value().s == "A_3");
    // operator chars inside quotes still split the expression, like the original
    addBeh(c, "Q", "{X^SET([$1+\"-\"+$2]);}");
    eval(c, "Q^RUN(\"A\",3)");
    CHECK(x->value().s == "A3");
}

TEST_CASE("onchanged and onbrutalchanged signals") {
    Container c(nullptr, "S", objects::TScene);
    auto* v = addVar(c, "V", Value::ofInt(0));
    auto* n = addVar(c, "N", Value::ofInt(0));
    auto* bn = addVar(c, "BN", Value::ofInt(0));
    v->addHandler("ONCHANGED^2", addBeh(c, "C2", "{N^SET(2);}"));
    v->addHandler("ONCHANGED", addBeh(c, "CA", "{N^SET(99);}"));
    v->addHandler("ONBRUTALCHANGED", addBeh(c, "BR", "{BN^INC();}"));
    v->set(Value::ofInt(2));
    CHECK(n->value().i == 2);
    v->set(Value::ofInt(2));  // unchanged: only brutal fires
    CHECK(n->value().i == 2);
    CHECK(bn->value().i == 2);
    v->set(Value::ofInt(5));
    CHECK(n->value().i == 99);
}

TEST_CASE("rng ranges follow the patched CXRandom") {
    engine::seedRandom(1234);
    for (int k = 0; k < 2000; k++) {
        int a = engine::random(7);
        CHECK((a >= 0 && a < 7));
        int b = engine::random(10, 5);
        CHECK((b >= 10 && b < 15));
    }
    CHECK(engine::random(0) == 0);
    auto v = engine::randomVector(0, 10, 10, true);
    std::sort(v.begin(), v.end());
    for (int i = 0; i < 10; i++) CHECK(v[i] == i);
    CHECK(engine::randomVector(0, 3, 20000, false).size() == 10000);
    CHECK(engine::randomVector(2, 8, 0, false).size() == 6);
}
