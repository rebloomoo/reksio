// variable / TIMER / ARRAY / STRUCT / scene runner / APPLICATION methods against the dll
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/scene.h"
#include "objects/container.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"
#include <limits>

#include <cmath>
#include <filesystem>

using namespace bloomoo;
using objects::Container;
using script::VType;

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
    script::Value get(const std::string& n) { return scene.getObject(n)->value(); }
};

// a variable V of the given type with change counters: N counts ONCHANGED, B ONBRUTALCHANGED
std::vector<std::string> counted(const std::string& type, const std::string& value) {
    return {"OBJECT=N", "N:TYPE=INTEGER", "OBJECT=B", "B:TYPE=INTEGER",
            "OBJECT=V", "V:TYPE=" + type, "V:VALUE=" + value,
            "V:ONCHANGED={N^INC();}", "V:ONBRUTALCHANGED={B^INC();}"};
}

struct AppEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    std::unique_ptr<engine::Application> app;
    engine::SceneBase* a = nullptr;
    engine::SceneBase* b = nullptr;
    script::Ctx ctx;
    AppEnv() {
        auto def = script::parseCnvLines({
            "OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=EP", "APP:STARTWITH=EP",
            "OBJECT=EP", "EP:TYPE=EPISODE", "EP:SCENES=A,B", "EP:STARTWITH=A",
            "OBJECT=A", "A:TYPE=SCENE",
            "OBJECT=B", "B:TYPE=SCENE",
        });
        app = engine::loadApplication(eng, def);
        app->initialize(nullptr);
        a = app->subs[0]->subs[0];
        b = app->subs[0]->subs[1];
    }
    void objects(Container* c, const std::vector<std::string>& lines) {
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(c, f));
    }
    script::Value run(Container* in, const std::string& s) {
        ctx.cont = in;
        return script::runText(s, ctx);
    }
};
}

// ---- variables ------------------------------------------------------------------

TEST_CASE("DEC: int wraps, double -1.0, string untouched, bool toggles (vcall dec, null result)") {
    Env i(counted("INTEGER", "-2147483648"));
    CHECK(i.run("V^DEC()").isNull());
    CHECK(i.get("V").i == 2147483647);
    CHECK(i.get("N").i == 1);  // onChange(true)
    CHECK(i.get("B").i == 1);

    Env d(counted("DOUBLE", "0.5"));
    d.run("V^DEC()");
    CHECK(d.get("V").d == -0.5);
    CHECK(d.get("N").i == 1);

    Env s(counted("STRING", "abc"));
    s.run("V^DEC()");
    CHECK(s.get("V").s == "abc");
    CHECK(s.get("N").i == 0);  // CMC_String::dec is empty, no signal at all
    CHECK(s.get("B").i == 0);

    Env b(counted("BOOL", "TRUE"));
    b.run("V^DEC()");
    CHECK(!b.get("V").b);  // swap(0,0)
    CHECK(b.get("N").i == 1);
}

TEST_CASE("MUL: set(calculate(arg, 3)) per type") {
    Env i(counted("INTEGER", "65536"));
    CHECK(i.run("V^MUL(65536)").isNull());
    CHECK(i.get("V").i == 0);  // 32 bit wrap
    CHECK(i.get("N").i == 1);
    i.run("V^MUL(5)");  // 0 * 5 stays 0: only the brutal signal
    CHECK(i.get("N").i == 1);
    CHECK(i.get("B").i == 2);

    Env i2(counted("INTEGER", "7"));
    i2.run("V^MUL(2.5)");  // the argument converts to int first, half away from zero
    CHECK(i2.get("V").i == 21);

    Env d(counted("DOUBLE", "1.5"));
    d.run("V^MUL(3)");
    CHECK(d.get("V").d == 4.5);

    Env b(counted("BOOL", "FALSE"));
    b.run("V^MUL(TRUE)");  // * is or
    CHECK(b.get("V").b);

    Env s(counted("STRING", "ab"));
    s.run("V^MUL(3)");  // ops 2..5 keep the left side
    CHECK(s.get("V").s == "ab");
    CHECK(s.get("N").i == 0);
    CHECK(s.get("B").i == 1);
}

