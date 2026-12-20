// the script interpreter family: one
// case per difference of that section, each against the dll function it names
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <functional>

#include "engine/engine.h"
#include "objects/archive.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/classobj.h"
#include "objects/condition.h"
#include "objects/image.h"
#include "objects/container.h"
#include "objects/structure.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/methodids.h"

using namespace bloomoo;
using objects::Container;
using objects::Object;
using script::Value;

namespace {
struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit Env(const std::vector<std::string>& lines) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        add(lines);
    }
    // more objects made and initialised in the scene, as a CNVLOADER load does
    void add(const std::vector<std::string>& lines) {
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    Value run(const std::string& s) { return script::runText(s, ctx); }
    std::string log() { return run("LOG^GET()").s; }
};

// runs fn in a child with strict mode on; true when it aborted (strictCrash)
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
}

TEST_CASE("difference 1: the entry ctor 0x10042670 binds names at parse, the run 0x10043b60 reads what it bound") {
    SUBCASE("a call target found at parse is called even after another object took its name") {
        Env e({"OBJECT=X", "X:TYPE=INTEGER", "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={X^SET(5);}"});
        Object* oldX = e.scene.getObject("X");
        auto owned = e.scene.removeObject(oldX);
        e.add({"OBJECT=X", "X:TYPE=INTEGER", "X:VALUE=1"});
        e.run("B^RUN()");
        CHECK(oldX->value().i == 5);
        CHECK(e.run("X^GET()").i == 1);
    }
    SUBCASE("a literal binds the object found at parse (+0xa4)") {
        Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=3",
               "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={LOG^SET(V);}"});
        Object* oldV = e.scene.getObject("V");
        auto owned = e.scene.removeObject(oldV);
        e.add({"OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=9"});
        e.run("B^RUN()");
        CHECK(e.log() == "3");
    }
    SUBCASE("expression operands bind when the expression is made") {
        Env e({"OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=2", "OBJECT=V", "V:TYPE=INTEGER",
               "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={V^SET([A+1]);}"});
        Object* oldA = e.scene.getObject("A");
        auto owned = e.scene.removeObject(oldA);
        e.add({"OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=40"});
        e.run("B^RUN()");
        CHECK(e.run("V^GET()").i == 3);
    }
    SUBCASE("an S|F target with no structure at parse is looked up whole at run, and is not found") {
        Env e({"OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={ST|F^SET(7);}"});
        e.add({"OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=F<INTEGER>"});
        e.run("B^RUN()");
        CHECK(e.run("ST|F^GET()").i == 0);
    }
    SUBCASE("code parsed while a @LOOP runs binds that loop's _I_, so a loop inside reads the outer one") {
        // the @IF code text is parsed on every run (a "temp" behaviour); its inline body is made
        // then, with the outer loop's _I_ in the container. no script of either game does this:
        // no inline {...} code below a paren depth of 2 and no
        // class NEW or CNV load under a @LOOP (loopparse.py)
        Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=B", "B:TYPE=BEHAVIOUR",
               "B:CODE={@IF(\"1\",\"_\",\"1\",\"@LOOP({LOG^SET([LOG+_I_]);},0,2,1);\",\"\");}"});
        e.run("@LOOP(\"B\",5,2,1)");
        CHECK(e.log() == "5566");
    }
    SUBCASE("a bound object that was freed: the dll reads freed memory, strict stops") {
        Env e({"OBJECT=X", "X:TYPE=INTEGER", "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={X^SET(5);}"});
        e.scene.removeObject(e.scene.getObject("X"));
        e.add({"OBJECT=X", "X:TYPE=INTEGER"});
        // guarded: looked up by name instead
        e.run("B^RUN()");
        CHECK(e.run("X^GET()").i == 5);
        CHECK(strictStops([&] { e.run("B^RUN()"); }));
    }
}

TEST_CASE("difference 2: an X|F head calls CMC_Structure::getField on whatever X is (0x10042af0)") {
    // every X|F^ head of both games is a STRUCT (2 RiKN, 402 RiKwA)
    Env e({"OBJECT=X", "X:TYPE=INTEGER", "OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=F<INTEGER>"});
    e.run("ST|F^SET(4)");
    CHECK(e.run("ST|F^GET()").i == 4);
    // an integer read as a structure: nothing under the guards, a crash in strict mode
    CHECK(e.run("X|F^GET()").isNull());
    CHECK(strictStops([&] { e.run("X|F^GET()"); }));
    CHECK_FALSE(strictStops([&] { e.run("ST|F^GET()"); }));
}

