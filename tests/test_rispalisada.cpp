// rispalisada: PALISADA13's rats. CAnimo::Load(CXString) runs
// CAnimo::Flush before the open (risp 0x10005e30 -> vt 0x40 0x10004ab0, riu 0x10006040 -> vt 0x44 0x10004cd0): a rat
// the script re-LOADs after a hit starts again from the global position (0, 0), and Load shows it (Visible(true))
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/resources.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;

namespace {

struct RispGame {
    const engine::GameProfile* was = engine::swapGame(&engine::rispRow());
    ~RispGame() { engine::swapGame(was); }
};

struct RiuGame {
    const engine::GameProfile* was = engine::swapGame(&engine::riuRow());
    ~RiuGame() { engine::swapGame(was); }
};

// one image w x h at (x, y), every alpha byte 0x40 (the alpha walk takes 1 .. 0x7f as set: a signed char > 0), events
// of one frame each
std::shared_ptr<engine::AnnData> oneImageAnn(int w, int h, int x, int y, std::vector<const char*> events) {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    formats::AnnImage im;
    im.w = im.packed.w = w;
    im.h = im.packed.h = h;
    im.x = x;
    im.y = y;
    im.packed.data.assign((size_t)w * h * 2, 0x11);
    im.packed.alpha.assign((size_t)w * h, 0x40);
    d->file.images.push_back(im);
    for (const char* n : events) {
        formats::AnnEvent e;
        e.name = n;
        e.raw.assign(0x43, 0);
        e.raw[0x20] = 1;
        e.raw[0x36] = 0xff;
        e.imageIndex.push_back(0);
        e.frames.push_back({});
        d->file.events.push_back(e);
    }
    return d;
}

// a rat as PALISADA13's animoSzczur (SZCZUR.ANN: its first frames drawn at x 677 .. 718, y 488 with the global
// position 0) and a coconut as animoKokos8 (drawn at 447, 18)
struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::Variable* log;
    std::vector<std::shared_ptr<engine::AnnData>> keep;
    Env() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto lv = std::make_unique<objects::Variable>(&scene, "LOG", script::VType::Str);
        log = static_cast<objects::Variable*>(scene.adopt(std::move(lv)));
        provide("SZCZUR.ANN", oneImageAnn(100, 98, 677, 488, {"LDRABINA", "LEWO", "TRAFIONYLEWO"}));
        provide("KOKOS8.ANN", oneImageAnn(42, 41, 447, 18, {"NASTARCIE", "SPADA"}));
        std::vector<std::string> lines = {
            "OBJECT=RAT", "RAT:TYPE=ANIMO", "RAT:VISIBLE=FALSE", "RAT:FILENAME=SZCZUR.ANN", "RAT:PRELOAD=TRUE",
            "RAT:MONITORCOLLISION=FALSE", "RAT:MONITORCOLLISIONALPHA=FALSE",
            "RAT:ONCOLLISION={LOG^SET([LOG+\"h\"]);}",
            "OBJECT=KOKOS", "KOKOS:TYPE=ANIMO", "KOKOS:VISIBLE=TRUE", "KOKOS:FILENAME=KOKOS8.ANN", "KOKOS:PRELOAD=TRUE",
            "KOKOS:MONITORCOLLISION=TRUE", "KOKOS:MONITORCOLLISIONALPHA=FALSE"};
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
        run("LOG^SET(\"\")");
    }
    void provide(const std::string& file, std::shared_ptr<engine::AnnData> d) {
        engine::Resources::Prepared p;
        p.anns.push_back({engine::resolveFile(file, scene.fileDir()), d});
        eng.resources().adopt(p);
        keep.push_back(d);
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    int i(const std::string& s) { return run(s).i; }
    std::string logged() const { return log->value().s; }
};

