// the save state's file (engine/state/container.h, registry.h): sections in and out, what a load refuses and with
// which words, a block's way from an old version to the build's
#include <doctest.h>

#include "engine/input.h"
#include "engine/state/registry.h"
#include "engine/state/savestate.h"
#include "engine/timers.h"
#include "platform/video.h"
#include "platform/savezip.h"

#include <cmath>

using namespace bloomoo;
using namespace bloomoo::engine::state;

namespace {
File sample() {
    File f;
    f.meta.game = "rikn";
    f.meta.scene = "MAPA";
    f.meta.savedAt = 1700000000;
    f.meta.gameMs = 123456;
    f.meta.passCount = 4242;
    Section a;
    a.tag = tagOf("HEAD");
    a.version = 1;
    Writer w;
    w.str("rikn");
    w.u32(7);
    a.data = w.b;
    Section b;
    b.tag = tagOf("GAME");
    b.version = 3;
    b.optional = true;
    b.data = std::vector<uint8_t>(2000, 0x41);
    f.sections = {a, b};
    f.thumb = "RIFFthumb";
    return f;
}
// a zip whose state.bin is these bytes
std::string zipWith(const std::string& json, const std::string& bin) {
    return platform::savezip::writeZip({{"state.json", json, 0, false}, {"state.bin", bin, 0, false}});
}
}

TEST_CASE("state bytes: little-endian, bit patterns, a short block turns bad and reads zeros") {
    Writer w;
    w.u8(0xab), w.u16(0x1234), w.u32(0xdeadbeef), w.u64(0x0102030405060708ull), w.i32(-2), w.flag(true);
    w.f32(-0.0f), w.f64(0.1);
    w.str("zażółć");
    CHECK(w.b[1] == 0x34);
    CHECK(w.b[3] == 0xef);
    Reader r(w.b);
    CHECK(r.u8() == 0xab);
    CHECK(r.u16() == 0x1234);
    CHECK(r.u32() == 0xdeadbeef);
    CHECK(r.u64() == 0x0102030405060708ull);
    CHECK(r.i32() == -2);
    CHECK(r.flag());
    float f = r.f32();
    CHECK(std::signbit(f));
    CHECK(r.f64() == 0.1);
    CHECK(r.str() == "zażółć");
    CHECK(r.done());
    CHECK(r.u32() == 0);
    CHECK(r.bad);
    CHECK_FALSE(r.done());
}

TEST_CASE("state container: a zip of state.json, state.bin and thumb.webp comes back the same, deflated") {
    File f = sample();
    std::string zip = packZip(f);
    // 2000 equal bytes: the zip is smaller than its state.bin
    CHECK(zip.size() < packBin(f.sections).size());
    File g;
    Refusal why;
    REQUIRE(readZip(zip, "rikn", g, why));
    CHECK(g.meta.game == "rikn");
    CHECK(g.meta.scene == "MAPA");
    CHECK(g.meta.savedAt == 1700000000);
    CHECK(g.meta.gameMs == 123456);
    CHECK(g.meta.passCount == 4242);
    CHECK(g.meta.format == kFormat);
    REQUIRE(g.sections.size() == 2);
    CHECK(g.sections[0].tag == tagOf("HEAD"));
    CHECK_FALSE(g.sections[0].optional);
    CHECK(g.sections[0].data == f.sections[0].data);
    CHECK(g.sections[1].optional);
    CHECK(g.sections[1].version == 3);
    CHECK(g.sections[1].data == f.sections[1].data);
    CHECK(g.thumb == "RIFFthumb");
    CHECK(g.find(tagOf("GAME")) == &g.sections[1]);
    CHECK(tagName(tagOf("GFX ")) == "GFX ");
    // the save box's own test takes it for a state, never for a save
    std::vector<platform::savezip::Entry> e;
    std::string zw;
    REQUIRE(platform::savezip::readZip(zip, e, zw));
    CHECK(platform::savezip::isStateZip(e));
}

