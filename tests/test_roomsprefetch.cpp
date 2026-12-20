// what the web build fetches ahead for ric's arcade rooms (formats/reach.h): the board a scene's __INIT__ loads by a
// variable, and a template's variable that is a structure's field
#include <doctest.h>

#include "formats/reach.h"
#include "formats/startorder.h"

using namespace bloomoo::formats;

TEST_CASE("roomsprefetch: a board's variable set from a store is read from the store (rikn's ARCADE)") {
    std::vector<std::string> arcade = {
        "__INIT__:CODE={CLSNOTESOBJ^NEW(\"NTS\");@STRING(\"SSCENE\",GSAVE^GET(\"ARCADE_SCENE_NAME\"));"
        "CNVLOADER^LOAD([SSCENE+\".CNV\"]);}",
    };
    CHECK(initBoardVars(arcade) == std::vector<std::string>{"store GSAVE ARCADE_SCENE_NAME"});
    // a plain variable stays one
    CHECK(initBoardVars({"__INIT__:CODE={CNVLOADER^LOAD([G_ROOM+\".CNV\"]);}"}) == std::vector<std::string>{"G_ROOM"});
}

TEST_CASE("roomsprefetch: the files __INIT__ loads by a variable and an end (ric's DIALOGS)") {
    std::vector<std::string> dialogs = {
        "__INIT__:CODE={SCENENAME^SET(\"DIALOGS\");BEHSETUP^RUN();}",
        "BEHSETUP:CODE={VARSTEMP0^SET([G_SDIALOGCHARACTER+\".ANN\"]);ANNCHARACTER^LOAD(VARSTEMP0);"
        "VARSTEMP0^SET([G_SDIALOGCHARACTER+\"_TLO.IMG\"]);IMGTLO^LOAD(VARSTEMP0);}",
        // a board: initBoardVars', not here
        "__TICK__:CODE={CNVLOADER^LOAD([G_SROOM+\".CNV\"]);}",
        // not reached from __INIT__
        "LATER:CODE={X^LOAD([G_SOTHER+\".ANN\"]);}",
    };
    CHECK(initLoads(dialogs) == std::vector<InitLoad>{{"G_SDIALOGCHARACTER", ".ANN"}, {"G_SDIALOGCHARACTER", "_TLO.IMG"}});
    CHECK(initLoads({"X:CODE={A^LOAD([G_A+\".ANN\"]);}"}).empty());
}

TEST_CASE("roomsprefetch: a start request asks for what the scene and its room read first ahead of the room's music") {
    // ric's ARCADE in miasto: its own start, then the room's _def rows and its entry talk, then the folder and music
    std::vector<std::string> own = {"arcade/arcade.cnv", "arcade/rex.ann"};
    std::vector<std::string> first = {"arcade/miasto/brama.ann", "arcade/miasto/wst0.arr", "wavs/nar_m223.wav"};
    std::vector<std::string> board = {"arcade/miasto.cnv", "arcade/miasto/brama.ann", "wavs/k_miasto_01.wav",
                                      "arcade/miasto/kosz.ann", "arcade/miasto/wst0.arr", "wavs/nar_m223.wav"};
    auto o = startOrder("arcade/miasto/bkg.img", own, first, board);
    CHECK(o == std::vector<std::string>{"arcade/miasto/bkg.img", "arcade/arcade.cnv", "arcade/rex.ann", "arcade/miasto/brama.ann",
                                        "arcade/miasto/wst0.arr", "wavs/nar_m223.wav", "arcade/miasto.cnv",
                                        "wavs/k_miasto_01.wav", "arcade/miasto/kosz.ann"});
    // no background, no board: the own start as it was
    CHECK(startOrder("", own, {}, {}) == own);
}

TEST_CASE("roomsprefetch: the board __INIT__ loads by a variable, through the behaviours it runs") {
    // ric's ARCADE: __INIT__ runs __LOAD_DB__, which loads [G_SARCADEOBJECTS+".CNV"]
    std::vector<std::string> arcade = {
        "__INIT__:CODE={VARBLOCKSCENE^SET(FALSE);__LOAD_DB__^RUN();@IF(\"A\",\"_\",\"1\",\"BFITMP1\",\"\");}",
        "__LOAD_DB__:CODE={VARSTEMP0^SET([G_SARCADEOBJECTS+\".CNV\"]);CNVLOADER^LOAD(VARSTEMP0);DBOBJECTS^LOAD(X);}",
        "BFITMP1:CODE={CNVLOADER^LOAD([G_SOTHER + \".CNV\"]);}",
        // not reached from __INIT__
        "LATER:CODE={CNVLOADER^LOAD([G_SCUTSCENE+\".CNV\"]);}",
        // reached, but no CNVLOADER on the line
        "__TICK__:CODE={S^SET([G_SNOLOAD+\".CNV\"]);}",
    };
    CHECK(initBoardVars(arcade) == std::vector<std::string>{"G_SARCADEOBJECTS", "G_SOTHER"});
    CHECK(initBoardVars({"X:CODE={CNVLOADER^LOAD([G_A+\".CNV\"]);}"}).empty());
}

TEST_CASE("roomsprefetch: a template's variable can be a structure's field") {
    // ric's arcade items: VARSTEMP1^SET(["ITEMS\"+SITEM|NAME+".ANN"])
    auto t = nameTemplates({"B:CODE={VARSTEMP1^SET([\"ITEMS\\\"+SITEM|NAME+\".ANN\"]);*VARSTEMP0^LOAD(VARSTEMP1);}"});
    CHECK(t.count({"ITEMS\\", ".ANN"}) == 1);
    CHECK(t.count({"ITEMS\\", ""}) == 0);
}