TEST_CASE("difference 3: a $ argument filled to [...] is a new CMC_Expression in the slot, read by the runner (0x10043e15)") {
    // reach: five such arguments (both BEHMUSICSET STARTMUSIC([$1+".WAV"]), three SETs in
    // clseifelenemy's CONSTRUCTOR), each the only argument, operands without side effects, no GROUP
    Env e({"OBJECT=C", "C:TYPE=INTEGER", "OBJECT=A", "A:TYPE=INTEGER", "OBJECT=B", "B:TYPE=INTEGER",
           "OBJECT=G", "G:TYPE=GROUP", "OBJECT=CNTB", "CNTB:TYPE=BEHAVIOUR", "CNTB:CODE={C^INC();@RETURN(C);}",
           "OBJECT=BEH", "BEH:TYPE=BEHAVIOUR", "BEH:CODE={G^SET([$1+CNTB^RUN()]);}"});
    e.run("G^ADD(\"A\",\"B\")");
    e.run("BEH^RUN(10)");
    // the group hands the expression on: each member calculates it
    CHECK(e.run("A^GET()").i == 11);
    CHECK(e.run("B^GET()").i == 12);
}

TEST_CASE("difference 4: a $ argument run as a new entry is deleted with its temp_N; an xtemp_N is deleted in place (0x10044082, 0x10044873)") {
    // no inline {...} with $n in either game (the section scans); the temp_N names are
    // the dll's own, no script names one
    script::resetTempIds();
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=B2", "B2:TYPE=BEHAVIOUR", "B2:CODE={LOG^SET($1);}",
           "OBJECT=BEH", "BEH:TYPE=BEHAVIOUR", "BEH:CODE={LOG^SET(B2^RUN($1,{LOG^SET(1);}));}",
           "OBJECT=BX", "BX:TYPE=BEHAVIOUR", "BX:CODE={B2^RUN($1);}",
           "OBJECT=SC", "SC:TYPE=STRING", "SC:VALUE={LOG^SET(2);}"});
    // temp_0 is the one the parse made; the run makes temp_1 for its new entry and deletes it
    CHECK(e.scene.getObject("temp_0"));
    e.run("BEH^RUN(5)");
    CHECK(e.log() == "5");
    CHECK(e.scene.getObject("temp_0"));
    CHECK(e.scene.getObject("temp_1") == nullptr);
    // a filled "{...}" is an xtemp_N behaviour that is deleted while the container still lists it
    e.run("BX^RUN(SC)");
    CHECK(e.log() == "xtemp_2");
    CHECK(e.scene.getObject("xtemp_2") == nullptr);
    CHECK(strictStops([&] { e.run("BX^RUN(SC)"); }));
}

TEST_CASE("difference 5: a *NAME call with no holder bound at parse reads getVariable(NAME) at run (0x1004441d)") {
    // reach: the *X^ holders with a TYPE element are all STRING; the 130 RiKN and 15 RiKwA without
    // one are @STRING / @INT locals made in the same file, variables
    // when the line runs
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=T", "T:TYPE=STRING", "T:VALUE=LOG",
           "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={@STRING(\"H\",\"LOG\");*H^SET(\"x\");}",
           "OBJECT=C", "C:TYPE=BEHAVIOUR", "C:CODE={*G^SET(\"y\");}"});
    // H is a local made by the line before: looked up now, a variable
    e.run("B^RUN()");
    CHECK(e.log() == "x");
    // G is no variable when C runs (a group made after the parse): getStringValue of null
    e.add({"OBJECT=G", "G:TYPE=GROUP"});
    CHECK(strictStops([&] { e.run("C^RUN()"); }));
}

TEST_CASE("difference 6: a target looked up at run takes getRunner(type) with no fallback (0x10044538)") {
    // reach: no $ in any call head of either game; targets missing at parse are class instances
    // (0xbbc, the class runner), @-locals (variables) and clones (ANIMO), all in the factory
    Env e({"OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={NP^GETNAME();}"});
    // a NETPEER (0x7da) has no runner in CMC_RunnerFactory::getRunner 0x10080720
    auto np = std::make_unique<Object>(&e.scene, "NP", 0x7da);
    e.scene.adopt(std::move(np));
    CHECK(e.run("NP^GETNAME()").s == "NP");
    CHECK_FALSE(strictStops([&] { e.run("NP^GETNAME()"); }));
    // B's line was parsed before NP existed: looked up now, through the factory
    CHECK(strictStops([&] { e.run("B^RUN()"); }));
}