// the rat walks left (behPirat1Lewo1: MOVE(-7, 0) a frame), is hit by the coconut (behPirat1Trafiony), and its
// onFinished^trafionylewo LOADs szczur.ann again and hides it; the next behPirat1Start plays LEWO again
void hitAndReload(Env& e) {
    e.run("RAT^PLAY(\"LEWO\")");
    e.run("RAT^MONITORCOLLISION(FALSE)");
    e.run("KOKOS^MONITORCOLLISION(TRUE)");
    e.run("KOKOS^SETPOSITION(-28,470)");  // the coconut lies at (419, 488) .. (461, 529)
    CHECK(e.i("RAT^GETPOSITIONX()") == 677);
    // the rat's box is x .. x + 100: 30 steps of 7 leave it at 467, clear of the coconut; the 31st (460) meets it
    for (int k = 0; k < 30; k++) e.run("RAT^MOVE(-7,0)");
    CHECK(e.i("RAT^GETPOSITIONX()") == 467);
    CHECK(e.logged() == "");  // risp's loader upper-cases the scripts: the log is "H"
    e.run("RAT^MOVE(-7,0)");
    CHECK(e.logged() == "H");  // the mover is told: CMC_Animo::onCollision 0x10026190 only when it is the first one
    for (int k = 0; k < 5; k++) e.run("RAT^MOVE(-7,0)");
    CHECK(e.i("RAT^GETPOSITIONX()") == 425);
    e.run("RAT^MOVE(-7,0)");
    CHECK(e.logged() == "H");  // still touching: no second ONCOLLISION
    e.run("RAT^REMOVEMONITORCOLLISION()");
    e.run("RAT^PLAY(\"TRAFIONYLEWO\")");
    CHECK(e.i("RAT^GETPOSITIONX()") == 418);
    e.run("RAT^LOAD(\"szczur.ann\")");
    e.run("RAT^HIDE()");
}

}

TEST_CASE("rispalisada: risp's LOAD flushes first, the hit rat starts again at the right edge (0x10005e30)") {
    RispGame g;
    Env e;
    hitAndReload(e);
    auto* rat = static_cast<objects::Animo*>(e.scene.getObject("RAT"));
    REQUIRE(rat);
    CHECK(rat->globalX() == 0);
    CHECK(e.i("RAT^GETPOSITIONX()") == 677);
    CHECK(e.i("RAT^GETPOSITIONY()") == 488);
    e.run("RAT^PLAY(\"LEWO\")");
    CHECK(e.i("RAT^GETPOSITIONX()") == 677);
}

TEST_CASE("rispalisada: risp's LOAD stops the player and shows it (Flush +0x268 1, Visible(true) 0x10005f6e)") {
    RispGame g;
    Env e;
    auto* rat = static_cast<objects::Animo*>(e.scene.getObject("RAT"));
    REQUIRE(rat);
    e.run("RAT^PLAY(\"LEWO\")");
    CHECK(e.run("RAT^ISPLAYING()").b);
    e.run("RAT^SETPOSITION(-665,0)");
    CHECK(e.i("RAT^GETPOSITIONX()") == 12);
    e.run("RAT^HIDE()");
    // no ISVISIBLE in 6.1's CMC_Animo_Runner::run 0x100266e0: the player's +0x68 itself
    CHECK(!rat->visible);
    e.run("RAT^LOAD(\"szczur.ann\")");
    CHECK(!e.run("RAT^ISPLAYING()").b);
    CHECK(rat->visible);
    CHECK(e.i("RAT^GETPOSITIONX()") == 677);
    // the first event with frames, frame 0
    CHECK(e.run("RAT^GETEVENTNAME()").toStr() == "LDRABINA");
}

TEST_CASE("rispalisada: riu's LOAD flushes too (0x10006040 -> vt 0x44 Flush 0x10004cd0)") {
    RiuGame g;
    Env e;
    e.run("RAT^SETPOSITION(-665,0)");
    e.run("RAT^MOVE(-7,3)");
    CHECK(e.i("RAT^GETPOSITIONX()") == 5);
    e.run("RAT^LOAD(\"szczur.ann\")");
    CHECK(e.i("RAT^GETPOSITIONX()") == 677);
    CHECK(e.i("RAT^GETPOSITIONY()") == 488);
    CHECK(e.run("RAT^ISVISIBLE()").b);
}