TEST_CASE("state container: what a load refuses") {
    File f = sample();
    auto raw = packBin(f.sections);
    std::string bin(raw.begin(), raw.end());
    File g;
    SUBCASE("another game") {
        Refusal why;
        CHECK_FALSE(readZip(packZip(f), "rikwa", g, why));
        CHECK(why.kind == Refusal::OtherGame);
        CHECK(why.text == "this is a state of another game (rikn)");
    }
    SUBCASE("a newer format, in the json and in the stream") {
        Refusal why;
        Meta m = f.meta;
        m.format = kFormat + 1;
        CHECK_FALSE(readZip(zipWith(metaJson(m), bin), "rikn", g, why));
        CHECK(why.kind == Refusal::Newer);
        std::string newer = bin;
        newer[4] = (char)(kFormat + 1);
        Refusal why2;
        CHECK_FALSE(readZip(zipWith(metaJson(f.meta), newer), "rikn", g, why2));
        CHECK(why2.kind == Refusal::Newer);
        CHECK(why2.text.find("newer than this build's") != std::string::npos);
    }
    SUBCASE("cut short: the zip, the stream inside a section, a section's header") {
        Refusal why;
        std::string zip = packZip(f);
        CHECK_FALSE(readZip(zip.substr(0, zip.size() / 2), "rikn", g, why));
        CHECK(why.kind == Refusal::Corrupt);
        for (size_t cut : {bin.size() - 1, bin.size() - 2001, (size_t)12, (size_t)6}) {
            Refusal w2;
            CHECK_FALSE(readZip(zipWith(metaJson(f.meta), bin.substr(0, cut)), "rikn", g, w2));
            CHECK(w2.kind == Refusal::Corrupt);
        }
    }
    SUBCASE("not a state, and the page's memory image of before") {
        Refusal why;
        CHECK_FALSE(readZip("hello", "rikn", g, why));
        CHECK(why.kind == Refusal::Corrupt);
        Refusal old;
        std::string image = platform::savezip::writeZip({{"state.json", "{\"game\":\"rikn\",\"sp\":1}", 0, false}, {"memory.bin", "xx", 0, false}});
        CHECK_FALSE(readZip(image, "rikn", g, old));
        CHECK(old.kind == Refusal::OldImage);
        CHECK(old.text == "this state is from an older build and cannot be loaded");
        Refusal magic;
        CHECK_FALSE(readZip(zipWith(metaJson(f.meta), "BMSX\1\0\0\0"), "rikn", g, magic));
        CHECK(magic.kind == Refusal::Corrupt);
    }
}

TEST_CASE("state registry: a block goes from its version to the build's one step at a time") {
    Registry reg;
    // v1: i32 a. v2: i32 a, i32 b (a fresh start's 5). v3: i64 a, i32 b
    reg.migrateType("FAKE", 1, [](Reader& old, Writer& out, Refusal&) {
        out.i32(old.i32());
        out.i32(5);
    });
    reg.migrateType("FAKE", 2, [](Reader& old, Writer& out, Refusal&) {
        out.i64(old.i32());
        out.i32(old.i32());
    });
    Writer v1;
    v1.i32(-9);
    std::vector<uint8_t> data = v1.b;
    Refusal why;
    REQUIRE(reg.migrate(Registry::typeKey("FAKE"), "FAKE", 1, 3, data, why));
    Reader r(data);
    CHECK(r.i64() == -9);
    CHECK(r.i32() == 5);
    CHECK(r.done());
    SUBCASE("the build's own version passes untouched") {
        std::vector<uint8_t> same = v1.b;
        Refusal w;
        CHECK(reg.migrate(Registry::typeKey("FAKE"), "FAKE", 3, 3, same, w));
        CHECK(same == v1.b);
    }
    SUBCASE("a newer block is refused with both versions named") {
        std::vector<uint8_t> d = v1.b;
        Refusal w;
        CHECK_FALSE(reg.migrate(Registry::typeKey("FAKE"), "FAKE (GAME/X)", 4, 3, d, w));
        CHECK(w.kind == Refusal::Newer);
        CHECK(w.text == "this state's FAKE (GAME/X) is of version 4, newer than this build's 3");
    }
    SUBCASE("a step nobody registered is refused") {
        std::vector<uint8_t> d = v1.b;
        Refusal w;
        CHECK_FALSE(reg.migrate(Registry::typeKey("OTHER"), "OTHER", 1, 2, d, w));
        CHECK(w.kind == Refusal::Newer);
    }
    SUBCASE("a migration that cannot be exact refuses in its own words") {
        reg.migrateSection(tagOf("TIMR"), 1, [](Reader&, Writer&, Refusal& w) { w.set(Refusal::Newer, "timers of before version 2 cannot be loaded"); });
        std::vector<uint8_t> d = v1.b;
        Refusal w;
        CHECK_FALSE(reg.migrate(Registry::sectionKey(tagOf("TIMR")), "TIMR part", 1, 2, d, w));
        CHECK(w.text == "timers of before version 2 cannot be loaded");
    }
    SUBCASE("an old block that is too short for its migration is a cut state") {
        std::vector<uint8_t> d = {1, 2};
        Refusal w;
        CHECK_FALSE(reg.migrate(Registry::typeKey("FAKE"), "FAKE", 1, 3, d, w));
        CHECK(w.kind == Refusal::Corrupt);
    }
}

