// preloadall: how risp, riu, riwc, rikn and rikwa name their next scenes, boards and sounds, as the web build's
// plan reads them (formats/reach.h)
#include <doctest.h>

#include "formats/bundle.h"
#include "formats/reach.h"

using namespace bloomoo::formats;

TEST_CASE("preloadall: a goto with a space before its bracket, and the episode's goto called by name") {
    ReachIndex idx;
    idx.scenes = {"MENUGLOWNE", "TRAMPOLINA", "14PERLY", "NAWRAKU", "LATAWIEC"};
    idx.runners = {"RATUNEK", "PIRACI"};
    // risp's TRAMPOLINA
    idx.add("trampolina.cnv", {"beh_exit:code = { Ratunek^goto (\"14perly\"); }"});
    CHECK(sceneReach(idx, "TRAMPOLINA", {"trampolina.cnv"}).next == std::vector<std::string>{"14PERLY"});
    // risp's MENUGLOWNE: the chapter's scene a variable the chapters' own scenes set
    idx.add("menu.cnv", {"dowraku:code={menuglowne^run(\"Ratunek\",\"Goto\",saverozdzial1);}"});
    idx.add("nawraku.cnv", {"surf:onInit={saverozdzial1^set(\"NaWraku\");}"});
    idx.add("latawiec.cnv", {"varLevel:onInit={saverozdzial1^set(\"Latawiec\");}"});
    Reach m = sceneReach(idx, "MENUGLOWNE", {"menu.cnv"}, {"menu.cnv"});
    CHECK(m.next == std::vector<std::string>{"NAWRAKU", "LATAWIEC"});
    CHECK(m.near == 0);
    CHECK(m.unresolved.empty());
    // a RUN of a behaviour by name stays a RUN
    idx.add("x.cnv", {"q:code={beh^run(\"a\",\"b\",c);}"});
    CHECK(idx.runs.count("BEH") == 1);
}

TEST_CASE("preloadall: a goto built at run time names its one-hop scenes: a variable and a concatenation") {
    ReachIndex idx;
    idx.scenes = {"MENU", "LEVEL1", "LEVEL2", "LEVEL3", "OTHER"};
    idx.runners = {"EP"};
    idx.add("menu.cnv", {"BTN:ONCLICKED={SNEXT^SET(\"OTHER\");EP^GOTO(SNEXT);}",
                         "BTN2:ONCLICKED={EP^GOTO([\"LEVEL\"+ILEVEL]);}"});
    Reach m = sceneReach(idx, "MENU", {"menu.cnv"}, {"menu.cnv"});
    // both in the scene's own code: near, fetched ahead with their folders
    CHECK(m.next == std::vector<std::string>{"OTHER", "LEVEL1", "LEVEL2", "LEVEL3"});
    CHECK(m.near == 4);
    CHECK(m.unresolved.empty());
}

TEST_CASE("preloadall: a variable the scene only clears takes the values the other scenes give it") {
    ReachIndex idx;
    idx.scenes = {"MENUGLOWNE", "S16_SPACEINVADERS", "S12_1_BUDA"};
    idx.runners = {"PRZYGODA", "UFO"};
    // riu's MENUGLOWNE: back to the scene a chapter was left in, VARLEVEL1 .. 8 set by the chapters' scenes
    idx.add("menu.cnv", {"BEHRESET:CODE={VARLEVEL1^SET( \"\" );VARLEVEL2^SET( \"\" );}",
                         "CONDGOTOROZDZIAL:ONRUNTIMESUCCESS={PRZYGODA^GOTO( UFO^RUN( [\"VARLEVEL\" + VARNR], \"GET\" ));}"});
    idx.add("s16.cnv", {"BEHINIT:CODE={VARLEVEL1^SET(\"S16_SPACEINVADERS\");}"});
    idx.add("s12.cnv", {"BEHINIT:CODE={VARLEVEL2^SET(\"S12_1_BUDA\");}"});
    Reach m = sceneReach(idx, "MENUGLOWNE", {"menu.cnv"}, {"menu.cnv"});
    CHECK(m.next == std::vector<std::string>{"S16_SPACEINVADERS", "S12_1_BUDA"});
    CHECK(m.near == 0);
    // and each of them read at run time (what the save holds: the chapter's scene goes first)
    CHECK(m.watch == std::vector<std::string>{"var VARLEVEL1", "var VARLEVEL2"});
    // a set here that names a scene keeps the others out
    idx.add("menu2.cnv", {"Q:CODE={VARX^SET(\"S12_1_BUDA\");PRZYGODA^GOTO(VARX);}"});
    idx.add("s16.cnv", {"R:CODE={VARX^SET(\"S16_SPACEINVADERS\");}"});
    CHECK(sceneReach(idx, "MENUGLOWNE", {"menu2.cnv"}, {"menu2.cnv"}).next == std::vector<std::string>{"S12_1_BUDA"});
}

TEST_CASE("preloadall: a scene's folder is its own unless another scene's lies below it; the boards' files") {
    // ric: the episode's scenes share przygoda/, ARCADE has arcade/ with its rooms below, no scene's
    std::map<std::string, std::vector<std::string>> entries = {
        {"START", {"common/x.class", "dane/game/przygoda/start.cnv"}},
        {"ARCADE", {"dane/game/przygoda/arcade/arcade.cnv", "dane/game/przygoda/arcade/miasto.cnv"}},
        {"APP", {"dane/application.def", "app.cnv"}},
    };
    auto dirs = sceneDirs(entries, {"START", "ARCADE"});
    CHECK(dirs == std::map<std::string, std::string>{{"START", "dane/game/przygoda"}, {"ARCADE", "dane/game/przygoda/arcade"}});
    CHECK(ownFolder(dirs, "ARCADE") == "dane/game/przygoda/arcade/");
    CHECK(ownFolder(dirs, "START") == "");
    CHECK(ownFolder(dirs, "APP") == "");
    // what the boards name comes with them: each followed through its tables, up to the cap
    std::map<std::string, std::vector<std::string>> refs = {
        {"a/miasto.cnv", {"a/miasto/brama.ann", "a/miasto/wst0.arr"}},
        {"a/miasto/wst0.arr", {"wavs/nar_m223.wav"}},
        {"a/teatr.cnv", {"a/teatr/dialogi.dta"}},
        {"a/teatr/dialogi.dta", {"wavs/big.wav"}},
    };
    std::map<std::string, size_t> sizes = {{"a/miasto/brama.ann", 10}, {"wavs/nar_m223.wav", 10}, {"wavs/big.wav", 100}};
    CHECK(boardsFiles({"a/miasto.cnv", "a/teatr.cnv"}, refs, sizes, 50) ==
          std::set<std::string>{"a/miasto.cnv", "a/miasto/brama.ann", "a/miasto/wst0.arr", "wavs/nar_m223.wav", "a/teatr.cnv",
                                "a/teatr/dialogi.dta"});
}
