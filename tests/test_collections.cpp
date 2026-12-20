// ARRAY / MULTIARRAY / GROUP / CNVLOADER against the dll rules
#include <doctest.h>

#include "engine/engine.h"
#include "objects/collections.h"
#include "objects/misc.h"
#include "objects/container.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <filesystem>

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
void freshSaves() {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_coll";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("t");  // the game's folder the saves go into
}
}

TEST_CASE("ARRAY: typed elements, NULL outside, CHANGEAT takes the new type, FIND by equality") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY", "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=7"});
    e.run("AR^ADD(1,\"ab\",I,TRUE)");
    CHECK(e.run("AR^GETSIZE()").i == 4);
    CHECK(e.run("AR^GET(2)").type == script::VType::Int);
    CHECK(e.run("AR^GET(2)").i == 7);
    CHECK(e.run("AR^GET(4)").s == "NULL");
    CHECK(e.run("AR^GET(-1)").s == "NULL");
    CHECK(e.run("AR^FIND(\"AB\")").i == 1);  // strings compare without case
    CHECK(e.run("AR^FIND(\"nope\")").i == -1);
    // a bool element equals any non zero number, the element's own type decides
    CHECK(e.run("AR^FIND(99)").i == 3);
    e.run("AR^CHANGEAT(0,\"x\")");
    CHECK(e.run("AR^GET(0)").type == script::VType::Str);
    e.run("AR^CHANGEAT(9,5)");  // past the end: nothing
    CHECK(e.run("AR^GETSIZE()").i == 4);
    e.run("AR^REMOVE(7)");
    CHECK(e.run("AR^GETSIZE()").i == 3);
    CHECK(e.run("AR^CONTAINS(TRUE)").b);
    e.run("AR^REMOVEALL()");
    e.run("AR^ADD(2,3,4)");
    CHECK(e.run("AR^GETSUMVALUE()").i == 9);
}

TEST_CASE("ARRAY files: save then load round trip, and a real game .arr") {
    freshSaves();
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY", "OBJECT=B", "B:TYPE=ARRAY"});
    e.run("AR^ADD(-5,\"zz\",TRUE)");
    e.run("AR^SAVE(\"$t\\a.arr\")");
    auto d = platform::vfs().read("t/a.arr");
    REQUIRE(d);
    CHECK(d->size() == 4 + 8 + 4 + 4 + 2 + 8);
    e.run("B^LOAD(\"$t\\a.arr\")");
    CHECK(e.run("B^GET(0)").i == -5);
    CHECK(e.run("B^GET(1)").s == "zz");
    CHECK(e.run("B^GET(2)").b);
#ifdef BLOOMOO_GAME_DIR
    REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
    e.run("B^LOAD(\"$DANE\\GAME\\PRZYGODA\\EIFELTOWER\\MAPA1.ARR\")");
    CHECK(e.run("B^GETSIZE()").i == 532);
    CHECK(e.run("B^GET(0)").type == script::VType::Int);
#endif
}

TEST_CASE("MULTIARRAY: values by coordinates, unset cells read NULL") {
    Env e({"OBJECT=M", "M:TYPE=MULTIARRAY", "M:DIMENSIONS=2"});
    e.run("M^SET(3,4,\"RR\")");
    e.run("M^SET(0,0,5)");
    CHECK(e.run("M^GET(3,4)").s == "RR");
    CHECK(e.run("M^GET(0,0)").i == 5);
    CHECK(e.run("M^GET(4,3)").s == "NULL");
}

TEST_CASE("MULTIARRAY: cell -1 hands back no object, a SET on it changes nothing") {
    Env e({"OBJECT=M", "M:TYPE=MULTIARRAY", "M:DIMENSIONS=2", "OBJECT=K", "K:TYPE=INTEGER", "K:VALUE=-77"});
    e.run("K^SET(M^GET(-1,0))");
    CHECK(e.run("K^GET()").i == -77);
    e.run("K^SET(M^GET(0,-1))");
    CHECK(e.run("K^GET()").i == 0);
}

