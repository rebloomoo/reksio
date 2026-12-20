// a handler whose behaviour was deleted, per dll (read with rea ghidra): a condition's kept ONRUNTIMESUCCESS /
// ONRUNTIMEFAILED pair, and CNVLOADER RELEASE against a member whose ONDONE handler it has deleted already:
// rikn 0x1004eb10 / rikwa 0x1004ef90 / riwc 0x100614c0 / ric 0x1005c140 delete the group's BEHAVIOURs, then give each
// member done(false), whose ONDONE calls the freed behaviour (CMC_Object::onSignal); riu 0x10045c20 goes through the
// members in order; risp 0x1002e2c0 removes nothing
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/misc.h"
#include "objects/strictaddr.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <csignal>
#include <filesystem>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;
using objects::Container;
using objects::Object;

namespace {
struct Row {
    const engine::GameProfile* was;
    explicit Row(const engine::GameProfile* g) : was(engine::swapGame(g)) {}
    ~Row() { engine::swapGame(was); }
};

// a scene with the counter N and its CNVLOADER; the file is t/z.cnv, name what a script calls it
struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    std::string name;
    explicit Env(const std::string& file, std::string n = "$t\\z.cnv") : name(std::move(n)) {
        auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_cnvrel";
        std::filesystem::remove_all(dir);
        platform::vfs().setSaveDir(dir.string());
        platform::vfs().putDir("t");
        platform::vfs().put("t/z.cnv", file);
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines({"OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=0"}));
        eng.initObjects(eng.createObjects(&scene, f));
        scene.adopt(std::make_unique<objects::CnvLoader>(&scene, nullptr));
    }
    void load() { script::runText("CNVLOADER^LOAD(\"" + name + "\")", ctx); }
    void release() { script::runText("CNVLOADER^RELEASE(\"" + name + "\")", ctx); }
    int64_t n() { return scene.getObject("N")->value().toInt(); }
};

// whether fn stops in strict mode (strictCrash), run in a child
bool strictStops(const std::function<void()>& fn) {
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}

const char* kInline = "OBJECT=ZV\nZV:TYPE=INTEGER\nZV:ONDONE={N^ADD(1);}\n";
// the behaviour an element of the file, after the member that names it (not made yet when the member is: no
// handler) and before it
const char* kNamedAfter = "OBJECT=ZV\nZV:TYPE=INTEGER\nZV:ONDONE=ZB\nOBJECT=ZB\nZB:TYPE=BEHAVIOUR\nZB:CODE={N^ADD(1);}\n";
const char* kNamedBefore = "OBJECT=ZB\nZB:TYPE=BEHAVIOUR\nZB:CODE={N^ADD(1);}\nOBJECT=ZV\nZV:TYPE=INTEGER\nZV:ONDONE=ZB\n";
const char* kPlain = "OBJECT=ZV\nZV:TYPE=INTEGER\n";

// the dlls that delete the behaviours first
void behavioursFirst(const engine::GameProfile* g) {
    Row r(g);
    for (const char* file : {kInline, kNamedBefore}) {
        CAPTURE(file);
        Env e(file);
        e.load();
        REQUIRE(e.scene.getObject("ZV"));
        REQUIRE(e.scene.getObject("ZV")->signalFlag("ONDONE"));
        e.release();
        // the freed behaviour is not run
        CHECK(e.n() == 0);
        CHECK(!e.scene.getObject("ZV"));
        CHECK(!e.scene.getObject("$t\\z.cnv"));
        // the dll calls through the freed block
        CHECK(strictStops([&] {
            Env s(file);
            s.load();
            s.release();
        }));
    }
    // no ONDONE handler: nothing freed is touched
    for (const char* file : {kPlain, kNamedAfter})
        CHECK(!strictStops([&] {
            Env s(file);
            s.load();
            s.release();
        }));
}
}

TEST_CASE("rikn CMC_CNVLoader::release 0x1004eb10: a member's ONDONE after its behaviour was deleted (onSignal 0x100770a7)") {
    behavioursFirst(&engine::gameRikn);
}

TEST_CASE("rikwa CMC_CNVLoader::release 0x1004ef90: a member's ONDONE after its behaviour was deleted (onSignal 0x10077537)") {
    behavioursFirst(&engine::gameRikwa);
}

TEST_CASE("riwc CMC_CNVLoader::release 0x100614c0: a member's ONDONE after its behaviour was deleted (onSignal 0x1008c3b0)") {
    behavioursFirst(&engine::gameRiwc);
}

TEST_CASE("ric CMC_CNVLoader::release 0x1005c140: a member's ONDONE after its behaviour was deleted (onSignal 0x100846f0)") {
    behavioursFirst(&engine::gameRic);
}

