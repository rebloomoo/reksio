// risp's window cursor drawn in the picture, as riu's (GameProfile::cursorIds / drawnCursor, platform/cursor.h), and
// MOUSE^SHOW / HIDE reaching ::ShowCursor (PIKLib61 CMC_Mouse::show 0x10035850 / hide 0x10035860 -> CWindow::ShowCursor
// 0x10063550 / HideCursor 0x10063560)
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/input.h"
#include "formats/cursor.h"
#include "formats/peres.h"
#include "objects/button.h"
#include "objects/container.h"
#include "platform/cursor.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <fstream>
#include <sstream>

using namespace bloomoo;

TEST_CASE("risp's row: ReksioPiraci.exe's cursors 0x68 main, 0x67 active, 0x69 wait, drawn in the picture") {
    CHECK(engine::gameRisp.cursorIds[0] == 0x68);
    CHECK(engine::gameRisp.cursorIds[1] == 0x67);
    CHECK(engine::gameRisp.cursorIds[2] == 0x69);
    CHECK(engine::gameRisp.drawnCursor);
}

TEST_CASE("risp MOUSE^HIDE / SHOW: ::ShowCursor's count on every call") {
    struct Row {
        const engine::GameProfile* was = engine::swapGame(&engine::gameRisp);
        ~Row() { engine::swapGame(was); }
    } row;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    scene.setEngine(&eng);
    script::Ctx ctx;
    ctx.cont = &scene;
    script::CnvElement e;
    e.name = "SCENEMOUSE";
    e.props.push_back({"TYPE", "MOUSE"});
    auto* mo = static_cast<objects::Mouse*>(scene.adopt(std::make_unique<objects::Mouse>(&scene, &e)));
    auto call = [&](const char* m) {
        script::Args a;
        mo->call(ctx, m, a);
    };
    CHECK(eng.input().cursorVisible);
    call("HIDE");
    CHECK(!eng.input().cursorVisible);
    call("SHOW");
    CHECK(eng.input().cursorVisible);
    // 28ZUKI's DISABLEBOMU: HIDE then SHOW, the count back where it was; MAPA's lone SHOWs raise it
    call("SHOW");
    call("HIDE");
    CHECK(eng.input().cursorVisible);
}

#ifdef BLOOMOO_GAME_DIR
TEST_CASE("ReksioPiraci.exe's cursors: groups 103 104 105, 32x32, the hotspot at 0,0, black and white only") {
    std::ifstream f(std::string(BLOOMOO_GAME_DIR) + "/../RiSP-piklib61/ReksioPiraci.exe", std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    std::string exe = ss.str();
    if (exe.empty()) return;
    CHECK(formats::peResources(exe, 1).size() == 3);
    CHECK(formats::peResources(exe, 21).empty());
    auto cs = formats::loadPeCursors(exe);
    REQUIRE(cs.size() == 3);
    platform::CursorSet s;
    s.setImages(cs);
    for (int id : engine::gameRisp.cursorIds) {
        const formats::CursorImage* c = s.find(id);
        REQUIRE(c);
        CHECK(c->w == 32);
        CHECK(c->h == 32);
        CHECK(c->hotX == 0);
        CHECK(c->hotY == 0);
    }
}
#endif
