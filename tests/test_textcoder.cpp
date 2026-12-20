#include <doctest.h>

#include "formats/textcoder.h"
#include "platform/vfs.h"

#include <fstream>
#include <sstream>

using namespace bloomoo::formats;

static std::string slurp(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

TEST_CASE("textcoder offsets") {
    CHECK(textCoderOffset(0) == 1);
    CHECK(textCoderOffset(1) == -1);
    CHECK(textCoderOffset(2) == 2);
    CHECK(textCoderOffset(3) == -2);
    CHECK(textCoderOffset(4) == 3);
    CHECK(textCoderOffset(5) == -3);
}

TEST_CASE("plain reader reads in the crt's text mode and skips the final byte scan") {
    TextFileReader z("AB\x1a" "CD\n");
    CHECK(z.getLine() == "A");  // ctrl-z ends the file, and the last byte is never scanned
    TextFileReader l("A\rB\n\n");
    CHECK(l.getLine() == "A\rB");  // only a \r in front of a \n goes
    TextFileReader r("AB\r\nCD\n");
    CHECK(r.getLine() == "AB");
    CHECK(r.getLine() == "CD");
    CHECK(r.eof());
    TextFileReader q("XY");
    CHECK(q.getLine() == "X");
}

TEST_CASE("encode decode roundtrip") {
    std::vector<std::string> lines = {"OBJECT=FOO", "FOO:TYPE=INTEGER", "", "FOO:VALUE=12", "X", "Y", "Z"};
    for (int cyc : {1, 3, 6, 9}) {
        auto enc = encodeText(lines, cyc);
        auto dec = readTextLines(enc);
        // the reader yields one trailing empty line when it hits the end marker
        REQUIRE(dec.size() >= lines.size());
        for (size_t i = 0; i < lines.size(); i++) CHECK(dec[i] == lines[i]);
    }
}

TEST_CASE("uncoded text passes through") {
    auto l = readTextLines("A=1\r\nB=2\r\n");
    REQUIRE(l.size() >= 2);
    CHECK(l[0] == "A=1");
    CHECK(l[1] == "B=2");
}

#ifdef BLOOMOO_GAME_DIR
TEST_CASE("decodes the real game.cnv") {
    auto data = slurp(std::string(BLOOMOO_GAME_DIR) + "/dane/game/game.cnv");
    REQUIRE(!data.empty());
    TextCoder tc(data);
    CHECK(tc.isCoded());
    CHECK(tc.cycle() == 6);
    auto lines = readTextLines(data);
    REQUIRE(lines.size() > 3);
    CHECK(lines[0] == "OBJECT=MOUSE");
    CHECK(lines[1] == "MOUSE:TYPE=MOUSE");
}

TEST_CASE("application.def decodes") {
    auto lines = readTextLines(slurp(std::string(BLOOMOO_GAME_DIR) + "/dane/application.def"));
    bool found = false;
    for (auto& l : lines) found |= (l == "GAME:TYPE=APPLICATION");
    CHECK(found);
}
#endif

TEST_CASE("vfs normalize") {
    using bloomoo::platform::Vfs;
    CHECK(Vfs::normalize("$COMMON\\SAVE\\SLOT0.DTA") == "$common/save/slot0.dta");
    CHECK(Vfs::normalize(".\\\\COMMON\\PIXEL.ANN") == "common/pixel.ann");
    CHECK(Vfs::normalize("dane/GAME/../game/x.img") == "dane/game/x.img");
}
