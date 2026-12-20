// riu's cursor drawn into the picture (GameProfile::drawnCursor, platform/cursor.h): the window's cursors are
// ReksioUfo.exe's LoadCursorA 0x68 (InitApplication's class cursor, +0x54), 0x67 (+0x58 active) and 0x69 (+0x5c
// wait); CWindow::SetCursor 0x100a3d80 is ::SetCursor unless LockCursor's +0x50. riu draws no cursor of its own, so
// the port draws the one picked at the mouse with its hotspot, one game pixel per cursor pixel
#include <doctest.h>

#include "engine/game.h"
#include "engine/input.h"
#include "formats/cursor.h"
#include "formats/peres.h"
#include "platform/cursor.h"

#include <fstream>
#include <sstream>

using namespace bloomoo;

namespace {

formats::CursorImage cursorOf(int id, int w, int h, int hx, int hy, uint8_t r, uint8_t g, uint8_t b) {
    formats::CursorImage c;
    c.id = id;
    c.w = w;
    c.h = h;
    c.hotX = hx;
    c.hotY = hy;
    c.rgba.assign((size_t)w * h * 4, 0);
    // the left column opaque, the rest clear
    for (int y = 0; y < h; y++) {
        uint8_t* p = &c.rgba[(size_t)y * w * 4];
        p[0] = r, p[1] = g, p[2] = b, p[3] = 255;
    }
    return c;
}

std::string slurpFile(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

}  // namespace

TEST_CASE("riu draws the window's cursor in the picture; the other games draw their own or keep the system's") {
    // ReksioUfo.exe: 0x68 main (InitApplication's class cursor), 0x67 active, 0x69 wait; nemo.exe's 104 / 103 / 105
    CHECK(engine::gameRiu.cursorIds[0] == 0x68);
    CHECK(engine::gameRiu.cursorIds[1] == 0x67);
    CHECK(engine::gameRiu.cursorIds[2] == 0x69);
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc, &engine::gameRic}) {
        CHECK(g->cursorIds[0] == 104);
        CHECK(g->cursorIds[1] == 103);
        CHECK(g->cursorIds[2] == 105);
    }
    CHECK(engine::gameRiu.drawnCursor);
    CHECK(!engine::gameRikn.drawnCursor);
    CHECK(!engine::gameRikwa.drawnCursor);
    CHECK(!engine::gameRiwc.drawnCursor);
    CHECK(!engine::gameRic.drawnCursor);
}

TEST_CASE("CursorSet::draw: the shape's image with its hotspot on the point, opaque pixels only, clipped") {
    platform::CursorSet s;
    // main 104 white with the hotspot at 0,0, wait 105 black with the hotspot at 1,2
    s.setImages({cursorOf(104, 3, 4, 0, 0, 255, 255, 255), cursorOf(105, 3, 4, 1, 2, 0, 0, 0)});
    gfx::Surface pic;
    pic.resize(10, 10);
    pic.fill(0x1234);
    REQUIRE(s.draw(pic, engine::CursorMain, 5, 5));
    for (int y = 0; y < 10; y++)
        for (int x = 0; x < 10; x++) {
            bool on = x == 5 && y >= 5 && y < 9;
            CHECK(pic.px[(size_t)y * 10 + x] == (on ? 0xffff : 0x1234));
        }
    pic.fill(0x1234);
    REQUIRE(s.draw(pic, engine::CursorWait, 5, 5));
    for (int y = 0; y < 10; y++)
        for (int x = 0; x < 10; x++) {
            bool on = x == 4 && y >= 3 && y < 7;
            CHECK(pic.px[(size_t)y * 10 + x] == (on ? 0x0000 : 0x1234));
        }
    // at an edge: what is outside the picture is left out
    pic.fill(0x1234);
    REQUIRE(s.draw(pic, engine::CursorMain, 9, 8));
    CHECK(pic.px[8 * 10 + 9] == 0xffff);
    CHECK(pic.px[9 * 10 + 9] == 0xffff);
    pic.fill(0x1234);
    REQUIRE(s.draw(pic, engine::CursorWait, 0, 0));
    CHECK(pic.px[0] == 0x1234);  // its column is at x -1
    // a shape whose cursor is not there draws nothing
    CHECK(!s.draw(pic, engine::CursorActive, 5, 5));
}

#ifdef BLOOMOO_GAME_DIR
TEST_CASE("ReksioUfo.exe's cursors: groups 103 104 105, 32x32, the hotspot at 0,0, black and white only") {
    std::string exe = slurpFile(std::string(BLOOMOO_GAME_DIR) + "/../RiU-piklib71/ReksioUfo.exe");
    if (exe.empty()) return;
    // three RT_CURSOR (1 bpp, 308 bytes), no RT_ANICURSOR (21): nothing animates
    CHECK(formats::peResources(exe, 1).size() == 3);
    CHECK(formats::peResources(exe, 21).empty());
    auto cs = formats::loadPeCursors(exe);
    REQUIRE(cs.size() == 3);
    platform::CursorSet s;
    s.setImages(cs);
    struct Row {
        const engine::GameProfile* was = engine::swapGame(&engine::gameRiu);
        ~Row() { engine::swapGame(was); }
    } row;
    for (int shape : {engine::CursorMain, engine::CursorActive, engine::CursorWait}) {
        CHECK(platform::CursorSet::groupFor(shape) == engine::gameRiu.cursorIds[shape - 1]);
        const formats::CursorImage* c = s.find(platform::CursorSet::groupFor(shape));
        REQUIRE(c);
        CHECK(c->w == 32);
        CHECK(c->h == 32);
        CHECK(c->hotX == 0);
        CHECK(c->hotY == 0);
        // drawn at the middle of a grey picture: some pixels black, some white, nothing else
        gfx::Surface pic;
        pic.resize(800, 600);
        pic.fill(0x8410);
        REQUIRE(s.draw(pic, shape, 400, 300));
        // only inside the 32 x 32 from the hotspot on
        int black = 0, white = 0, other = 0, outside = 0;
        for (int y = 0; y < 600; y++)
            for (int x = 0; x < 800; x++) {
                uint16_t p = pic.px[(size_t)y * 800 + x];
                if (p == 0x8410) continue;
                if (x < 400 || x >= 432 || y < 300 || y >= 332) outside++;
                if (p == 0) black++;
                else if (p == 0xffff) white++;
                else other++;
            }
        CHECK(black > 20);
        CHECK(white > 20);
        CHECK(other == 0);
        CHECK(outside == 0);
    }
}
#endif
