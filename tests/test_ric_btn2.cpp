// ric's button group: the ric paths of CButton, CHotSpotButton
// and MOUSE^MOVE driven with the group's fields on a copy of rikn's row (ric does not run yet), each against the
// shared path, plus CSwitchButton and CMessage, which no ric script reaches
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_btn2_ric.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/container.h"
#include "objects/image.h"
#include "objects/message_ric_riu.h"
#include "objects/switchbutton_ric_riu_risp.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "button_clone.h"

using namespace bloomoo;
using objects::Container;
using script::Value;
using script::VType;

namespace {
// the group's fields over rikn's row, for as long as the case runs
struct RicRow {
    engine::GameProfile g = engine::gameRikn;
    const engine::GameProfile* was;
    RicRow() {
        engine::applyRicBtn2(g);
        was = engine::swapGame(&g);
    }
    ~RicRow() { engine::swapGame(was); }
};

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::Variable* log = nullptr;
    Env() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto lv = std::make_unique<objects::Variable>(&scene, "LOG", VType::Str);
        log = static_cast<objects::Variable*>(scene.adopt(std::move(lv)));
        eng.input().unitInitialize();
        eng.input().unit().updated = true;
        eng.input().unit().active = true;
    }
    template <class T> T* make(const std::string& name) {
        auto o = std::make_unique<T>(&scene, nullptr);
        o->setName(name);
        return static_cast<T*>(scene.adopt(std::move(o)));
    }
    // a 1x1 bitmap: CImage's visible byte counts only with pixels (Image::isVisible)
    objects::Image* image(const std::string& name) {
        auto* im = make<objects::Image>(name);
        auto b = std::make_shared<formats::Bitmap>();
        b->w = b->h = 1;
        b->px = {0};
        im->setBitmapRef(b, true);
        return im;
    }
    Value call(objects::Object* o, const std::string& m, script::Args a = {}) { return o->call(ctx, m, a); }
    // a button with the three looks, enabled
    objects::Button* button(objects::Image*& s, objects::Image*& m, objects::Image*& c) {
        s = image("STD");
        m = image("MV");
        c = image("CL");
        auto* b = make<objects::Button>("B");
        b->setActiveRect({0, 0, 10, 10});
        b->setStd(s, true, false);
        b->gfxOnMove = m;
        b->gfxOnClick = c;
        call(b, "ENABLE");
        return b;
    }
};
}

TEST_CASE("ric-btn2: the group's fields, false in rikn's, rikwa's and riwc's rows") {
    engine::GameProfile g = engine::gameRikn;
    engine::applyRicBtn2(g);
    CHECK(g.buttonForce == objects::buttonForceRic);
    CHECK(g.buttonNoEndCursor);
    CHECK(g.buttonUpShowsStd);
    CHECK(g.mouseMoveTwiceX);
    CHECK(g.buttonSetNoAlpha);
    CHECK(g.buttonNoCtorSyn);
    CHECK(g.mouseNoActiveRect);
    for (const engine::GameProfile* o : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc}) {
        CHECK(o->buttonForce == nullptr);
        CHECK(!o->buttonNoEndCursor);
        CHECK(!o->buttonUpShowsStd);
        CHECK(!o->mouseMoveTwiceX);
    }
}

TEST_CASE("ric CButton::Force 0x10014c00: the release shows the standard, the onMove look stays hidden") {
    for (bool ric : {false, true}) {
        std::unique_ptr<RicRow> row;
        if (ric) row = std::make_unique<RicRow>();
        Env e;
        objects::Image *s, *m, *c;
        auto* b = e.button(s, m, c);
        // hovered: the onMove look up, the standard down
        m->visible = true;
        s->visible = false;
        b->force(true);
        CHECK(!m->visible);
        CHECK(c->visible);
        b->force(false);
        CHECK(!c->visible);
        if (ric) {
            CHECK(!m->visible);
            CHECK(s->visible);
        } else {
            // rikn 0x1000240f: the onMove look again, the standard untouched
            CHECK(m->visible);
            CHECK(!s->visible);
        }
    }
}