// ric's ALCHEMY.CNV has ANNDODO:ONFINISHED^WLOSY_OGON_UCIEKA={...} twice: initializeBehaviours 0x10084a10 makes
// beh_ANNDODO_ONFINISHED^WLOSY_OGON_UCIEKA for each and lists both in +0x30, CMC_ObjectsContainer::addObject
// 0x10086640 deletes the first when the second comes. CMC_CNVLoader::load 0x1005bf20 gives every entry of the list
// to CMC_Groupped::add 0x1006fbb0, which is the vector's contains and add of the pointer: nothing of the freed one is
// read there (the port read its name: a use after free, the statesweep's ARCADE-ALCHEMY crash)
void sameBehaviourTwice(const engine::GameProfile* g) {
    Row r(g);
    const char* file = "OBJECT=ZV\nZV:TYPE=INTEGER\nZV:ONCHANGED^1={N^ADD(1);}\nZV:ONCHANGED^1={N^ADD(2);}\n";
    Env e(file);
    e.load();
    Object* zv = e.scene.getObject("ZV");
    REQUIRE(zv);
    REQUIRE(zv->tmpBehList().size() == 2);
    auto& list = zv->tmpBehList();
    CHECK(!Object::alive(list[0].p, list[0].uid));
    CHECK(Object::alive(list[1].p, list[1].uid));
    auto* grp = dynamic_cast<objects::Group*>(e.scene.getObject("$t\\z.cnv"));
    REQUIRE(grp);
    // the member, the freed one (kept, no name, no container), the second behaviour
    REQUIRE(grp->members.size() == 3);
    CHECK(grp->live(grp->members[0]) == zv);
    CHECK(grp->members[1].obj == list[0].p);
    CHECK(grp->members[1].where == nullptr);
    CHECK(!grp->live(grp->members[1]));
    CHECK(grp->live(grp->members[2]) == list[1].p);
    CHECK(grp->live(grp->members[2])->name() == "beh_ZV_ONCHANGED^1");
    // the load itself stops nowhere, strict or not
    CHECK(!strictStops([&] {
        Env s(file);
        s.load();
    }));
}

TEST_CASE("ric CMC_CNVLoader::load 0x1005bf20: a property's behaviour made twice, the first freed in the list") {
    sameBehaviourTwice(&engine::gameRic);
}

TEST_CASE("rikn CMC_CNVLoader::load: a property's behaviour made twice, the first freed in the list") {
    sameBehaviourTwice(&engine::gameRikn);
}

TEST_CASE("riu CMC_CNVLoader::release 0x10045c20: members in order, only a BEHAVIOUR member ahead is freed by the done") {
    Row r(&engine::gameRiu);
    {
        // the inline behaviour is the scene's, not the group's: alive, ONDONE runs
        Env e(kInline);
        e.load();
        e.release();
        CHECK(e.n() == 1);
        CHECK(!e.scene.getObject("ZV"));
    }
    {
        // the member first: no handler
        Env e(kNamedAfter);
        e.load();
        e.release();
        CHECK(e.n() == 0);
    }
    {
        // the behaviour first: deleted when the member's done calls it (onSignal 0x1005eb60)
        Env e(kNamedBefore);
        e.load();
        e.release();
        CHECK(e.n() == 0);
        CHECK(!e.scene.getObject("ZV"));
    }
    CHECK(strictStops([&] {
        Env s(kNamedBefore);
        s.load();
        s.release();
    }));
    CHECK(!strictStops([&] {
        Env s(kNamedAfter);
        s.load();
        s.release();
    }));
}

TEST_CASE("risp CMC_CNVLoader::load 0x1002e160: the group's ctor reads the name of a null element (0x10036d70)") {
    Row r(&engine::gameRisp);
    // no "$" names in PIKLib61
    const char* name = "t\\z.cnv";
    Env e(kPlain, name);
    e.load();
    // nothing is made before the read
    CHECK(!e.scene.getObject("ZV"));
    CHECK(!e.scene.getObject(name));
    CHECK(strictStops([&] {
        Env s(kPlain, name);
        s.load();
    }));
    // no element, or no file: nothing, no group
    CHECK(!strictStops([&] {
        Env s("", name);
        s.load();
        script::runText("CNVLOADER^LOAD(\"t\\none.cnv\")", s.ctx);
    }));
}

