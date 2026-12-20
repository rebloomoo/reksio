// risp-int: the integration's hook-ups and the CLanguageOSVer test
// risp-core2b kept with its CPlaylist model (that model is gone: risp-seq2's objects/playlist_risp.cpp is the one)
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_core_risp.h"
#include "objects/playlist_risp.h"
#include "platform/vfs.h"
#include "script/interp_risp.h"

#include <algorithm>
#include <filesystem>
#include <map>
#include <string>

using namespace bloomoo;
using namespace bloomoo::engine;

namespace {
struct RispGame {
    const GameProfile* was = swapGame(&rispRow());
    ~RispGame() { swapGame(was); }
};

// a playable the unit lists, as the playlist sees it
struct Item : objects::PlaylistItemRisp {
    std::string log;
    std::vector<objects::PlaylistRisp*> obs;
    void visible(bool on) override { log += on ? "V" : "v"; }
    void play(const std::string& p) override { log += "P(" + p + ")"; }
    void stop(bool) override { log += "S"; }
    void pause() override {}
    void resume() override {}
    void show() override { log += "+"; }
    void hide() override { log += "-"; }
    void addNotifier(objects::PlaylistRisp* o) override { obs.push_back(o); }
    void removeNotifier(objects::PlaylistRisp* o) override { std::erase(obs, o); }
    bool isAnimo() const override { return false; }
    void animoPlay(const std::string&, int) override {}
    void animoPlay() override {}
};
}  // namespace

TEST_CASE("risp CLanguageOSVer: the five codes and the lower case folders") {
    const GameProfile& g = rispRow();
    REQUIRE(g.languageCount == 5);
    std::map<std::string, int> ids;
    for (int i = 0; i < g.languageCount; i++) ids[g.languages[i].code] = g.languages[i].id;
    CHECK(g.languageFolders[ids["0415"]] == std::string("pol"));
    CHECK(g.languageFolders[ids["0419"]] == std::string("rus"));
    CHECK(ids.count("040E") == 0);
    CHECK(g.languageFolderCount == 6);
}

TEST_CASE("risp-int: the row's hook-ups (runner slots, QuitOnError, the playlist and canvas refresh of the unit)") {
    const GameProfile& g = rispRow();
    CHECK(g.runnerRisp[2]);
    CHECK(g.runnerRisp[4]);
    CHECK(g.runnerRisp[5]);
    CHECK(g.runnerRisp[6]);
    CHECK(g.quitOnError == quitOnErrorRisp);
    CHECK(g.animoLoadError);
    CHECK(g.playlistLoadRisp == unitPlaylistLoadRisp);
    CHECK(g.unitCanvasRefreshed == unitCanvasRefreshedRisp);
    CHECK(g.playlistMake);
    for (const GameProfile* o : {&gameRikn, &gameRikwa, &gameRiwc, &ricRow(), &riuRow()}) {
        CHECK_FALSE(o->quitOnError);
        CHECK_FALSE(o->unitCanvasRefreshed);
        CHECK_FALSE(o->runnerRisp[2]);
    }
    // the 37 names of CMC_Animo_Runner::run 0x100266e0 are methodnames_risp.cpp's
    const auto* n = script::runnerNamesRisp(objects::TAnimo);
    REQUIRE(n);
    CHECK(n->size() == 37);
}

TEST_CASE("risp-int: CUnit6's playlist: loadDefaultPlaylist, the initial update's play(\"Playlist\"), the canvas refresh "
          "goes on, setRetCode") {
    RispGame rg;
    ManualClock clk;
    Engine eng{&clk};
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_risp_int";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("u");
    platform::vfs().put("u/SC.pls", "OBJECT=PLAYLIST\nPLAYLIST:SHOW=BG\nPLAYLIST:ENTER=3\nPLAYLIST:QUIT=1");
    UnitRisp& u = unitRisp();
    u = UnitRisp{};
    Item bg;
    u.objects.push_back({"BG", nullptr, &bg});
    REQUIRE(unitLoadDefaultPlaylistRisp(eng, u, "u/SC.pls"));
    REQUIRE(u.pl);
    CHECK(u.pl->isLoaded());
    // onInitialUpdate 0x1005d510: the playlist's play("Playlist") (vt 0x34): SHOW waits for the canvas
    unitOnInitialUpdateRisp();
    CHECK(bg.log == "V");
    CHECK(u.retCode == 0);
    // onCanvasRefreshed 0x1005d590 hands it on: ENTER 3 -> (3 - 1) | 0x100, the pass stops there
    unitCanvasRefreshedRisp();
    CHECK(u.retCode == 0x102);
    // done deletes it
    u.pl.reset();
    unitCanvasRefreshedRisp();
    u = UnitRisp{};
}