TEST_CASE("difference 7: done(bool) 0x100412b0 deletes the lines, and each line its temp_N (0x10043360)") {
    // no script-visible effect in RiKN / RiKwA: the temp_N names are the dll's own
    script::resetTempIds();
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={@LOOP({LOG^SET(1);},0,1,1);}"});
    CHECK(e.scene.getObject("temp_0"));
    // init again (vtable 0x28): done(false) through vtable 0x30, the old line takes temp_0 along
    dynamic_cast<objects::Behaviour*>(e.scene.getObject("B"))->init();
    CHECK(e.scene.getObject("temp_0") == nullptr);
    CHECK(e.scene.getObject("temp_1"));
    e.run("B^RUN()");
    CHECK(e.log() == "1");
    // the unload's done(true): +0xbd 0, the top lines keep theirs; the behaviour runs no more
    e.scene.getObject("B")->doneOnUnload();
    CHECK(e.scene.getObject("temp_1"));
    e.run("LOG^SET(\"\")");
    e.run("B^RUN()");
    CHECK(e.log() == "");
    // an @IF code text is a "temp" behaviour that is deleted after its run, with its temp_N
    e.run("@IF(\"1\",\"_\",\"1\",\"LOG^SET({LOG^SET(2);});\",\"\")");
    CHECK(e.scene.getObject("temp_2") == nullptr);
}

TEST_CASE("difference 8: RUNLOOPED 0x100450a0 reads its first two arguments unchecked and answers __RETURN__ itself") {
    // no ^RUNLOOPED( in either game
    Env e({"OBJECT=N", "N:TYPE=INTEGER", "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={N^INC();@RETURN(N);}"});
    Value r = e.run("B^RUNLOOPED(0,3)");
    CHECK(e.run("N^GET()").i == 3);
    CHECK(r.toStr() == "3");
    CHECK(r.var == e.scene.getObject("__RETURN__"));
    // RUN's answer is a copy
    CHECK(e.run("B^RUN()").var == nullptr);
    CHECK(e.run("B^RUNLOOPED(1)").isNull());
    CHECK(strictStops([&] { e.run("B^RUNLOOPED(1)"); }));
    CHECK(strictStops([&] { e.run("B^RUNLOOPED()"); }));
}

TEST_CASE("difference 9: @IF, @WHILE and @LOOP call vtable 0xa0 on whatever object the code argument names") {
    // no code argument of either game names an object other than a behaviour
    // (8768 @IF, 329 @LOOP, 57 @WHILE arguments)
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=V", "V:TYPE=INTEGER", "OBJECT=B", "B:TYPE=BEHAVIOUR",
           "B:CODE={LOG^SET(\"b\");}"});
    e.run("@IF(\"1\",\"_\",\"1\",\"B\",\"\")");
    CHECK(e.log() == "b");
    e.run("@IF(\"1\",\"_\",\"1\",\"V\",\"\")");
    CHECK(strictStops([&] { e.run("@IF(\"1\",\"_\",\"1\",\"V\",\"\")"); }));
    CHECK(strictStops([&] { e.run("@LOOP(\"V\",0,1,1)"); }));
    CHECK(strictStops([&] { e.run("@WHILE(\"1\",\"_\",\"2\",\"V\")"); }));
    CHECK_FALSE(strictStops([&] { e.run("@IF(\"1\",\"_\",\"1\",\"B\",\"\")"); }));
}

TEST_CASE("difference 10: @RETURN 0x10054d20 keeps __RETURN__ in container->getScene(), the scene for a class instance") {
    // reach: 23 RiKN @RETURN in class files (clsinventory, clsnotes, clssave, clswalker,
    // clseifelenemy), RiKwA clsSave's 6. the value a method answers is the same (runClass looks
    // __RETURN__ up from the instance, through the definition, to the scene); what differs is
    // which one a later read sees
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=CLS", "CLS:TYPE=CLASS", "CLS:DEF=NONE.CLASS",
           "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={@RETURN(\"b\");INST^M();}"});
    e.run("CLS^NEW(\"INST\")");
    auto* inst = dynamic_cast<objects::ClassObj*>(e.scene.getObject("INST"));
    REQUIRE(inst);
    CHECK(inst->sceneRef() == &e.scene);
    auto* m = static_cast<objects::Behaviour*>(inst->adopt(std::make_unique<objects::Behaviour>(inst, "M", "{@RETURN(\"7\");}")));
    m->init();
    CHECK(e.run("INST^M()").s == "7");
    CHECK(inst->getLocal("__RETURN__") == nullptr);
    REQUIRE(e.scene.getLocal("__RETURN__"));
    CHECK(e.scene.getLocal("__RETURN__")->value().s == "7");
    // a scene behaviour's own @RETURN is replaced by the method's it calls after it
    CHECK(e.run("B^RUN()").s == "7");
}

