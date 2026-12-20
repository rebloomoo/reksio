// SYSTEM, DIALOG, JOYSTICK, INTERNET, NET*, CONDITION / COMPLEXCONDITION checked against the
// CMC_*_Runner bodies of the dll
#include <doctest.h>

#include "engine/engine.h"
#include "objects/behaviour.h"
#include "objects/bloomooweb.h"
#include "objects/button.h"
#include "objects/condition.h"
#include "objects/container.h"
#include "objects/dialog.h"
#include "objects/image.h"
#include "objects/internet.h"
#include "objects/joystick.h"
#include "objects/misc.h"
#include "objects/net.h"
#include "objects/selfextract.h"
#include "objects/netio.h"
#include "objects/system.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <vorbis/vorbisenc.h>

#include <chrono>
#include <cmath>
#include <ctime>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <thread>

#include <SDL3/SDL_filesystem.h>
#ifndef _WIN32
#include <pwd.h>
#endif
#include <sys/wait.h>
#include <unistd.h>

#include "engine/game.h"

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
        load(lines);
    }
    void load(const std::vector<std::string>& lines) {
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    std::string log() { return run("LOG^GET()").s; }
};

// 2026-10-22 12:34:56 UTC, a Thursday
std::time_t fixedTime(int year = 2026, int mon = 10, int day = 22, int h = 12, int mi = 34, int s = 56) {
    std::tm t{};
    t.tm_year = year - 1900;
    t.tm_mon = mon - 1;
    t.tm_mday = day;
    t.tm_hour = h;
    t.tm_min = mi;
    t.tm_sec = s;
    return timegm(&t);
}

struct SysEnv : Env {
    SysEnv() : Env({"OBJECT=LOG", "LOG:TYPE=STRING"}) {
        scene.adopt(std::make_unique<objects::SystemObj>(&scene));
        objects::SystemObj::now() = [] { return fixedTime(); };
    }
    ~SysEnv() { objects::SystemObj::now() = [] { return std::time(nullptr); }; }
};

void freshSaves() {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_systypes";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
}

template <class F>
bool waitFor(F f, int ms = 3000) {
    auto t0 = std::chrono::steady_clock::now();
    while (!f()) {
        if (std::chrono::steady_clock::now() - t0 > std::chrono::milliseconds(ms)) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return true;
}
}

// ---- SYSTEM -------------------------------------------------------------------------

namespace {
bool sysAbortsStrict(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);  // keep the FILE alive: strictCrash still prints to it
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}
}

TEST_CASE("CBlooMooWEB registry: get / set / update / delete against the virtual one (N 0x100f3510 .. 0x100f3a40)") {
    namespace bm = objects::bmweb;
    bm::registry().clear();
    CHECK(bm::getRegistry(bm::HKCU, "A\\B", "X") == "");  // not open
    CHECK(bm::setRegistry(bm::HKCU, "A\\B", "X", "v1"));
    CHECK(bm::registry().exists(bm::HKCU, "A"));  // RegCreateKeyExA makes the keys above
    CHECK(bm::getRegistry(bm::HKCU, "a\\b", "x") == "v1");  // no case
    CHECK(bm::getRegistry(bm::HKLM, "A\\B", "X") == "");
    CHECK(bm::addRegistry(bm::HKCU, "A\\B", "X", "v2"));
    CHECK(bm::getRegistry(bm::HKCU, "A\\B", "X") == "v2");
    // KEY_READ: RegDeleteValueA is denied
    bm::deleteRegistry(bm::HKCU, "A\\B", "X");
    CHECK(bm::getRegistry(bm::HKCU, "A\\B", "X") == "v2");
    // 200 bytes with the terminator fit, 200 characters do not (ERROR_MORE_DATA)
    bm::setRegistry(bm::HKCU, "A\\B", "L", std::string(199, 'a'));
    CHECK(bm::getRegistry(bm::HKCU, "A\\B", "L").size() == 199);
    bm::setRegistry(bm::HKCU, "A\\B", "L", std::string(200, 'a'));
    CHECK(bm::getRegistry(bm::HKCU, "A\\B", "L") == "");
    // the subkeys first, then the key
    bm::setRegistry(bm::HKCU, "A\\B\\C", "Y", "1");
    CHECK_FALSE(bm::deleteRegistryKey(bm::HKCU, "Q"));
    CHECK(bm::deleteRegistryKey(bm::HKCU, "A\\B"));
    CHECK_FALSE(bm::registry().exists(bm::HKCU, "A\\B\\C"));
    CHECK(bm::registry().exists(bm::HKCU, "A"));
    bm::registry().clear();
}

TEST_CASE("SYSTEM INSTALL / UNINSTALL (N 0x10093620 / 0x10093780): CBlooMooWEB's keys, no file touched") {
    namespace bm = objects::bmweb;
    freshSaves();
    bm::registry().clear();
    SysEnv e;
    // the extract and the remove are refused: the strict build stops at once
    CHECK(sysAbortsStrict([&] { e.run("SYSTEM^INSTALL(\"gra\",\"Gra Pelna\")"); }));
    CHECK(sysAbortsStrict([&] { e.run("SYSTEM^UNINSTALL(\"gra\")"); }));
    if (objects::strictMode()) return;
    bm::setRegistry(bm::HKCU, "Software\\AidemMedia\\BlooMooWeb", "Path", "C:\\bmweb");
    bm::setRegistry(bm::HKCU, "Software\\AidemMedia\\BlooMooWeb", "File", "bmweb.exe");
    CHECK(e.run("SYSTEM^INSTALL(\"gra\",\"Gra Pelna\")").isNull());
    const std::string k = "Software\\AidemMedia\\BlooMooWeb\\gra";
    const std::string u = "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\BlooMooWEB_gra";
    CHECK(bm::getRegistry(bm::HKCU, k, "TimesPlayed") == "0");
    CHECK(bm::getRegistry(bm::HKCU, k, "TotalTime") == "0");
    CHECK(bm::getRegistry(bm::HKCU, k, "InstallTime") == std::to_string((int32_t)fixedTime()));
    CHECK(bm::getRegistry(bm::HKCU, k, "FullName") == "Gra Pelna");
    CHECK(bm::getRegistry(bm::HKLM, u, "DisplayName") == "BlooMooWEB - gra");
    CHECK(bm::getRegistry(bm::HKLM, u, "UninstallString") == "C:\\bmweb\\bmweb.exe -uninstall -game gra");
    // the folder there with an InstallTime: nothing again
    // a write needs its folder to exist, as fopen does (the saves family)
    platform::vfs().putDir(bm::sandbox());
    platform::vfs().putDir(std::string(bm::sandbox()) + "/gra");
    platform::vfs().write(std::string(bm::sandbox()) + "/gra/x.txt", "x");
    CHECK(bm::isDirectory("gra"));
    bm::setRegistry(bm::HKCU, k, "FullName", "kept");
    e.run("SYSTEM^INSTALL(\"gra\",\"Other\")");
    CHECK(bm::getRegistry(bm::HKCU, k, "FullName") == "kept");
    // uninstall: the folder stays (refused), both keys go
    e.run("SYSTEM^UNINSTALL(\"gra\")");
    CHECK_FALSE(bm::registry().exists(bm::HKCU, k));
    CHECK_FALSE(bm::registry().exists(bm::HKLM, u));
    CHECK(bm::registry().exists(bm::HKCU, "Software\\AidemMedia\\BlooMooWeb"));
    CHECK(platform::vfs().read(std::string(bm::sandbox()) + "/gra/x.txt"));
    bm::registry().clear();
    freshSaves();
}

TEST_CASE("SYSTEM: the built-in object, type 11000") {
    SysEnv e;
    auto* o = e.scene.getObject("SYSTEM");
    REQUIRE(o);
    CHECK(o->type() == objects::TSystem);
}

