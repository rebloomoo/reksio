// the hidden passes of a presented frame redraw only the state (Canvas::redrawState), the shown
// one composes the screen: the game must end up where a redraw of every pass would leave it
#include <doctest.h>

#include "engine/random.h"
#include "engine/runtime.h"
#include "engine/scene.h"
#include "formats/image.h"
#include "gfx/canvas.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "objects/image.h"
#include "objects/misc.h"
#include "objects/sequence.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <filesystem>
#include <functional>
#include <sstream>

using namespace bloomoo;

namespace {
uint64_t hashBytes(const void* p, size_t n, uint64_t h = 1469598103934665603ull) {
    auto* b = static_cast<const uint8_t*>(p);
    for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ull;
    return h;
}

void rect(std::ostringstream& o, const gfx::Rect& r) { o << r.x0 << ',' << r.y0 << ',' << r.x1 << ',' << r.y1 << ' '; }

// what a redraw can leave behind: the background position, mode and pixels, then per screen
// item its bounding box (cut to the destiny), the clipping rect, an IMAGE's pixels and alpha,
// a TEXT's placed lines and word ranges
std::string redrawState(gfx::Canvas& cv) {
    std::ostringstream o;
    o << "bkg " << cv.backgroundX() << ',' << cv.backgroundY() << ',' << cv.scrollMode();
    if (gfx::Surface* s = cv.background()) o << ' ' << s->w << 'x' << s->h << ' ' << hashBytes(s->px.data(), s->px.size() * 2);
    o << '\n';
    for (auto& it : cv.items()) {
        gfx::Drawable* d = it.d;
        o << it.priority << ' ' << d->isVisible() << ' ';
        rect(o, d->boundingBox());
        if (auto* i = dynamic_cast<objects::Image*>(d)) {
            o << "img ";
            rect(o, i->clip);
            if (const formats::Bitmap* b = i->bitmap())
                o << hashBytes(b->px.data(), b->px.size() * 2, hashBytes(b->alpha.data(), b->alpha.size()));
        } else if (auto* a = dynamic_cast<objects::Animo*>(d)) {
            o << "ani " << a->image << ' ';
            rect(o, a->clip);
        } else if (auto* t = dynamic_cast<objects::Text*>(d)) {
            o << "txt ";
            for (auto& l : t->lines)
                if (l) {
                    o << l->posX << ',' << l->posY << ',' << (int)l->opacity << ' ';
                    rect(o, l->clip);
                    if (l->ht) {
                        o << l->ht->y0 << ',' << l->ht->y1 << ':';
                        for (auto& w : l->ht->words) o << w.x0 << '-' << w.x1 << ' ';
                    }
                }
        }
        o << '\n';
    }
    return o.str();
}

// the same canvas content, one redrawn and drawn every pass, the other redrawn in state only
// but on the last pass of each frame
void sameAfterPasses(gfx::Canvas& a, gfx::Canvas& b, const std::function<void(int)>& step, int frames, int passes) {
    gfx::Surface sa, sb;
    sa.resize(a.width, a.height);
    sb.resize(b.width, b.height);
    for (int f = 0; f < frames; f++) {
        for (int p = 0; p < passes; p++) {
            a.render(sa);
            if (p == passes - 1) b.render(sb);
            else b.redrawState(sb);
            // the state after every pass, the pixels after the shown one
            REQUIRE(redrawState(a) == redrawState(b));
            step(f * passes + p);
        }
        REQUIRE(redrawState(a) == redrawState(b));
        REQUIRE((sa.px == sb.px));
    }
}

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit Env(const std::vector<std::string>& lines) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    void run(const std::string& s) { script::runText(s, ctx); }
};
}

#ifdef BLOOMOO_GAME_DIR
namespace {
// T and A (13x13) have soft alpha: copyToCanvas adds A's alpha into T's on every redraw, so
// T's pixels depend on how many redraws there were. K is cut by the destiny and its clip
std::vector<std::string> drawOntoScene() {
    return {"OBJECT=T", "T:TYPE=IMAGE", "T:FILENAME=$DANE\\GAME\\PRZYGODA\\LOTBALONEM\\KROPA.IMG", "T:VISIBLE=TRUE",
            "T:TOCANVAS=TRUE", "T:PRIORITY=1",
            "OBJECT=A", "A:TYPE=IMAGE", "A:FILENAME=$DANE\\GAME\\PRZYGODA\\LOTBALONEM\\KROPA.IMG", "A:VISIBLE=TRUE",
            "A:TOCANVAS=FALSE", "A:PRIORITY=0",
            "OBJECT=K", "K:TYPE=IMAGE", "K:FILENAME=$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA11.IMG", "K:VISIBLE=TRUE",
            "K:TOCANVAS=TRUE", "K:PRIORITY=2",
            "OBJECT=CO", "CO:TYPE=CANVAS_OBSERVER"};
}

void drawOntoRun(bool background, const std::string& move, long wantFallbacks) {
    Env a(drawOntoScene()), b(drawOntoScene());
    for (Env* e : {&a, &b}) {
        // a 20 x 15 screen, so the 20 x 15 background can cover it
        e->eng.canvas().width = 20;
        e->eng.canvas().height = 15;
        if (background) e->run("CO^SETBACKGROUND(\"$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA12.IMG\")");
        e->run("T^SETPOSITION(0,0)");
        e->run("A^SETPOSITION(3,2)");
        e->run("A^DRAWONTO(\"T\")");
        e->run("K^SETPOSITION(12,8)");  // off the right / bottom edge: the destiny cuts the box
        e->run("K^SETCLIPPING(2,2,9,9)");
    }
    auto* ta = dynamic_cast<objects::Image*>(a.scene.getObject("T"));
    REQUIRE(ta);
    REQUIRE(ta->queue.size() == 1);
    REQUIRE(ta->bitmap()->hasAlpha());
    const std::vector<uint8_t> alpha0 = ta->bitmap()->alpha;
    auto step = [&](Env& e, int i) {
        e.run("A^SETPOSITION(" + std::to_string(i % 7) + "," + std::to_string(i % 5) + ")");
        if (!move.empty()) e.run(move);
    };
    sameAfterPasses(
        a.eng.canvas(), b.eng.canvas(), [&](int i) { step(a, i), step(b, i); }, 6, 5);
    CHECK(b.eng.canvas().stateFallbacks == wantFallbacks);
    // the alpha did build up
    CHECK(ta->bitmap()->alpha != alpha0);
}
}