TEST_CASE("difference 11: @FOR 0x10055b00 calls vtable 0xa0 on any found object and deletes a found one named temp") {
    // no @FOR( in either game
    Env e({"OBJECT=I", "I:TYPE=INTEGER", "OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=V", "V:TYPE=INTEGER",
           "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={LOG^SET([LOG+I]);}"});
    e.run("@FOR(I,\"B\",0,3,1)");
    CHECK(e.log() == "012");
    // a found variable is not replaced by a fresh "temp": strict stops, nothing under the guards
    e.run("LOG^SET(\"\")");
    e.run("@FOR(I,\"V\",0,3,1)");
    CHECK(e.log() == "");
    CHECK(strictStops([&] { e.run("@FOR(I,\"V\",0,3,1)"); }));
    // a behaviour called temp of the scene's own is deleted after the loop in the dll
    e.scene.adopt(std::make_unique<objects::Behaviour>(&e.scene, "temp", "{}"));
    CHECK(strictStops([&] { e.run("@FOR(I,\"temp\",0,1,1)"); }));
    CHECK_FALSE(strictStops([&] { e.run("@FOR(I,\"B\",0,1,1)"); }));
}

TEST_CASE("difference 12: @RUNONTIMER 0x10055eb0 replaces with uninitialised strings and leaves its behaviours without lines") {
    // no @RUNONTIMER( in either game
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=TICK", "TICK:TYPE=BEHAVIOUR", "TICK:CODE={LOG^SET([LOG+$1]);}",
           "OBJECT=NAME", "NAME:TYPE=STRING"});
    e.run("NAME^SET(@RUNONTIMER(100,2,\"TICK\",\"LOG^SET([LOG+\\\"f\\\"]);\"))");
    for (int i = 0; i < 4; i++) {
        e.clk.t += 100;
        e.eng.timers().poll();
    }
    // neither the copy nor the finish made of the text has lines: nothing runs
    CHECK(e.log() == "");
    CHECK(e.scene.getObject(e.run("NAME^GET()").s) == nullptr);
    CHECK(strictStops([&] { e.run("@RUNONTIMER(100,1,\"TICK\",\"\")"); }));
}

TEST_CASE("difference 13: @CREATE 0x10056510 makes the bare object, names it and adds it, no element and no init") {
    // no @CREATE( in either game
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING"});
    e.run("@CREATE(\"ANIMO\",\"AN\")");
    e.run("@CREATE(\"BUTTON\",\"BT\")");
    e.run("@CREATE(\"animo\",\"NO\")");
    Object* an = e.scene.getObject("AN");
    REQUIRE(an);
    CHECK(an->type() == objects::TAnimo);
    CHECK(an->def == nullptr);
    CHECK(e.scene.getObject("BT"));
    CHECK(e.scene.getObject("NO") == nullptr);
}

TEST_CASE("@CREATE BUTTON 0x1005671c: CMC_Button(container) 0x10046540, no CButton, every button method faults") {
    // no @CREATE( in either game (portwave1)
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING"});
    e.run("@CREATE(\"BUTTON\",\"BT\")");
    auto* bt = dynamic_cast<objects::Button*>(e.scene.getObject("BT"));
    REQUIRE(bt);
    CHECK(!bt->hasCButton);
    CHECK(!bt->deleteGfx);
    // guarded: the runner's methods do nothing; the CMC_Object ones still run
    e.run("BT^ENABLE()");
    CHECK(!bt->btnEnabled);
    CHECK(strictStops([&] { e.run("BT^SETPRIORITY(3)"); }));
    CHECK(strictStops([&] { e.run("BT^SYN()"); }));
    // serialize's load gives it a CButton (createButton)
    objects::XArchive ar;
    ar.storing = true;
    bt->archive(ar);
    ar.storing = false;
    ar.pos = 0;
    bt->archive(ar);
    CHECK(bt->hasCButton);
}

