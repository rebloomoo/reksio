// script interpreter provenance: each case pins a branch of the decompile that the rewrite
// used to get wrong
#include <doctest.h>

#include "engine/engine.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/structure.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;

namespace {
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
    script::Value with(const std::vector<std::string>& params, const std::string& s) {
        script::Ctx c = ctx;
        c.params = &params;
        return script::runText(s, c);
    }
    int i(const std::string& n) { return scene.getObject(n)->value().i; }
    std::string s(const std::string& n) { return scene.getObject(n)->value().s; }
};
}

TEST_CASE("entry ctor 0x1000331e: any name starting with THIS is THIS, the method from index 5") {
    Env e({"OBJECT=THISX", "THISX:TYPE=INTEGER", "OBJECT=V", "V:TYPE=INTEGER"});
    e.ctx.self = e.scene.getObject("V");
    e.run("THISX^SET(5)");  // THIS with method "^SET": nothing answers it
    CHECK(e.i("THISX") == 0);
    CHECK(e.i("V") == 0);
    e.run("THIS^SET(4)");
    CHECK(e.i("V") == 4);
}

TEST_CASE("entry ctor 0x1000331e: inline code with $n clears +0xa2, so run 0x100011c7 setParams it") {
    Env e({"OBJECT=V", "V:TYPE=INTEGER", "OBJECT=OUTER", "OUTER:TYPE=BEHAVIOUR",
           "OUTER:CODE={@RETURN({V^SET($1);});}"});
    std::string name = e.run("OUTER^RUN(7)").toStr();
    REQUIRE(name.rfind("temp_", 0) == 0);
    auto* t = dynamic_cast<objects::Behaviour*>(e.scene.getObject(name));
    REQUIRE(t);
    t->run(nullptr, nullptr, false);
    CHECK(e.i("V") == 7);
}

TEST_CASE("entry run 0x100011c7: \"[...$...]\" makes an expression that is never calculated, the text is the value") {
    Env e({});
    auto v = e.with({"5"}, "[$1+1]");
    CHECK(v.type == script::VType::Str);
    CHECK(v.s == "[$1+1]");
}

TEST_CASE("CMC_Expression 0x1005a420/0x100034d6: operands run without parameters") {
    Env e({});
    std::vector<std::string> p{"2"};
    script::Ctx c = e.ctx;
    c.params = &p;
    auto v = script::evalExpression("$1+1", c);
    CHECK(v.s == "$11");
}

TEST_CASE("entry ctor 0x1000331e: *[...] is an expression built at parse time, $n stays") {
    Env e({"OBJECT=V", "V:TYPE=INTEGER"});
    e.with({"\"V\""}, "*[$1]^SET(3)");
    CHECK(e.i("V") == 0);
}

TEST_CASE("entry run 0x100011c7: only a $-named target gets its method filled") {
    Env e({"OBJECT=V", "V:TYPE=INTEGER"});
    e.with({"SET"}, "V^$1(4)");
    CHECK(e.i("V") == 0);
    e.with({"V", "SET"}, "$1^$2(4)");
    CHECK(e.i("V") == 4);
}

TEST_CASE("entry run 0x100011c7: a $-named target is looked up by name only, no S|F") {
    Env e({"OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=X<INTEGER>"});
    auto* st = dynamic_cast<objects::Structure*>(e.scene.getObject("ST"));
    REQUIRE(st);
    e.with({"ST|X"}, "$1^SET(9)");
    CHECK(st->field("X")->value().i == 0);
    e.run("ST|X^SET(9)");
    CHECK(st->field("X")->value().i == 9);
}

TEST_CASE("entry run 0x100011c7: a literal's filled text is looked up, not calculated") {
    Env e({});
    auto v = e.with({"[1+2]"}, "$1");
    CHECK(v.type == script::VType::Str);
    CHECK(v.s == "[1+2]");
}