TEST_CASE("SYSTEM: the runner's switch has no default, CMC_Runner's methods are null too (N 0x10094dc0)") {
    SysEnv e;
    CHECK(e.run("SYSTEM^GETNAME()").isNull());
    CHECK(e.run("SYSTEM^ADDBEHAVIOUR(\"ONX\",\"B\")").isNull());
    CHECK(e.run("SYSTEM^NOSUCHMETHOD()").isNull());
    // what the table has still runs
    CHECK(e.run("SYSTEM^GETYEAR()").i == 2026);
}

TEST_CASE("SYSTEM^GETDATE: (year*100 + mon)*100 + mday - 999899, utc") {
    SysEnv e;
    CHECK(e.run("SYSTEM^GETDATE()").i == 261023);
}

TEST_CASE("SYSTEM^GETDATESTRING: an integer comes back (the text goes into a pooled INTEGER)") {
    SysEnv e;
    auto v = e.run("SYSTEM^GETDATESTRING()");
    CHECK(v.type == script::VType::Int);
    CHECK(v.i == 0);
}

TEST_CASE("SYSTEM^GETDAY and GETDAYOFWEEK: both mday + 1") {
    SysEnv e;
    CHECK(e.run("SYSTEM^GETDAY()").i == 23);
    CHECK(e.run("SYSTEM^GETDAYOFWEEK()").i == 23);
}

TEST_CASE("SYSTEM^GETDAYOFWEEKSTRING: the table read at wday + 1, Saturday past the end") {
    SysEnv e;
    CHECK(e.run("SYSTEM^GETDAYOFWEEKSTRING()").s == "Piatek");  // a Thursday
    objects::SystemObj::now() = [] { return fixedTime(2026, 10, 25); };  // Sunday
    CHECK(e.run("SYSTEM^GETDAYOFWEEKSTRING()").s == "Poniedzialek");
    objects::SystemObj::now() = [] { return fixedTime(2026, 10, 24); };  // Saturday: the dll crashes
    CHECK(e.run("SYSTEM^GETDAYOFWEEKSTRING()").s == "");
}

TEST_CASE("SYSTEM^GETMONTH and GETMONTHSTRING: mon + 1, the name one month on, December past the end") {
    SysEnv e;
    CHECK(e.run("SYSTEM^GETMONTH()").i == 10);
    CHECK(e.run("SYSTEM^GETMONTHSTRING()").s == "Listopad");
    objects::SystemObj::now() = [] { return fixedTime(2026, 1, 5); };
    CHECK(e.run("SYSTEM^GETMONTHSTRING()").s == "Luty");
    objects::SystemObj::now() = [] { return fixedTime(2026, 12, 5); };
    CHECK(e.run("SYSTEM^GETMONTHSTRING()").s == "");
}

TEST_CASE("SYSTEM^GETYEAR GETHOUR GETMINUTES GETSECONDS: gmtime fields") {
    SysEnv e;
    CHECK(e.run("SYSTEM^GETYEAR()").i == 2026);
    CHECK(e.run("SYSTEM^GETHOUR()").i == 12);
    CHECK(e.run("SYSTEM^GETMINUTES()").i == 34);
    CHECK(e.run("SYSTEM^GETSECONDS()").i == 56);
}

TEST_CASE("SYSTEM^GETTIMESTRING: a string of uninitialised bytes in the dll, empty here") {
    SysEnv e;
    auto v = e.run("SYSTEM^GETTIMESTRING()");
    CHECK(v.type == script::VType::Str);
    CHECK(v.s == "");
    // strict: a strcpy out of a malloc(hour) nobody wrote (N 0x10094d60)
    std::fflush(stdout);
    std::fflush(stderr);
    for (const char* call : {"SYSTEM^GETTIMESTRING()", "SYSTEM^GETDATESTRING()"}) {
        pid_t pid = fork();
        if (pid == 0) {
            std::signal(SIGABRT, SIG_DFL);
            std::fclose(stderr);
            objects::strictMode() = true;
            SysEnv c;
            c.run(call);
            _exit(0);
        }
        int st = 0;
        waitpid(pid, &st, 0);
        CHECK((WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT));
    }
}

TEST_CASE("SYSTEM^GETSYSTEMTIME: timeGetTime is the clock the timers read, the game clock (N 0x100932d0)") {
    SysEnv e;
    e.clk.t = 123456;
    CHECK(e.run("SYSTEM^GETSYSTEMTIME()").i == 123456);
    e.clk.t += 17;
    CHECK(e.run("SYSTEM^GETSYSTEMTIME()").i == 123473);
    // fast forward moves the game clock and so the answer, as it moves the timers
    e.eng.skipAhead(1000);
    CHECK(e.run("SYSTEM^GETSYSTEMTIME()").i == 124473);
    CHECK(e.eng.clock().now() == 124473u);
    // a DWORD past 2^31 reads as a negative INTEGER
    e.clk.t = 0x80000010u - 1000u;
    CHECK(e.run("SYSTEM^GETSYSTEMTIME()").i == (int)0x80000010u);
}

TEST_CASE("SYSTEM^GETMHZ: a fixed 3000 on every target and in every game that has it (an intended exception)") {
    // riu's and risp's runners have no GETMHZ
    for (const char* id : {"rikn", "rikwa", "riwc", "ric"}) {
        CAPTURE(id);
        REQUIRE(engine::setGame(id));
        SysEnv e;
        auto v = e.run("SYSTEM^GETMHZ()");
        CHECK(v.type == script::VType::Int);
        CHECK(v.i == 3000);
    }
    engine::setGame("rikn");
}

TEST_CASE("SYSTEM^DELAY: sleeps, returns nothing") {
    SysEnv e;
    auto t0 = std::chrono::steady_clock::now();
    auto v = e.run("SYSTEM^DELAY(20)");
    CHECK(v.isNull());
    CHECK(std::chrono::steady_clock::now() - t0 >= std::chrono::milliseconds(15));
    CHECK(e.run("SYSTEM^DELAY()").isNull());  // the dll reads past the arguments
}

TEST_CASE("SYSTEM^DELAY: Sleep((DWORD)n), a negative n hangs, only in strict mode (N 0x10093340)") {
    SysEnv e;
    // the guard: past 2^31 ms is not waited for
    auto t0 = std::chrono::steady_clock::now();
    CHECK(e.run("SYSTEM^DELAY(-1)").isNull());
    CHECK(e.run("SYSTEM^DELAY(-5)").isNull());
    CHECK(e.run("SYSTEM^DELAY(0)").isNull());
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(500));
    // strict: INFINITE. the child is still sleeping when it is killed
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::fclose(stderr);
        objects::strictMode() = true;
        SysEnv c;
        c.run("SYSTEM^DELAY(-1)");
        _exit(0);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    int st = 0;
    CHECK(waitpid(pid, &st, WNOHANG) == 0);
    kill(pid, SIGKILL);
    waitpid(pid, &st, 0);
}

TEST_CASE("SYSTEM: ISFILEEXIST, CREATEDIR, GETFOLDERLOCATION test the vector, no argument is no crash (N 0x100938b0)") {
    // the call entry's vector is CXVector(0x65, 0.75) with an argument text and null without: the
    // runners' +0x18 tests hold for any argument and fail without one
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::fclose(stderr);
        objects::strictMode() = true;
        SysEnv c;
        bool ok = !c.run("SYSTEM^ISFILEEXIST()").b && !c.run("SYSTEM^CREATEDIR()").b &&
                  c.run("SYSTEM^GETFOLDERLOCATION()").s == "ERROR";
        _exit(ok ? 0 : 3);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    CHECK(WIFEXITED(st));
    CHECK(WEXITSTATUS(st) == 0);
}

TEST_CASE("SYSTEM^COPYFILE: overwrite copy, false for a missing source") {
    freshSaves();
    SysEnv e;
    platform::vfs().put("sys/a.txt", "abc");
    platform::vfs().put("sys/b.txt", "old");
    CHECK(e.run("SYSTEM^COPYFILE(\"sys\\a.txt\",\"sys\\b.txt\")").b);
    CHECK(*platform::vfs().read("sys/b.txt") == "abc");
    CHECK_FALSE(e.run("SYSTEM^COPYFILE(\"sys\\none.txt\",\"sys\\c.txt\")").b);
}