TEST_CASE("GROUP: ADD keeps existing objects once, ADDCLONES is inclusive, other calls go to all") {
    Env e({"OBJECT=A", "A:TYPE=INTEGER", "OBJECT=A_1", "A_1:TYPE=INTEGER", "OBJECT=A_2", "A_2:TYPE=INTEGER",
           "OBJECT=G", "G:TYPE=GROUP"});
    e.run("G^ADD(\"A\",\"A\",\"MISSING\")");
    CHECK(e.run("G^GETSIZE()").i == 1);
    e.run("G^ADDCLONES(\"A\",1,2)");
    CHECK(e.run("G^GETSIZE()").i == 3);
    e.run("G^SET(4)");
    CHECK(e.scene.getObject("A_2")->value().i == 4);
    CHECK(e.scene.getObject("A")->value().i == 4);
    e.run("G^REMOVE(\"A_1\")");
    e.run("G^ADD(1)");  // forwarded? no: ADD is the group's own method
    CHECK(e.run("G^GETSIZE()").i == 2);
}

TEST_CASE("CNVLOADER brings a file's objects into the scene") {
    freshSaves();
    platform::vfs().put("t/more.cnv", "OBJECT=X\nX:TYPE=INTEGER\nX:VALUE=12\n");
    // the application makes the one CNVLOADER (CMC_Application::initialize 0x100044a8); an
    // element of that type makes nothing
    Env e({"OBJECT=CNVLOADER", "CNVLOADER:TYPE=CNVLOADER"});
    e.scene.adopt(std::make_unique<objects::CnvLoader>(&e.scene, nullptr));
    e.run("CNVLOADER^LOAD(\"$t\\more.cnv\")");
    REQUIRE(e.scene.getObject("X"));
    CHECK(e.scene.getObject("X")->value().i == 12);
}

TEST_CASE("THIS in a signal handler is the object that raised it, GAME reaches the application") {
    Env e({"OBJECT=A", "A:TYPE=INTEGER", "A:ONBRUTALCHANGED={LOG^SET(THIS^GETNAME());}",
           "OBJECT=LOG", "LOG:TYPE=STRING"});
    e.run("A^SET(3)");
    CHECK(e.run("LOG^GET()").s == "A");
    // the application is in its own table (CMC_Scene ctor 0x10080e50, addObject(this))
    Container app{nullptr, "GAME", objects::TApplication};
    app.addObject(&app, false);
    Container ep{&app, "EP", objects::TEpisode};
    CHECK(ep.getObject("GAME") == &app);
    CHECK(ep.getObject("NOPE") == nullptr);
}

TEST_CASE("THIS inside an @IF condition is the signalling object (CUTSCENKI's BEHFINISHEDANN)") {
    Env e({"OBJECT=SENDINGOBJ", "SENDINGOBJ:TYPE=STRING", "SENDINGOBJ:VALUE=ANN3",
           "OBJECT=LOG", "LOG:TYPE=STRING",
           "OBJECT=OK", "OK:TYPE=BEHAVIOUR", "OK:CODE={LOG^SET(\"next\");}",
           "OBJECT=ANN3", "ANN3:TYPE=GROUP"});
    // the handler runs for ANN3 (its ONFINISHED), a group stands in for the animo here
    e.ctx.self = e.scene.getObject("ANN3");
    e.run("@IF(\"SENDINGOBJ\",\"_\",THIS^GETNAME(),\"OK\",\"\")");
    CHECK(e.run("LOG^GET()").s == "next");
    e.run("LOG^SET(\"\")");
    e.run("@IF(\"SENDINGOBJ'THIS^GETNAME()\",\"OK\",\"\")");
    CHECK(e.run("LOG^GET()").s == "next");
}

TEST_CASE("toString slot (vt 0x1c): the name, the variables' text, \"Filter\" and a GROUP's members joined") {
    Env e({"OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=7", "OBJECT=S", "S:TYPE=STRING", "S:VALUE=x",
           "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={}", "OBJECT=F", "F:TYPE=STATICFILTER", "F:ACTION=ROTATE",
           "OBJECT=G", "G:TYPE=GROUP", "OBJECT=H", "H:TYPE=GROUP"});
    CHECK(e.scene.getObject("A")->toString() == "7");
    CHECK(e.scene.getObject("S")->toString() == "x");
    // CMC_Object::toString 0x10078df0: a copy of the name
    CHECK(e.scene.getObject("B")->toString() == "B");
    CHECK(e.scene.getObject("F")->toString() == "Filter");
    CHECK(e.scene.getObject("G")->toString() == "");
    e.run("H^ADD(\"S\")");
    e.run("G^ADD(\"A\",\"B\",\"F\",\"H\")");
    CHECK(e.scene.getObject("G")->toString() == "7,B,Filter,x");
    objects::CxBuf b = e.scene.getObject("G")->toStringBuf();
    CHECK(b.len == 12);
}
