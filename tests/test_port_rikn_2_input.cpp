// port wave port-rikn-2: CButton's, CMC_Mouse's and CUnit6's dead members
#include <doctest.h>

#include "engine/engine.h"
#include "objects/button.h"
#include "objects/container.h"

#include <memory>

using namespace bloomoo;

namespace {
struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    Env() { scene.setEngine(&eng); }
    template <class T>
    T* make(const std::string& name) {
        auto o = std::make_unique<T>(&scene, nullptr);
        o->setName(name);
        return static_cast<T*>(scene.adopt(std::move(o)));
    }
};
}  // namespace

TEST_CASE("port-rikn-2: CButton::SetSound / Accent(int, bool) / onKeyDown / clone, CHotSpotButton vt 0x44") {
    Env e;
    auto* b = e.make<objects::Button>("B");
    b->setSound(0, "S1");
    b->setSound(1, "S2");
    b->setSound(2, "S3");
    CHECK(b->getSOOnMove() == "S1");
    CHECK(b->getSOOnClick() == "S2");
    b->accentOf(5, true);
    b->accentOf(0, true);
    CHECK(b->gfx == b->gfxStd);
    // the hot key: a match with +0x64 ends the unit with +0x68
    engine::Unit& u = e.eng.input().unit();
    b->setButtonUnit(&u);
    b->hotKey = "AB";
    b->hotKeyEnds = true;
    b->hotKeyRetCode = 7;
    b->onHotKey('x');
    CHECK(u.getRetCode() == 0);
    b->onHotKey('a');
    b->onHotKey('b');
    CHECK(b->hotKeyTyped == "AB");
    CHECK(u.getRetCode() == 7);
    u.setRetCode(0);
    b->hotKey = "<ANY>";
    b->hotKeyRetCode = 3;
    b->onHotKey('q');
    CHECK(u.getRetCode() == 3);
    auto* c = e.make<objects::Button>("C");
    b->frozen = true;
    b->cloneInto(*c);
    CHECK(c->frozen);
    CHECK(c->hotKey == "<ANY>");
    CHECK(c->getSOOnMove() == "S1");
    CHECK(b->onHotSpotVt44() == 0);
}

TEST_CASE("port-rikn-2: CMC_Mouse::set / move / onMouseMove(x, y, relative)") {
    Env e;
    auto* m = e.make<objects::Mouse>("MOUSE");
    m->x = 10;
    m->y = 20;
    m->moveBy(3, 4);
    CHECK(m->x == 13);
    CHECK(m->y == 24);
    m->onMouseMoveRel(1, 1, 1);
    CHECK(m->x == 14);
    CHECK(m->y == 25);
    m->onMouseMoveRel(5, 6, 0);
    CHECK(m->x == 5);
    CHECK(m->y == 6);
    m->setCursorKind(9);
    m->setCursorKind(1);
    CHECK(e.eng.input().cursorShape == engine::CursorMain);
}