TEST_CASE("difference 14: @GETCURRENTSCENE 0x10056850 names container->getScene(), @GETAPPLICATIONNAME 0x10056810 the application") {
    // neither builtin in either game
    Env e({"OBJECT=CLS", "CLS:TYPE=CLASS", "CLS:DEF=NONE.CLASS"});
    e.run("CLS^NEW(\"INST\")");
    auto* inst = dynamic_cast<objects::ClassObj*>(e.scene.getObject("INST"));
    REQUIRE(inst);
    // a class declared inside an instance: its instances' getScene is that instance, not the
    // scene the parents lead to
    auto f = std::make_shared<script::CnvFile>(script::parseCnvLines({"OBJECT=CLS2", "CLS2:TYPE=CLASS", "CLS2:DEF=NONE.CLASS"}));
    e.eng.createObjects(inst, f);
    script::Ctx ic;
    ic.cont = inst;
    script::runText("CLS2^NEW(\"INST2\")", ic);
    auto* inst2 = dynamic_cast<objects::ClassObj*>(inst->getObject("INST2"));
    REQUIRE(inst2);
    script::Ctx c2;
    c2.cont = inst2;
    CHECK(script::runText("@GETCURRENTSCENE()", c2).s == "INST");
    CHECK(script::runText("@GETCURRENTSCENE()", ic).s == "S");
    // the application, wherever the code is
    Container app{nullptr, "GAME", objects::TApplication};
    Container sc{&app, "SC", objects::TScene};
    script::Ctx sctx;
    sctx.cont = &sc;
    CHECK(script::runText("@GETAPPLICATIONNAME()", sctx).s == "GAME");
}

TEST_CASE("difference 15: CMC_Expression::calculate 0x10059c60 runs its operands with itself and keeps a lone operand's result") {
    // no THIS inside [...] and no lone [[...]] in either game; a bare [[x]] reaches the same value through the
    // reader's convert
    Env e({"OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=6", "OBJECT=W", "W:TYPE=INTEGER"});
    auto x = script::makeExpression("[V]", &e.scene);
    Value r = script::calculate(*x);
    // the inner expression itself, uncalculated
    CHECK(r.lazy != nullptr);
    CHECK(r.toInt() == 6);
    e.run("W^SET([[V]])");
    CHECK(e.run("W^GET()").i == 6);
    CHECK(e.run("[[V]+1]").i == 7);
    // THIS in an operand is the expression: the variable runner on it, not ported
    CHECK(strictStops([&] { e.run("W^SET([THIS^GET()+1])"); }));
}

TEST_CASE("difference 17: CMC_Condition::valid(bool) 0x1004fc50 skips the convert for an expression, a failed one is false") {
    // no CONDITION object in either game
    Env e({"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=5", "OBJECT=S", "S:TYPE=STRING", "S:VALUE=5",
           "OBJECT=G", "G:TYPE=GROUP",
           "OBJECT=C1", "C1:TYPE=CONDITION", "C1:OPERAND1=I", "C1:OPERATOR=EQUAL", "C1:OPERAND2=S",
           "OBJECT=C2", "C2:TYPE=CONDITION", "C2:OPERAND1=[I+0]", "C2:OPERATOR=EQUAL", "C2:OPERAND2=S",
           "OBJECT=C3", "C3:TYPE=CONDITION", "C3:OPERAND1=I", "C3:OPERATOR=LESS", "C3:OPERAND2=[I+1]",
           "OBJECT=C4", "C4:TYPE=CONDITION", "C4:OPERAND1=G", "C4:OPERATOR=EQUAL", "C4:OPERAND2=S",
           "OBJECT=C5", "C5:TYPE=CONDITION", "C5:OPERAND1=I", "C5:OPERATOR=EQUAL", "C5:OPERAND2=G"});
    auto cond = [&](const char* n) { return dynamic_cast<objects::Condition*>(e.scene.getObject(n)); };
    REQUIRE(cond("C1"));
    CHECK(cond("C1")->valid(false));
    // an expression on the left: no convert, its equals calculates
    CHECK(cond("C2")->valid(false));
    CHECK(cond("C3")->valid(false));
    // the left a non-variable: the right is converted to its type, which fails: false at once
    CHECK_FALSE(cond("C4")->valid(false));
    CHECK_FALSE(strictStops([&] { cond("C4")->valid(false); }));
    // the right a non-variable: its convert is past its vtable
    CHECK(strictStops([&] { cond("C5")->valid(false); }));
}

TEST_CASE("difference 18: getSingleBehaviour 0x10078020 answers only past the count, so a condition's runtime handlers never run") {
    // no condition object and no ONRUNTIME text in either game
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=I", "I:TYPE=INTEGER",
           "OBJECT=OK", "OK:TYPE=BEHAVIOUR", "OK:CODE={LOG^SET(\"ok\");}",
           "OBJECT=C", "C:TYPE=CONDITION", "C:OPERAND1=I", "C:OPERATOR=EQUAL", "C:OPERAND2=0",
           "C:ONRUNTIMESUCCESS=OK", "C:ONRUNTIMEFAILED=OK"});
    auto* c = dynamic_cast<objects::Condition*>(e.scene.getObject("C"));
    REQUIRE(c);
    CHECK(c->hasHandler("ONRUNTIMESUCCESS"));
    CHECK(c->valid(true));
    CHECK(e.log() == "");
    CHECK(e.run("C^CHECK(TRUE)").toBool());
    CHECK(e.log() == "");
}

