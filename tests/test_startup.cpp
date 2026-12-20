// nemo.exe / Rex5.exe WinMain 0x407380: the start-up decisions, Rex5's PRODUCT folder, SUBDIR's
// cd path, the CApplication ctor's ini copy
#include <doctest.h>

#include "engine/game.h"
#include "engine/paths.h"
#include "engine/startup.h"
#include "objects/variable.h"
#include "platform/vfs.h"

#include <filesystem>

using namespace bloomoo;
using engine::ExeFacts;
using engine::ExeStep;

TEST_CASE("WinMain: the start-up steps in their order") {
    ExeFacts f;
    CHECK(engine::exeDecide(f).step == ExeStep::Run);
    // the temp updater first, then uninstall, another window (the cd check always passes: an intended exception)
    ExeFacts a = f;
    a.tempUpdate = a.uninstall = a.otherInstance = true;
    CHECK(engine::exeDecide(a).step == ExeStep::CopyExe);
    a.tempUpdate = false;
    CHECK(engine::exeDecide(a).step == ExeStep::Uninstall);
    a.uninstall = false;
    CHECK(engine::exeDecide(a).step == ExeStep::OtherInstance);
    a.otherInstance = false;
    CHECK(engine::exeDecide(a).step == ExeStep::Run);
    // the web install: failed, install, else its path on a hard disk (no findCD)
    ExeFacts w = f;
    w.webInstall = true;
    w.installOk = false;
    CHECK(engine::exeDecide(w).step == ExeStep::InstallFailed);
    w.installOk = true;
    w.install = true;
    CHECK(engine::exeDecide(w).step == ExeStep::Installed);
    w.install = false;
    w.cmdPath = "C:\\GRA";
    auto ws = engine::exeDecide(w);
    CHECK(ws.step == ExeStep::Run);
    CHECK(ws.hdd);
    CHECK(ws.path == "C:\\GRA");
    // SUBDIR only without a path on the command line
    ExeFacts s = f;
    s.subdir = "GRA";
    CHECK(engine::exeDecide(s).path == "GRA");
    s.cmdPath = "X";
    CHECK(engine::exeDecide(s).path == "X");
    // findCD always passes (an intended exception, 2026-11-12): with or without DEMO or a hard disk path
    ExeFacts c = f;
    CHECK(engine::exeDecide(c).step == ExeStep::Run);
    c.demo = true;
    CHECK(engine::exeDecide(c).step == ExeStep::Run);
    c.demo = false;
    c.cmdHdd = true;
    CHECK(engine::exeDecide(c).step == ExeStep::Run);
}

static void saves(const char* tag) {
    auto dir = std::filesystem::temp_directory_path() / tag;
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
}

TEST_CASE("exeStartup: the port's facts, SUBDIR's cd path for $ names and application.def, rootPath for resolveFileNameEx") {
    saves("bloomoo_test_startup");
    REQUIRE(platform::vfs().put("bloomoo.ini", "[MAIN]\r\nINI=g.ini\r\nSUBDIR=Gra\r\n"));
    REQUIRE(platform::vfs().put("g.ini", ""));
    CHECK(engine::exeStartup() == "gra/dane/application.def");
    CHECK(engine::cdPath() == "gra");
    CHECK(engine::resolveFile("$COMMON\\A.DTA", "x") == "gra/common/a.dta");
    CHECK(engine::resolveFileEx("$COMMON\\A.DTA", "x") == "common/a.dta");
    CHECK(engine::resolveFile("A.DTA", "x") == "x/a.dta");
    REQUIRE(platform::vfs().put("bloomoo.ini", "[MAIN]\r\nINI=g.ini\r\n"));
    CHECK(engine::exeStartup() == "dane/application.def");
    CHECK(engine::cdPath().empty());
    CHECK(engine::resolveFile("$COMMON\\A.DTA", "x") == "common/a.dta");
}

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#include <csignal>
#include "objects/behaviour.h"
static bool startupAbortsStrict(const std::function<void()>& fn) {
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

TEST_CASE("exeStartup in strict mode: copy.exe refused, a missing ini passes findCD (the intended cd exception)") {
    saves("bloomoo_test_startup_strict");
    REQUIRE(platform::vfs().put("bloomoo.ini", "[MAIN]\r\nINI=g.ini\r\n"));
    REQUIRE(platform::vfs().put("g.ini", ""));
    CHECK(!startupAbortsStrict([] { engine::exeStartup(); }));
    REQUIRE(platform::vfs().put("temp/up.EXE", "x"));
    CHECK(startupAbortsStrict([] { engine::exeStartup(); }));
    // guarded: the game runs
    CHECK(engine::exeStartup() == "dane/application.def");
    saves("bloomoo_test_startup_strict2");
    REQUIRE(platform::vfs().put("bloomoo.ini", "[MAIN]\r\nINI=gone.ini\r\n"));
    CHECK(!startupAbortsStrict([] { engine::exeStartup(); }));
    CHECK(engine::exeStartup() == "dane/application.def");
    // a DEMO application has no cd check either
    REQUIRE(platform::vfs().put("dane/application.def", "OBJECT=DEMO\nDEMO:TYPE=APPLICATION\n"));
    CHECK(!startupAbortsStrict([] { engine::exeStartup(); }));
}
#endif

TEST_CASE("Rex5 PRODUCT: Bloomoo.ini and the game's ini copied once into the product folder, read from there") {
    // Rex5.exe WinMain 0x407380 (CopyFileA 0x407e20, failIfExists), W CApplication ctor 0x100176e0
    saves("bloomoo_test_startup_product");
    REQUIRE(platform::vfs().put("bloomoo.ini", "[MAIN]\r\nPRODUCT=Rex\r\nTITLE=root\r\nINI=rex5.ini\r\n"));
    REQUIRE(platform::vfs().put("rex5.ini", "[S]\r\nA=1\r\n"));
    // nemo.exe has no PRODUCT
    CHECK(objects::productFolder().empty());
    CHECK(objects::bloomooIniMain("TITLE") == "root");
    CHECK(objects::iniFile() == "rex5.ini");
    REQUIRE(engine::setGame("rikwa"));
    CHECK(objects::productFolder() == "appdata/aidemmedia/rex");
    CHECK(objects::bloomooIniMain("TITLE") == "root");
    CHECK(platform::vfs().has("appdata/aidemmedia/rex/bloomoo.ini"));
    // the copy is not replaced: a later root change is not seen
    REQUIRE(platform::vfs().put("bloomoo.ini", "[MAIN]\r\nPRODUCT=Rex\r\nTITLE=changed\r\nINI=rex5.ini\r\n"));
    CHECK(objects::bloomooIniMain("TITLE") == "root");
    CHECK(objects::iniFile() == "appdata/aidemmedia/rex/rex5.ini");
    CHECK(objects::iniGet("S", "A") == "1");
    objects::iniPut("S", "A", "2");
    CHECK(objects::iniGet("S", "A") == "2");
    CHECK(*platform::vfs().readPlain("rex5.ini") == "[S]\r\nA=1\r\n");
    // SYSTEM^GETPRODUCTPATH (0x10093450): the config file's folder; GETROOTPATH: ROOTPATH as read
    CHECK(engine::game().productPath() == "$\\appdata\\aidemmedia\\rex\\");
    CHECK(engine::game().rootPath() == "");
    REQUIRE(platform::vfs().put("bloomoo.ini", "[MAIN]\r\nROOTPATH=D:\\GRY\r\n"));
    CHECK(engine::game().rootPath() == "D:\\GRY");
    CHECK(engine::game().productPath() == "$\\");
    engine::setGame("rikn");
}
