// riwcsweep1's ports: CXArchive's double conversion
// (0x100111e0 / 0x10011370) and CAnimo::Load3 / Save3's frame record +4 block (0x1000a980 / 0x1000b500). the riwc
// row is put in place for a case and the shared one checked against it
#include <doctest.h>

#include "engine/game.h"
#include "engine/input.h"
#include "engine/timers.h"
#include "formats/ann.h"
#include "objects/archive.h"

#include <string>
#include <vector>

using namespace bloomoo;

namespace {
struct RiwcScope {
    const engine::GameProfile* was;
    RiwcScope() : was(engine::swapGame(&engine::gameRiwc)) {}
    ~RiwcScope() { engine::swapGame(was); }
};

void put16(std::string& s, uint16_t v) {
    s += (char)(v & 0xff);
    s += (char)(v >> 8);
}
void put32(std::string& s, uint32_t v) {
    for (int i = 0; i < 4; i++) s += (char)((v >> (8 * i)) & 0xff);
}

// an NVP file with no images and one event of one frame whose record has a name and the +4 block set
std::string nvpWithExtra(const std::string& extra) {
    std::string s("NVP", 4);
    put16(s, 0);  // images
    put16(s, 16);  // bpp
    put16(s, 1);  // events
    s.resize(0x2c, '\0');
    put32(s, 0);  // author
    put32(s, 0);  // description
    std::string ev(0x43, '\0');
    ev[0] = 'E';
    ev[0x20] = 1;
    s += ev;
    put16(s, 0);  // the frame's image
    std::string fr(0x1e, '\0');
    fr[0] = 1;  // name pointer
    fr[4] = 1;  // +4 pointer
    fr[0x18] = (char)0xff;
    s += fr;
    put32(s, 2);
    s += std::string("A\0", 2);
    s += extra;
    return s;
}
}

TEST_CASE("riwc CXArchive double: 3 decimals (fmul 0.001 / fmul 1000.0, _ftol), rikn / rikwa 4") {
    // shared: >> fild, fdiv 10000.0; << fmul 10000.0, _ftol2
    CHECK(objects::archiveDoubleIn(12345) == 1.2345);
    CHECK(objects::archiveDoubleOut(1.5) == 15000);
    RiwcScope r;
    // 0x100111e0: fild, fmul by the double 0.001
    CHECK(objects::archiveDoubleIn(12345) == 12345 * 0.001);
    CHECK(objects::archiveDoubleIn(-7) == -7 * 0.001);
    // 0x10011370: fmul 1000.0, msvcrt's _ftol (chop)
    CHECK(objects::archiveDoubleOut(1.5) == 1500);
    CHECK(objects::archiveDoubleOut(-1.2345) == -1234);
    CHECK(objects::archiveDoubleOut(0.0009) == 0);
    objects::XArchive ar;
    ar.putDouble(2.25);
    CHECK(ar.data == std::string("\xca\x08\0\0", 4));
    ar.storing = false;
    double d = 0;
    ar.getDouble(d);
    CHECK(d == 2250 * 0.001);
}