TEST_CASE("difference 19: CMC_ComplexCondition::valid 0x1004f490 looks both conditions up first, a missing one is false") {
    // no COMPLEXCONDITION object in either game
    Env e({"OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=1", "OBJECT=V", "V:TYPE=INTEGER",
           "OBJECT=T", "T:TYPE=CONDITION", "T:OPERAND1=A", "T:OPERAND2=1",
           "OBJECT=OR", "OR:TYPE=COMPLEXCONDITION", "OR:CONDITION1=T", "OR:CONDITION2=NOPE", "OR:OPERATOR=OR",
           "OBJECT=OK", "OK:TYPE=COMPLEXCONDITION", "OK:CONDITION1=T", "OK:CONDITION2=T", "OK:OPERATOR=OR",
           "OBJECT=VV", "VV:TYPE=COMPLEXCONDITION", "VV:CONDITION1=V", "VV:CONDITION2=T", "VV:OPERATOR=AND"});
    // T alone would make the OR true; NOPE is missing, so nothing is asked
    CHECK_FALSE(e.run("OR^CHECK(FALSE)").toBool());
    CHECK_FALSE(strictStops([&] { e.run("OR^CHECK(FALSE)"); }));
    CHECK(e.run("OK^CHECK(FALSE)").toBool());
    // a variable is no condition: its +0xa0 is another function
    CHECK(strictStops([&] { e.run("VV^CHECK(FALSE)"); }));
}

TEST_CASE("difference 20: CMC_Object::onSignal 0x10077040 walks the live handler list and calls whatever object an entry holds") {
    // reach: no handler of either game changes the list of the signal it runs for, through RUN
    // and @IF names six levels down; CutScenki's BEHSTOP removes
    // SOBJACTION's ONBRUTALCHANGED^__END__ only from MOUSE ONCLICK / KEYBOARD ONKEYDOWN handlers
    // (SCLICKSELECTOR, SCHEATSTRING), never while that signal runs; no handler names a non-behaviour
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=V", "V:TYPE=STRING", "OBJECT=G", "G:TYPE=GROUP",
           "OBJECT=H1", "H1:TYPE=BEHAVIOUR", "H1:CODE={LOG^SET([LOG+\"1\"]);V^REMOVEBEHAVIOUR(\"ONSIGNAL$A\");}",
           "OBJECT=H2", "H2:TYPE=BEHAVIOUR", "H2:CODE={LOG^SET([LOG+\"2\"]);}",
           "OBJECT=H3", "H3:TYPE=BEHAVIOUR", "H3:CODE={LOG^SET([LOG+\"3\"]);V^ADDBEHAVIOUR(\"ONSIGNAL$C\",\"H2\");}"});
    e.run("V^OVERIDESIGNALS(FALSE)");
    e.run("V^ADDBEHAVIOUR(\"ONSIGNAL$A\",\"H1\")");
    e.run("V^ADDBEHAVIOUR(\"ONSIGNAL$A\",\"H2\")");
    e.run("V^ADDBEHAVIOUR(\"ONSIGNAL$A\",\"H2\")");
    auto* v = e.scene.getObject("V");
    // H1 empties the list it runs from: H2 never runs and the signal answers false
    CHECK_FALSE(v->onSignal("ONSIGNAL^A"));
    CHECK(e.log() == "1");
    // an entry added during the signal runs in it too
    e.run("LOG^SET(\"\")");
    e.run("V^ADDBEHAVIOUR(\"ONSIGNAL$C\",\"H3\")");
    CHECK(v->onSignal("ONSIGNAL^C"));
    CHECK(e.log() == "32");
    // a group as the handler: its +0xa0 is called
    e.run("V^ADDBEHAVIOUR(\"ONSIGNAL$B\",\"G\")");
    CHECK(v->onSignal("ONSIGNAL^B"));
    CHECK(strictStops([&] { v->onSignal("ONSIGNAL^B"); }));
}

