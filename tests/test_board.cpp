// the debug texts' board (plansza, platform/board.h): a CNVLOADER's file names it, the scene's unload clears it,
// and the label is the file's name (a "__" table's folder)
#include <doctest.h>

#include "engine/engine.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/misc.h"
#include "platform/board.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <filesystem>

using namespace bloomoo;

TEST_CASE("board: the label of a board file") {
    CHECK(platform::boardLabel("dane/game/przygoda/arcade/paryz.cnv") == "paryz");
    CHECK(platform::boardLabel("dane/game/przygoda/cutscenki/00a_intro/__scena.txt") == "00a_intro");
    CHECK(platform::boardLabel("dane/game/przygoda/cutscenki/rtype1.txt") == "rtype1");
    CHECK(platform::boardLabel("CNVLEVEL1.CNV") == "cnvlevel1");
    CHECK(platform::boardLabel("$t\\More.cnv") == "more");
}

TEST_CASE("board: a CNVLOADER's file is the board until the scene unloads") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_board";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("t");
    platform::vfs().put("t/paryz.cnv", "OBJECT=X\nX:TYPE=INTEGER\nX:VALUE=12\n");
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "ARCADE", objects::TScene};
    scene.setEngine(&eng);
    script::Ctx ctx;
    ctx.cont = &scene;
    auto f = std::make_shared<script::CnvFile>(script::parseCnvLines({"OBJECT=CNVLOADER", "CNVLOADER:TYPE=CNVLOADER"}));
    eng.initObjects(eng.createObjects(&scene, f));
    scene.adopt(std::make_unique<objects::CnvLoader>(&scene, nullptr));
    platform::clearBoard();
    CHECK(platform::currentBoard().empty());
    script::runText("CNVLOADER^LOAD(\"$t\\paryz.cnv\")", ctx);
    REQUIRE(scene.getObject("X"));
    CHECK(platform::currentBoard() == "paryz");
    // a second one (ric's arcade loads a cutscene's cnv over its room) is the board, its release brings back the room
    platform::vfs().put("t/scenka.cnv", "OBJECT=Y\nY:TYPE=INTEGER\n");
    script::runText("CNVLOADER^LOAD(\"$t\\scenka.cnv\")", ctx);
    CHECK(platform::currentBoard() == "scenka");
    script::runText("CNVLOADER^RELEASE(\"$t\\scenka.cnv\")", ctx);
    CHECK(platform::currentBoard() == "paryz");
    // the scene's unload (SceneBase::unload's forgetScene): no board until the next one loads its own
    scene.unloadObjects();
    eng.forgetScene(&scene);
    CHECK(platform::currentBoard().empty());
}