TEST_CASE("riwc CAnimo::Load3 / Save3: the +4 block as a u32 count and its bytes, saved back as a c string") {
    std::string ex;
    put32(ex, 3);
    ex += std::string("xy\0", 3);
    {
        RiwcScope r;
        // Load3 0x1000a980: fread(&n, 1, 4), new(n), fread(+4, 1, n)
        auto a = formats::loadAnn(nvpWithExtra(ex));
        REQUIRE(a);
        REQUIRE(a->events.size() == 1);
        REQUIRE(a->events[0].frames.size() == 1);
        auto& f = a->events[0].frames[0];
        CHECK(f.name == "A");
        CHECK(f.extra == std::vector<uint8_t>{3, 0, 0, 0, 'x', 'y', 0});
        // Save3 0x1000b500: after the name, strlen(+4) + 1 and those bytes, then the sound name (none)
        formats::AnnSaveAnimo s;
        s.events = a->events;
        std::string out = formats::animoSave3(s, 0);
        std::string tail;
        put32(tail, 2);
        tail += std::string("A\0", 2);
        put32(tail, 3);
        tail += std::string("xy\0", 3);
        CHECK(out.size() >= tail.size());
        CHECK(out.substr(out.size() - tail.size()) == tail);
        // a block with no nul in it: strlen runs on past it (strict stops); the guard ends it there
        s.events[0].frames[0].extra = {2, 0, 0, 0, 'x', 'y'};
        out = formats::animoSave3(s, 0);
        CHECK(out.substr(out.size() - tail.size()) == tail);
        // a count past the end of the file: a short read, the load fails
        std::string bad;
        put32(bad, 100);
        CHECK_FALSE(formats::loadAnn(nvpWithExtra(bad)));
    }
    // rikn / rikwa: the block is a dropped u32 and 12 bytes, and Save3 writes nothing for it
    std::string twelve(16, '\0');
    auto a = formats::loadAnn(nvpWithExtra(twelve));
    REQUIRE(a);
    CHECK(a->events[0].frames[0].extra.size() == 16);
    formats::AnnSaveAnimo s;
    s.events = a->events;
    std::string out = formats::animoSave3(s, 0);
    std::string tail;
    put32(tail, 2);
    tail += std::string("A\0", 2);
    CHECK(out.substr(out.size() - tail.size()) == tail);
}

TEST_CASE("riwc CDXMouse::tick: a move entry per move record, no updateSignal") {
    // a move, a left press, a move: the cursor is read at the tick, (7, 7) for both moves
    auto pass = [](engine::Input& in) {
        in.mouseMoved(5, 5);
        in.mouseButton(0, true);
        in.mouseMoved(7, 7);
        in.tick();
    };
    // then a move in a second pass before any flush
    auto again = [](engine::Input& in) {
        in.mouseMoved(9, 9);
        in.tick();
    };
    {
        // rikn / rikwa 0x100d42b0: updateSignal moves the queued move entry, +0x10 / +0x14 stay
        engine::ManualClock clk;
        engine::Input in(clk);
        pass(in);
        CHECK(in.queuedMouseEntries() == 2);
        again(in);
        CHECK(in.queuedMouseEntries() == 2);
        CHECK(in.dxPointX() == 7);
    }
    RiwcScope r;
    // riwc 0x1001d5e0: every move here is diagonal, an X and a Y record each: 2 + press + 2, then 2 more;
    // +0xc / +0x10 the last read point
    engine::ManualClock clk;
    engine::Input in(clk);
    pass(in);
    CHECK(in.queuedMouseEntries() == 5);
    again(in);
    CHECK(in.queuedMouseEntries() == 7);
    CHECK(in.dxPointX() == 9);
    CHECK(in.dxPointY() == 9);
}

TEST_CASE("riwc mouse: a DirectInput record per axis, a diagonal move two entries, a straight one one") {
    auto entries = [](int x, int y) {
        engine::ManualClock clk;
        engine::Input in(clk);
        in.seedMouse(10, 10);
        in.mouseMoved(x, y);
        in.tick();
        return in.queuedMouseEntries();
    };
    // rikn / rikwa: one record for any move
    CHECK(entries(20, 20) == 1);
    CHECK(entries(20, 10) == 1);
    CHECK(entries(10, 20) == 1);
    RiwcScope r;
    // riwc: X (DIMOFS_X) and Y (DIMOFS_Y) records, each its own move entry
    CHECK(entries(20, 20) == 2);
    CHECK(entries(20, 10) == 1);
    CHECK(entries(10, 20) == 1);
    CHECK(entries(10, 10) == 0);
    // records in a row are not merged: two straight moves before the tick are two entries
    engine::ManualClock clk;
    engine::Input in(clk);
    in.seedMouse(10, 10);
    in.mouseMoved(11, 10);
    in.mouseMoved(12, 10);
    in.tick();
    CHECK(in.queuedMouseEntries() == 2);
}