TEST_CASE("DIV: int truncates toward zero, double divides, bool and string keep their value") {
    Env i(counted("INTEGER", "-7"));
    CHECK(i.run("V^DIV(2)").isNull());
    CHECK(i.get("V").i == -3);
    CHECK(i.get("N").i == 1);
    // the dll faults on an int divide by zero (idiv); the rewrite gives 0
    i.run("V^DIV(0)");
    CHECK(i.get("V").i == 0);

    Env d(counted("DOUBLE", "7.0"));
    d.run("V^DIV(2)");
    CHECK(d.get("V").d == 3.5);
    d.run("V^DIV(0)");  // x87 with masked exceptions: inf
    CHECK(std::isinf(d.get("V").d));

    Env b(counted("BOOL", "TRUE"));
    b.run("V^DIV(FALSE)");
    CHECK(b.get("V").b);
    CHECK(b.get("N").i == 0);

    Env s(counted("STRING", "xy"));
    s.run("V^DIV(2)");
    CHECK(s.get("V").s == "xy");
}

TEST_CASE("MOD: int keeps the dividend's sign, double truncates both sides to int") {
    Env i(counted("INTEGER", "-7"));
    CHECK(i.run("V^MOD(3)").isNull());
    CHECK(i.get("V").i == -1);
    CHECK(i.get("N").i == 1);

    Env d(counted("DOUBLE", "7.9"));
    d.run("V^MOD(2.5)");  // _ftol: 7 % 2
    CHECK(d.get("V").d == 1.0);
    Env d2(counted("DOUBLE", "-7.5"));
    d2.run("V^MOD(2)");
    CHECK(d2.get("V").d == -1.0);

    Env b(counted("BOOL", "FALSE"));
    b.run("V^MOD(TRUE)");
    CHECK(!b.get("V").b);
}

TEST_CASE("SQRT: double result written back and returned, ONCHANGED only for NaN") {
    Env d(counted("DOUBLE", "16.0"));
    auto r = d.run("V^SQRT()");
    CHECK(r.type == VType::Dbl);
    CHECK(r.d == 4.0);
    CHECK(d.get("V").d == 4.0);
    // CMC_Double::setValue signals onChange(x != x)
    CHECK(d.get("N").i == 0);
    CHECK(d.get("B").i == 1);
    d.run("V^SQRT(99)");  // arguments ignored
    CHECK(d.get("V").d == 2.0);

    Env n(counted("DOUBLE", "-4.0"));
    n.run("V^SQRT()");
    CHECK(std::isnan(n.get("V").d));
    CHECK(n.get("N").i == 1);
}

