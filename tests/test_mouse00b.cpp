// an intended exception: in a game picked in the launcher, CUTSCENKI's __INIT__ MOUSE^SETPOSITION
// (50,550) starting an outro cutscene keeps the pointer and tells the game it is there; every other cutscene warps as
// the dll does. the name is GSAVE's, as BEHINITSCENE reads it right after (engine::OutroCutscenes)
#include <doctest.h>

#include "objects/behaviour.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "gfx/canvas.h"
#include "objects/button.h"
#include "objects/container.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <filesystem>
#include <string>
#include <vector>

using namespace bloomoo;
using objects::Container;
using script::Value;

namespace {
struct Scope {
    const engine::GameProfile* was;
    explicit Scope(const engine::GameProfile* g) : was(engine::swapGame(g)) {}
    ~Scope() { engine::swapGame(was); }
};

struct Moves : engine::MouseListener {
    int n = 0;
    bool onMouseMove(int, int) override { return ++n, false; }
};

// CUTSCENKI with GSAVE (clsSave's DBVARS / DBGVARS) holding the given rows, and the application's MOUSE
struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container app{nullptr, "GAME", objects::TScene};
    Container scene{&app, "CUTSCENKI", objects::TScene};
    Container save{&scene, "GSAVE", objects::TClass};
    script::Ctx ctx;
    Moves moves;
    int warps = 0;
    objects::Mouse* mouse = nullptr;
    Env(const std::string& vars, const std::string& gvars) {
        auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_mouse00b";
        std::filesystem::remove_all(dir);
        platform::vfs().setSaveDir(dir.string());
        platform::vfs().put("t/slot.dta", vars);
        platform::vfs().put("t/global.dta", gvars);
        for (Container* c : {&app, &scene, &save}) c->setEngine(&eng);
        scene.addObject(&save, false);
        ctx.cont = &save;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(
            {"OBJECT=STLINE", "STLINE:TYPE=STRUCT", "STLINE:FIELDS=NAME<STRING>,VALUE<STRING>", "OBJECT=DBVARS",
             "DBVARS:TYPE=DATABASE", "DBVARS:MODEL=STLINE", "OBJECT=DBGVARS", "DBGVARS:TYPE=DATABASE",
             "DBGVARS:MODEL=STLINE"}));
        eng.initObjects(eng.createObjects(&save, f));
        script::runText("DBVARS^LOAD(\"$t\\slot.dta\")", ctx);
        script::runText("DBGVARS^LOAD(\"$t\\global.dta\")", ctx);
        eng.input().unitInitialize();
        eng.input().unit().updated = true;
        eng.input().addMouseListener(&moves, 1);
        eng.input().warpCursor = [&](int, int) { warps++; };
        mouse = static_cast<objects::Mouse*>(app.adopt(std::make_unique<objects::Mouse>(&app, nullptr)));
        ctx.cont = &scene;
    }
    ~Env() { eng.input().removeMouseListener(&moves); }
    void initCall() {
        script::Args a{Value::ofInt(50), Value::ofInt(550)};
        mouse->call(ctx, "SETPOSITION", a);
    }
    void pass() {
        gfx::Canvas c;
        eng.input().tick();
        eng.input().flush(c);
    }
    void pick() {
        // the launcher's pick, its start-up call already kept back
        eng.input().seedMouse(500, 400);
        CHECK(eng.input().takeSeed());
    }
};

const std::string kRiknGlobal = "game_status|ZAJEZDNIA\r\n";

// (picked, the call warped, a move told, GETPOSX)
struct Seen {
    int warps, moves, x;
};
Seen play(const engine::GameProfile* g, const std::string& vars, const std::string& gvars, bool picked) {
    Scope s(g);
    Env e(vars, gvars);
    if (picked) e.pick();
    e.initCall();
    e.pass();
    script::Args none;
    return {e.warps, e.moves.n, e.mouse->call(e.ctx, "GETPOSX", none).i};
}
}  // namespace

TEST_CASE("rikn: an outro cutscene's start keeps the pointer after a launcher pick, others warp") {
    for (const char* n : {"39_outro", "39B_OUTRO", "40_credits", "41_SZKAP1_EASY", "41c_szkap3"}) {
        CAPTURE(n);
        Seen p = play(&engine::gameRikn, std::string("cs_scene_name|") + n + "\r\n", kRiknGlobal, true);
        CHECK(p.warps == 0);
        CHECK(p.moves == 1);
        CHECK(p.x == 500);
    }
    // any other cutscene, or no pick: the dll's warp, no move of it under BLOOMOO_STRICT=1, one at its point by
    // default (an intended exception)
    for (bool strict : {true, false}) {
        bool was = objects::strictMode();
        objects::strictMode() = strict;
        Seen o = play(&engine::gameRikn, "cs_scene_name|38_FINAL\r\n", kRiknGlobal, true);
        CHECK(o.warps == 1);
        CHECK(o.moves == (strict ? 0 : 1));
        CHECK(o.x == 50);
        Seen np = play(&engine::gameRikn, "cs_scene_name|39_OUTRO\r\n", kRiknGlobal, false);
        CHECK(np.warps == 1);
        CHECK(np.moves == (strict ? 0 : 1));
        objects::strictMode() = was;
    }
    // GAME_STATUS INTRO_TYTUL: BEHINITSCENE plays 00_INTRO_TYTUL whatever the slot names
    Seen t = play(&engine::gameRikn, "cs_scene_name|39_OUTRO\r\n", "game_status|intro_tytul\r\n", true);
    CHECK(t.warps == 1);
}

TEST_CASE("rikwa: an outro cutscene's start keeps the pointer after a launcher pick, others warp") {
    for (const char* n : {"OUTROA00", "outroa03", "OUTROB02", "OFERTA", "OUTROC"}) {
        CAPTURE(n);
        Seen p = play(&engine::gameRikwa, std::string("cs_name|") + n + "\r\n", "", true);
        CHECK(p.warps == 0);
        CHECK(p.moves == 1);
        CHECK(p.x == 500);
    }
    Seen o = play(&engine::gameRikwa, "cs_name|00_INTRO_TYTUL\r\n", "", true);
    CHECK(o.warps == 1);
    CHECK(o.x == 50);
    CHECK(play(&engine::gameRikwa, "cs_name|OUTROC\r\n", "", false).warps == 1);
}

TEST_CASE("the outro list is rikn's and rikwa's only: riwc's SETPOSITION in a scene of that name warps") {
    Seen w = play(&engine::gameRiwc, "cs_name|OUTROC\r\ncs_scene_name|39_OUTRO\r\n", "", true);
    CHECK(w.warps == 1);
}