TEST_CASE("risp CMC_CNVLoader::release 0x1002e2c0: CMC_Scene::removeObject is the empty 0x10062de0, nothing leaves") {
    Row r(&engine::gameRisp);
    auto group = [](Env& e) {
        auto g = std::make_unique<objects::Group>(&e.scene, "G");
        g->add(e.scene.getObject("N"), &e.scene);
        e.scene.adopt(std::move(g));
    };
    Env e(kPlain);
    group(e);
    script::runText("CNVLOADER^RELEASE(\"G\")", e.ctx);
    // no done, no delete: the member and the group stay
    CHECK(e.scene.getObject("N"));
    CHECK(dynamic_cast<objects::Group*>(e.scene.getObject("G")));
    CHECK(!strictStops([&] {
        Env s(kPlain);
        group(s);
        script::runText("CNVLOADER^RELEASE(\"G\")", s.ctx);
    }));
    // +0x48 of another type walked as the vector
    CHECK(strictStops([&] {
        Env s(kPlain);
        script::runText("CNVLOADER^RELEASE(\"N\")", s.ctx);
    }));
    script::runText("CNVLOADER^RELEASE(\"N\")", e.ctx);
    CHECK(e.scene.getObject("N"));
}

// ---- ONRUNTIMESUCCESS / ONRUNTIMEFAILED of a condition ------------------------------------------------------------

namespace {
// a condition K (V == 1) whose ONRUNTIMESUCCESS is the behaviour OK, made before it
struct CondEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    CondEnv() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(
            {"OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=0", "OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=1", "OBJECT=OK",
             "OK:TYPE=BEHAVIOUR", "OK:CODE={N^ADD(1);}", "OBJECT=K", "K:TYPE=CONDITION", "K:OPERAND1=V",
             "K:OPERATOR=EQUAL", "K:OPERAND2=1", "K:ONRUNTIMESUCCESS=OK", "OBJECT=KK", "KK:TYPE=COMPLEXCONDITION",
             "KK:CONDITION1=K", "KK:OPERATOR=AND", "KK:CONDITION2=K", "KK:ONRUNTIMESUCCESS=OK"}));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    void check(const char* k) { script::runText(std::string(k) + "^CHECK(TRUE)", ctx); }
    // OK deleted, the conditions keep the pair
    void drop() { scene.removeObject(scene.getObject("OK")); }
    int64_t n() { return scene.getObject("N")->value().toInt(); }
};

// the dlls whose condition keeps getBehaviour's pair and calls its behaviour
void pairFires(const engine::GameProfile* g) {
    Row r(g);
    CondEnv e;
    e.check("K");
    CHECK(e.n() == 1);
    e.check("KK");
    // both K inside are asked with their signals too, then KK's own handler
    CHECK(e.n() == 4);
    CHECK(!strictStops([&] {
        CondEnv s;
        s.check("K");
        s.check("KK");
    }));
    // the behaviour deleted: its vtable is read from the freed block
    e.drop();
    e.check("K");
    e.check("KK");
    CHECK(e.n() == 4);
    for (const char* k : {"K", "KK"})
        CHECK(strictStops([&] {
            CondEnv s;
            s.drop();
            s.check(k);
        }));
}
}

TEST_CASE("rikn / rikwa CMC_BasicCondition 0x10040290: getSingleBehaviour 0x10078020 keeps null, nothing to read") {
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa}) {
        Row r(g);
        CondEnv e;
        e.check("K");
        e.check("KK");
        CHECK(e.n() == 0);
        e.drop();
        CHECK(!strictStops([&] {
            CondEnv s;
            s.drop();
            s.check("K");
            s.check("KK");
        }));
    }
}

TEST_CASE("riwc CMC_Condition::valid 0x10063280 / CMC_ComplexCondition::valid 0x100621d0: the kept pair's behaviour runs") {
    pairFires(&engine::gameRiwc);
}

TEST_CASE("ric CMC_Condition::valid 0x1005e0a0 / CMC_ComplexCondition::valid 0x1005ceb0: the kept pair's behaviour runs") {
    pairFires(&engine::gameRic);
}

TEST_CASE("riu CMC_Condition::valid 0x10047570 / CMC_ComplexCondition::valid 0x10046820: the kept pair's behaviour runs") {
    pairFires(&engine::gameRiu);
}

TEST_CASE("risp CMC_Condition::valid 0x1002f0d0 / CMC_ComplexCondition::valid 0x1002e9f0: the kept pair's behaviour runs") {
    pairFires(&engine::gameRisp);
}

TEST_CASE("strict notes: a risp address is risp's own") {
    const char* msg = "CMC_Object::CMC_Object 0x10036d70 (getName of a null element)";
    char buf[512];
    objects::strictAddrNotes(msg, "risp", buf, sizeof buf);
    CHECK(std::string(buf).empty());
    objects::strictAddrNotes(msg, "rikn", buf, sizeof buf);
    CHECK(std::string(buf).find("is risp's address") != std::string::npos);
    // a shared message's address in risp's dll
    objects::strictAddrNotes("CMC_Condition::valid 0x100633ed", "risp", buf, sizeof buf);
    CHECK(std::string(buf).find("0x1002f0d0") != std::string::npos);
}