TEST_CASE("ric CButton::Force 0x10014c00: a visible onMove look is hidden on the release too") {
    RicRow row;
    Env e;
    objects::Image *s, *m, *c;
    auto* b = e.button(s, m, c);
    b->force(true);
    m->visible = true;
    b->force(false);
    CHECK(!m->visible);
    CHECK(!c->visible);
    CHECK(s->visible);
    // no change: nothing touched
    m->visible = true;
    CHECK(!b->force(false));
    CHECK(m->visible);
}

TEST_CASE("ric CButton::Enable 0x10015510 / DisableButVisible 0x100154c0: no EndActiveCursor of their own") {
    for (bool ric : {false, true}) {
        std::unique_ptr<RicRow> row;
        if (ric) row = std::make_unique<RicRow>();
        for (bool dbv : {false, true}) {
            Env e;
            objects::Image *s, *m, *c;
            auto* b = e.button(s, m, c);
            // focused: CHotSpot::Enable 0x1002eeb0 ends no cursor itself
            b->focused = true;
            auto& in = e.eng.input();
            in.cursorShape = engine::CursorActive;
            e.call(b, dbv ? "DISABLEBUTVISIBLE" : "DISABLE");
            CHECK(!b->btnEnabled);
            CHECK(!m->visible);
            CHECK(!c->visible);
            CHECK(s->visible == dbv);
            if (ric) CHECK(in.cursorShape == engine::CursorActive);
            else CHECK(in.cursorShape == engine::CursorMain);
        }
    }
}

TEST_CASE("ric CHotSpotButton::OnLButtonUp 0x10015060: the standard shown again while the button is enabled") {
    for (bool ric : {false, true}) {
        std::unique_ptr<RicRow> row;
        if (ric) row = std::make_unique<RicRow>();
        Env e;
        objects::Image *s, *m, *c;
        auto* b = e.button(s, m, c);
        b->force(true);
        s->visible = false;
        m->visible = false;
        CHECK(b->onLButtonUp(2, 3) == 1);
        CHECK(b->lastClickX == 2);
        CHECK(b->lastClickY == 3);
        // ric's Force(false) shows it already; rikn shows the onMove look and leaves the standard
        CHECK(s->visible == ric);
        // an ONACTION that disables: Enable(false) hides it and the up does not show it
        if (ric) {
            auto beh = std::make_unique<objects::Behaviour>(&e.scene, "BDIS", "{B^DISABLE();}");
            beh->init();
            b->addHandler("ONACTION", static_cast<objects::Behaviour*>(e.scene.adopt(std::move(beh))));
            e.call(b, "ENABLE");
            b->force(true);
            CHECK(b->onLButtonUp(2, 3) == 1);
            CHECK(!b->btnEnabled);
            CHECK(!s->visible);
        }
    }
}

TEST_CASE("ric CMC_Mouse_Runner::run 0x1007d080 case 0xb: MOVE is posX + dx, posX + dy") {
    for (bool ric : {false, true}) {
        std::unique_ptr<RicRow> row;
        if (ric) row = std::make_unique<RicRow>();
        Env e;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines({"OBJECT=M", "M:TYPE=MOUSE"}));
        e.eng.initObjects(e.eng.createObjects(&e.scene, f));
        auto* mo = dynamic_cast<objects::Mouse*>(e.scene.getObject(ric ? "MOUSE" : "M"));
        REQUIRE(mo);
        mo->setPosition(10, 50);
        e.call(mo, "MOVE", {Value::ofInt(3), Value::ofInt(4)});
        CHECK(mo->x == 13);
        CHECK(mo->y == (ric ? 14 : 54));
    }
}