TEST_CASE("SYSTEM^MINIMIZE: nothing without a window, null result") {
    SysEnv e;
    CHECK(e.run("SYSTEM^MINIMIZE()").isNull());
}

TEST_CASE("SYSTEM^ISCMDLINEPARAMETER / GETCMDLINEPARAMETER: -name or /name, case sensitive, the next token") {
    SysEnv e;
    objects::setCommandLine("\"game.exe\" -window /level 3 last", {"-window", "/level", "3", "last"});
    CHECK(e.run("SYSTEM^ISCMDLINEPARAMETER(\"window\")").b);
    CHECK(e.run("SYSTEM^ISCMDLINEPARAMETER(\"level\")").b);
    CHECK_FALSE(e.run("SYSTEM^ISCMDLINEPARAMETER(\"WINDOW\")").b);
    CHECK_FALSE(e.run("SYSTEM^ISCMDLINEPARAMETER(\"last\")").b);  // no dash
    CHECK(e.run("SYSTEM^GETCMDLINEPARAMETER(\"level\")").s == "3");
    CHECK(e.run("SYSTEM^GETCMDLINEPARAMETER(\"window\")").s == "/level");
    CHECK(e.run("SYSTEM^GETCMDLINEPARAMETER(\"last\")").s == "");  // not a parameter
    objects::setCommandLine("\"game.exe\" -end", {"-end"});
    CHECK(e.run("SYSTEM^GETCMDLINEPARAMETER(\"end\")").s == "");  // nothing after it
    objects::setCommandLine("", {});
}

TEST_CASE("SYSTEM^GETCOMMANDLINE: the whole line, program quoted") {
    SysEnv e;
    char a0[] = "game.exe", a1[] = "-x", a2[] = "two words";
    char* argv[] = {a0, a1, a2};
    objects::setCommandLine(3, argv);
    CHECK(e.run("SYSTEM^GETCOMMANDLINE()").s == "\"game.exe\" -x \"two words\"");
    CHECK(e.run("SYSTEM^ISCMDLINEPARAMETER(\"x\")").b);
    objects::setCommandLine("", {});
}

TEST_CASE("SYSTEM^INSTALL / UNINSTALL: no installer, null result") {
    SysEnv e;
    CHECK(e.run("SYSTEM^INSTALL(\"PKG\",\"FILE\")").isNull());
    CHECK(e.run("SYSTEM^UNINSTALL(\"PKG\")").isNull());
}

TEST_CASE("SYSTEM^GETUSERNAME: the login name or ERROR") {
    SysEnv e;
    CHECK_FALSE(e.run("SYSTEM^GETUSERNAME()").s.empty());
}

TEST_CASE("SYSTEM^GETUSERNAME: GetUserNameA's account name, not the environment's (N 0x10092dd0)") {
    SysEnv e;
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
    const char* old = std::getenv("USER");
    std::string keep = old ? old : "";
    setenv("USER", "not-the-account", 1);
    std::string got = e.run("SYSTEM^GETUSERNAME()").s;
    CHECK(got != "not-the-account");
    CHECK(got == getpwuid(geteuid())->pw_name);
    if (old) setenv("USER", keep.c_str(), 1);
    else unsetenv("USER");
#endif
}

TEST_CASE("SYSTEM^GETFOLDERLOCATION: RiKN always ERROR, RiKwA the CSIDL's folder (W 0x10093320)") {
    SysEnv e;
    CHECK(e.run("SYSTEM^GETFOLDERLOCATION(5)").s == "ERROR");
    CHECK(e.run("SYSTEM^GETFOLDERLOCATION(26)").s == "ERROR");
    REQUIRE(engine::setGame("rikwa"));
#if defined(__APPLE__)
    std::string home = SDL_GetUserFolder(SDL_FOLDER_HOME);
    // CSIDL_APPDATA, the default: the application data folder, not the home folder
    CHECK(e.run("SYSTEM^GETFOLDERLOCATION(26)").s == home + "Library/Application Support");
    CHECK(e.run("SYSTEM^GETFOLDERLOCATION()").s == home + "Library/Application Support");
    CHECK(e.run("SYSTEM^GETFOLDERLOCATION(40)").s == home.substr(0, home.size() - 1));
    // no trailing separator, as SHGetSpecialFolderPathA gives it
    std::string docs = e.run("SYSTEM^GETFOLDERLOCATION(5)").s;
    CHECK((docs.empty() || docs.back() != '/'));
#endif
    // a CSIDL the platform has no folder for: the failure's unset buffer, "" here
    CHECK(e.run("SYSTEM^GETFOLDERLOCATION(999)").s == "");
    engine::setGame("rikn");
}

TEST_CASE("SYSTEM^ISFILEEXIST: through the vfs, false for an empty name") {
    freshSaves();
    SysEnv e;
    platform::vfs().put("sys/here.txt", "x");
    CHECK(e.run("SYSTEM^ISFILEEXIST(\"sys\\here.txt\")").b);
    CHECK_FALSE(e.run("SYSTEM^ISFILEEXIST(\"sys\\gone.txt\")").b);
    CHECK_FALSE(e.run("SYSTEM^ISFILEEXIST(\"\")").b);
}

TEST_CASE("SYSTEM^CREATEDIR: true for a path, false for an empty one") {
    SysEnv e;
    CHECK(e.run("SYSTEM^CREATEDIR(\"saves\\new\")").b);
    CHECK_FALSE(e.run("SYSTEM^CREATEDIR(\"\")").b);
}

// ---- CONDITION ----------------------------------------------------------------------

TEST_CASE("CONDITION: properties, operator names, default EQUAL, signals list") {
    Env e({"OBJECT=C", "C:TYPE=CONDITION", "C:OPERAND1=A", "C:OPERAND2=B", "C:OPERATOR=GREATEREQUAL",
           "OBJECT=D", "D:TYPE=CONDITION", "D:OPERATOR=greater"});
    auto* c = dynamic_cast<objects::Condition*>(e.scene.getObject("C"));
    REQUIRE(c);
    CHECK(c->type() == objects::TCondition);
    CHECK(c->operand1 == "A");
    CHECK(c->opCode == 6);
    // names are matched exactly
    CHECK(dynamic_cast<objects::Condition*>(e.scene.getObject("D"))->opCode == 1);
    CHECK(c->signalNames().back() == "ONRUNTIMEFAILED");
    CHECK(objects::typeToString(c->type()) == "CONDITION");
}

TEST_CASE("CONDITION^CHECK: operands run as behaviour lines, the second converted to the first one's type") {
    Env e({"OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=5", "OBJECT=S", "S:TYPE=STRING", "S:VALUE=abc",
           "OBJECT=EQ", "EQ:TYPE=CONDITION", "EQ:OPERAND1=A", "EQ:OPERAND2=5", "EQ:OPERATOR=EQUAL",
           "OBJECT=NE", "NE:TYPE=CONDITION", "NE:OPERAND1=A", "NE:OPERAND2=\"5\"", "NE:OPERATOR=NOTEQUAL",
           "OBJECT=LT", "LT:TYPE=CONDITION", "LT:OPERAND1=A", "LT:OPERAND2=7", "LT:OPERATOR=LESS",
           "OBJECT=LE", "LE:TYPE=CONDITION", "LE:OPERAND1=A", "LE:OPERAND2=5", "LE:OPERATOR=LESSEQUAL",
           "OBJECT=GT", "GT:TYPE=CONDITION", "GT:OPERAND1=A^GET()", "GT:OPERAND2=4", "GT:OPERATOR=GREATER",
           "OBJECT=GE", "GE:TYPE=CONDITION", "GE:OPERAND1=A", "GE:OPERAND2=6", "GE:OPERATOR=GREATEREQUAL",
           "OBJECT=IO", "IO:TYPE=CONDITION", "IO:OPERAND1=A", "IO:OPERAND2=INTEGER", "IO:OPERATOR=INSTANCEOF",
           "OBJECT=SC", "SC:TYPE=CONDITION", "SC:OPERAND1=S", "SC:OPERAND2=\"ABC\"",
           "OBJECT=NUL", "NUL:TYPE=CONDITION", "NUL:OPERAND1=A^SET(1)", "NUL:OPERAND2=1"});
    CHECK(e.run("EQ^CHECK()").b);
    CHECK_FALSE(e.run("NE^CHECK()").b);
    CHECK(e.run("LT^CHECK()").b);
    CHECK(e.run("LE^CHECK()").b);
    CHECK(e.run("GT^CHECK()").b);
    CHECK_FALSE(e.run("GE^CHECK()").b);
    CHECK_FALSE(e.run("IO^CHECK()").b);  // no case for INSTANCEOF
    CHECK(e.run("SC^CHECK()").b);        // string equality ignores case
    CHECK_FALSE(e.run("NUL^CHECK()").b);  // a null operand compares nothing
    e.run("A^SET(9)");
    CHECK_FALSE(e.run("EQ^CHECK()").b);
}