// a state carries the data it was made on: a disc's run does not load into the packed game nor into
// another disc, the packed game's not into a disc of other data; a state of before (no release) loads anywhere
TEST_CASE("state container: the release a state was saved on") {
    struct Back {
        std::string was = runRelease();
        ~Back() { setRunRelease(was); }
    } back;
    CHECK(releaseOf("") == "packed");
    CHECK(releaseOf("45f53c61-3d4ab6e9b1528f6a") == "disc-45f53c61-3d4ab6e9b1528f6a");
    File f = sample();
    File g;
    auto load = [&](const std::string& saved, const std::string& running, Refusal& why) {
        f.meta.release = saved;
        setRunRelease(running);
        return readZip(packZip(f), "rikn", g, why);
    };
    SUBCASE("the same release, and the json keeps it") {
        Refusal why;
        CHECK(load("disc-45f53c61-3d4ab6e9b1528f6a", "disc-45f53c61-3d4ab6e9b1528f6a", why));
        CHECK(g.meta.release == "disc-45f53c61-3d4ab6e9b1528f6a");
        CHECK(metaJson(f.meta).find("\"release\":\"disc-45f53c61-3d4ab6e9b1528f6a\"") != std::string::npos);
    }
    SUBCASE("a disc's state into the packed game, the packed game's into a disc, one disc's into another") {
        for (auto [saved, running] : {std::pair<const char*, const char*>{"disc-45f53c61-3d4ab6e9b1528f6a", "packed"},
                                      {"packed", "disc-45f53c61-3d4ab6e9b1528f6a"},
                                      {"disc-45f53c61-3d4ab6e9b1528f6a", "disc-45f53c61-0000000000000001"}}) {
            Refusal why;
            CHECK_FALSE(load(saved, running, why));
            CHECK(why.kind == Refusal::OtherRelease);
            CHECK(why.text == "this state is from another disc or data release and cannot be loaded");
        }
    }
    SUBCASE("a state of before loads anywhere, and with no release running nothing is checked") {
        Refusal why;
        CHECK(load("", "disc-45f53c61-3d4ab6e9b1528f6a", why));
        CHECK(metaJson(f.meta).find("release") == std::string::npos);
        CHECK(load("packed", "", why));
        CHECK_FALSE(why);
    }
    SUBCASE("a check of the file alone (no game named) leaves it to the load") {
        Refusal why;
        f.meta.release = "packed";
        setRunRelease("disc-45f53c61-3d4ab6e9b1528f6a");
        CHECK(readZip(packZip(f), "", g, why));
    }
}

// the game's mouse at the save goes into state.json beside the sections: a load puts the game's
// mouse there and warps the real pointer to it through the window's scaling; a state of before has none
TEST_CASE("state mouse: written to state.json, read back, a load warps the pointer there through a scaled window") {
    File f = sample();
    f.meta.hasMouse = true;
    f.meta.mouseX = 613;
    f.meta.mouseY = 77;
    CHECK(metaJson(f.meta).find("\"mouseX\":613,\"mouseY\":77") != std::string::npos);
    File g;
    Refusal why;
    REQUIRE(readZip(packZip(f), "rikn", g, why));
    CHECK(g.meta.hasMouse);
    CHECK(g.meta.mouseX == 613);
    CHECK(g.meta.mouseY == 77);
    // the sections are not touched by it
    CHECK(packBin(g.sections) == packBin(f.sections));

    // a fit picture in a 1000 x 700 point window on a 2x screen, as Video::toWindow maps it
    using platform::Scaling;
    engine::ManualClock clk;
    engine::Input in(clk);
    in.mouseMoved(10, 20);
    float wx = -1, wy = -1;
    in.warpCursor = [&](int x, int y) { platform::pictureToWindow(x, y, 1000, 700, 2000, 1400, 800, 600, Scaling::Fit, wx, wy); };
    CHECK(placeMouse(in, g.meta));
    CHECK(in.mouseX() == 613);
    CHECK(in.mouseY() == 77);
    int bx = -1, by = -1;
    platform::windowToPicture(wx, wy, 1000, 700, 2000, 1400, 800, 600, Scaling::Fit, bx, by);
    CHECK(bx == 613);
    CHECK(by == 77);

    // a state of before: no point, no warp, the mouse as the state had it
    File old = sample();
    std::string json = metaJson(old.meta);
    CHECK(json.find("mouseX") == std::string::npos);
    File o;
    REQUIRE(readZip(packZip(old), "rikn", o, why));
    CHECK_FALSE(o.meta.hasMouse);
    wx = wy = -1;
    CHECK_FALSE(placeMouse(in, o.meta));
    CHECK(wx == -1);
    CHECK(in.mouseX() == 613);
}
