// an intended exception: after a launcher pick the start-up MOUSE^SETPOSITION moves neither the pointer nor
// the game's cursor. the mouse stays where the pointer is and the game hears a move there (Input::pointerArrived),
// so riwc / ric's G_CURSOR (Game.cnv, drawn from MOUSE ONMOVE) leaves 0,0. the next call warps as the dll does
#include <doctest.h>

#include "objects/behaviour.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_btn_ric.h"
#include "gfx/canvas.h"
#include "objects/button.h"
#include "objects/container.h"
#include "script/interp.h"

#include <vector>

using namespace bloomoo;
using script::Value;

namespace {
const engine::GameProfile& ricRow() {
    static const engine::GameProfile g = [] {
        engine::GameProfile p = engine::gameRiwc;
        p.key = "ric";
        engine::applyRicBtn(p);
        p.mouseDirect = true;
        return p;
    }();
    return g;
}

struct Scope {
    const engine::GameProfile* was;
    explicit Scope(const engine::GameProfile* g) : was(engine::swapGame(g)) {}
    ~Scope() { engine::swapGame(was); }
};

struct Moves : engine::MouseListener {
    std::vector<std::pair<int, int>> seen;
    bool onMouseMove(int x, int y) override {
        seen.push_back({x, y});
        return false;
    }
};

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    Moves moves;
    int warps = 0;
    Env() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        // as in a scene: CUnit6::initialize, then the first redraw
        eng.input().unitInitialize();
        eng.input().unit().updated = true;
        eng.input().addMouseListener(&moves, 1);
        eng.input().warpCursor = [&](int, int) { warps++; };
    }
    ~Env() { eng.input().removeMouseListener(&moves); }
    objects::Mouse* mouse() {
        return static_cast<objects::Mouse*>(scene.adopt(std::make_unique<objects::Mouse>(&scene, nullptr)));
    }
    void setPosition(objects::Mouse* m, int x, int y) {
        script::Args a{Value::ofInt(x), Value::ofInt(y)};
        m->call(ctx, "SETPOSITION", a);
    }
    // a pass: the device's tick and the queue's dispatch (rikn / rikwa / riwc), or the exe's poll (ric)
    void pass() {
        gfx::Canvas c;
        if (engine::game().mouseDirect) eng.input().pollMouseDirect(c);
        eng.input().tick();
        eng.input().flush(c);
    }
};

void startUp(const engine::GameProfile* g) {
    Scope s(g);
    Env e;
    e.eng.input().windowActive = true;
    e.eng.input().seedMouse(500, 400);
    auto* m = e.mouse();
    e.setPosition(m, 400, 300);
    CHECK(e.warps == 0);
    script::Args none;
    CHECK(m->call(e.ctx, "GETPOSX", none).i == 500);
    CHECK(m->call(e.ctx, "GETPOSY", none).i == 400);
    e.pass();
    // the move at the pointer, once
    REQUIRE(!e.moves.seen.empty());
    CHECK(e.moves.seen.back() == std::make_pair(500, 400));
    const size_t n = e.moves.seen.size();
    e.pass();
    CHECK(e.moves.seen.size() == n);
    // an in-game call (riwc Krzemienie's restore, the labyrinth spell's centring) warps as the dll does, no move told
    e.setPosition(m, 400, 300);
    CHECK(e.warps == 1);
    CHECK(m->call(e.ctx, "GETPOSX", none).i == 400);
    e.pass();
    CHECK(e.moves.seen.size() == n);
}
}  // namespace

TEST_CASE("launcher pick: the start-up SETPOSITION keeps the pointer and tells the game it is there (riwc)") {
    startUp(&engine::gameRiwc);
}

TEST_CASE("launcher pick: the start-up SETPOSITION keeps the pointer and tells the game it is there (ric)") {
    startUp(&ricRow());
}

TEST_CASE("launcher pick: the start-up SETPOSITION keeps the pointer and tells the game it is there (rikn / rikwa)") {
    startUp(&engine::gameRikn);
    startUp(&engine::gameRikwa);
}

TEST_CASE("no launcher pick: SETPOSITION warps and no move is told (the dll's SetCursorPos)") {
    // the dll's way under BLOOMOO_STRICT=1; by default one move at the warp's point (an intended exception)
    for (bool strict : {true, false}) {
        bool was = objects::strictMode();
        objects::strictMode() = strict;
        Scope s(&engine::gameRiwc);
        Env e;
        auto* m = e.mouse();
        e.setPosition(m, 400, 300);
        CHECK(e.warps == 1);
        e.pass();
        // riwc: a record per axis that moved (mouseMoveEachRecord), both here
        CHECK(e.moves.seen.size() == (strict ? 0u : 2u));
        objects::strictMode() = was;
    }
}