TEST_CASE("CONDITION^CHECK: the argument (true without one); ONRUNTIMESUCCESS / ONRUNTIMEFAILED never run (getSingleBehaviour 0x10078020)") {
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=1",
           "OBJECT=C", "C:TYPE=CONDITION", "C:OPERAND1=A", "C:OPERAND2=1",
           "C:ONRUNTIMESUCCESS={LOG^SET([LOG+\"s\"]);}", "C:ONRUNTIMEFAILED={LOG^SET([LOG+\"f\"]);}"});
    e.run("C^CHECK()");
    e.run("C^CHECK(TRUE)");
    e.run("C^CHECK(FALSE)");
    e.run("A^SET(2)");
    CHECK_FALSE(e.run("C^CHECK()").b);
    CHECK(e.log() == "");
}

TEST_CASE("CONDITION: the outcome handlers are the ones the definition gave (kept at creation)") {
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=1",
           "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={LOG^SET([LOG+\"b\"]);}",
           "OBJECT=C", "C:TYPE=CONDITION", "C:OPERAND1=A", "C:OPERAND2=1"});
    e.run("C^ADDBEHAVIOUR(\"ONRUNTIMESUCCESS\",\"B\")");
    e.run("C^CHECK()");
    CHECK(e.log() == "");
}

TEST_CASE("CONDITION^BREAK: a passing condition breaks the calling behaviour") {
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=1",
           "OBJECT=C", "C:TYPE=CONDITION", "C:OPERAND1=A", "C:OPERAND2=1",
           "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={LOG^SET([LOG+\"1\"]);C^BREAK();LOG^SET([LOG+\"2\"]);}",
           "OBJECT=OUTER", "OUTER:TYPE=BEHAVIOUR", "OUTER:CODE={B^RUN();LOG^SET([LOG+\"o\"]);}"});
    e.run("OUTER^RUN()");
    CHECK(e.log() == "1");  // the break reaches the caller too
    e.run("LOG^SET(\"\")");
    e.run("A^SET(0)");
    e.run("OUTER^RUN()");
    CHECK(e.log() == "12o");
}

TEST_CASE("CONDITION^ONE_BREAK: a passing condition ends only the calling behaviour") {
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=1",
           "OBJECT=C", "C:TYPE=CONDITION", "C:OPERAND1=A", "C:OPERAND2=1",
           "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={LOG^SET([LOG+\"1\"]);C^ONE_BREAK();LOG^SET([LOG+\"2\"]);}",
           "OBJECT=OUTER", "OUTER:TYPE=BEHAVIOUR", "OUTER:CODE={B^RUN();LOG^SET([LOG+\"o\"]);}"});
    e.run("OUTER^RUN()");
    CHECK(e.log() == "1o");
}

TEST_CASE("COMPLEXCONDITION: AND / OR of two conditions, short-circuit, unknown operator is AND; no runtime handler runs") {
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=1",
           "OBJECT=T", "T:TYPE=CONDITION", "T:OPERAND1=A", "T:OPERAND2=1", "T:ONRUNTIMESUCCESS={LOG^SET([LOG+\"t\"]);}",
           "OBJECT=F", "F:TYPE=CONDITION", "F:OPERAND1=A", "F:OPERAND2=2", "F:ONRUNTIMEFAILED={LOG^SET([LOG+\"f\"]);}",
           "OBJECT=AND", "AND:TYPE=COMPLEXCONDITION", "AND:CONDITION1=F", "AND:CONDITION2=T", "AND:OPERATOR=AND",
           "OBJECT=OR", "OR:TYPE=COMPLEXCONDITION", "OR:CONDITION1=F", "OR:CONDITION2=T", "OR:OPERATOR=OR",
           "OR:ONRUNTIMESUCCESS={LOG^SET([LOG+\"O\"]);}",
           "OBJECT=XX", "XX:TYPE=COMPLEXCONDITION", "XX:CONDITION1=T", "XX:CONDITION2=F", "XX:OPERATOR=or",
           "OBJECT=MISS", "MISS:TYPE=COMPLEXCONDITION", "MISS:CONDITION1=NOPE", "MISS:CONDITION2=T", "MISS:OPERATOR=OR"});
    CHECK(e.scene.getObject("AND")->type() == objects::TComplexCondition);
    CHECK_FALSE(e.run("AND^CHECK(FALSE)").b);
    CHECK(e.log() == "");  // F is false, T is never asked; the handlers are null
    e.run("LOG^SET(\"\")");
    CHECK(e.run("OR^CHECK()").b);
    CHECK(e.log() == "");
    e.run("LOG^SET(\"\")");
    CHECK_FALSE(e.run("XX^CHECK(FALSE)").b);  // "or" is not OR: AND of true and false
    CHECK(e.log() == "");
    e.run("LOG^SET(\"\")");
    CHECK_FALSE(e.run("MISS^CHECK(FALSE)").b);  // a missing one: false before anything is asked
}

TEST_CASE("BEHAVIOUR CONDITION: RUNC and signals check it, RUN does not; resolved when the file loads") {
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=0",
           "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CONDITION=C", "B:CODE={LOG^SET([LOG+\"b\"]);}",
           "OBJECT=C", "C:TYPE=CONDITION", "C:OPERAND1=A", "C:OPERAND2=1", "C:ONRUNTIMEFAILED={LOG^SET([LOG+\"f\"]);}",
           "OBJECT=M", "M:TYPE=BEHAVIOUR", "M:CONDITION=NOTHERE", "M:CODE={LOG^SET([LOG+\"m\"]);}"});
    e.run("B^RUNC()");
    CHECK(e.log() == "");  // failed: the code does not run (ONRUNTIMEFAILED is null)
    e.run("B^RUN()");
    CHECK(e.log() == "b");
    e.run("A^SET(1)");
    e.run("B^RUNC()");
    CHECK(e.log() == "bb");
    e.run("M^RUNC()");  // a name that finds nothing: no condition
    CHECK(e.log() == "bbm");
}

TEST_CASE("BEHAVIOUR CONDITION: a later file resolves the behaviours already there again") {
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=0",
           "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CONDITION=C", "B:CODE={LOG^SET([LOG+\"b\"]);}"});
    e.load({"OBJECT=C", "C:TYPE=CONDITION", "C:OPERAND1=A", "C:OPERAND2=1"});
    // the second load resolves every behaviour of the container again (resolveObjects): C
    // is found and fails
    e.run("B^RUNC()");
    CHECK(e.log() == "");
    e.run("A^SET(1)");
    e.run("B^RUNC()");
    CHECK(e.log() == "b");
}

// ---- DIALOG -------------------------------------------------------------------------

TEST_CASE("DIALOG: type and handlers") {
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=D", "D:TYPE=DIALOG", "D:ONINIT={LOG^SET(\"i\");}"});
    CHECK(e.scene.getObject("D")->type() == objects::TDialog);
    CHECK(e.log() == "i");
    CHECK(objects::typeToString(objects::TDialog) == "DIALOG");
}