TEST_CASE("ric CSwitchButton: ctors, the two click looks, Force, Tag and the hotspot's button down") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    scene.setEngine(&eng);
    auto mk = [&](const char* n) {
        auto o = std::make_unique<objects::Image>(&scene, nullptr);
        o->setName(n);
        return static_cast<objects::Image*>(scene.adopt(std::move(o)));
    };
    auto* a = mk("A");
    auto* bb = mk("BB");
    auto* mv = mk("MV");
    objects::SwitchButtonRicRiuRisp sb(&eng.input(), &eng.canvas(), {1, 2, 30, 40}, 7, 0);
    CHECK(sb.getID() == 7);
    CHECK(sb.id == 7);
    CHECK(sb.hs->enabled);
    CHECK(sb.enabled);
    CHECK(sb.hs->rect.x1 == 30);
    CHECK(sb.priority == 0x66);
    CHECK(sb.event == 0x43);
    sb.setOnClickA(a, nullptr);
    sb.setOnClickB(bb, nullptr);
    sb.setOnMove(mv, nullptr);
    CHECK(a->visible);
    CHECK(!bb->visible);
    CHECK(sb.getStandard() == a);
    CHECK(!sb.isTagged());
    // Force(true): B the current one
    CHECK(sb.force(true));
    CHECK(sb.getStandard() == bb);
    CHECK(!a->visible);
    CHECK(bb->visible);
    CHECK(sb.isTagged());
    CHECK(!sb.force(false));
    CHECK(sb.getStandard() == a);
    // frozen: the argument back, nothing done
    sb.freeze(true);
    CHECK(mv->visible);
    CHECK(sb.force(true));
    CHECK(sb.getStandard() == a);
    sb.enable(false);
    CHECK(!sb.frozen);
    CHECK(!mv->visible);
    CHECK(!sb.hs->enabled);
    sb.enable(true);
    // Tag: B, onMove becomes +0x58 (null here)
    sb.tag(true);
    CHECK(sb.getStandard() == bb);
    CHECK(sb.getState());
    CHECK(sb.getOnMove() == nullptr);
    sb.tag(false);
    CHECK(sb.getStandard() == a);
    CHECK(!sb.getState());
    // locked: no tag
    sb.lock(true);
    sb.tag(true);
    CHECK(sb.getStandard() == a);
    sb.lock(false);
    // the hotspot's button down switches: from A, state 0 and B current; OnClick gets whether it is B
    CHECK(sb.hotspotLButtonDown(5, 5) == 0);
    CHECK(sb.getStandard() == bb);
    CHECK(sb.getState());  // OnClick 0x100d7ad0 writes +0x3c with that bool after
    CHECK(bb->visible);
    CHECK(!a->visible);
    sb.hotspotLButtonDown(5, 5);
    CHECK(sb.getStandard() == a);
    CHECK(!sb.getState());
    // Accent: the hotspot follows the graphic
    sb.accent(4);
    CHECK(sb.hs->gfx == bb);
    sb.accent(a);
    CHECK(sb.hs->gfx == a);
    sb.setActiveRect({0, 0, 5, 5});
    CHECK(sb.hs->gfx == nullptr);
    CHECK(sb.hs->rect.x1 == 5);
    // DisableButVisible only when enabled
    sb.disableButVisible();
    CHECK(!sb.enabled);
    CHECK(!sb.hs->enabled);
}

