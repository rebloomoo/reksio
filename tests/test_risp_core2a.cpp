// risp-core2a's rows: PIKLib61's CUnit6 (startMusic 0x1005e760,
// the dynamic cnv, the object and playable lists, isToDestroy), CWindow::QuitOnError 0x10063430 and OnWindowCommand
// 0x10063420, the music holder's volume
#include <doctest.h>

#include "engine/game.h"
#include "engine/game_core_risp.h"
#include "engine/runtime.h"
#include "script/cnv.h"

using namespace bloomoo;

namespace {

struct RispScope {
    const engine::GameProfile* was;
    RispScope() : was(engine::swapGame(&engine::rispRow())) {}
    ~RispScope() { engine::swapGame(was); }
};

// the lines as 6.1's loader leaves them (CMElementsLoader::load 0x100426b0 upper cases the tokens)
engine::UnitRisp unitWith(const std::vector<std::string>& lines) {
    engine::UnitRisp u;
    u.elements = std::make_unique<script::CnvFile>(script::parseCnvLines(lines));
    return u;
}

}

TEST_CASE("risp's row: core2a's fields") {
    const engine::GameProfile& g = engine::rispRow();
    CHECK(g.unitStartMusicFn == engine::unitStartMusicRisp);
    CHECK(g.unitStopMusicEmpty);
    CHECK(g.unitSceneInit == engine::unitSceneInitRisp);
    CHECK(g.unitSceneDone == engine::unitSceneDoneRisp);
    CHECK(g.musicStartVolume == -1000);
    CHECK(g.quitOnErrorPosts);
    // the other games keep theirs
    CHECK(engine::game().unitStartMusicFn == nullptr);
    CHECK(engine::game().musicStartVolume == 0);
}

TEST_CASE("risp's CUnit6::startMusic 0x1005e760: the scene's music, else the MUSIC element's pick unless it plays") {
    RispScope rs;
    engine::UnitRisp none;
    CHECK(engine::unitMusicPickRisp(none, "", "") == "");
    CHECK(engine::unitMusicPickRisp(none, "a.wav", "a.wav") == "a.wav");
    engine::UnitRisp u = unitWith({"OBJECT=MUSIC", "MUSIC:TYPE=MUSIC", "MUSIC:FILENAME=muza2.WAV"});
    CHECK(engine::unitMusicPickRisp(u, "", "") == "MUZA2.WAV");
    // equalsIgnoreCase with +0xe4: the same name leaves it empty (nothing started)
    CHECK(engine::unitMusicPickRisp(u, "", "MUZA2.wav") == "");
    // the scene's own name wins over the element
    CHECK(engine::unitMusicPickRisp(u, "x.wav", "") == "x.wav");
    engine::UnitRisp other = unitWith({"OBJECT=TLO", "TLO:TYPE=IMAGE", "TLO:FILENAME=a.img"});
    CHECK(engine::unitMusicPickRisp(other, "", "") == "");
}

TEST_CASE("risp's CUnit6 lists: isToDestroy, addObject's own name, remove deletes") {
    engine::UnitRisp u = unitWith({"OBJECT=Kot", "Kot:TYPE=ANIMO", "Kot:FILENAME=a.ann"});
    CHECK(engine::unitIsToDestroyRisp(u, "KOT"));
    // contains 0x100423c0 does not upper case the name it is given
    CHECK_FALSE(engine::unitIsToDestroyRisp(u, "Kot"));
    u.name = "SCENA";
    int gone = 0;
    engine::unitAddObjectRisp(u, {"A", [&] { gone++; }});
    engine::unitAddObjectRisp(u, {"A", [&] { gone++; }});
    CHECK(u.objects.size() == 2);
    // addObject 0x1005da00 looks up the unit's own name: an object of that name stops every later add
    engine::unitAddObjectRisp(u, {"SCENA", nullptr});
    engine::unitAddObjectRisp(u, {"B", nullptr});
    CHECK(u.objects.size() == 3);
    engine::unitRemoveObjectRisp(u, "a");
    CHECK(gone == 1);
    CHECK(u.objects.size() == 2);
    engine::unitAddPlayableRisp(u, {"P", nullptr});
    engine::unitAddPlayableRisp(u, {"P", nullptr});
    CHECK(u.playables.size() == 1);
    CHECK(engine::unitFindRisp(u.playables, "p") != nullptr);
}

TEST_CASE("risp's CWindow::QuitOnError 0x10063430: the box, then type 1 posts the quit") {
    RispScope rs;
    engine::Runtime rt;
    CHECK(engine::quitOnErrorTextRisp(2000, "a.ann") == "Wystąpił błąd krytyczny, plik: a.ann nie został odnaleziony.");
    CHECK(engine::quitOnErrorTextRisp(5, "a").empty());
    CHECK_FALSE(engine::quitOnErrorRisp(rt, 2000, 0, "a"));
    CHECK_FALSE(rt.quitPosted);
    CHECK(engine::quitOnErrorRisp(rt, 2000, 1, "a"));
    CHECK(rt.quitPosted);
}

TEST_CASE("risp's CWindow::OnWindowCommand 0x10063420: the application's vt 0x38 with every id") {
    static int seen = 0;
    engine::windowOnWindowCommandRisp(0x9c41, [](void*, int id) { seen = id; }, nullptr);
    CHECK(seen == 0x9c41);
}