namespace {
std::vector<std::string> dialogScene() {
    return {"OBJECT=BG", "BG:TYPE=IMAGE", "BG:TOCANVAS=TRUE", "BG:PRIORITY=5", "BG:VISIBLE=TRUE",
            "OBJECT=P", "P:TYPE=IMAGE", "P:TOCANVAS=TRUE", "P:PRIORITY=7", "P:VISIBLE=FALSE",
            "OBJECT=Q", "Q:TYPE=IMAGE", "Q:VISIBLE=FALSE",
            "OBJECT=T", "T:TYPE=TEXT", "T:VISIBLE=FALSE",
            "OBJECT=G", "G:TYPE=IMAGE", "G:TOCANVAS=TRUE", "G:PRIORITY=3",
            "OBJECT=BT", "BT:TYPE=BUTTON", "BT:GFXSTANDARD=G", "BT:ENABLE=FALSE",
            "OBJECT=V", "V:TYPE=INTEGER", "OBJECT=D", "D:TYPE=DIALOG"};
}
}

TEST_CASE("DIALOG^SETBACKGROUND: the graphic to priority 100000, visibility untouched; other types ignored") {
    Env e(dialogScene());
    auto& cv = e.eng.canvas();
    e.run("D^SETBACKGROUND(\"V\")");
    auto* d = dynamic_cast<objects::Dialog*>(e.scene.getObject("D"));
    CHECK(d->background.empty());
    e.run("D^SETBACKGROUND(\"BG\")");
    CHECK(d->background == "BG");
    CHECK(cv.priority(dynamic_cast<gfx::Drawable*>(e.scene.getObject("BG"))) == 100000);
    CHECK(e.run("BG^ISVISIBLE()").b);
    e.run("D^SETBACKGROUND(\"NOPE\")");  // getType on null in the dll
    CHECK(d->background == "BG");
}

TEST_CASE("DIALOG^ADD: a graphic moves the background to its priority + 100001, a button its graphics") {
    Env e(dialogScene());
    auto& cv = e.eng.canvas();
    auto pr = [&](const char* n) { return cv.priority(dynamic_cast<gfx::Drawable*>(e.scene.getObject(n))); };
    e.run("D^SETBACKGROUND(\"BG\")");
    e.run("D^ADD(\"P\")");
    CHECK(pr("P") == 7);
    CHECK(pr("BG") == 100008);
    e.run("D^ADD(\"Q\")");  // not on the screen: -1
    CHECK(pr("BG") == 100000);
    e.run("D^ADD(\"P\")");  // once only
    CHECK(pr("BG") == 100000);
    e.run("D^ADD(\"BT\")");
    CHECK(pr("G") == 100004);
    auto* d = dynamic_cast<objects::Dialog*>(e.scene.getObject("D"));
    CHECK(d->graphics.size() == 2);
    CHECK(d->buttons.size() == 1);
    e.run("D^ADD(\"V\")");  // an INTEGER: nothing
    CHECK(d->graphics.size() == 2);
}

TEST_CASE("DIALOG^SHOW / HIDE: graphics and buttons together, HIDE also hides the background") {
    Env e(dialogScene());
    e.run("D^SETBACKGROUND(\"BG\")");
    e.run("D^ADD(\"P\")");
    e.run("D^ADD(\"T\")");
    e.run("D^ADD(\"BT\")");
    auto* bt = dynamic_cast<objects::Button*>(e.scene.getObject("BT"));
    auto* t = dynamic_cast<objects::Text*>(e.scene.getObject("T"));
    e.run("D^SHOW()");
    CHECK(e.run("P^ISVISIBLE()").b);
    CHECK(t->visible);
    CHECK(bt->btnEnabled);
    e.run("D^HIDE()");
    CHECK_FALSE(e.run("P^ISVISIBLE()").b);
    CHECK_FALSE(t->visible);
    CHECK_FALSE(bt->btnEnabled);
    CHECK_FALSE(e.run("BG^ISVISIBLE()").b);
    e.run("D^SHOW()");
    CHECK_FALSE(e.run("BG^ISVISIBLE()").b);  // SHOW leaves the background alone
}

// ---- JOYSTICK -----------------------------------------------------------------------

TEST_CASE("JOYSTICK: type, PORT (1 without it), no device in tests") {
    Env e({"OBJECT=J", "J:TYPE=JOYSTICK", "OBJECT=K", "K:TYPE=JOYSTICK", "K:PORT=3"});
    auto* j = dynamic_cast<objects::Joystick*>(e.scene.getObject("J"));
    REQUIRE(j);
    CHECK(j->type() == objects::TJoystick);
    CHECK(j->port == 1);
    CHECK(dynamic_cast<objects::Joystick*>(e.scene.getObject("K"))->port == 3);
    CHECK_FALSE(j->hasDevice);
}

TEST_CASE("JOYSTICK^ISLEFT / ISRIGHT: the x axis against 0, -1 without a device") {
    Env e({"OBJECT=J", "J:TYPE=JOYSTICK"});
    CHECK(e.run("J^ISLEFT()").b);
    CHECK_FALSE(e.run("J^ISRIGHT()").b);
    auto* j = dynamic_cast<objects::Joystick*>(e.scene.getObject("J"));
    j->attachTestDevice(2);
    objects::Joystick::State s;
    s.x = 600;
    j->apply(s);
    CHECK(e.run("J^ISRIGHT()").b);
    CHECK_FALSE(e.run("J^ISLEFT()").b);
}

TEST_CASE("JOYSTICK^GETPOSITION: axis / 65535 * 800 truncated, Z and other names 0") {
    Env e({"OBJECT=J", "J:TYPE=JOYSTICK"});
    CHECK(e.run("J^GETPOSITION(\"X\")").i == 0);  // -1 -> -0.01
    auto* j = dynamic_cast<objects::Joystick*>(e.scene.getObject("J"));
    j->attachTestDevice(1);
    objects::Joystick::State s;
    s.x = 1000;
    s.y = -1000;
    for (int i = 0; i < 4; i++) j->apply(s);
    CHECK(e.run("J^GETPOSITION(\"X\")").i == 12);
    CHECK(e.run("J^GETPOSITION(\"Y\")").i == -12);
    CHECK(e.run("J^GETPOSITION(\"Z\")").i == 0);
    CHECK(e.run("J^GETPOSITION(\"x\")").i == 0);
}

TEST_CASE("JOYSTICK^GETBUTTONSTATE: 1 while held; 0 without a device (the dll reads a null array)") {
    Env e({"OBJECT=J", "J:TYPE=JOYSTICK"});
    CHECK(e.run("J^GETBUTTONSTATE(0)").i == 0);
    auto* j = dynamic_cast<objects::Joystick*>(e.scene.getObject("J"));
    j->attachTestDevice(4);
    objects::Joystick::State s;
    s.buttons[2] = 0x80;
    j->apply(s);
    CHECK(e.run("J^GETBUTTONSTATE(2)").i == 1);
    CHECK(e.run("J^GETBUTTONSTATE(1)").i == 0);
    CHECK(e.run("J^GETBUTTONSTATE(9)").i == 0);
}

