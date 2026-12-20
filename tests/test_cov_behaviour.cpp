// BEHAVIOUR runner methods checked against CMC_Behaviour_Runner
#include <doctest.h>

#include "engine/engine.h"
#include "objects/behaviour.h"
#include "objects/container.h"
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
};
}

TEST_CASE("RUNLOOPED: counter as $1, the step and later arguments follow, a break ends it") {
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=G", "G:TYPE=GROUP", "OBJECT=V", "V:TYPE=INTEGER",
           "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={LOG^SET([LOG+$1+$2+$3+\"|\"]);}"});
    // from 3, four rounds, step 2: 3 and 5; $2 is the step itself, $3 the object name quoted
    e.run("B^RUNLOOPED(3,4,2,G)");
    CHECK(e.run("LOG^GET()").s == "32G|52G|");
    e.run("LOG^SET(\"\")");
    e.run("B^RUNLOOPED(0,3)");
    CHECK(e.run("LOG^GET()").s == "0$2$3|1$2$3|2$2$3|");
}

TEST_CASE("RUNLOOPED: @BREAK stops the loop") {
    Env e({"OBJECT=N", "N:TYPE=INTEGER",
           "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={N^INC();@IF(\"$1\",\"_\",\"2\",\"{@BREAK();}\",\"\");}"});
    e.run("B^RUNLOOPED(0,10)");
    CHECK(e.run("N^GET()").i == 3);
}

TEST_CASE("@FOR: the variable steps up or down, a break stops it and the caller") {
    Env e({"OBJECT=I", "I:TYPE=INTEGER", "OBJECT=LOG", "LOG:TYPE=STRING",
           "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={LOG^SET([LOG+I+\"|\"]);}",
           "OBJECT=C", "C:TYPE=BEHAVIOUR", "C:CODE={@FOR(I,\"B\",0,3,1);LOG^SET([LOG+\"end\"]);}",
           "OBJECT=K", "K:TYPE=BEHAVIOUR", "K:CODE={LOG^SET([LOG+I]);@IF(\"I\",\"_\",\"4\",\"{@BREAK();}\",\"\");}",
           "OBJECT=D", "D:TYPE=BEHAVIOUR", "D:CODE={@FOR(I,\"K\",6,-5,-1);LOG^SET([LOG+\"end\"]);}"});
    e.run("C^RUN()");
    CHECK(e.run("LOG^GET()").s == "0|1|2|end");
    e.run("LOG^SET(\"\")");
    // 6 down to above 1, the break at 4 also ends D before its last line
    e.run("D^RUN()");
    CHECK(e.run("LOG^GET()").s == "654");
}

TEST_CASE("@RUNONTIMER: rounds on the timer, then the finish runs and the copy leaves; the copy has no lines") {
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING",
           "OBJECT=TICK", "TICK:TYPE=BEHAVIOUR", "TICK:CODE={LOG^SET([LOG+$1+$2]);}",
           "OBJECT=FIN", "FIN:TYPE=BEHAVIOUR", "FIN:CODE={LOG^SET([LOG+\"f\"]);}",
           "OBJECT=NAME", "NAME:TYPE=STRING"});
    e.run("NAME^SET(@RUNONTIMER(100,3,\"TICK\",\"FIN\",\"x\"))");
    std::string name = e.run("NAME^GET()").s;
    CHECK(name.rfind("timer_", 0) == 0);
    REQUIRE(e.scene.getObject(name));
    for (int i = 0; i < 5; i++) {
        e.clk.t += 100;
        e.eng.timers().poll();
    }
    // the copy is never initialised (0x10056309 then addObject, no init): its rounds run nothing
    CHECK(e.run("LOG^GET()").s == "f");
    CHECK(e.scene.getObject(name) == nullptr);
}

TEST_CASE("@RUNONTIMER: the interval goes to CXTimer::add unsigned, a negative one wraps (N 0x100415d0)") {
    Env e({"OBJECT=TICK", "TICK:TYPE=BEHAVIOUR", "TICK:CODE={}", "OBJECT=NAME", "NAME:TYPE=STRING"});
    e.run("NAME^SET(@RUNONTIMER(-1,0,\"TICK\",\"\"))");
    std::string name = e.run("NAME^GET()").s;
    auto* b = e.scene.getObject(name);
    REQUIRE(b);
    auto* t = e.eng.timers().find(b);
    REQUIRE(t);
    CHECK(t->elapse == 0xffffffffu);
    // 0xffffffff * (count + 1) + start is start - count - 1: due at once, and again every pass
    uint32_t start = t->start;
    e.eng.timers().poll();
    CHECK(t->count == 1u);
    e.eng.timers().poll();
    CHECK(t->count == 2u);
    CHECK(t->start == start);
    // about -2^31: start + 2^31 - 1 for the first round, weeks away
    e.run("NAME^SET(@RUNONTIMER(-2147483647,0,\"TICK\",\"\"))");
    auto* t2 = e.eng.timers().find(e.scene.getObject(e.run("NAME^GET()").s));
    REQUIRE(t2);
    CHECK(t2->elapse == 0x80000001u);
    e.clk.t += 100000;
    e.eng.timers().poll();
    CHECK(t2->count == 0u);
}