TEST_CASE("difference 21: CMC_Object::addBehaviour 0x100790e0 writes flags[getSignalIndex] with no check for -1") {
    // every ADDBEHAVIOUR signal and every handler property of both games has its base in its
    // type's list (3792 RiKN, 1903 RiKwA properties, 0 outside)
    Env e({"OBJECT=V", "V:TYPE=INTEGER", "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={}"});
    e.run("V^ADDBEHAVIOUR(\"ONCHANGED$1\",\"B\")");
    CHECK(e.scene.getObject("V")->signalFlag("ONCHANGED"));
    CHECK_FALSE(strictStops([&] { e.run("V^ADDBEHAVIOUR(\"ONCHANGED$1\",\"B\")"); }));
    // a name the list does not have: the byte before the flags is written
    e.run("V^ADDBEHAVIOUR(\"ONNOTHING\",\"B\")");
    CHECK_FALSE(e.scene.getObject("V")->signalFlag("ONNOTHING"));
    CHECK(strictStops([&] { e.run("V^ADDBEHAVIOUR(\"ONNOTHING\",\"B\")"); }));
    // after REMOVEALLBEHAVIOURS the list is gone: every index is -1
    e.run("V^REMOVEALLBEHAVIOURS()");
    CHECK(strictStops([&] { e.run("V^ADDBEHAVIOUR(\"ONCHANGED$1\",\"B\")"); }));
}

TEST_CASE("difference 22: CMC_Object::clone 0x100782d0 / 0x10078310 crashes on a type without a copy and verifies each copied key") {
    // CLONE receivers of both games are ANIMO and IMAGE; none of them, named or through
    // *SANN / *SANNNAME / *SSPADANAME, has a click, release or focus handler (clonemouse.py)
    Env e({"OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={}", "OBJECT=T", "T:TYPE=TIMER"});
    e.run("T^CLONE(1)");
    CHECK(e.scene.getObject("T_1") == nullptr);
    CHECK(strictStops([&] { e.run("T^CLONE(1)"); }));
    // the copy's verifyBehaviour runs per key: an image with an ONCLICK handler listens after it
    auto img = std::make_unique<objects::Image>(&e.scene, nullptr);
    img->setName("IMG");
    auto* ip = static_cast<objects::Image*>(e.scene.adopt(std::move(img)));
    ip->addHandler("ONCLICK", dynamic_cast<objects::Behaviour*>(e.scene.getObject("B")));
    e.run("IMG^CLONE(1)");
    auto* c = dynamic_cast<objects::Image*>(e.scene.getObject("IMG_1"));
    REQUIRE(c);
    CHECK(c->listening);
}

TEST_CASE("difference 23: CMC_Runner::send 0x1007e6d0 reads args[0] as a CMC_String with no getParameter") {
    // no ^SEND( in either game
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=V", "V:TYPE=STRING", "OBJECT=N", "N:TYPE=INTEGER",
           "OBJECT=H", "H:TYPE=BEHAVIOUR", "H:CODE={LOG^SET([LOG+\"h\"]);}"});
    e.run("V^ADDBEHAVIOUR(\"ONSIGNAL$A\",\"H\")");
    e.run("V^SEND(\"A\")");
    CHECK(e.log() == "h");
    CHECK_FALSE(strictStops([&] { e.run("V^SEND(\"A\")"); }));
    // an expression is not calculated, an integer is read as a string, no argument is a null vector
    CHECK(strictStops([&] { e.run("V^SEND([\"A\"])"); }));
    CHECK(strictStops([&] { e.run("V^SEND(N)"); }));
    CHECK(strictStops([&] { e.run("V^SEND()"); }));
}

TEST_CASE("difference 16: CMC_Behaviour::runLine 0x10041eb0 runs a #c method by id, char & 0x7f, through the runner's table") {
    // no ^# in either game
    Env e({"OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=4", "OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=4"});
    // the variable runner's id 4 is INC (prepareMthHashSet 0x1009c730); a condition runs it
    CHECK(script::conditionValid("V^#\x04()", "_", "5", e.ctx) == false);
    CHECK(e.run("V^GET()").i == 5);
    // GETNAME is CMC_Runner's 99 ('c')
    CHECK(script::conditionValid("V^#c()", "_", "\"V\"", e.ctx));
    // the same id by name
    CHECK(script::conditionValid("N^INC()", "_", "5", e.ctx) == false);
    CHECK(e.run("N^GET()").i == 5);
    // an id no switch takes: the variable runner's run N 0x1009e290 falls back to CMC_Runner::run
    // N 0x1007ee90, whose switch has 0x60..0x6d only: null, no stop
    CHECK_FALSE(strictStops([&] { e.run("V^#\x7f()"); }));
    CHECK(e.run("V^GET()").i == 5);
}

