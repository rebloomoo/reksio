// an intended exception
// every game's cd check passes whatever the data folder holds, strict mode included, and the cd path is the
// game's data folder. rikn / rikwa: CPath::isCD and findCD N 0x100170c0 / W 0x10017150 (startup.cpp); riwc: findCD
// 0x1000d9d0 (startup_riwc.cpp); ric: findCD 0x1000dce0 (startup_ric.cpp); riu: FindCD 0x1000be90 (startup_riu.cpp)
#include <doctest.h>

#ifndef _WIN32
#include "engine/filedead.h"
#include "engine/game.h"
#include "engine/game_core_ric.h"
#include "engine/game_core_riu.h"
#include "engine/game_riwc.h"
#include "engine/paths.h"
#include "engine/startup.h"
#include "objects/behaviour.h"
#include "platform/vfs.h"

#include <csignal>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;

namespace {

// the start-up of one game row on an empty data folder (no ini, no Ufo.ini, nothing), in strict mode: exit 0 when
// it returns the data folder's application.def with the cd path at the data folder
bool passesOnEmptyData(const engine::GameProfile* row, const std::function<std::string()>& start) {
    const auto dir = std::filesystem::temp_directory_path() / ("bloomoo_test_cdpass_" + std::to_string(getpid()));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "data");
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        engine::swapGame(row);
        if (!platform::vfs().mount((dir / "data").string())) _exit(2);
        platform::vfs().setSaveDir((dir / "saves").string());
        objects::strictMode() = true;
        engine::cdPath() = "elsewhere";
        const std::string def = start();
        _exit(def == "dane/application.def" && engine::cdPath().empty() ? 0 : 3);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    std::filesystem::remove_all(dir);
    return WIFEXITED(st) && WEXITSTATUS(st) == 0;
}

}

TEST_CASE("cd check exception: rikn and rikwa's findCD passes on a folder with no ini, strict mode included") {
    CHECK(passesOnEmptyData(&engine::gameRikn, [] { return engine::exeStartup(); }));
    CHECK(passesOnEmptyData(&engine::gameRikwa, [] { return engine::exeStartup(); }));
}

TEST_CASE("cd check exception: riwc's findCD 0x1000d9d0 passes on a folder with no ini") {
    CHECK(passesOnEmptyData(&engine::gameRiwc, [] { return engine::exeStartupRiwc(); }));
}

TEST_CASE("cd check exception: ric's findCD 0x1000dce0 passes on a folder with no Czarodzieje.ini") {
    CHECK(passesOnEmptyData(&engine::ricRow(), [] { return engine::exeStartupRic(); }));
}

TEST_CASE("cd check exception: riu's FindCD 0x1000be90 finds the cd in the game folder, Ufo.ini or not") {
    CHECK(passesOnEmptyData(&engine::riuRow(), [] { return engine::exeStartupRiu(); }));
}

TEST_CASE("cd check exception: CPath::isCD passes (the game runs, no Autorun.exe), WinMain goes on") {
    engine::DllPath p(nullptr, "c:\\game");
    CHECK_FALSE(p.isCD());
    engine::ExeFacts f;
    CHECK(engine::exeDecide(f).step == engine::ExeStep::Run);
}
#endif
