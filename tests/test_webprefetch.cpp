// the scenes a scene can go to, from its scripts (formats/reach.h), and the names its scripts build at
// run time: what the web build fetches ahead (assetpack's rest / next / unresolved manifest lines)
#include <doctest.h>

#include "formats/reach.h"

using namespace bloomoo::formats;

namespace {
ReachIndex index3() {
    ReachIndex idx;
    idx.scenes = {"A", "B", "C", "MENU", "CUT"};
    idx.runners = {"EP", "APP"};
    idx.startWith["EP2"] = "C";
    idx.runners.insert("EP2");
    return idx;
}
}

TEST_CASE("reach: a quoted goto, a variable, a store and a behaviour's argument") {
    ReachIndex idx = index3();
    idx.add("ep.cnv", {
                          "OBJECT=SNAME",
                          "SNAME:TYPE=STRING",
                          "BEHGO:CODE={SNAME^SET($1);EP^GOTO(SNAME);}",
                          "BEHBACK:CODE={SNAME^SET(GSAVE^GET(\"SCENE_NAME\"));EP^GOTO(SNAME);}",
                          "BEHMENU:CODE={EP^GOTO(\"MENU\");}",
                      });
    idx.add("a.cnv", {
                         "BTN:ONCLICKED={BEHGO^RUN(\"B\");}",
                         "X:ONDONE={GSAVE^SET(\"SCENE_NAME\",\"CUT\");GSAVE^SET(\"OTHER\",\"C\");EP^GOTO(\"A\");}",
                         "Y:ONDONE={APP^GOTO(\"EP2\");}",
                     });
    idx.add("b.cnv", {"Z:ONDONE={EP^GOTO([\"X\"+N]);REX^GOTO(3,12);}"});
    Reach a = sceneReach(idx, "A", {"a.cnv", "ep.cnv"});
    // the scene itself is left out (a restart), the episode goes to its first scene
    CHECK(a.next == std::vector<std::string>{"B", "CUT", "MENU", "C"});
    CHECK(a.unresolved.empty());
    // with the scene's own scripts named: what its own code goes to first (BEHGO is RUN from a.cnv,
    // BEHMENU from nowhere it has)
    Reach near = sceneReach(idx, "A", {"a.cnv", "ep.cnv"}, {"a.cnv"});
    CHECK(near.next == std::vector<std::string>{"B", "C", "CUT", "MENU"});
    Reach b = sceneReach(idx, "B", {"b.cnv", "ep.cnv"});
    // the key no script of b sets: what the game's other scripts set it to (a save brings one of them back),
    // in the order found
    CHECK(b.next == std::vector<std::string>{"CUT", "MENU"});
    // no RUN gives $1, a name built at run time: said, never guessed; REX is no runner
    REQUIRE(b.unresolved.size() == 2);
    CHECK(b.unresolved[0].find("no RUN of BEHGO") != std::string::npos);
    CHECK(b.unresolved[1].find("built at run time") != std::string::npos);
    // what the page reads at run time for them: the store's key (the expression is no array or field)
    CHECK(b.watch == std::vector<std::string>{"store GSAVE SCENE_NAME"});
    idx.add("c.cnv", {"Q:CODE={EP^GOTO(ARR^GET(0));EP^GOTO(S|NAME);}"});
    CHECK(sceneReach(idx, "C", {"c.cnv"}).watch == std::vector<std::string>{"array ARR", "field S NAME"});
}

TEST_CASE("reach: a name no scene has is said, a variable's VALUE counts") {
    ReachIndex idx = index3();
    idx.add("c.cnv", {"S:VALUE=B", "Q:CODE={EP^GOTO(S);EP^GOTO(\"NOPE\");}"});
    Reach c = sceneReach(idx, "C", {"c.cnv"});
    CHECK(c.next == std::vector<std::string>{"B"});
    // a name of nothing of the game: said apart, no target the page could still learn
    CHECK(c.unresolved.empty());
    REQUIRE(c.nofile.size() == 1);
    CHECK(c.nofile[0].find("\"NOPE\" names no scene, episode or board") != std::string::npos);
}

TEST_CASE("reach: names built from a quoted start and end, words and cells") {
    auto t = nameTemplates({"X:CODE={DB^LOAD([\"$COMMON\\HELP\\\"+SNAME+\".TXT\"]);}",
                            "Y:CODE={I^LOAD([\"$COMMON\\HELP\\\"+SIMG+\"_A.IMG\"]);S^LOAD([\"$WAVS\\\"+W+\".WAV\"]);}",
                            "Z:CODE={S^SET([\"A\"+B+C]);}"});
    CHECK(t.count({"$COMMON\\HELP\\", ".TXT"}) == 1);
    CHECK(t.count({"$COMMON\\HELP\\", "_A.IMG"}) == 1);
    CHECK(t.count({"$WAVS\\", ".WAV"}) == 1);
    // two variables: no template
    CHECK(t.size() == 3);
    CHECK(quotedWords({"B:ONCLICKED={HELP^START(\"Piraci\");}"}) == std::set<std::string>{"PIRACI"});
    CHECK(tableCells({"Kret_P131|piraci|null|x"}) == std::set<std::string>{"KRET_P131", "PIRACI", "NULL"});
    CHECK(splitArgs("\"A,B\", F(1,2) ,x").size() == 3);
}