TEST_CASE("JOYSTICK signals: ONBUTTONDOWN^n / ONBUTTONUP^n else the plain one, ONMOVE^axis, ^dir, plain") {
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=J", "J:TYPE=JOYSTICK",
           "J:ONBUTTONDOWN^1={LOG^SET([LOG+\"d1\"]);}", "J:ONBUTTONDOWN={LOG^SET([LOG+\"d\"]);}",
           "J:ONBUTTONUP={LOG^SET([LOG+\"u\"]);}", "J:ONMOVE^X={LOG^SET([LOG+\"X\"]);}",
           "J:ONMOVE^DOWN={LOG^SET([LOG+\"DOWN\"]);}", "J:ONMOVE={LOG^SET([LOG+\"M\"]);}"});
    auto* j = dynamic_cast<objects::Joystick*>(e.scene.getObject("J"));
    j->attachTestDevice(3);
    objects::Joystick::State s;
    s.buttons[0] = 0x80;
    s.buttons[1] = 0x80;
    s.x = 60;  // over 50 from -1: at once
    e.eng.input().flush(e.eng.canvas());  // the poller reads the real device: none here
    j->apply(s);
    j->flushSignals(true);
    CHECK(e.log() == "dd1X");
    e.run("LOG^SET(\"\")");
    s.buttons[0] = 0;
    s.y = 500;  // has to stay for four polls
    for (int i = 0; i < 3; i++) {
        j->apply(s);
        j->flushSignals(true);
        s.buttons[0] = 0x80;  // pressed again: a down edge on the next poll, then held
    }
    CHECK(e.log() == "ud");
    j->apply(s);
    j->flushSignals(true);
    CHECK(e.log() == "udDOWN");
    e.run("LOG^SET(\"\")");
    s.z = -900;
    for (int i = 0; i < 4; i++) j->apply(s);
    j->flushSignals(false);  // dropped
    CHECK(e.log() == "");
    s.z = 900;
    for (int i = 0; i < 4; i++) j->apply(s);
    j->flushSignals(true);
    CHECK(e.log() == "M");  // ONMOVE^Z and ONMOVE^IN have no handler
}

// ---- INTERNET -----------------------------------------------------------------------

namespace {
// a one-shot http server on loopback
struct TinyHttp {
    int fd = -1, port = 0;
    std::thread th;
    std::string request;
    explicit TinyHttp(std::string body) {
        namespace io = objects::netio;
        for (port = 47700; port < 47800; port++) {
            fd = io::socketTcp();
            if (io::bindIp(fd, "127.0.0.1", port) && io::listenFd(fd, 1)) break;
            io::closeSocket(fd);
            fd = -1;
        }
        th = std::thread([this, body] {
            namespace io = objects::netio;
            std::string ip;
            int c = -1;
            waitFor([&] { return (c = io::acceptWait(fd, 20, ip)) >= 0; });
            if (c < 0) return;
            char buf[1024];
            waitFor([&] {
                long n = io::recvWait(c, buf, sizeof buf, 20);
                if (n > 0) request.append(buf, (size_t)n);
                return request.find("\r\n\r\n") != std::string::npos;
            });
            io::sendAll(c, "HTTP/1.0 200 OK\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
            io::closeSocket(c);
        });
    }
    ~TinyHttp() {
        if (th.joinable()) th.join();
        objects::netio::closeSocket(fd);
    }
};
}

TEST_CASE("INTERNET: type, SERVER with http:// put in front, VARSERVER when missing") {
    Env e({"OBJECT=VARSERVER", "VARSERVER:TYPE=STRING", "VARSERVER:VALUE=example.org",
           "OBJECT=I", "I:TYPE=INTEGER", "OBJECT=N", "N:TYPE=INTERNET", "N:SERVER=a.b",
           "OBJECT=M", "M:TYPE=INTERNET"});
    auto* n = dynamic_cast<objects::Internet*>(e.scene.getObject("N"));
    REQUIRE(n);
    CHECK(n->type() == objects::TInternet);
    CHECK(n->server == "http://a.b");
    CHECK(dynamic_cast<objects::Internet*>(e.scene.getObject("M"))->server == "http://example.org");
}

TEST_CASE("INTERNET^GETPROGRESS: 0 without a total") {
    Env e({"OBJECT=N", "N:TYPE=INTERNET"});
    CHECK(e.run("N^GETPROGRESS()").i == 0);
}

TEST_CASE("INTERNET^GETPROGRESS: bytes * 100 wraps at 32 bits before the divide (0x1006971a)") {
    Env e({"OBJECT=N", "N:TYPE=INTERNET"});
    auto* n = dynamic_cast<objects::Internet*>(e.scene.getObject("N"));
    REQUIRE(n);
    n->setTotalSize(21474837);
    n->onDownload(21474836);  // * 100 = 2147483600, the last that fits
    CHECK(e.run("N^GETPROGRESS()").i == 99);
    n->onDownload(1);  // * 100 = 2147483700, -2147483596 as 32 bits
    CHECK(e.run("N^GETPROGRESS()").i == -99);
}

TEST_CASE("CXSocket::is_ipaddr 0x100e7eb0: the byte weighted sum is 32 bits") {
    namespace net = objects::net;
    CHECK(net::isIpAddr("1.2.3.4"));
    CHECK(net::isIpAddr("0.0.0.255"));   // 255 << 24
    CHECK(!net::isIpAddr("0.0.0.256"));  // 256 << 24 is 0 in 32 bits
    CHECK(!net::isIpAddr("0.0.256.255"));
    CHECK(net::isIpAddr("0.0.0.128"));  // the sign bit alone is not 0
    CHECK(!net::isIpAddr("0.0.0.0"));
    CHECK(!net::isIpAddr("1.2.3"));
}

TEST_CASE("INTERNET^GET: http:// + path, &slash and &equals undone, the body into the file, ONDOWNLOADED") {
    freshSaves();
    platform::vfs().putDir("net");
    TinyHttp srv("hello");
    REQUIRE(srv.fd >= 0);
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=N", "N:TYPE=INTERNET",
           "N:ONDOWNLOADED={LOG^SET([LOG+\"ok\"]);}", "N:ONERROR={LOG^SET([LOG+\"err\"]);}"});
    auto* n = dynamic_cast<objects::Internet*>(e.scene.getObject("N"));
    e.run("N^GET(\"127.0.0.1:" + std::to_string(srv.port) + "&slashget.php?a&equals1\",\"net&slashdl.txt\")");
    REQUIRE(waitFor([&] { return n->finished(); }));
    CHECK(srv.request.rfind("GET /get.php?a=1 HTTP/1.0\r\n", 0) == 0);
    CHECK(e.log() == "");  // the scene's domodal raises it
    n->flushDownloadFinished();
    CHECK(e.log() == "ok");
    n->flushDownloadFinished();  // once
    CHECK(e.log() == "ok");
    CHECK(*platform::vfs().read("net/dl.txt") == "hello");
    CHECK(e.run("N^GETPROGRESS()").i == 100);
}

TEST_CASE("INTERNET^GET: a url that does not open is ONERROR with the last message") {
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=N", "N:TYPE=INTERNET",
           "N:ONDOWNLOADED={LOG^SET([LOG+\"ok\"]);}", "N:ONERROR={LOG^SET([LOG+\"err\"]);}"});
    auto* n = dynamic_cast<objects::Internet*>(e.scene.getObject("N"));
    e.run("N^GET(\"127.0.0.1:1/x\",\"f.txt\")");
    CHECK(n->finished());
    CHECK(n->message() == "Error while creating worker thread.");
    n->flushDownloadFinished();
    CHECK(e.log() == "err");
    CHECK(n->message() == "");
}

