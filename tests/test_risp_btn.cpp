// risp's btn group: PIKLib61's BUTTON, MOUSE and KEYBOARD paths,
// driven with risp's row (risp does not run yet), each against the riu path it starts from
#include "script/interp_risp.h"
#include <algorithm>
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/input.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/container.h"
#include "objects/image.h"
#include "script/cnv.h"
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
        eng.input().unitInitialize();
        eng.input().unit().updated = true;
        eng.input().unit().active = true;
    }
    template <class T> T* adopt(std::unique_ptr<T> o) { return static_cast<T*>(scene.adopt(std::move(o))); }
    objects::Image* image(const std::string& name) {
        auto o = std::make_unique<objects::Image>(&scene, nullptr);
        o->setName(name);
        auto* im = adopt(std::move(o));
        auto b = std::make_shared<formats::Bitmap>();
        b->w = b->h = 1;
        b->px = {0};
        im->setBitmapRef(b, true);
        im->setVisible(true);
        return im;
    }
    objects::Button* button(script::CnvElement& e) { return adopt(std::make_unique<objects::Button>(&scene, &e)); }
    Value call(objects::Object* o, const std::string& m, script::Args a = {}) { return o->call(ctx, m, a); }
};

script::CnvElement element(const std::string& name, std::vector<std::pair<std::string, std::string>> props) {
    script::CnvElement e;
    e.name = name;
    for (auto& [k, v] : props) e.props.push_back({k, v});
    return e;
}
}  // namespace

// the names a risp runner's chain compares (script/methodnames_risp.cpp); a name outside goes to CMC_Runner::run
static bool inChain(int type, const std::string& m) {
    const std::vector<std::string>* n = script::runnerNamesRisp(type);
    return n && std::find(n->begin(), n->end(), m) != n->end();
}

TEST_CASE("risp-btn: the group's fields, untouched in the other rows") {
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiu}) {
        CHECK(!g->btnSignalsNoFlag);
        CHECK(!g->buttonCtorNoPriority);
        CHECK(!g->buttonPrioFromStd);
        CHECK(!g->buttonDisableButVisibleBare);
        CHECK(!g->inputObjectsDllNames);
        CHECK(!g->inputHandlersRisp);
    }
    CHECK(engine::gameRisp.btnSignalsNoFlag);
    CHECK(engine::gameRisp.btnRunner == objects::btnRunnerRisp);
}

TEST_CASE("risp CMC_Button 0x1002c530: no PRIORITY; the hotspot's priority is the standard's (0x10013120)") {
    RispRow row;
    Env env;
    auto e = element("B", {{"TYPE", "BUTTON"}, {"ENABLE", "TRUE"}, {"GFXSTANDARD", "STD"}, {"PRIORITY", "7"}});
    auto* s = env.image("STD");
    auto* b = env.button(e);
    CHECK(b->prio == 0);
    env.eng.canvas().setPriority(s, 12);
    CHECK(b->priority(env.eng.canvas()) == 12);
    // a RECT button with no standard: CHotSpot::getPriority 0x1000ad30's 0
    auto r = element("R", {{"TYPE", "BUTTON"}, {"ENABLE", "TRUE"}, {"RECT", "1,2,30,40"}, {"PRIORITY", "9"}});
    auto* rb = env.button(r);
    CHECK(rb->priority(env.eng.canvas()) == 0);
}

TEST_CASE("risp CButton::DisableButVisible 0x10012da0: no graphic shown or hidden") {
    auto e = element("B", {{"TYPE", "BUTTON"}, {"ENABLE", "TRUE"}, {"GFXSTANDARD", "STD"}, {"GFXONMOVE", "MV"}});
    RispRow row;
    Env env;
    auto* s = env.image("STD");
    auto* m = env.image("MV");
    auto* b = env.button(e);
    b->onFocusOn(0, 0);
    CHECK(m->isVisible());
    s->setVisible(false);
    env.call(b, "DISABLEBUTVISIBLE");
    CHECK(!b->btnEnabled);
    CHECK(!b->enabled);
    CHECK(m->isVisible());
    CHECK(!s->isVisible());
}