TEST_CASE("entry ctor 0x1000331e: &NAME is the variable found when the line was parsed") {
    Env e({"OBJECT=V", "V:TYPE=STRING", "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={V^SET(&W);}"});
    auto w = std::make_unique<objects::Variable>(&e.scene, "W", script::VType::Str);
    w->setRaw(script::Value::ofStr("hello"));
    e.scene.adopt(std::move(w));
    e.run("B^RUN()");
    CHECK(e.s("V") == "W");
}

TEST_CASE("@LOOP 0x100556f0 / @FOR 0x10055b00 / @WHILE 0x10054a30: code text makes a temp that is never initialised") {
    Env e({"OBJECT=V", "V:TYPE=INTEGER", "OBJECT=I", "I:TYPE=INTEGER"});
    e.run("@LOOP(\"V^INC();\",0,3,1)");
    CHECK(e.i("V") == 0);
    e.run("@FOR(I,\"V^INC();\",0,3,1)");
    CHECK(e.i("V") == 0);
    CHECK(e.i("I") == 2);
    // the condition stays true; the dll spins, the guard stops
    e.run("@WHILE(\"V\",\"<\",\"3\",\"V^INC();\")");
    CHECK(e.i("V") == 0);
    // inline code is a temp_ behaviour from the entry ctor, which is initialised
    e.run("@LOOP({V^INC();},0,3,1)");
    CHECK(e.i("V") == 3);
}

TEST_CASE("@LOOP 0x100556f0: a step that never reaches the end runs a million rounds, then the guard stops it") {
    // the dll has no step test: the body runs until it breaks (a -1 step from 0 ends only when the counter wraps)
    Env e({"OBJECT=V", "V:TYPE=INTEGER"});
    e.run("@LOOP({V^INC();},0,3,-1)");
    CHECK(e.i("V") == 1000001);
    e.run("@LOOP({V^INC();},3,-3,1)");
    CHECK(e.i("V") == 2000002);
}

TEST_CASE("@FOR 0x10055b00: only an integer variable takes the counter (getParameterInteger)") {
    Env e({"OBJECT=S", "S:TYPE=STRING", "OBJECT=V", "V:TYPE=INTEGER"});
    e.run("@FOR(S,{V^INC();},0,2,1)");
    CHECK(e.s("S") == "");
    CHECK(e.i("V") == 2);
}

TEST_CASE("entry run 0x100011c7: an xtemp_ behaviour is never initialised") {
    Env e({"OBJECT=V", "V:TYPE=INTEGER"});
    e.with({"{V^INC();}"}, "@IF(\"1'1\",$1,\"\")");
    CHECK(e.i("V") == 0);
}

TEST_CASE("CMC_Behaviour::init 0x10005696: a '{' still in front strips one char off each end again") {
    Env e({"OBJECT=V", "V:TYPE=INTEGER"});
    auto b = std::make_unique<objects::Behaviour>(&e.scene, "B", "{{V^INC();}}");
    b->init();
    b->run(nullptr, nullptr, false);
    CHECK(e.i("V") == 1);
}

TEST_CASE("CMC_Behaviour::run 0x10041d90: no lines before init") {
    Env e({"OBJECT=V", "V:TYPE=INTEGER"});
    objects::Behaviour b(&e.scene, "B", "{V^INC();}");
    CHECK(!b.run(nullptr, nullptr, false));
    CHECK(e.i("V") == 0);
    b.init();
    b.run(nullptr, nullptr, false);
    CHECK(e.i("V") == 1);
}

TEST_CASE("CMC_Behaviour::run 0x10041d90: the line array is read again after each entry") {
    // the nested run setParams the inline code to 10; the outer run's third line is the new one
    Env e({"OBJECT=V", "V:TYPE=INTEGER", "OBJECT=OREF", "OREF:TYPE=BEHAVIOUR", "OREF:CODE={O^RUN(10);}",
           "OBJECT=O", "O:TYPE=BEHAVIOUR",
           "O:CODE={@IF(\"1'1\",{V^ADD($1);@IF(\"V'1\",OREF,\"\");V^ADD($1);},\"\");}"});
    e.run("O^RUN(1)");
    CHECK(e.i("V") == 31);
}

TEST_CASE("CMC_Behaviour::runLine 0x10041eb0: *X takes the object X names, not X as a parameter") {
    Env e({"OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=5"});
    CHECK(!script::conditionValid("*\"V\"^GET()'5", e.ctx));
}