namespace {
// a small ogg vorbis stream (mono, 8000 Hz) for the ".wav" fix-up
std::string makeOgg(int frames) {
    vorbis_info vi;
    vorbis_info_init(&vi);
    vorbis_encode_init_vbr(&vi, 1, 8000, 0.1f);
    vorbis_comment vc;
    vorbis_comment_init(&vc);
    vorbis_dsp_state vd;
    vorbis_block vb;
    vorbis_analysis_init(&vd, &vi);
    vorbis_block_init(&vd, &vb);
    ogg_stream_state os;
    ogg_stream_init(&os, 1);
    std::string out;
    auto page = [&](ogg_page& og) {
        out.append((const char*)og.header, (size_t)og.header_len);
        out.append((const char*)og.body, (size_t)og.body_len);
    };
    ogg_packet h1, h2, h3;
    vorbis_analysis_headerout(&vd, &vc, &h1, &h2, &h3);
    ogg_stream_packetin(&os, &h1);
    ogg_stream_packetin(&os, &h2);
    ogg_stream_packetin(&os, &h3);
    ogg_page og;
    while (ogg_stream_flush(&os, &og)) page(og);
    float** buf = vorbis_analysis_buffer(&vd, frames);
    for (int i = 0; i < frames; i++) buf[0][i] = 0.3f * std::sin(i * 0.2f);
    vorbis_analysis_wrote(&vd, frames);
    vorbis_analysis_wrote(&vd, 0);
    ogg_packet op;
    while (vorbis_analysis_blockout(&vd, &vb) == 1) {
        vorbis_analysis(&vb, nullptr);
        vorbis_bitrate_addblock(&vb);
        while (vorbis_bitrate_flushpacket(&vd, &op)) {
            ogg_stream_packetin(&os, &op);
            while (ogg_stream_pageout(&os, &og)) page(og);
        }
    }
    while (ogg_stream_flush(&os, &og)) page(og);
    ogg_stream_clear(&os);
    vorbis_block_clear(&vb);
    vorbis_dsp_clear(&vd);
    vorbis_comment_clear(&vc);
    vorbis_info_clear(&vi);
    return out;
}
}

TEST_CASE("SFX01 package: ReadTOC layout, data offsets at the entry starts, bad magic and missing file fail") {
    freshSaves();
    std::string pkg = objects::SelfExtract::build({{"a.txt", "hello"}, {"sub\\b.bin", std::string(300, 'x')}}, 1);
    CHECK(pkg.compare(0, 5, "SFX01") == 0);
    platform::vfs().put("temp/p.sfx", pkg);
    objects::SelfExtract x("temp\\p.sfx");
    REQUIRE(x.readTOC());
    REQUIRE(x.toc().size() == 2);
    CHECK(x.toc()[0].filename == "a.txt");
    CHECK(x.toc()[0].dataOffset == 9);
    CHECK(x.toc()[0].fileLength == 5);
    CHECK(x.toc()[0].compressionType == 1);
    CHECK(x.toc()[1].dataOffset == 9 + 9 + x.toc()[0].compressionLength + 4 + 5);
    CHECK(x.toc()[1].filename == "sub\\b.bin");
    platform::vfs().put("temp/bad.sfx", "SFX02....");
    CHECK_FALSE(objects::SelfExtract("temp\\bad.sfx").readTOC());
    CHECK_FALSE(objects::SelfExtract("temp\\none.sfx").readTOC());
}

TEST_CASE("SFX01 ExtractOne: zlib and stored entries into dir\\name, a past-the-end index is false") {
    freshSaves();
    platform::vfs().put("temp/z.sfx", objects::SelfExtract::build({{"a.txt", "hello"}, {"sub\\b.txt", "bee"}}, 1));
    platform::vfs().put("temp/s.sfx", objects::SelfExtract::build({{"c.txt", "stored"}}, 2));
    objects::SelfExtract z("temp\\z.sfx");
    REQUIRE(z.readTOC());
    z.extractFiles("out");
    CHECK(*platform::vfs().read("out/a.txt") == "hello");
    CHECK(*platform::vfs().read("out/sub/b.txt") == "bee");
    CHECK_FALSE(z.extractOne(2, "out"));
    objects::SelfExtract st("temp\\s.sfx");
    REQUIRE(st.readTOC());
    CHECK(st.extractOne(0, "out\\"));
    CHECK(*platform::vfs().read("out/c.txt") == "stored");
}

TEST_CASE("SFX01 ExtractOne: a .wav entry goes through COgg 0x100e9a60, whose calls are refused") {
    freshSaves();
    std::string ogg = makeOgg(4000);
    platform::vfs().put("temp/w.sfx", objects::SelfExtract::build({{"s.wav", ogg}, {"n.wav", "not ogg"}}, 2));
    objects::SelfExtract w("temp\\w.sfx");
    REQUIRE(w.readTOC());
    w.extractFiles("snd");
    // the guard: fopen and ov_open refused, no temp.wav made, the stored bytes stay
    CHECK(*platform::vfs().read("snd/s.wav") == ogg);
    CHECK(*platform::vfs().read("snd/n.wav") == "not ogg");
    CHECK_FALSE(platform::vfs().exists("snd/temp.wav"));
}

TEST_CASE("INTERNET^EXTRACT: the package from temp\\, its files into the folder") {
    freshSaves();
    platform::vfs().put("temp/pkg.exe", objects::SelfExtract::build({{"x.txt", "xx"}}, 1));
    Env e({"OBJECT=N", "N:TYPE=INTERNET"});
    CHECK(e.run("N^EXTRACT(\"pkg.exe\",\"dir\")").isNull());
    CHECK(*platform::vfs().read("dir/x.txt") == "xx");
    CHECK(e.run("N^EXTRACT(\"gone.exe\",\"dir2\")").isNull());
    CHECK_FALSE(platform::vfs().exists("dir2/x.txt"));
}

// ---- NETSERVER / NETCLIENT / NETPEER ------------------------------------------------

namespace {
struct NetEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container a{nullptr, "A", objects::TScene}, b{nullptr, "B", objects::TScene};
    objects::NetServer* srv = nullptr;
    objects::NetClient* cli = nullptr;
    script::Ctx ca, cb;
    NetEnv() {
        a.setEngine(&eng);
        b.setEngine(&eng);
        ca.cont = &a;
        cb.cont = &b;
        std::vector<std::string> defs = {"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=V", "V:TYPE=INTEGER",
                                          "OBJECT=VV", "VV:TYPE=INTEGER", "OBJECT=Q", "Q:TYPE=INTEGER",
                                          "Q:NETNOTIFY=TRUE",
                                          "OBJECT=BH", "BH:TYPE=BEHAVIOUR", "BH:CODE={LOG^SET([LOG+\"beh\"]);}",
                                          "OBJECT=ONC", "ONC:TYPE=BEHAVIOUR", "ONC:CODE={LOG^SET([LOG+$1+$2]);}"};
        for (Container* c : {&a, &b}) {
            auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(defs));
            eng.initObjects(eng.createObjects(c, f));
        }
        srv = static_cast<objects::NetServer*>(a.adopt(std::make_unique<objects::NetServer>(&a)));
        cli = static_cast<objects::NetClient*>(b.adopt(std::make_unique<objects::NetClient>(&b)));
    }
    // frames until the condition holds (the receivers run on their own threads)
    template <class F>
    bool until(F f, int ms = 3000) {
        return waitFor(
            [&] {
                eng.input().flush(eng.canvas());
                return f();
            },
            ms);
    }
    script::Value runA(const std::string& s) { return script::runText(s, ca); }
    script::Value runB(const std::string& s) { return script::runText(s, cb); }
};
}

TEST_CASE("NETSERVER: type, signals, START counts as started, STOP, ISSTARTED") {
    NetEnv e;
    CHECK(e.srv->type() == objects::TNetServer);
    CHECK(e.srv->signalNames().front() == "ONNEWPLAYER");
    CHECK_FALSE(e.runA("NETSERVER^ISSTARTED()").b);
    e.srv->port = 1;  // a port that cannot be bound: still started, as in the dll
    e.runA("NETSERVER^START()");
    CHECK(e.runA("NETSERVER^ISSTARTED()").b);
    e.runA("NETSERVER^STOP()");
    CHECK_FALSE(e.runA("NETSERVER^ISSTARTED()").b);
}

TEST_CASE("NETSERVER^GETPLAYERSNO / GETPLAYERNAME / GETLOGGEDPLAYERNAME without players") {
    NetEnv e;
    CHECK(e.runA("NETSERVER^GETPLAYERSNO()").i == 0);
    CHECK(e.runA("NETSERVER^GETPLAYERNAME(0)").s == "");  // unchecked read in the dll
    CHECK(e.runA("NETSERVER^GETLOGGEDPLAYERNAME()").s == "");
}