TEST_CASE("difference 16: a #c id dispatches as each runner's run(int) does: its cases, ANIMO's isPaused, the fallback") {
    // fixed; unreachable in RiKN/RiKwA: no ^# in either game. the 39 run(int) bodies of both dlls
    // (methodids.cpp kRuns)
    Env e({"OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=4"});
    // a CONDITION's run N 0x100405b0 takes 1..3 and has no fallback: GETNAME (99, 'c') is null there
    CHECK(script::methodById(10, 99).kind == script::IdCall::Null);
    CHECK(script::methodById(10, 1).kind == script::IdCall::Call);
    // the same id on a variable reaches CMC_Runner::run's GETNAME
    CHECK(script::conditionValid("V^#c()", "_", "\"V\"", e.ctx));
    // 19 is no case of the variable runner, nor of CMC_Runner::run: null, no stop
    CHECK_FALSE(strictStops([&] { e.run("V^#\x13()"); }));
    CHECK(script::methodById(1, 19).kind == script::IdCall::Null);
    CHECK(script::methodById(2000, 14).kind == script::IdCall::AnimoIsPaused);
    // IMAGE 28 SETSCALEFACTOR is named but no case of N 0x10067a50: CMC_Runner::run, null
    CHECK(script::methodById(0x7d8, 28).kind == script::IdCall::Null);
    // FONT 5 GETHEIGHT the same (N 0x1005ebc0 takes 1..4)
    CHECK(script::methodById(0x7d2, 5).kind == script::IdCall::Null);
    CHECK(script::methodById(0x7d2, 4).kind == script::IdCall::Call);
    // a CLASS's run N 0x1004e630 takes NEW and DELETE only
    CHECK(script::methodById(0xbbc, 99).kind == script::IdCall::Null);
    // the base ids through the fallback
    auto r = script::methodById(0x7d8, 99);
    REQUIRE(r.kind == script::IdCall::Call);
    CHECK(std::string(r.name) == "GETNAME");
    // NETCLIENT falls back to CMC_NetPeer_Runner::run, then CMC_Runner::run
    CHECK(std::string(script::methodById(0x7dc, 99).name) == "GETNAME");
    // SYSTEM's run has no fallback; W adds its cases 33 and 34
    CHECK(script::methodById(11000, 99).kind == script::IdCall::Null);
}

TEST_CASE("resolveParameter 0x100422e0 hands a named variable itself and a set keeps no link to its source") {
    // N 0x100424af getObject -> 0x1004251d the return (W 0x100428ff, riwc 0x10052060, ric 0x1004c5a0 alike): no copy,
    // so getSize 0x1009ff40 writes the INTEGER a condition operand names. CMC_Integer::set 0x100688d0 copies +0x50 only
    Env e({"OBJECT=V", "V:TYPE=VECTOR", "V:SIZE=3", "OBJECT=N", "N:TYPE=INTEGER", "OBJECT=M", "M:TYPE=INTEGER",
           "OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=F<INTEGER>", "OBJECT=LOG", "LOG:TYPE=STRING"});
    e.run("@IF(\"V^GETSIZE(N)\",\"_\",\"3\",\"LOG^SET(1);\",\"\")");
    CHECK(e.log() == "1");
    CHECK(e.run("N^GET()").i == 3);
    // set from another variable: the value, not the variable, is kept
    e.run("M^SET(7)");
    e.run("N^SET(M)");
    CHECK(e.scene.getObject("N")->value().var == nullptr);
    e.run("@IF(\"V^GETSIZE(N)\",\"_\",\"3\",\"LOG^SET(2);\",\"\")");
    CHECK(e.log() == "2");
    CHECK(e.run("N^GET()").i == 3);
    CHECK(e.run("M^GET()").i == 7);
    // the same with the source deleted
    e.run("N^SET(M)");
    e.scene.removeObject(e.scene.getObject("M"));
    e.run("@IF(\"V^GETSIZE(N)\",\"_\",\"3\",\"LOG^SET(3);\",\"\")");
    CHECK(e.log() == "3");
    CHECK(e.run("N^GET()").i == 3);
    // a structure field named in a condition operand is the field itself too
    e.run("@IF(\"V^GETSIZE(ST|F)\",\"_\",\"3\",\"LOG^SET(4);\",\"\")");
    CHECK(e.log() == "4");
    CHECK(e.run("ST|F^GET()").i == 3);
    // a copy of a field set from a variable does not name that variable
    e.add({"OBJECT=K", "K:TYPE=INTEGER"});
    e.run("K^SET(9)");
    e.run("ST|F^SET(K)");
    e.run("V^GETSIZE(ST^GETFIELD(0))");
    CHECK(e.run("K^GET()").i == 9);
}