TEST_CASE("redraw state: DRAWONTO with alpha, clipped images, a scrolled background, hidden passes vs drawn") {
    REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
    // mode 1 moved sideways covers the screen at every position: the hidden passes stay state only
    drawOntoRun(true, "CO^MOVEBKG(7,0)", 0);
    // no background: what nothing covers keeps the redraws before, so every pass is composed
    drawOntoRun(false, "", 6 * 4);
}

namespace {
struct Run {
    engine::ManualClock clk;
    engine::Runtime rt{&clk};
    Run(const char* save, const std::string& scene, bool every) {
        auto dir = std::filesystem::temp_directory_path() / save;
        std::filesystem::remove_all(dir);
        platform::vfs().setSaveDir(dir.string());
        rt.startScene = scene;
        rt.composeEveryPass = every;
        REQUIRE(rt.boot());
    }
};

// a deterministic monkey: mouse moves and clicks at frame boundaries (no escape)
void feed(engine::Input& in, uint32_t& seed, int frame) {
    auto rnd = [&](int n) {
        seed = seed * 1103515245u + 12345u;
        return (int)((seed >> 16) % (uint32_t)n);
    };
    int phase = frame % 6;
    if (phase == 0) in.mouseMoved(rnd(800), rnd(600));
    else if (phase == 2) in.mouseButton(0, true);
    else if (phase == 3) in.mouseButton(0, false);
}

// what a run looks like after each presented frame: the redraw state, the scene's and the
// episode's variables, the presented screen
struct Shot {
    uint32_t now;
    std::string scene, state;
    std::vector<uint16_t> screen;
};

std::vector<Shot> play(const std::string& scene, int frames, int passes, uint32_t stepMs, bool every,
                       long* fallbacks = nullptr) {
    // the runs go one after the other from the same seeds (both generators are process wide)
    engine::seedRandom(12345);
    objects::seedCrtRand(1);
    Run r(every ? "bloomoo_rp_a" : "bloomoo_rp_b", scene, every);
    uint32_t seed = 7;
    std::vector<Shot> out;
    for (int f = 0; f < frames; f++) {
        feed(r.rt.input(), seed, f);
        r.clk.t += stepMs;
        if (!r.rt.frames(passes, stepMs)) break;
        engine::SceneBase* sc = r.rt.currentScene();
        std::string st = redrawState(r.rt.canvas());
        for (objects::Container* c : {(objects::Container*)sc, (objects::Container*)r.rt.currentEpisode()})
            if (c)
                for (objects::Object* o : c->objects())
                    if (o->type() == objects::TInteger || o->type() == objects::TString || o->type() == objects::TBool ||
                        o->type() == objects::TDouble)
                        st += o->name() + "=" + o->value().toStr() + "\n";
        out.push_back({r.rt.clock().now(), sc ? sc->name() : "", st, r.rt.screen.px});
    }
    if (fallbacks) *fallbacks = r.rt.canvas().stateFallbacks;
    return out;
}

void compareRuns(const std::string& scene, int frames, int passes, uint32_t stepMs) {
    long fallbacks = 0;
    auto a = play(scene, frames, passes, stepMs, true);
    auto b = play(scene, frames, passes, stepMs, false, &fallbacks);
    REQUIRE(a.size() == b.size());
    for (size_t f = 0; f < a.size(); f++) {
        INFO("start " << scene << " frame " << f << " in " << a[f].scene);
        REQUIRE(a[f].now == b[f].now);
        REQUIRE(a[f].scene == b[f].scene);
        REQUIRE(a[f].state == b[f].state);
        REQUIRE((a[f].screen == b[f].screen));
    }
    MESSAGE(scene << ": " << a.size() << " frames, " << (a.empty() ? "" : a.back().scene) << " at the end, "
                  << fallbacks << " hidden passes composed in full");
}
}

// headless (allowHold off) an animation frame not decoded yet is decoded on the spot when it is
// drawn (AnnData::image's call_once waits for the worker that has it), so the presented pixels
// do not depend on the decode threads' timing and the screens are compared exactly
// (a case each: they are the slowest tests there are, ctest runs them side by side)
TEST_CASE("redraw passes real game: boot and menus, every pass composed vs only the shown one") {
    REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
    compareRuns("", 600, 4, 4);   // four 4 ms passes per frame
}

TEST_CASE("redraw passes real game: F7, every pass composed vs only the shown one") {
    REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
    compareRuns("", 200, 20, 17);
}

TEST_CASE("redraw passes real game: scrolled background, every pass composed vs only the shown one") {
    REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
    compareRuns("DZUNGLA", 300, 20, 17);
}

TEST_CASE("redraw passes real game: TARGOWISKO, every pass composed vs only the shown one") {
    REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
    compareRuns("TARGOWISKO", 300, 20, 17);
}

TEST_CASE("redraw passes real game: EIFELTOWER, every pass composed vs only the shown one") {
    REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
    compareRuns("EIFELTOWER", 300, 20, 17);
}
#endif