TEST_CASE("CMElementsLoader::getLine 0x1000554c: tabs out, '/' joins lines, trimmed") {
    auto f = script::parseCnvLines({"  OBJECT=X", "X:TYPE=INTEGER  ", "OBJECT=LONG/", "NAME", "X:VALUE=a\tb"});
    REQUIRE(f.find("X"));
    CHECK(f.find("X")->type() == "INTEGER");
    CHECK(f.find("LONGNAME"));
    CHECK(!f.find("LONG/"));
    CHECK(f.find("X")->get("VALUE") == "ab");
}

TEST_CASE("CMElementsLoader::load 0x100062ad: DEF:NAME(K=V|K=V), first element of a name wins") {
    auto f = script::parseCnvLines({"DEF:NUM(TYPE=INTEGER|VALUE = 3)", "DEF:NUM(TYPE=STRING)"});
    REQUIRE(f.find("NUM"));
    CHECK(f.find("NUM")->type() == "INTEGER");
    CHECK(f.find("NUM")->get("VALUE") == "3");
    CHECK(f.elements.size() == 2);
}

TEST_CASE("CMElementsLoader::load 0x100062ad: tokens after OBJECT are read as a new statement") {
    auto f = script::parseCnvLines({"OBJECT=B", "OBJECT=A=B=TYPE=INTEGER"});
    REQUIRE(f.find("A"));
    REQUIRE(f.find("B"));
    CHECK(f.find("B")->type() == "INTEGER");
}

TEST_CASE("\"[...]\" arguments are calculated when the runner reads them (CMC_Expression::convert 0x10001f37)") {
    // the argument loop of CMC_Behaviour_Entry::run 0x10043b60 keeps the CMC_Expression; the
    // other arguments run first, so an expression sees what they did
    Env e({"OBJECT=A", "A:TYPE=INTEGER", "OBJECT=L", "L:TYPE=STRING", "OBJECT=B", "B:TYPE=INTEGER",
           "OBJECT=G", "G:TYPE=GROUP", "OBJECT=X", "X:TYPE=INTEGER", "OBJECT=Y", "Y:TYPE=INTEGER"});
    e.run("L^SET([A+1],A^SET(5))");
    CHECK(e.s("L") == "6");
    // a GROUP hands the vector on: every member calculates it again
    e.run("G^ADD(\"X\",\"Y\")");
    e.run("A^SET(0)");
    e.run("G^SET([A+1])");
    CHECK(e.i("X") == 1);
    CHECK(e.i("Y") == 1);
    // an object that is not there reads nothing: the expression never runs
    e.run("NOPE^SET([B^SET(9)+0])");
    CHECK(e.i("B") == 0);
}

TEST_CASE("BEH^RUN() runs with null params: inline code is not setParams'ed again (0x1000331e, 0x10004ed0)") {
    // no argument text, no argument vectors, getParams gives null, so the entries' inline
    // behaviours keep their parse; with params each run parses them again: new temp_ objects,
    // the old lines deleted with theirs (done(false) 0x100412b0 through vtable 0x30)
    script::resetTempIds();
    Env e({"OBJECT=V", "V:TYPE=INTEGER", "OBJECT=W", "W:TYPE=INTEGER", "OBJECT=B", "B:TYPE=BEHAVIOUR",
           "B:CODE={V^SET(0);@WHILE(\"V\",\"<\",\"1\",\"{@LOOP(\"{W^INC();}\",0,1,1);V^INC();}\");}"});
    size_t before = e.scene.objects().size();
    e.run("B^RUN()");
    e.run("B^RUN()");
    CHECK(e.i("W") == 2);
    CHECK(e.scene.objects().size() == before);
    CHECK(e.scene.getObject("temp_1"));
    e.run("B^RUN(1)");
    CHECK(e.i("W") == 3);
    CHECK(e.scene.objects().size() == before);
    CHECK(e.scene.getObject("temp_1") == nullptr);
    CHECK(e.scene.getObject("temp_2"));
}
