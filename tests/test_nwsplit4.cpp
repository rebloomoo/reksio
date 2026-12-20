// nwsplit4: the RiKN / RiKwA branch compare of part 4. W's CFile isNet branches (CFile::Open W 0x100f68f0,
// CFile::fileExists W 0x100f7040, CFile::getNetPath W 0x100f5720), which RiKN's dll does not have
#include <doctest.h>

#include "engine/game.h"
#include "engine/paths.h"
#include "objects/behaviour.h"
#include "platform/vfs.h"

#include <csignal>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace bloomoo;

namespace {
#ifndef _WIN32
bool abortsStrict(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}
#endif

struct Setup {
    bool was = objects::strictMode();
    Setup() {
        objects::strictMode() = false;
        auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_nwsplit4";
        std::filesystem::remove_all(dir);
        platform::vfs().setSaveDir(dir.string());
        REQUIRE(platform::vfs().put("dane/game/s/a.cnv", "x"));
        REQUIRE(platform::vfs().put("top.txt", "t"));
    }
    ~Setup() {
        objects::strictMode() = was;
        engine::gameProductPath().clear();
        engine::setGame("rikn");
    }
};
}

TEST_CASE("W CFile::getNetPath: the name from the data, COMMON or WAVS folder on gameProductPath, as written") {
    Setup s;
    engine::gameProductPath() = "D:\\GRY";
    CHECK(engine::netPath("dane/game/s/a.cnv") == "D:\\GRYdane/game/s/a.cnv");
    CHECK(engine::netPath("common/x.img") == "D:\\GRYcommon/x.img");
    CHECK(engine::netPath("snd/wavs/q.wav") == "D:\\GRYwavs/q.wav");
    // none of them: the name as it is
    CHECK(engine::netPath("top.txt") == "top.txt");
}

TEST_CASE("CFile::fileExists: the plain fopen; W retries through getNetPath only with gameProductPath set") {
    Setup s;
    for (const char* g : {"rikn", "rikwa"}) {
        REQUIRE(engine::setGame(g));
        CHECK(engine::cfileExists("a.cnv", "dane/game/s"));
        CHECK_FALSE(engine::cfileExists("b.cnv", "dane/game/s"));
        // no gameProductPath: no try made
        CHECK_FALSE(engine::netOpen("dane/game/s/b.cnv", "x"));
    }
    engine::gameProductPath() = "D:\\GRY";
    // N 0x100f5ec0 has no retry, whatever the path holds
    REQUIRE(engine::setGame("rikn"));
    CHECK_FALSE(engine::netOpen("dane/game/s/b.cnv", "x"));
    CHECK_FALSE(engine::cfileExists("b.cnv", "dane/game/s"));
    REQUIRE(engine::setGame("rikwa"));
    // the retry's getNetPath name is in the ROOTPATH folder: refused, the guard says no
    CHECK(engine::netOpen("dane/game/s/b.cnv", "x"));
    CHECK_FALSE(engine::cfileExists("b.cnv", "dane/game/s"));
    // a name with no data folder in it: getNetPath leaves it, the retry opens the resolved name
    CHECK_FALSE(engine::netOpen("top.txt", "x"));
    CHECK(engine::cfileExists("$top.txt", ""));
    CHECK_FALSE(engine::cfileExists("$none.txt", ""));
    // a drive name: the full name stays "" and nothing opens
    CHECK_FALSE(engine::cfileExists("C:top.txt", ""));
#ifndef _WIN32
    CHECK(abortsStrict([] { engine::cfileExists("b.cnv", "dane/game/s"); }));
    CHECK_FALSE(abortsStrict([] { engine::cfileExists("a.cnv", "dane/game/s"); }));
#endif
}

TEST_CASE("W CFile::Open: getNetPath's name tried first while gameProductPath is set, not for a ~ name") {
    Setup s;
    REQUIRE(engine::setGame("rikwa"));
    // nothing set: the language folder chain as before
    CHECK(engine::openFileName("dane/game/s/a.cnv") == "dane/game/s/a.cnv");
    CHECK(platform::vfs().read(engine::resolveFile("a.cnv", "dane/game/s")) == std::string("x"));
    engine::gameProductPath() = "D:\\GRY";
    // non-strict: the refused fopens fail and the plain tries open the file
    CHECK(platform::vfs().read(engine::resolveFile("a.cnv", "dane/game/s")) == std::string("x"));
    CHECK(engine::openTilde() == false);
#ifndef _WIN32
    CHECK(abortsStrict([] { platform::vfs().read(engine::resolveFile("a.cnv", "dane/game/s")); }));
    // the "~" branch comes before isNet
    CHECK_FALSE(abortsStrict([] { platform::vfs().read(engine::resolveFile("~Dane\\GAME\\S\\A.CNV", "dane/game/s")); }));
    // a name getNetPath leaves as it is: the same file as the plain tries
    CHECK_FALSE(abortsStrict([] { platform::vfs().read(engine::resolveFile("$top.txt", "")); }));
    REQUIRE(engine::setGame("rikn"));
    CHECK_FALSE(abortsStrict([] { platform::vfs().read(engine::resolveFile("a.cnv", "dane/game/s")); }));
#endif
}
