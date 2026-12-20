// CAnimo::Load3's frame record +4 block per game: rikn N 0x100a9e80 a dropped u32 and 12 bytes, rikwa W 0x100aa650
// a u32 count and that many bytes (into new(0x14))
#include <doctest.h>

#include "engine/game.h"
#include "formats/ann.h"

#include <string>
#include <vector>

using namespace bloomoo;

namespace {
void put16(std::string& s, uint16_t v) {
    s += (char)(v & 0xff);
    s += (char)(v >> 8);
}
void put32(std::string& s, uint32_t v) {
    for (int i = 0; i < 4; i++) s += (char)((v >> (8 * i)) & 0xff);
}

// an NVP file with no images and one event of two frames: the first with a name and the +4 block set, the
// second with a name only; what follows the first block shows where the reader went on
std::string nvp(const std::string& extra) {
    std::string s("NVP", 4);
    put16(s, 0);
    put16(s, 16);
    put16(s, 1);
    s.resize(0x2c, '\0');
    put32(s, 0);
    put32(s, 0);
    std::string ev(0x43, '\0');
    ev[0] = 'E';
    ev[0x20] = 2;
    s += ev;
    put16(s, 0);
    put16(s, 0);
    std::string fr(0x1e, '\0');
    fr[0] = 1;
    fr[4] = 1;
    s += fr;
    put32(s, 2);
    s += std::string("A\0", 2);
    s += extra;
    std::string fr2(0x1e, '\0');
    fr2[0] = 1;
    s += fr2;
    put32(s, 2);
    s += std::string("B\0", 2);
    return s;
}

struct RikwaScope {
    RikwaScope() { REQUIRE(engine::setGame("rikwa")); }
    ~RikwaScope() { engine::setGame("rikn"); }
};
}

TEST_CASE("CAnimo::Load3 +4 block: rikn a dropped u32 and 12 bytes, rikwa a u32 count and its bytes") {
    // rikn: 4 + 12 bytes whatever the u32 says
    std::string twelve;
    put32(twelve, 3);
    twelve += std::string(12, 'z');
    {
        REQUIRE(engine::setGame("rikn"));
        auto a = formats::loadAnn(nvp(twelve));
        REQUIRE(a);
        REQUIRE(a->events[0].frames.size() == 2);
        CHECK(a->events[0].frames[0].extra.size() == 16);
        CHECK(a->events[0].frames[1].name == "B");
    }
    RikwaScope r;
    // W 0x100aa9b7..0x100aa9fc: fread(&n, 1, 4), new(0x14), fread(+4, 1, n)
    std::string three;
    put32(three, 3);
    three += "xyz";
    auto a = formats::loadAnn(nvp(three));
    REQUIRE(a);
    REQUIRE(a->events[0].frames.size() == 2);
    CHECK(a->events[0].frames[0].extra == std::vector<uint8_t>{3, 0, 0, 0, 'x', 'y', 'z'});
    CHECK(a->events[0].frames[1].name == "B");
    // the full 0x14 block
    std::string full;
    put32(full, 0x14);
    full += std::string(0x14, 'q');
    a = formats::loadAnn(nvp(full));
    REQUIRE(a);
    CHECK(a->events[0].frames[0].extra.size() == 4 + 0x14);
    CHECK(a->events[0].frames[1].name == "B");
    // rikn's 4 + 12 layout read the rikwa way: the count 3 takes 3 bytes, the rest is misread
    a = formats::loadAnn(nvp(twelve));
    CHECK((!a || a->events[0].frames.size() != 2 || a->events[0].frames[1].name != "B"));
    // a count past the end of the file: a short read, the load fails
    std::string past;
    put32(past, 1000);
    CHECK_FALSE(formats::loadAnn(nvp(past)));
}