TEST_CASE("NETCLIENT: type, signals, CONNECT failing, ISCONNECTED, DISCONNECT") {
    NetEnv e;
    CHECK(e.cli->type() == objects::TNetClient);
    CHECK(e.cli->signalNames().front() == "ONCONNECTED");
    e.cli->port = 1;
    e.runB("NETCLIENT^CONNECT(\"127.0.0.1\")");
    CHECK_FALSE(e.runB("NETCLIENT^ISCONNECTED()").b);
    e.runB("NETCLIENT^CONNECT(\"no.such.host.invalid\")");
    CHECK_FALSE(e.runB("NETCLIENT^ISCONNECTED()").b);
    e.runB("NETCLIENT^DISCONNECT()");
    CHECK_FALSE(e.runB("NETCLIENT^ISCONNECTED()").b);
    CHECK(e.runB("NETCLIENT^GETLATESTTEXT()").s == "");
}

TEST_CASE("NET loopback: hello names the player, the server's text/cmd/variable/behaviour reach the client") {
    freshSaves();
    platform::vfs().put("bloomoo.ini", "[PLAYER]\r\nNAME=kuba\r\n");
    // the dll binds to what the host name resolves to; the test pins it to loopback so a
    // stale dns entry for this machine cannot send it elsewhere
    objects::netio::hostIpOverride() = "127.0.0.1";
    std::string ip = objects::netio::hostIp();
    CHECK(objects::NetPeer::playerName() == "kuba");
    NetEnv e;
    int sleepWas = objects::NetClient::receiverSleepMs();
    objects::NetClient::receiverSleepMs() = 20;  // the dll's 1000 ms, shortened for the test
    e.srv->port = e.cli->port = 47811;
    e.srv->addHandler("ONNEWPLAYER", dynamic_cast<objects::Behaviour*>(e.a.getObject("BH")));
    e.runA("NETSERVER^START()");
    e.runB("NETCLIENT^CONNECT(\"" + ip + "\")");
    REQUIRE(e.runB("NETCLIENT^ISCONNECTED()").b);
    REQUIRE(e.until([&] { return e.runA("NETSERVER^GETLOGGEDPLAYERNAME()").s == "kuba"; }));
    CHECK(e.runA("NETSERVER^GETPLAYERSNO()").i == 1);
    CHECK(e.runA("NETSERVER^GETPLAYERNAME(0)").s == "kuba");
    CHECK(e.runA("LOG^GET()").s == "beh");

    e.runA("NETSERVER^SENDTEXT(\"yo\")");
    CHECK(e.until([&] { return e.runB("NETCLIENT^GETLATESTTEXT()").s == "Received text message: 'yo' from " + ip + ".\n"; }));

    e.cli->addHandler("ONCOMMAND^GO", dynamic_cast<objects::Behaviour*>(e.b.getObject("ONC")));
    e.runA("NETSERVER^SENDCMD(\"GO\",\"1\",\"2\")");
    CHECK(e.until([&] { return e.runB("LOG^GET()").s == "12"; }));

    e.runA("V^SET(42)");
    e.runA("VV^SET(43)");
    e.runA("NETSERVER^SENDVARIABLE(\"VV\")");  // a two letter name decodes from the wrong offset
    e.runA("NETSERVER^SENDVARIABLE(\"V\")");
    CHECK(e.until([&] { return e.runB("V^GET()").i == 42; }));
    CHECK(e.runB("VV^GET()").i == 0);

    // NETNOTIFY: a change sends the variable through the started server (CMC_Variable::onChange
    // N 0x1009a64c, vtable 0xa4 sendVar("", this))
    e.runA("Q^SET(7)");  // one letter: see the two letter name above
    CHECK(e.until([&] { return e.runB("Q^GET()").i == 7; }));

    e.runB("LOG^SET(\"\")");
    e.runA("NETSERVER^SENDBEHAVIOUR(\"kuba\",\"BH\")");
    CHECK(e.until([&] { return e.runB("LOG^GET()").s == "beh"; }));

    // the client's own sends test a socket field that is never set: nothing goes out
    e.runB("NETCLIENT^SENDTEXT(\"hi\")");
    e.until([&] { return false; }, 300);
    CHECK(e.runA("NETSERVER^GETLATESTTEXT()").s == "");

    // the bye is 8 bytes; the message stack wants more than 8 before it hands one out
    e.srv->addHandler("ONDESTROYPLAYER", dynamic_cast<objects::Behaviour*>(e.a.getObject("BH")));
    e.runA("LOG^SET(\"\")");
    e.runB("NETCLIENT^DISCONNECT()");
    CHECK_FALSE(e.runB("NETCLIENT^ISCONNECTED()").b);
    e.until([&] { return false; }, 300);
    CHECK(e.runA("NETSERVER^GETPLAYERSNO()").i == 1);
    CHECK(e.runA("LOG^GET()").s == "");
    e.runA("NETSERVER^STOP()");
    CHECK(e.runA("NETSERVER^GETPLAYERSNO()").i == 0);
    objects::NetClient::receiverSleepMs() = sleepWas;
    objects::netio::hostIpOverride().clear();
}

TEST_CASE("NET wire: CNetMessage layouts, the message stack, variable offsets, isIpAddr") {
    namespace net = objects::net;
    std::string t = net::stringMessage(net::Text, "hi");
    CHECK(t == std::string("\x05\0\0\0\x0b\0\0\0hi\0", 11));
    CHECK(net::header(net::Bye) == std::string("\x04\0\0\0\x08\0\0\0", 8));
    std::string c = net::cmdMessage("GO", {"a", "bc"});
    CHECK(c == std::string("\x01\0\0\0\x10\0\0\0GO\0a\0bc\0", 16));
    std::string cmd;
    std::vector<std::string> ps;
    net::cmdParts(c, cmd, ps);
    CHECK(cmd == "GO");
    CHECK(ps == std::vector<std::string>{"a", "bc"});
    net::cmdParts(net::cmdMessage("X", {}), cmd, ps);
    CHECK(ps.empty());
    std::string v = net::variableMessage("V", script::Value::ofInt(7));
    CHECK(v == std::string("\x02\0\0\0\x12\0\0\0V\0\x01\0\0\0\x07\0\0\0", 18));
    CHECK(net::variableOffset(v) == 10);
    script::Value out;
    CHECK(net::netrestore(v, 10, out));
    CHECK(out.i == 7);
    CHECK(net::variableOffset(net::variableMessage("VV", script::Value::ofInt(7))) == 10);  // the value is at 11
    CHECK(net::variableMessage("S", script::Value::ofStr("ab")).size() == 9 + 1 + 4 + 3);
    CHECK(net::variableMessage("B", script::Value::ofBool(true)).size() == 9 + 1 + 5);
    CHECK(net::variableMessage("D", script::Value::ofDbl(1.5)).size() == 9 + 1 + 12);
    std::string p = net::pingMessage(1234);
    CHECK(p.size() == 0x400);
    CHECK(net::type(p) == net::Ping);
    CHECK(net::pingFlag(p) == 0);

    net::MessageStack st;
    std::string bye = net::header(net::Bye);
    st.push(bye.data(), bye.size());
    std::string m;
    CHECK_FALSE(st.get(m));  // exactly 8 buffered: not handed out
    st.push(t.data(), 3);
    CHECK(st.get(m));
    CHECK(m == bye);
    CHECK_FALSE(st.get(m));
    st.push(t.data() + 3, t.size() - 3);
    CHECK(st.get(m));
    CHECK(m == t);

    CHECK(net::isIpAddr("127.0.0.1"));
    CHECK_FALSE(net::isIpAddr("0.0.0.0"));
    CHECK_FALSE(net::isIpAddr("1.2.3"));
    CHECK_FALSE(net::isIpAddr("localhost"));
}

TEST_CASE("NET processing: a ping request goes back as a response, then to the listener") {
    NetEnv e;
    objects::NetPeer::Raw r{objects::net::pingMessage(5), "x", -1};
    e.srv->process(r);  // answered on socket -1 here: nothing sent, nothing raised
    CHECK(e.runA("NETSERVER^GETLATESTTEXT()").s == "");
}