TEST_CASE("ric CHotSpotSwitchButton focus 0x100d75c0 / 0x100d7650: the onMove look over the current one") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    scene.setEngine(&eng);
    auto mk = [&](const char* n) {
        auto o = std::make_unique<objects::Image>(&scene, nullptr);
        o->setName(n);
        return static_cast<objects::Image*>(scene.adopt(std::move(o)));
    };
    auto* a = mk("A");
    auto* mv = mk("MV");
    objects::SwitchButtonRicRiuRisp sb(&eng.input(), &eng.canvas(), 1, 0);
    sb.setOnClickA(a, nullptr);
    sb.setOnMove(mv, nullptr);
    mv->visible = false;
    CHECK(sb.hotspotFocusOn(1, 1) == 0);
    CHECK(mv->visible);
    CHECK(!a->visible);
    CHECK(sb.hst->moveSoundOn);
    sb.hotspotFocusOff(1, 1);
    CHECK(!mv->visible);
    CHECK(a->visible);
    CHECK(!sb.hst->moveSoundOn);
    // a unit not yet updated: nothing shown
    engine::Unit u;
    u.updated = false;
    sb.setUnit(&u);
    CHECK(sb.hotspotFocusOn(1, 1) == 0);
    CHECK(!mv->visible);
    CHECK(!sb.hst->moveSoundOn);
}

TEST_CASE("ric CMessage 0x100bb750: the members as given, the result 0") {
    int s = 0, r = 0;
    objects::MessageRic m(&s, &r, 5, 6, 7, true);
    CHECK(m.getSender() == &s);
    CHECK(m.getReceiver() == &r);
    CHECK(m.getCode() == 5);
    CHECK(m.getParameter1() == 6);
    CHECK(m.getParameter2() == 7);
    CHECK(m.notify());
    CHECK(m.getResult() == 0);
    m.setResult(9);
    CHECK(m.getResult() == 9);
    objects::MessageRic c = m;
    CHECK(c.getResult() == 9);
}

TEST_CASE("ricleft: CHotSpotSwitchButton 0x100d76b0 (button up): onAction while enabled, 0, no strict stop") {
    bool was = objects::strictMode();
    objects::strictMode() = true;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::SwitchButtonRicRiuRisp sb(&eng.input(), &eng.canvas(), 1, 0);
    CHECK(sb.hotspotLButtonUp(2, 3) == 0);
    sb.enable(false);
    CHECK(sb.hotspotLButtonUp(2, 3) == 0);
    objects::strictMode() = was;
}

TEST_CASE("ricleft: CButton::Freeze (N 0x100a3dd0, ric 0x10015710): +0x6d and the onMove look's Visible") {
    for (bool ric : {false, true}) {
        std::unique_ptr<RicRow> row;
        if (ric) row = std::make_unique<RicRow>();
        Env e;
        objects::Image *s, *m, *c;
        auto* b = e.button(s, m, c);
        m->visible = false;
        const bool sv = s->visible, cv = c->visible;
        b->freeze(true);
        CHECK(b->frozen);
        CHECK(m->visible);
        CHECK(s->visible == sv);
        CHECK(c->visible == cv);
        b->freeze(false);
        CHECK(!b->frozen);
        CHECK(!m->visible);
        // no onMove look: only the flag
        b->gfxOnMove = nullptr;
        b->freeze(true);
        CHECK(b->frozen);
        CHECK(!m->visible);
    }
}

TEST_CASE("ricrows: CButton::clone ric 0x10015d10: the source's id, the three bytes before the graphics") {
    for (bool ric : {false, true}) {
        std::unique_ptr<RicRow> row;
        if (ric) row = std::make_unique<RicRow>();
        Env e;
        objects::Image *s, *m, *c;
        auto* b = e.button(s, m, c);
        clonetest::cloneSource(*b, s, m, c);
        auto* k = clonetest::cloneOf(*b, e.scene, e.eng);
        clonetest::checkCloned(*b, *k, s, m, c);
        // rikn 0x100a40b0: CButton(window, rect, 0, 0) and no such bytes
        CHECK(k->id == (ric ? 7 : 0));
        CHECK(k->stdPlays == ric);
        CHECK(k->movePlays == ric);
        CHECK(k->clickPlays == ric);
        // the source keeps what it had
        CHECK(b->id == 7);
        CHECK(b->gfx == s);
        CHECK(b->lastClickX == 3);
    }
}