TEST_CASE("@RUNONTIMER: the copy goes into CPublicTrash, whose 10 s sweep frees it, skipping the slot after (N 0x10100930)") {
    Env e({"OBJECT=TICK", "TICK:TYPE=BEHAVIOUR", "TICK:CODE={}", "OBJECT=NAME", "NAME:TYPE=STRING"});
    auto& trash = e.eng.publicTrash;
    size_t before = trash.size();
    e.run("NAME^SET(@RUNONTIMER(100,1,\"TICK\",\"\"))");
    e.run("NAME^SET(@RUNONTIMER(100,1,\"TICK\",\"\"))");
    CHECK(trash.size() == before + 2);
    // both rounds end: out of the scene, set to delete, still in the trash
    e.clk.t += 100;
    e.eng.timers().poll();
    CHECK(trash.size() == before + 2);
    // the trash's own entry was added first (the CWindow ctor) and is due 10000 ms after it
    e.clk.t += 10000;
    e.eng.timers().poll();
    // the first goes, the one moved into its slot waits for the next sweep
    CHECK(trash.size() == before + 1);
    e.clk.t += 10000;
    e.eng.timers().poll();
    CHECK(trash.size() == before);
}

TEST_CASE("BEHAVIOUR^BREAK takes the behaviour out of its container") {
    Env e({"OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={}"});
    e.run("B^BREAK()");
    CHECK(e.scene.getObject("B") == nullptr);
}

TEST_CASE("@VALUE, @GETCURRENTSCENE, @GETAPPLICATIONNAME, @CREATE, @MSGBOX") {
    Container app{nullptr, "GAME", objects::TApplication};
    Env e({"OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=7", "OBJECT=OUT", "OUT:TYPE=STRING"});
    e.scene.setParent(&app);
    CHECK(e.run("@VALUE(\"V\")").i == 7);
    e.run("OUT^SET(@GETCURRENTSCENE())");
    CHECK(e.run("OUT^GET()").s == "S");
    e.run("OUT^SET(@GETAPPLICATIONNAME())");
    CHECK(e.run("OUT^GET()").s == "GAME");
    e.run("@CREATE(\"ANIMO\",\"NEWANN\")");
    REQUIRE(e.scene.getObject("NEWANN"));
    CHECK(e.scene.getObject("NEWANN")->type() == objects::TAnimo);
    e.run("@CREATE(\"TIMER\",\"NOPE\")");  // only the four graphics/sound types
    CHECK(e.scene.getObject("NOPE") == nullptr);
    e.run("@MSGBOX(\"hi\")");
}

TEST_CASE("guards: a step that never reaches the end stops by default; recursion stops at 400 unless strict") {
    Env e({"OBJECT=N", "N:TYPE=INTEGER", "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={N^INC();}",
           "OBJECT=R", "R:TYPE=BEHAVIOUR", "R:CODE={N^INC();@IF(\"N\",\"<\",\"600\",\"R\",\"\");}"});
    objects::strictMode() = false;
    e.run("B^RUNLOOPED(0,5,0)");  // the dll spins here: a million rounds that do not count up end it
    CHECK(e.run("N^GET()").i == 1000001);
    e.run("N^SET(0)");
    e.run("R^RUN()");
    CHECK(e.run("N^GET()").i < 600);  // cut off by the depth guard
    // strict: the dll recurses all the way (its stack holds 600 of these)
    objects::strictMode() = true;
    e.run("N^SET(0)");
    e.run("R^RUN()");
    CHECK(e.run("N^GET()").i == 600);
    objects::strictMode() = false;
}

TEST_CASE("@CONV, @BOOL/@DOUBLE/@STRING, @WHILE, @ONEBREAK, @CONTINUE") {
    Env e({"OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=0", "OBJECT=LOG", "LOG:TYPE=STRING",
           "OBJECT=W", "W:TYPE=BEHAVIOUR", "W:CODE={N^INC();@BREAK();}",
           "OBJECT=C", "C:TYPE=BEHAVIOUR", "C:CODE={LOG^SET([LOG+\"a\"]);@CONTINUE();LOG^SET([LOG+\"b\"]);}",
           "OBJECT=O", "O:TYPE=BEHAVIOUR", "O:CODE={LOG^SET([LOG+\"x\"]);@ONEBREAK();LOG^SET([LOG+\"y\"]);}",
           "OBJECT=P", "P:TYPE=BEHAVIOUR", "P:CODE={O^RUN();LOG^SET([LOG+\"z\"]);}"});
    CHECK(e.run("@CONV(\"12\",\"INTEGER\")").type == script::VType::Int);
    CHECK(e.run("@CONV(\"12\",\"INTEGER\")").i == 12);
    CHECK(e.run("@CONV(7,\"STRING\")").s == "7");
    CHECK(e.run("@CONV(1,\"NOPE\")").isNull());  // a crash in the dll, nothing under the guards
    e.run("@BOOL(\"BB\",TRUE)");
    CHECK(e.run("BB^GET()").b);
    e.run("@DOUBLE(\"DD\",2.5)");
    CHECK(e.run("DD^GET()").d == doctest::Approx(2.5));
    e.run("@STRING(\"SS\",\"q\")");
    CHECK(e.run("SS^GET()").s == "q");
    // the run result is not looked at: a break inside does not end the loop
    e.run("@WHILE(\"N\",\"<\",\"3\",\"W\")");
    CHECK(e.run("N^GET()").i == 3);
    // CONTINUE and ONEBREAK end only the behaviour they run in
    e.run("C^RUN()");
    CHECK(e.run("LOG^GET()").s == "a");
    e.run("LOG^SET(\"\")");
    e.run("P^RUN()");
    CHECK(e.run("LOG^GET()").s == "xz");
}
