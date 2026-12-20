// the btn3 group of ric's port (RiC-Patched/PIKLIB8.dll): each
// ported function under a ric row (riwc's with the btn3 fields applied: the whole ric row is made at integration),
// and the other games' paths unchanged
#include <doctest.h>

#include "engine/engine.h"
#include "engine/filemisc.h"
#include "engine/game.h"
#include "engine/game_btn3_ric.h"
#include "engine/game_riwc.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/misc.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <cstdio>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;
using objects::Container;
using script::Value;

namespace {
const engine::GameProfile& ricRow() {
    static const engine::GameProfile g = [] {
        engine::GameProfile p = engine::gameRiwc;
        p.key = "ric";
        // the row riccore makes has no runnerOverride of riwc's: the text runner hook stands on its own
        p.runnerOverride = nullptr;
        engine::applyRicBtn3(p);
        return p;
    }();
    return g;
}

struct GameScope {
    const engine::GameProfile* was;
    explicit GameScope(const engine::GameProfile* g) : was(engine::swapGame(g)) {}
    ~GameScope() { engine::swapGame(was); }
};

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit Env(const std::vector<std::string>& lines) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    Value run(const std::string& s) { return script::runText(s, ctx); }
    objects::Text* text(const std::string& n) { return dynamic_cast<objects::Text*>(scene.getObject(n)); }
};

// runs fn in a child with strict mode on; true when it aborted (strictCrash)
bool strictStops(const std::function<void()>& fn) {
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return !(WIFEXITED(st) && WEXITSTATUS(st) == 0);
}

const std::vector<std::string> kText = {"OBJECT=TX", "TX:TYPE=TEXT", "TX:HJUSTIFY=RIGHT", "TX:VJUSTIFY=BOTTOM",
                                        "TX:RECT=0,0,10,10", "OBJECT=IM", "IM:TYPE=IMAGE"};
}

TEST_CASE("ric CMC_Text_Runner::setRect 0x100aabf0: LEFT / TOP, four parameters for any count but 1") {
    {
        GameScope s(&ricRow());
        Env e(kText);
        auto* t = e.text("TX");
        REQUIRE(t);
        CHECK(t->hjust == objects::JRight);
        CHECK(t->vjust == objects::JBottom);
        e.run("TX^SETRECT(5,6,105,56)");
        CHECK(t->hjust == objects::JLeft);
        CHECK(t->vjust == objects::JTop);
        CHECK(t->rect.x0 == 5);
        CHECK(t->rect.y1 == 56);
        // two arguments: still four reads, the missing two past the vector (0 guarded)
        e.run("TX^SETRECT(1,2)");
        CHECK(t->rect.x0 == 1);
        CHECK(t->rect.y0 == 2);
        CHECK(t->rect.x1 == 0);
        CHECK(strictStops([&] { e.run("TX^SETRECT(1,2)"); }));
        // one argument that names nothing: its vt 0xd8 through null
        CHECK(strictStops([&] { e.run("TX^SETRECT(\"NONE\")"); }));
        // one that names a graphics object: its rect
        e.run("TX^SETRECT(\"IM\")");
        CHECK(t->hjust == objects::JLeft);
    }
    // rikn / rikwa / riwc: the text's own justifies, a count other than 1 or 4 does nothing
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc}) {
        GameScope s(g);
        Env e(kText);
        auto* t = e.text("TX");
        REQUIRE(t);
        e.run("TX^SETRECT(5,6,105,56)");
        CHECK(t->hjust == objects::JRight);
        CHECK(t->vjust == objects::JBottom);
        CHECK(t->rect.x0 == 5);
        e.run("TX^SETRECT(1,2)");
        CHECK(t->rect.x0 == 5);
    }
}

TEST_CASE("ric CMC_Text_Runner::setPosition 0x100aa350 = riwc 0x100b2a50: x for both coordinates") {
    {
        GameScope s(&ricRow());
        Env e(kText);
        auto* t = e.text("TX");
        e.run("TX^SETPOSITION(30,70)");
        CHECK(t->posX == 30);
        CHECK(t->posY == 30);
    }
    // rikn: the justify rect moved to (x, y)
    Env e(kText);
    auto* t = e.text("TX");
    e.run("TX^SETPOSITION(30,70)");
    CHECK(t->rect.x0 == 30);
    CHECK(t->rect.y0 == 70);
}

TEST_CASE("ric CFile::fSeek 0x10021370 / fTell 0x100213b0: msvcrt's fseek / ftell of +0x10 straight") {
    const std::string data = "0123456789";
    engine::PlainFile f;
    f.data = &data;
    CHECK(engine::fSeekRic(f, 4, 0) == 0);
    CHECK(engine::fTellRic(f) == 4);
    CHECK(engine::fSeekRic(f, 3, 1) == 0);
    CHECK(engine::fTellRic(f) == 7);
    CHECK(engine::fSeekRic(f, -2, 2) == 0);
    CHECK(engine::fTellRic(f) == 8);
    // past the end is allowed, before the start or another origin is -1 with the position kept
    CHECK(engine::fSeekRic(f, 5, 2) == 0);
    CHECK(engine::fTellRic(f) == 15);
    CHECK(engine::fSeekRic(f, -1, 0) == -1);
    CHECK(engine::fSeekRic(f, 0, 7) == -1);
    CHECK(engine::fTellRic(f) == 15);
    // not open: ftell is not called (0), fseek gets the null FILE*
    engine::PlainFile none;
    CHECK(engine::fTellRic(none) == 0);
    CHECK(engine::fSeekRic(none, 0, 0) == -1);
    CHECK(strictStops([&] { engine::fSeekRic(none, 0, 0); }));
}

TEST_CASE("ric btn3 fields: riwc's text, font and edit box answers, ric's text runner; the others' rows untouched") {
    const engine::GameProfile& r = ricRow();
    CHECK(r.textNoNbsp);
    CHECK(r.textNoHypertext);
    CHECK(r.fontClipThroughRedraw);
    CHECK(r.textRedraw == engine::gameRiwc.textRedraw);
    CHECK(r.fontRedraw == engine::gameRiwc.fontRedraw);
    CHECK(r.fontFindNoRemap);
    CHECK(r.fontKerningOneFrame);
    CHECK(r.editBoxOneLine);
    CHECK(r.editBoxDtorKeepsBox);
    CHECK(r.cnvLoaderOwnScene);
    CHECK(r.textRunner == engine::textCallRic);
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc})
        CHECK(g->textRunner == nullptr);
}