TEST_CASE("reach: names inside a loop's quoted code block") {
    // ric's hills: @LOOP("{V^SET(["GORKI0\HILL"+_I_+".ANN"]);...}",0,N,1)
    auto t = nameTemplates({"B:CODE={@LOOP(\"{VARSTEMP0^SET([\"GORKI0\\HILL\"+_I_+\".ANN\"]);*VARSTEMP1^LOAD(VARSTEMP0);}\",0,9,1);}"});
    CHECK(t.count({"GORKI0\\HILL", ".ANN"}) == 1);
    CHECK(quotedWords({"B:CODE={@LOOP(\"{X^PLAY(\"GO\");}\",0,2,1);}"}).count("GO") == 1);
}

TEST_CASE("reach: an array's item at a goto is what its ADDs put there") {
    ReachIndex idx = index3();
    // ric's new game: M_ARRGAMESETS^ADD("INTRO_1","NULL",...), then a goto to its item 0 through a variable
    idx.add("menu.class", {"DEFSETS:CODE={ARR^REMOVEALL();ARR^ADD(\"A\",\"NULL\",\"X\");G_S^SET(ARR^GET(0));}",
                           "MORE:CODE={ONE^ADD(\"B\");ONE^ADD(\"C\");}"});
    idx.add("h.cnv", {"NEW:CODE={EP^GOTO(G_S);}", "OTHER:CODE={EP^GOTO(ONE^GET(1));EP^GOTO(ARR^GET(2));}"});
    Reach h = sceneReach(idx, "MENU", {"menu.class", "h.cnv"});
    CHECK(h.next == std::vector<std::string>{"A", "B", "C"});
    // item 2 of the ADD is "X", no scene: said; the arrays stay read at run time (a save can fill them)
    CHECK(h.unresolved.empty());
    REQUIRE(h.nofile.size() == 1);
    CHECK(h.nofile[0].find("\"X\" names no scene") != std::string::npos);
    CHECK(h.watch == std::vector<std::string>{"array ARR", "array ONE"});
}

TEST_CASE("reach: a goto target that names a board, and a structure's field from the tables' cells") {
    ReachIndex idx = index3();
    // ric's arcade: rooms are boards (cnvs loaded by name), the room's table rows hold its exits
    idx.boards = {"BIALO", "LUSTRO"};
    idx.cells = {"BIALO\\DRZWI.ANN", "LUSTRO", "3", "B"};
    idx.add("arc.cnv", {"BEHGOTO:CODE={G_S^SET($1);EP^GOTO(G_S);}", "T:CODE={BEHGOTO^RUN(\"BIALO\");BEHGOTO^RUN(SOBJECT|SPARAM0);}"});
    Reach a = sceneReach(idx, "A", {"arc.cnv"});
    CHECK(a.next == std::vector<std::string>{"B"});
    CHECK(a.boards == std::vector<std::string>{"BIALO", "LUSTRO"});
    CHECK(a.unresolved.empty());
    CHECK(a.watch == std::vector<std::string>{"field SOBJECT SPARAM0"});
}

TEST_CASE("reach: a variable whose name is built, read with RUN GET") {
    ReachIndex idx = index3();
    // riu's main menu: PRZYGODA^GOTO( UFO^RUN( ["VARLEVEL" + VARNR], "GET" )), each VARLEVELn set by a chapter's scene
    idx.add("menu.cnv", {"BTN:ONCLICKED={EP^GOTO( UFO^RUN( [\"VARLEVEL\" + VARNR], \"GET\" ));}"});
    idx.add("b.cnv", {"BEHINIT:CODE={VARLEVEL1^SET(\"B\");}"});
    idx.add("c.cnv", {"BEHINIT:CODE={VARLEVEL2^SET(\"C\");}"});
    Reach m = sceneReach(idx, "MENU", {"menu.cnv"}, {"menu.cnv"});
    CHECK(m.next == std::vector<std::string>{"B", "C"});
    CHECK(m.unresolved.empty());
}

TEST_CASE("reach: where a scene's __INIT__ goes on by itself") {
    ReachIndex idx = index3();
    // ric's START: __INIT__ names BFITMP0 in an @IF, BFITMP0 goes to INTRO_1; a click elsewhere goes to C
    idx.add("a.cnv", {"__INIT__:CODE={X^RUN();@IF(\"S_B\",\"_\",\"TRUE\",\"BFITMP0\",\"\");}", "BFITMP0:CODE={EP^GOTO(\"B\");@BREAK();}",
                      "BTN:ONCLICKED={EP^GOTO(\"C\");}"});
    Reach a = sceneReach(idx, "A", {"a.cnv"}, {"a.cnv"});
    CHECK(a.sure == std::vector<std::string>{"B"});
    CHECK(a.next == std::vector<std::string>{"B", "C"});
}
