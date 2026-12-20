// the on screen keys' line, on the games' own scripts when they are there
#include <doctest.h>

#include "engine/keyuse.h"
#include "formats/textcoder.h"

#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

using namespace bloomoo;
namespace fs = std::filesystem;

static engine::KeyUse of(std::vector<std::string> lines) { return engine::keyUseOf(script::parseCnvLines(lines)); }

TEST_CASE("keyUseOf: named keys count, the cheat string's bare ONKEYDOWN does not") {
    auto k = of({"OBJECT=KEYBOARD", "KEYBOARD:TYPE=KEYBOARD", "KEYBOARD:ONKEYDOWN={S^ADD(KEYBOARD^GETLATESTKEY());}"});
    CHECK_FALSE(k.wanted());
    k = of({"OBJECT=KEYBOARD", "KEYBOARD:TYPE=KEYBOARD", "KEYBOARD:ONKEYDOWN^P={G^PAUSE();}"});
    CHECK_FALSE(k.wanted());
    CHECK(k.letters == "P");
    k = of({"OBJECT=KEYBOARD", "KEYBOARD:TYPE=KEYBOARD", "KEYBOARD:ONKEYUP^LEFT={X^RUN();}"});
    CHECK(k.arrows);
    // a handler with nothing in it does nothing
    k = of({"OBJECT=KEYBOARD", "KEYBOARD:TYPE=KEYBOARD", "KEYBOARD:ONKEYDOWN^SPACE={}"});
    CHECK_FALSE(k.space);
    k = of({"OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={@IF(KEYBOARD^ISKEYDOWN(\"DOWN\"),\"_\",\"TRUE\",\"X\",\"\");}"});
    CHECK(k.arrows);
    k = of({"OBJECT=KEYBOARD", "KEYBOARD:TYPE=KEYBOARD", "KEYBOARD:ONKEYDOWN^SPACE={X^RUN();}", "KEYBOARD:ONKEYDOWN^2={X^RUN();}"});
    CHECK(k.space);
    CHECK(k.digits == "2");
    // no keyboard's signal on something else
    k = of({"OBJECT=A", "A:TYPE=ANIMO", "A:ONKEYDOWN^UP={X^RUN();}"});
    CHECK_FALSE(k.wanted());
}

static bool wantedIn(const std::string& dir, const std::string& scene) {
    for (auto& e : fs::recursive_directory_iterator(dir)) {
        std::string n = e.path().filename().string();
        for (auto& c : n) c = (char)tolower(c);
        std::string want = scene + ".cnv";
        for (auto& c : want) c = (char)tolower(c);
        if (n != want) continue;
        std::ifstream f(e.path(), std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        return engine::keyUseOf(script::parseCnv(ss.str())).wanted();
    }
    FAIL("no scene " << scene);
    return false;
}

TEST_CASE("the games' scenes on either side of the line") {
    std::string rikn = BLOOMOO_GAME_DIR, rikwa = rikn + "/../RiKwA-Patched";
    if (fs::is_directory(rikn + "/dane")) {
        for (const char* s : {"wykopaliska", "dzungla", "wegorze", "targowisko", "lotbalonem", "bdusa", "tunel", "onorientexpress", "slon", "dorozka", "eifeltower"})
            CHECK_MESSAGE(wantedIn(rikn + "/dane", s), s);
        for (const char* s : {"cutscenki", "konst_eczka", "menusloty", "mapa", "arcade", "kolej", "start", "notes", "hanoi"})
            CHECK_MESSAGE(!wantedIn(rikn + "/dane", s), s);
    }
    if (fs::is_directory(rikwa + "/dane")) {
        for (const char* s : {"piraci", "rtype", "bdash", "labirynty", "miotly"})
            CHECK_MESSAGE(wantedIn(rikwa + "/dane", s), s);
        for (const char* s : {"cutscenki", "mg", "start", "piracimenu", "rtypemenu"})
            CHECK_MESSAGE(!wantedIn(rikwa + "/dane", s), s);
    }
}

TEST_CASE("keyUseOf: a key whose handler only works in the cheat difficulty is not shown") {
    auto cnv = script::parseCnvLines({"OBJECT=KEYBOARD", "KEYBOARD:TYPE=KEYBOARD",
                                      "KEYBOARD:ONKEYUP^SPACE={@IF(\"SGAMEDIFFICULTY\",\"_\",\"\"CHEAT\"\",\"BFITMP29\",\"\");}",
                                      "KEYBOARD:ONKEYDOWN^LEFT={BLEFT^SET(TRUE);}"});
    auto k = engine::keyUseOf(cnv);
    CHECK(k.arrows);
    CHECK(!k.space);
}
