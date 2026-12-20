// risp-btn2: PIKLib61's IMAGE and CANVAS_OBSERVER runner cases,
// driven with risp's row (risp does not run yet)
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/canvasobserver.h"
#include "objects/container.h"
#include "objects/image.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;
using script::Value;

namespace {
struct RispRow {
    const engine::GameProfile* was;
    RispRow() { was = engine::swapGame(&engine::gameRisp); }
    ~RispRow() { engine::swapGame(was); }
};

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    Env() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
    }
    template <class T> T* adopt(std::unique_ptr<T> o) { return static_cast<T*>(scene.adopt(std::move(o))); }
    objects::Image* image(const std::string& name, int w, int h) {
        auto o = std::make_unique<objects::Image>(&scene, nullptr);
        o->setName(name);
        auto* im = adopt(std::move(o));
        auto b = std::make_shared<formats::Bitmap>();
        b->w = w;
        b->h = h;
        b->px.assign((size_t)w * h, 0);
        im->setBitmapRef(b, true);
        im->setVisible(true);
        return im;
    }
    Value call(objects::Object* o, const std::string& m, script::Args a = {}) { return o->call(ctx, m, a); }
};
}  // namespace

TEST_CASE("risp-btn2: the fields, untouched in the other rows") {
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiu}) {
        CHECK(!g->imageRunner);
        CHECK(!g->observerRunner);
        CHECK(!g->imageNoMouse);
        CHECK(!g->imageCollisionOwn);
        CHECK(!g->quitOnError);
    }
    CHECK(engine::gameRisp.imageRunner == objects::imageRunnerRisp);
    CHECK(engine::gameRisp.observerRunner == objects::observerRunnerRisp);
    CHECK(engine::gameRisp.imageNameIsImg("X.JPG"));
}

TEST_CASE("risp CMC_Image::getBehavioursList 0x10033050: five names, no mouse signals") {
    {
        RispRow row;
        Env env;
        auto* a = env.image("A", 4, 4);
        CHECK(a->signalNames() ==
              std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL", "ONCOLLISION", "ONCOLLISIONFINISHED"});
    }
    Env env;
    CHECK(env.image("A", 4, 4)->signalNames().size() == 9);
}

TEST_CASE("risp CMC_CanvasObserver_Runner 0x1002dc80: GETGRAPHICSAT gives \"\" for none, max compared with min") {
    RispRow row;
    Env env;
    auto* ob = env.adopt(std::make_unique<objects::CanvasObserver>(&env.scene, "CO"));
    auto* a = env.image("A", 4, 4);
    auto* b = env.image("B", 4, 4);
    env.eng.canvas().put(a, 5);
    env.eng.canvas().put(b, 9);
    CHECK(env.call(ob, "GETGRAPHICSAT", {Value::ofInt(1), Value::ofInt(1)}).toStr() == "B");
    CHECK(env.call(ob, "GETGRAPHICSAT", {Value::ofInt(50), Value::ofInt(50)}).toStr() == "");
    // min 6, max 100: 0x1004d640 tests prio <= min, so neither passes
    CHECK(env.call(ob, "GETGRAPHICSAT", {Value::ofInt(1), Value::ofInt(1), Value::ofInt(6), Value::ofInt(100)})
              .toStr() == "");
    // min 0, max 100: prio <= 0 is none either
    CHECK(env.call(ob, "GETGRAPHICSAT", {Value::ofInt(1), Value::ofInt(1), Value::ofInt(0), Value::ofInt(100)})
              .toStr() == "");
    // min 5, max 0: prio >= 5 and <= 5
    CHECK(env.call(ob, "GETGRAPHICSAT", {Value::ofInt(1), Value::ofInt(1), Value::ofInt(5), Value::ofInt(0)})
              .toStr() == "A");
    // three arguments: no min / max
    CHECK(env.call(ob, "GETGRAPHICSAT", {Value::ofInt(1), Value::ofInt(1), Value::ofInt(6)}).toStr() == "B");
}

TEST_CASE("risp CMC_Image_Runner 0x100333a0: SETSCALEFACTOR stores, SETCLIPPING of a name, HIDE flushes nothing "
          "without FLUSHAFTERPLAYED") {
    RispRow row;
    Env env;
    auto* a = env.image("A", 4, 4);
    auto* b = env.image("B", 4, 4);
    env.call(a, "SETSCALEFACTOR", {Value::ofInt(500), Value::ofInt(2000)});
    CHECK(a->scaleX == doctest::Approx(0.5f));
    CHECK(a->scaleY == doctest::Approx(2.0f));
    // GetBoundingBox 0x10020730: right = left + _ftol(4 * 0.5), bottom = top + _ftol(4 * 2.0)
    CHECK(a->boundingBox().x1 - a->boundingBox().x0 == 2);
    CHECK(a->boundingBox().y1 - a->boundingBox().y0 == 8);
    b->x = 3;
    b->y = 2;
    env.call(a, "SETCLIPPING", {Value::ofStr("B")});
    CHECK(a->clip.x0 == 3);
    CHECK(a->clip.y0 == 2);
    env.call(a, "HIDE");
    CHECK(!a->visible);
    CHECK(a->bitmap());
    env.call(a, "SHOW");
    CHECK(a->visible);
}