TEST_CASE("COPYFILE: CopyFileA over an existing file, bool result, variable untouched") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_covvars";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    Env e({"OBJECT=S", "S:TYPE=STRING", "S:VALUE=keep"});
    REQUIRE(platform::vfs().put("t/a.txt", "hello"));
    REQUIRE(platform::vfs().put("t/b.txt", "old"));
    auto r = e.run("S^COPYFILE(\"$t\\a.txt\",\"$t\\b.txt\")");
    CHECK(r.type == VType::Bool);
    CHECK(r.b);
    auto d = platform::vfs().read("t/b.txt");
    REQUIRE(d);
    CHECK(*d == "hello");
    CHECK(e.get("S").s == "keep");
    CHECK(!e.run("S^COPYFILE(\"$t\\none.txt\",\"$t\\c.txt\")").b);
}

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#include <csignal>
#include "objects/behaviour.h"
// runs fn in a child with strict mode on; true when it aborted (strictCrash)
static bool varsAbortStrict(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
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

TEST_CASE("NETNOTIFY with no peer sends nothing; an object of another type named NETSERVER or NETCLIENT stops strict mode") {
    // CMC_Variable::onChange N 0x1009a400 / W 0x1009ab20: +0x68 +0x28 of NETSERVER, +0x64 +0x34 of NETCLIENT
    Env e({"OBJECT=NN", "NN:TYPE=INTEGER", "NN:NETNOTIFY=TRUE"});
    e.run("NN^SET(3)");
    CHECK(e.get("NN").i == 3);
    CHECK(!varsAbortStrict([&] { e.run("NN^SET(4)"); }));
    Env s({"OBJECT=NN", "NN:TYPE=INTEGER", "NN:NETNOTIFY=TRUE", "OBJECT=NETSERVER", "NETSERVER:TYPE=INTEGER"});
    s.run("NN^SET(3)");
    CHECK(varsAbortStrict([&] { s.run("NN^SET(4)"); }));
    Env c({"OBJECT=NN", "NN:TYPE=INTEGER", "NN:TOINI=FALSE", "NN:NETNOTIFY=TRUE", "OBJECT=NETCLIENT", "NETCLIENT:TYPE=STRING"});
    CHECK(varsAbortStrict([&] { c.run("NN^SET(4)"); }));
    // a plain variable does not look
    Env p({"OBJECT=NN", "NN:TYPE=INTEGER", "OBJECT=NETSERVER", "NETSERVER:TYPE=INTEGER"});
    CHECK(!varsAbortStrict([&] { p.run("NN^SET(4)"); }));
}
#endif

TEST_CASE("COPYFILE into a folder that is not there: N's CopyFileA fails, W makes the folder first") {
    // N CMC_Variable_Runner::copyFile 0x1009def0, W 0x1009e610 (MakeSureDirectoryPathExists 0x1009e793)
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_covvars_dirs";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    REQUIRE(platform::vfs().put("t/a.txt", "hello"));
    {
        Env e({"OBJECT=S", "S:TYPE=STRING"});
        CHECK(!e.run("S^COPYFILE(\"$t\\a.txt\",\"$new\\sub\\b.txt\")").b);
        CHECK(!platform::vfs().exists("new/sub/b.txt"));
        CHECK(!platform::vfs().dirExists("new"));
    }
    REQUIRE(engine::setGame("rikwa"));
    {
        Env e({"OBJECT=S", "S:TYPE=STRING"});
        CHECK(e.run("S^COPYFILE(\"$t\\a.txt\",\"$new\\sub\\b.txt\")").b);
        CHECK(*platform::vfs().read("new/sub/b.txt") == "hello");
        // a "~" left after resolveFileNameEx is cut, the rest is CopyFileA's name as it is
        CHECK(e.run("S^COPYFILE(\"~t\\a.txt\",\"~t\\d.txt\")").b);
        CHECK(*platform::vfs().read("t/d.txt") == "hello");
        CHECK(!e.run("S^COPYFILE(\"~$t\\a.txt\",\"~t\\e.txt\")").b);
    }
    engine::setGame("rikn");
}

TEST_CASE("a CFile write into a folder that is not there writes nothing, both games; the save folder itself is there") {
    // CFile::Open N 0x100f6600 / W 0x100f68f0: every fopen fails, +8 = 2000
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_covvars_nodir";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    CHECK(platform::vfs().dirExists(""));
    CHECK(platform::vfs().write("top.txt", "x"));
    CHECK(!platform::vfs().write("nope/a.txt", "x"));
    CHECK(!platform::vfs().exists("nope/a.txt"));
    // a folder the game ships (here one with a file in it) takes the write; the port's save
    // folder gets its own copy of the folder
    REQUIRE(platform::vfs().put("shipped/f.txt", "1"));
    CHECK(platform::vfs().write("shipped/g.txt", "2"));
    CHECK(*platform::vfs().read("shipped/g.txt") == "2");
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY"});
    e.run("AR^ADD(1)");
    e.run("AR^SAVE(\"$nope\\x.arr\")");
    CHECK(!platform::vfs().exists("nope/x.arr"));
    e.run("AR^SAVE(\"$shipped\\x.arr\")");
    CHECK(platform::vfs().exists("shipped/x.arr"));
}

TEST_CASE("CFile::Open tries the language subfolder copy first (getLocalFileName), the ini and CopyFileA do not") {
    // CLanguageOSVer::getLocalFileName N 0x100f91c0 / W 0x100f9910
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_covvars_lang";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    REQUIRE(platform::vfs().put("dane/x.txt", "plain"));
    REQUIRE(platform::vfs().put("dane/pol/x.txt", "polish"));
    REQUIRE(platform::vfs().put("dane/y.txt", "only plain"));
    const std::string keep = engine::languageFolder();
    engine::languageFolder() = "POL";
    CHECK(*platform::vfs().read("dane/x.txt") == "polish");
    CHECK(*platform::vfs().read("dane/y.txt") == "only plain");
    // a file of the root: its full name has the root's "\" before it
    REQUIRE(platform::vfs().put("r.txt", "root"));
    REQUIRE(platform::vfs().put("pol/r.txt", "polish root"));
    CHECK(*platform::vfs().read("r.txt") == "polish root");
    CHECK(*platform::vfs().readPlain("dane/x.txt") == "plain");
    // a write opens the copy too when it opens for reading
    CHECK(platform::vfs().write("dane/x.txt", "new"));
    CHECK(*platform::vfs().readPlain("dane/pol/x.txt") == "new");
    CHECK(*platform::vfs().readPlain("dane/x.txt") == "plain");
    engine::languageFolder() = "";
    CHECK(*platform::vfs().read("dane/x.txt") == "plain");
    engine::languageFolder() = keep;
}

// ---- TIMER ----------------------------------------------------------------------

TEST_CASE("TIMER DISABLE: stops ticking, keeps the tick count; ENABLE restarts from 0") {
    Env e({"OBJECT=N", "N:TYPE=INTEGER",
           "OBJECT=T", "T:TYPE=TIMER", "T:ELAPSE=100", "T:ONTICK={N^INC();}"});
    e.clk.t += 100;
    e.eng.timers().poll();
    CHECK(e.get("N").i == 1);
    CHECK(e.run("T^DISABLE()").isNull());
    e.clk.t += 100;
    e.eng.timers().poll();
    e.clk.t += 100;
    e.eng.timers().poll();
    CHECK(e.get("N").i == 1);
    CHECK(e.run("T^GETTICKS()").i == 1);  // disable only clears +0x50
    e.run("T^DISABLE()");                  // twice is harmless
    e.run("T^ENABLE()");
    CHECK(e.run("T^GETTICKS()").i == 0);
    e.clk.t += 100;
    e.eng.timers().poll();
    CHECK(e.get("N").i == 2);
    CHECK(e.run("T^GETTICKS()").i == 1);
}

// ---- ARRAY ----------------------------------------------------------------------

TEST_CASE("ARRAY REMOVEAT: only 0..size-1 removes") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY"});
    e.run("AR^ADD(10,20,30)");
    CHECK(e.run("AR^REMOVEAT(1)").isNull());
    CHECK(e.run("AR^GETSIZE()").i == 2);
    CHECK(e.run("AR^GET(1)").i == 30);
    e.run("AR^REMOVEAT(2)");
    e.run("AR^REMOVEAT(-1)");
    CHECK(e.run("AR^GETSIZE()").i == 2);
    e.run("AR^REMOVEAT(0)");
    CHECK(e.run("AR^GET(0)").i == 30);
}

