// riu-int: the riu row as the integration wired it (every group's applyRiu<Group>, the runnerLacks of all of them)
// and the start-up's cd (FindCD 0x1000be90 finds Ufo.ini in the game's data)
#include <doctest.h>

#include "engine/game.h"
#include "engine/game_core_riu.h"
#include "engine/input.h"
#include "objects/behaviour.h"
#include "objects/object.h"
#include "platform/vfs.h"

#include <cstdio>
#include <filesystem>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;

namespace {

std::string riuDir() {
    return (std::filesystem::path(BLOOMOO_GAME_DIR).parent_path() / "RiU-piklib71").string();
}

}

TEST_CASE("riu-int: the riu row has every group's fields and asks every group's runnerLacks") {
    const engine::GameProfile& g = engine::gameRiu;
    CHECK(std::string(g.key) == "riu");
    // core, animo, seq, coll, btn, text, scene: one field each that only their apply sets
    CHECK(g.tickRiu);
    CHECK(g.collisionNotifyAlways);
    CHECK(g.seqPanDivisor == 400);
    CHECK(g.timerSetWritesTicks);
    CHECK(g.imageMonitorNoFlag);
    CHECK(g.sceneInit != nullptr);
    REQUIRE(g.runnerLacks != nullptr);
    // seq's SEQUENCE GETEVENTNAME, coll's TIMER PAUSE, text's FONT GETHEIGHT
    CHECK(g.runnerLacks(objects::TTimer, "PAUSE"));
    CHECK(g.runnerLacks(objects::TFont, "GETHEIGHT"));
    CHECK(g.runnerLacks(objects::TSequence, "GETEVENTNAME"));
    CHECK_FALSE(g.runnerLacks(objects::TSequence, "PLAY"));
}

TEST_CASE("riu-int: FindCD finds the cd when the game's data holds Ufo.ini (no strict stop)") {
    if (!std::filesystem::exists(riuDir() + "/Ufo.ini")) return;
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        objects::strictMode() = true;
        engine::swapGame(&engine::gameRiu);
        if (!platform::vfs().mount(riuDir())) _exit(2);
        _exit(engine::exeStartupRiu() == "dane/application.def" ? 0 : 3);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    CHECK(WIFEXITED(st));
    CHECK(WEXITSTATUS(st) == 0);
}

TEST_CASE("riu-int: CMC_Keyboard of riu, getKeySignal 0x10057ac0's names and no enabled test") {
    CHECK(engine::gameRiu.keyboardRiu);
    REQUIRE(engine::gameRiu.keySignal == engine::keySignalNameRiu);
    CHECK_FALSE(engine::gameRikn.keyboardRiu);
    CHECK(engine::gameRikn.keySignal == nullptr);
    CHECK_FALSE(engine::ricRow().keyboardRiu);
    CHECK(std::string(engine::keySignalNameRiu(0x01)) == "ESC");
    CHECK(std::string(engine::keySignalNameRiu(0x1c)) == "ENTER");
    CHECK(std::string(engine::keySignalNameRiu(0xc8)) == "UP");
    CHECK(std::string(engine::keySignalNameRiu(0xcf)) == "END");
    CHECK(std::string(engine::keySignalNameRiu(0xd3)) == "DELETE");
    // no letters, digits, space or tab in riu's table (the other games' have them)
    for (int c : {0x02, 0x0b, 0x0e, 0x0f, 0x10, 0x1e, 0x39, 0x47, 0x4f, 0xd4})
        CHECK(std::string(engine::keySignalNameRiu(c)).empty());
    CHECK(std::string(engine::keySignalName(0x1e)) == "A");
}

TEST_CASE("riu-int: riu takes riwc / ric's FILTER fade fields, keeps its own ROTATE kernel and STATICFILTER keys") {
    const engine::GameProfile& g = engine::gameRiu;
    CHECK(g.dynFilterRiwcRic);
    CHECK(g.filterFtol == engine::gameRiwc.filterFtol);
    CHECK(g.vectorFsqrt != nullptr);
    CHECK(g.staticRotate == nullptr);
    CHECK(g.staticRotateRiu != nullptr);
    CHECK_FALSE(g.staticFilterKeysRiwcRic);
    CHECK(g.staticFilterRiu);
}