TEST_CASE("risp CMC_Button::onControlAction 0x1002cf20: ONACTION with no signal flag") {
    RispRow row;
    Env env;
    auto e = element("B", {{"TYPE", "BUTTON"}, {"ENABLE", "TRUE"}, {"RECT", "0,0,10,10"}});
    auto* b = env.button(e);
    // REMOVEALLBEHAVIOURS: later adds set no flag (CMC_Object +0x28 zeroed)
    env.call(b, "REMOVEALLBEHAVIOURS");
    auto beh = std::make_unique<objects::Behaviour>(&env.scene, "BDIS", "{B^DISABLE();}");
    beh->init();
    b->addHandler("ONACTION", static_cast<objects::Behaviour*>(env.scene.adopt(std::move(beh))));
    // (risp-int: under risp-scene's model REMOVEALLBEHAVIOURS is no CMC_Button_Runner name: CMC_Runner::run 0x10037f60
    // ignores it, and the flag is whatever addHandler left; onControlAction does not read it)
    CHECK(b->btnEnabled);
    b->onLButtonDown(1, 1);
    b->onLButtonUp(1, 1);
    CHECK(!b->btnEnabled);
}

TEST_CASE("risp CMC_Button_Runner 0x1002d230: one argument ACCENT / SETSTD, no GET* / SYN / priority names") {
    RispRow row;
    CHECK(!inChain(objects::TButton, "GETPRIORITY"));
    CHECK(!inChain(objects::TButton, "SETPRIORITY"));
    CHECK(!inChain(objects::TButton, "SYN"));
    CHECK(!inChain(objects::TButton, "GETSTD"));
    CHECK(inChain(objects::TButton, "SETRECT"));
    CHECK(inChain(objects::TButton, "DISABLEBUTVISIBLE"));
    CHECK(!inChain(objects::TKeyboard, "ISKEYDOWN"));
    CHECK(!inChain(objects::TMouse, "CLICK"));
    CHECK(inChain(objects::TMouse, "MOVE"));
    CHECK(!inChain(objects::TImage, "SAVE"));
    CHECK(inChain(objects::TImage, "MERGEALPHA"));
    CHECK(!inChain(objects::TCanvasObserver, "SAVE"));
    Env env;
    auto e = element("B", {{"TYPE", "BUTTON"}, {"ENABLE", "TRUE"}, {"GFXSTANDARD", "STD"}});
    auto* s1 = env.image("STD");
    auto* s2 = env.image("STD2");
    auto* b = env.button(e);
    // the old standard is unlinked whatever the second argument says
    env.call(b, "SETSTD", {Value::ofStr("STD2"), Value::ofBool(false)});
    CHECK(b->gfxStd == s2);
    CHECK(env.eng.canvas().priority(s1) != env.eng.canvas().priority(s2));
}

TEST_CASE("risp CMC_Mouse 0x10035550 and its runner 0x10035f20") {
    RispRow row;
    Env env;
    env.eng.input().seedMouse(50, 60);
    auto e = element("SCENEMOUSE", {{"TYPE", "MOUSE"}});
    auto* mo = env.adopt(std::make_unique<objects::Mouse>(&env.scene, &e));
    CHECK(mo->name() == "Mouse");
    CHECK(mo->x == 0);
    CHECK(mo->y == 0);
    const bool wasOn = env.eng.input().mouseEnabled;
    env.call(mo, "DISABLE");
    CHECK(!mo->enabled);
    CHECK(env.eng.input().mouseEnabled == wasOn);
    env.call(mo, "ENABLE");
    CHECK(mo->enabled);
    env.call(mo, "SET", {Value::ofStr("wait")});
    CHECK(mo->cursorState == 2);
    env.call(mo, "SET", {Value::ofStr("Arrow")});
    CHECK(mo->cursorState == 1);
    // the left click's point is kept, the right one's is not
    mo->onClick(0, 5, 6);
    mo->onClick(2, 7, 8);
    CHECK(mo->lastClickX == 5);
    CHECK(mo->lastClickY == 6);
}

TEST_CASE("risp CMC_Keyboard 0x10034a30: \"Keyboard\", DISABLE enables (0x10034cd0)") {
    RispRow row;
    Env env;
    auto e = element("KEYBOARD", {{"TYPE", "KEYBOARD"}});
    auto* kb = env.adopt(std::make_unique<objects::Keyboard>(&env.scene, &e));
    CHECK(kb->name() == "Keyboard");
    kb->enabled = false;
    env.call(kb, "DISABLE");
    CHECK(kb->enabled);
    kb->onChar('a');
    CHECK(kb->latestChar == 'a');
}