TEST_CASE("ARRAY COPYTO: appends copies to the named array, does not clear it") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY", "OBJECT=TG", "TG:TYPE=ARRAY"});
    e.run("AR^ADD(1,\"x\")");
    e.run("TG^ADD(9)");
    CHECK(e.run("AR^COPYTO(\"TG\")").isNull());
    CHECK(e.run("TG^GETSIZE()").i == 3);
    CHECK(e.run("TG^GET(0)").i == 9);
    CHECK(e.run("TG^GET(1)").i == 1);
    CHECK(e.run("TG^GET(2)").s == "x");
    CHECK(e.run("AR^GETSIZE()").i == 2);
    e.run("AR^CHANGEAT(0,5)");  // the target holds copies
    CHECK(e.run("TG^GET(1)").i == 1);
    // the game's pattern: REMOVEALL then COPYTO
    e.run("TG^REMOVEALL()");
    e.run("AR^COPYTO(\"TG\")");
    CHECK(e.run("TG^GETSIZE()").i == 2);
    e.run("AR^COPYTO(\"NOPE\")");  // no target: nothing
}

// ---- STRUCT ---------------------------------------------------------------------

TEST_CASE("STRUCT GETFIELD: integer index, or the name after the last '_', case sensitive") {
    Env e({"OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=OBJ<STRING>,MY_X<INTEGER>"});
    e.run("ST^SET(\"a\",5)");
    CHECK(e.run("ST^GETFIELD(0)").s == "a");
    CHECK(e.run("ST^GETFIELD(1)").i == 5);
    CHECK(e.run("ST^GETFIELD(1)").type == VType::Int);
    CHECK(e.run("ST^GETFIELD(\"OBJ\")").s == "a");
    CHECK(e.run("ST^GETFIELD(\"obj\")").isNull());
    // variable ST_MY_X answers to "X" only
    CHECK(e.run("ST^GETFIELD(\"X\")").i == 5);
    CHECK(e.run("ST^GETFIELD(\"MY_X\")").isNull());
    CHECK(e.run("ST^GETFIELD(\"1\")").isNull());  // a string argument is a name
}

// ---- scene runner ---------------------------------------------------------------

TEST_CASE("REMOVECLONES: range in the scene itself, -1 means 1 / clone count, count kept") {
    AppEnv e;
    e.objects(e.a, {"OBJECT=AR", "AR:TYPE=ARRAY"});
    e.run(e.a, "AR^CLONE(4)");
    REQUIRE(e.a->getObject("AR_4"));
    // called from scene B: the lookup still goes through A
    e.run(e.b, "A^REMOVECLONES(\"AR\",2,3)");
    CHECK(e.a->getLocal("AR_1"));
    CHECK(!e.a->getLocal("AR_2"));
    CHECK(!e.a->getLocal("AR_3"));
    CHECK(e.a->getLocal("AR_4"));
    CHECK(e.run(e.a, "AR^GETCLONESNO()").i == 4);
    e.run(e.a, "A^REMOVECLONES(\"AR\",-1,-1)");
    CHECK(!e.a->getLocal("AR_1"));
    CHECK(!e.a->getLocal("AR_4"));
    CHECK(e.a->getLocal("AR"));
}

// ---- APPLICATION ----------------------------------------------------------------

TEST_CASE("APPLICATION EXIT: quit flag, then ONEXIT") {
    AppEnv e;
    e.objects(e.a, {"OBJECT=N", "N:TYPE=INTEGER", "OBJECT=BX", "BX:TYPE=BEHAVIOUR", "BX:CODE={N^INC();}"});
    e.run(e.a, "APP^ADDBEHAVIOUR(\"ONEXIT\",\"BX\")");
    CHECK(!e.app->exitRequested);
    CHECK(e.run(e.a, "APP^EXIT()").isNull());
    CHECK(e.app->exitRequested);
    CHECK(e.a->getObject("N")->value().i == 1);
}

TEST_CASE("APPLICATION RUNENV: scene from the application, behaviour from that scene") {
    AppEnv e;
    e.objects(e.a, {"OBJECT=V", "V:TYPE=INTEGER", "OBJECT=BEH", "BEH:TYPE=BEHAVIOUR", "BEH:CODE={V^ADD(5);}"});
    e.objects(e.b, {"OBJECT=V", "V:TYPE=INTEGER"});
    CHECK(e.run(e.b, "APP^RUNENV(\"A\",\"BEH\")").isNull());
    CHECK(e.a->getObject("V")->value().i == 5);
    CHECK(e.b->getObject("V")->value().i == 0);
    // the behaviour keeps its own container afterwards
    CHECK(e.a->getObject("BEH")->container() == e.a);
    e.run(e.b, "APP^RUNENV(\"NOPE\",\"BEH\")");
    e.run(e.b, "APP^RUNENV(\"B\",\"BEH\")");  // B has no BEH
    e.run(e.b, "APP^RUNENV(\"A\")");
    CHECK(e.a->getObject("V")->value().i == 5);
}

// the second audit's readings against the listing
TEST_CASE("DOUBLE: ROUND tests the hundredths, compare with a nan is 1, mod through _ftol (0x1009c590, 0x10053701)") {
    using script::Value;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    CHECK(Value::ofDbl(nan).compare(Value::ofDbl(1.0)) == 1);
    CHECK(Value::ofDbl(1.0).compare(Value::ofDbl(nan)) == 1);
    CHECK(Value::ofDbl(1.0).compare(Value::ofDbl(2.0)) == -1);
    CHECK(script::roundHalfAway(nan) == (int)0x80000000u);
    CHECK(script::roundHalfAway(2.5) == 3);
    CHECK(script::roundHalfAway(-2.5) == -3);
}
