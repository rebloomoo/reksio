// BUTTON / KEYBOARD / MOUSE runner methods against the dll (addresses next to each case)
#include <doctest.h>

#include "engine/engine.h"
#include "engine/scene.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/container.h"
#include "objects/image.h"
#include "objects/sound.h"
#include "audio/pcm.h"
#include "script/cnv.h"
#include "objects/variable.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;
using script::Value;
using script::VType;

namespace {
struct InputEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::Variable* log = nullptr;
    InputEnv() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto lv = std::make_unique<objects::Variable>(&scene, "LOG", VType::Str);
        log = static_cast<objects::Variable*>(scene.adopt(std::move(lv)));
        // as in a scene: CUnit6::initialize, then the first redraw (onInitialUpdate)
        eng.input().unitInitialize();
        // the window starts with auto repeat on; both games' __PRZYGODA_INIT__ turns it off
        eng.input().autoRepeat = false;
        eng.input().unit().updated = true;
    }
    template <class T>
    T* make(const std::string& name) {
        auto o = std::make_unique<T>(&scene, nullptr);
        o->setName(name);
        return static_cast<T*>(scene.adopt(std::move(o)));
    }
    objects::Image* image(const std::string& name) { return make<objects::Image>(name); }
    void on(objects::Object* o, const std::string& sig, const std::string& text) {
        auto b = std::make_unique<objects::Behaviour>(&scene, "B_" + o->name() + sig,
                                                      "{LOG^SET([LOG+\"" + text + "\"]);}");
        b->init();
        o->addHandler(sig, static_cast<objects::Behaviour*>(scene.adopt(std::move(b))));
    }
    Value call(objects::Object* o, const std::string& m, script::Args a = {}) { return o->call(ctx, m, a); }
    std::string logged() const { return log->value().s; }
    void flush() {
        clk.t += 20;
        eng.input().flush(eng.canvas());
    }
};
}

// ---- BUTTON ----------------------------------------------------------------

TEST_CASE("BUTTON^DISABLE: CButton::Enable(false) 0x100a3d50 hides the three looks, clears the freeze flag") {
    InputEnv e;
    auto* std_ = e.image("STD");
    auto* mv = e.image("MV");
    auto* cl = e.image("CL");
    auto* b = e.make<objects::Button>("B");
    b->setActiveRect({0, 0, 10, 10});
    b->setStd(std_, true, false);
    b->gfxOnMove = mv;
    b->gfxOnClick = cl;
    e.call(b, "ENABLE");
    CHECK(std_->visible);
    b->force(true);
    CHECK(cl->visible);
    b->frozen = true;
    auto& in = e.eng.input();
    in.cursorShape = engine::CursorActive;
    CHECK(e.call(b, "DISABLE").isNull());
    CHECK(!std_->visible);
    CHECK(!mv->visible);
    CHECK(!cl->visible);
    CHECK(!b->btnEnabled);
    CHECK(!b->enabled);   // CHotSpot::Enable 0x10004a8e
    CHECK(!b->frozen);    // +0x6d is the freeze flag
    CHECK(b->pressed);    // Force's +0x6c is left alone
    CHECK(in.cursorShape == engine::CursorMain);  // CWindow::EndActiveCursor 0x1000576d
    // re-enabled it is still pressed, so Force(false) brings the hover look up
    e.call(b, "ENABLE");
    b->force(false);
    CHECK(!cl->visible);
    CHECK(mv->visible);
    CHECK(std_->visible);
}

TEST_CASE("BUTTON^DISABLEBUTVISIBLE: CButton::DisableButVisible 0x100a3ce0 keeps only the standard look") {
    InputEnv e;
    auto* std_ = e.image("STD");
    auto* mv = e.image("MV");
    auto* cl = e.image("CL");
    auto* b = e.make<objects::Button>("B");
    b->setActiveRect({0, 0, 10, 10});
    b->setStd(std_, true, false);
    b->gfxOnMove = mv;
    b->gfxOnClick = cl;
    e.call(b, "ENABLE");
    b->force(true);
    b->frozen = true;
    std_->visible = false;
    e.eng.input().cursorShape = engine::CursorActive;
    CHECK(e.call(b, "DISABLEBUTVISIBLE").isNull());
    CHECK(e.eng.input().cursorShape == engine::CursorMain);
    CHECK(b->frozen);
    CHECK(std_->visible);
    CHECK(!mv->visible);
    CHECK(!cl->visible);
    CHECK(!b->btnEnabled);
    CHECK(!b->enabled);
    CHECK(b->pressed);
    // disabled: a click gives nothing
    CHECK(b->onLButtonDown(1, 1) == 0);
}

TEST_CASE("BUTTON^SETSTD: setStd 0x1000425a, drop the old graphic defaults to true, no alpha to false") {
    InputEnv e;
    auto* a = e.image("A");
    auto* b2 = e.image("B2");
    auto* c = e.image("C");
    auto* b = e.make<objects::Button>("B");
    auto& cv = e.eng.canvas();
    script::runText("B^SETSTD(\"A\")", e.ctx);
    CHECK(b->gfxStd == a);
    CHECK(cv.contains(a));
    // no rect: CButton::Set 0x10002a40 hands the graphic to CHotSpot::Set as the hit area
    CHECK(b->gfx == a);
    CHECK(!b->ignoreAlpha);
    // one argument: the old one leaves the canvas
    script::runText("B^SETSTD(\"B2\")", e.ctx);
    CHECK(b->gfxStd == b2);
    CHECK(!cv.contains(a));
    CHECK(cv.contains(b2));
    // FALSE keeps the old one, third argument is the hotspot's skip alpha flag
    script::runText("B^SETSTD(\"C\",FALSE,TRUE)", e.ctx);
    CHECK(b->gfxStd == c);
    CHECK(cv.contains(b2));
    CHECK(b->gfx == c);
    CHECK(b->ignoreAlpha);
    // without a rect the standard graphic is also the accent and the dragged one
    CHECK(b->gfxAccent == c);
    CHECK(b->gfxDrag == c);
    // with a rect of the CButton (+0x2c) the hit area stays the rect
    script::runText("B^SETRECT(0,0,5,5)", e.ctx);
    CHECK(b->gfx == nullptr);
    script::runText("B^SETSTD(\"A\")", e.ctx);
    CHECK(b->gfxStd == a);
    CHECK(b->gfx == nullptr);
    CHECK(b->gfxDrag == c);
    CHECK(!cv.contains(c));
}

// ---- KEYBOARD --------------------------------------------------------------

TEST_CASE("KEYBOARD^DISABLE: CMC_Keyboard::disable 0x10002734 only clears +0x5d, key signals stop") {
    InputEnv e;
    auto* k = e.make<objects::Keyboard>("K");
    e.on(k, "ONKEYDOWN", "d");
    e.eng.input().key(0x1e, true);
    e.flush();
    CHECK(e.logged() == "d");
    CHECK(e.call(k, "DISABLE").isNull());
    CHECK(!k->enabled);
    e.eng.input().key(0x1e, false);
    e.eng.input().key(0x30, true);
    e.flush();
    CHECK(e.logged() == "d");
    CHECK(k->latestKey == "A");  // not updated while disabled
    e.call(k, "ENABLE");
    CHECK(k->enabled);
}

TEST_CASE("CKeyboard(CWindow*) N 0x100d62b0 / W 0x100d6330: a new window starts with auto repeat on") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    CHECK(eng.input().autoRepeat);
}

TEST_CASE("KEYBOARD^SETAUTOREPEAT: CKeyboard::setAutoRepeat 0x10006dbb, removeKey on release only with it") {
    InputEnv e;
    auto* k = e.make<objects::Keyboard>("K");
    e.on(k, "ONKEYDOWN", "d");
    e.on(k, "ONKEYUP", "u");
    auto& in = e.eng.input();
    CHECK(e.call(k, "SETAUTOREPEAT", {Value::ofBool(true)}).isNull());
    CHECK(in.autoRepeat);
    // with auto repeat a press released before the flush is gone (CKeyboard::tick 0x10001438)
    in.key(0x1e, true);
    in.key(0x1e, false);
    e.flush();
    CHECK(e.logged() == "u");
    // without it the queued press still fires, then the release
    e.log->setRaw(Value::ofStr(""));
    script::runText("K^SETAUTOREPEAT(FALSE)", e.ctx);
    CHECK(!in.autoRepeat);
    in.key(0x1e, true);
    in.key(0x1e, false);
    e.flush();
    CHECK(e.logged() == "du");
}

TEST_CASE("KEYBOARD^ISKEYDOWN: isKeyDown 0x10002bdf / CKeyboard::isKeyPressed 0x10007342") {
    InputEnv e;
    auto* k = e.make<objects::Keyboard>("K");
    auto& in = e.eng.input();
    auto down = [&](const char* n) {
        Value v = e.call(k, "ISKEYDOWN", {Value::ofStr(n)});
        CHECK(v.type == VType::Bool);
        return v.b;
    };
    // no argument: isAnyKeyPressed
    CHECK(e.call(k, "ISKEYDOWN").type == VType::Bool);
    CHECK(!e.call(k, "ISKEYDOWN").b);
    in.key(0x12, true);  // E
    CHECK(e.call(k, "ISKEYDOWN").b);
    // names compare case blind, the rest goes by the first character, case sensitive
    CHECK(down("E"));
    CHECK(!down("e"));
    CHECK(down("ENTER"));  // 'E'
    CHECK(!down("left"));
    in.key(0xcb, true);
    CHECK(down("LeFt"));
    in.key(0x36, true);
    CHECK(down("shift"));
    CHECK(down("RSHIFT"));
    CHECK(!down("lshift"));
    in.key(0x39, true);
    CHECK(down("space"));
    CHECK(down(" "));
    CHECK(down("SPACJA") == false);  // 'S', not the space bar
    CHECK(!down("!"));
    CHECK(!down(""));
    // disabled: a name is always false, no argument still asks the keyboard
    e.call(k, "DISABLE");
    CHECK(!down("E"));
    CHECK(e.call(k, "ISKEYDOWN").b);
}

TEST_CASE("KEYBOARD^GETLATESTKEY: getLatestKey 0x100015af returns +0x4c, set only when a key signal is handled") {
    InputEnv e;
    auto* k = e.make<objects::Keyboard>("K");
    auto& in = e.eng.input();
    Value v = e.call(k, "GETLATESTKEY");
    CHECK(v.type == VType::Str);
    CHECK(v.s == "");
    // no ONKEYDOWN behaviour: onKeyDown 0x10004b24 returns before storing the name
    in.key(0x01, true);
    e.flush();
    CHECK(e.call(k, "GETLATESTKEY").s == "");
    // an ONKEYDOWN^ variant is enough (getSignalIndex 0x10001546 cuts at '^')
    e.on(k, "ONKEYDOWN^SPACE", "s");
    in.key(0x01, false);
    in.key(0xcb, true);
    e.flush();
    CHECK(e.call(k, "GETLATESTKEY").s == "LEFT");
    // releases store it only with an ONKEYUP behaviour (onKeyUp 0x10003e31)
    in.key(0xcb, false);
    e.flush();
    CHECK(e.call(k, "GETLATESTKEY").s == "LEFT");
    e.on(k, "ONKEYUP", "u");
    in.key(0x39, true);
    e.flush();
    in.key(0x39, false);
    in.key(0x1e, true);  // A down stored first, the release of SPACE after it
    e.flush();
    CHECK(e.logged() == "su");
    CHECK(e.call(k, "GETLATESTKEY").s == "SPACE");
}

TEST_CASE("KEYBOARD^ISENABLED: run case 7 (isEnabled 0x1000495d) is the +0x5d bool") {
    InputEnv e;
    auto* k = e.make<objects::Keyboard>("K");
    Value v = e.call(k, "ISENABLED");
    CHECK(v.type == VType::Bool);
    CHECK(v.b);
    e.call(k, "DISABLE");
    CHECK(!e.call(k, "ISENABLED").b);
    e.call(k, "ENABLE");
    CHECK(e.call(k, "ISENABLED").b);
}

// ---- MOUSE -----------------------------------------------------------------

TEST_CASE("MOUSE^HIDE: CMC_Mouse::hide 0x10006c30, once per object, on the ShowCursor counter") {
    InputEnv e;
    auto& in = e.eng.input();
    auto* m1 = e.make<objects::Mouse>("M1");
    auto* m2 = e.make<objects::Mouse>("M2");
    CHECK(m1->shown);  // +0x64 starts 1
    CHECK(e.call(m1, "HIDE").isNull());
    CHECK(!in.cursorVisible);
    CHECK(in.cursorCount == -1);
    e.call(m1, "HIDE");  // already hidden by this object
    CHECK(in.cursorCount == -1);
    e.call(m2, "HIDE");
    CHECK(in.cursorCount == -2);
    e.call(m1, "SHOW");
    CHECK(in.cursorCount == -1);
    CHECK(!in.cursorVisible);
    e.call(m2, "SHOW");
    CHECK(in.cursorVisible);
    e.call(m2, "SHOW");
    CHECK(in.cursorCount == 0);
}

TEST_CASE("MOUSE^SETPOSITION after a launcher pick: the first one keeps the mouse, the next one warps") {
    InputEnv e;
    auto& in = e.eng.input();
    in.seedMouse(400, 411);
    auto* m = e.make<objects::Mouse>("M");
    int warps = 0;
    in.warpCursor = [&](int, int) { warps++; };
    e.call(m, "SETPOSITION", {Value::ofInt(50), Value::ofInt(550)});
    CHECK(e.call(m, "GETPOSX").i == 400);
    CHECK(e.call(m, "GETPOSY").i == 411);
    CHECK(warps == 0);
    e.call(m, "SETPOSITION", {Value::ofInt(50), Value::ofInt(550)});
    CHECK(e.call(m, "GETPOSX").i == 50);
    CHECK(e.call(m, "GETPOSY").i == 550);
    CHECK(warps == 1);
}

TEST_CASE("MOUSE^GETPOSX: getPosX 0x10004002 -> CMC_Mouse::getPosX 0x10003512 (+0x54), set by onMouseMove") {
    InputEnv e;
    auto& in = e.eng.input();
    in.mouseMoved(12, 34);
    auto* m = e.make<objects::Mouse>("M");
    // the constructor takes the cursor position
    Value v = e.call(m, "GETPOSX");
    CHECK(v.type == VType::Int);
    CHECK(v.i == 12);
    in.onMouseMove(e.eng.canvas(), 200, 100);
    CHECK(e.call(m, "GETPOSX").i == 200);
    // stored before the active rect and signal checks (0x10001bea)
    e.call(m, "SETACTIVERECT", {Value::ofInt(0), Value::ofInt(0), Value::ofInt(10), Value::ofInt(10)});
    e.call(m, "DISABLESIGNAL");
    in.onMouseMove(e.eng.canvas(), 300, 50);
    CHECK(e.call(m, "GETPOSX").i == 300);
    // MOUSE^DISABLE closes the window gate (CWindow+0x2a), listeners hear nothing
    e.call(m, "DISABLE");
    in.onMouseMove(e.eng.canvas(), 400, 60);
    CHECK(e.call(m, "GETPOSX").i == 300);
}

TEST_CASE("MOUSE^GETPOSY: getPosY 0x10006c17 -> CMC_Mouse::getPosY 0x10001d84 (+0x58)") {
    InputEnv e;
    auto& in = e.eng.input();
    in.mouseMoved(12, 34);
    auto* m = e.make<objects::Mouse>("M");
    Value v = e.call(m, "GETPOSY");
    CHECK(v.type == VType::Int);
    CHECK(v.i == 34);
    in.onMouseMove(e.eng.canvas(), 200, 100);
    CHECK(e.call(m, "GETPOSY").i == 100);
    CHECK(e.call(m, "GETPOSX").i == 200);
}

TEST_CASE("MOUSE^ISLBUTTONDOWN: isLButtonDown 0x10007441 is GetKeyState(VK_LBUTTON), not the object state") {
    InputEnv e;
    auto& in = e.eng.input();
    auto* m = e.make<objects::Mouse>("M");
    Value v = e.call(m, "ISLBUTTONDOWN");
    CHECK(v.type == VType::Bool);
    CHECK(!v.b);
    in.mouseButton(0, true);
    CHECK(e.call(m, "ISLBUTTONDOWN").b);
    e.call(m, "DISABLE");  // the object and window flags do not matter
    CHECK(e.call(m, "ISLBUTTONDOWN").b);
    in.mouseButton(1, true);  // right button
    in.mouseButton(0, false);
    CHECK(!e.call(m, "ISLBUTTONDOWN").b);
}

// ---- BUTTON, the rest of the runner -------------------------------------------

namespace {
// a button over 0,0..10,10 with three looks, enabled
struct ButtonEnv : InputEnv {
    objects::Image* std_ = image("STD");
    objects::Image* mv = image("MV");
    objects::Image* cl = image("CL");
    objects::Button* b = make<objects::Button>("B");
    ButtonEnv() {
        b->setActiveRect({0, 0, 10, 10});
        b->setStd(std_, true, false);
        b->setOnMove(mv, "");
        b->setOnClick(cl, "");
        call(b, "ENABLE");
    }
    void move(int x, int y) {
        eng.input().mouseMoved(x, y);
        flush();
    }
    void press(bool down) {
        eng.input().mouseButton(0, down);
        flush();
    }
};
}

TEST_CASE("BUTTON^SETRECT: setRect 0x10004ad9, one argument is a graphics object, else four numbers") {
    InputEnv e;
    auto* img = e.image("IMG");
    auto* b = e.make<objects::Button>("B");
    b->gfx = img;
    CHECK(e.call(b, "SETRECT", {Value::ofInt(1), Value::ofInt(2), Value::ofInt(30), Value::ofInt(40)}).isNull());
    CHECK(b->rect.x0 == 1);
    CHECK(b->rect.y0 == 2);
    CHECK(b->rect.x1 == 30);
    CHECK(b->rect.y1 == 40);
    CHECK(b->btnRect.x1 == 30);
    // CHotSpot::SetActiveRect 0x10004fcf drops the graphics object
    CHECK(b->gfx == nullptr);
    // a name: its bounding box (an empty image has none), an unknown name an empty rect
    script::runText("B^SETRECT(\"IMG\")", e.ctx);
    CHECK(b->rect.x1 == 0);
    script::runText("B^SETRECT(1,1,5,5)", e.ctx);
    script::runText("B^SETRECT(\"NOPE\")", e.ctx);
    CHECK(b->rect.x0 == 0);
    CHECK(b->rect.x1 == 0);
    CHECK(b->btnRect.y1 == 0);
    // two or three numbers read past the vector in the dll; the missing ones are 0 here
    script::runText("B^SETRECT(3,4)", e.ctx);
    CHECK(b->rect.x0 == 3);
    CHECK(b->rect.y0 == 4);
    CHECK(b->rect.x1 == 0);
}

TEST_CASE("BUTTON^ENABLE: enable 0x100030d5 -> CButton::Enable(true), standard look and hotspot on") {
    InputEnv e;
    auto* std_ = e.image("STD");
    auto* mv = e.image("MV");
    auto* b = e.make<objects::Button>("B");
    b->setActiveRect({0, 0, 10, 10});
    b->setStd(std_, true, false);
    b->setOnMove(mv, "");
    std_->visible = false;
    CHECK(!b->enabled);
    CHECK(e.call(b, "ENABLE").isNull());
    CHECK(b->btnEnabled);
    CHECK(b->enabled);
    CHECK(std_->visible);
    CHECK(!mv->visible);
    // a button under the cursor does not get the focus from ENABLE, only from the next move
    auto& in = e.eng.input();
    in.mouseMoved(5, 5);
    e.call(b, "DISABLE");
    e.flush();
    CHECK(!b->focused);
    e.call(b, "ENABLE");
    CHECK(!b->focused);
    in.mouseMoved(6, 5);
    e.flush();
    CHECK(b->focused);
}

TEST_CASE("BUTTON signal order: hover, click, release, leave (CHotSpotButton 0x1019bd54)") {
    ButtonEnv e;
    auto* m = e.make<objects::Mouse>("M");
    e.on(e.b, "ONFOCUSON", "F");
    e.on(e.b, "ONFOCUSOFF", "f");
    e.on(e.b, "ONCLICKED", "c");
    e.on(e.b, "ONRELEASED", "r");
    e.on(e.b, "ONACTION", "a");
    e.on(m, "ONMOVE", "m");
    e.on(m, "ONCLICK", "C");
    e.on(m, "ONRELEASE", "R");
    // focus on: the hover look replaces the standard one (+0x71 is 1), MOUSE still hears the move
    e.move(5, 5);
    CHECK(e.logged() == "Fm");
    CHECK(e.mv->visible);
    CHECK(!e.std_->visible);
    // a move inside: no new focus
    e.move(6, 5);
    CHECK(e.logged() == "Fmm");
    // press: ONCLICKED, then Force(true) shows the click look; MOUSE does not hear it
    e.press(true);
    CHECK(e.logged() == "Fmmc");
    CHECK(e.cl->visible);
    CHECK(e.b->pressed);
    // release: Force(false), ONRELEASED, ONACTION, then MOUSE's ONRELEASE
    e.press(false);
    CHECK(e.logged() == "FmmcraR");
    CHECK(!e.cl->visible);
    CHECK(e.mv->visible);
    CHECK(e.b->lastClickX == 6);
    // the release cleared the focus flag, so the next move inside focuses again
    e.move(7, 5);
    CHECK(e.logged() == "FmmcraRFm");
    // leave: the standard look comes back
    e.move(50, 50);
    CHECK(e.logged() == "FmmcraRFmfm");
    CHECK(!e.mv->visible);
    CHECK(e.std_->visible);
    // a click outside goes to MOUSE
    e.press(true);
    e.press(false);
    CHECK(e.logged() == "FmmcraRFmfmCR");
}

TEST_CASE("BUTTON signals of a disabled button and the right button") {
    ButtonEnv e;
    e.on(e.b, "ONFOCUSON", "F");
    e.on(e.b, "ONFOCUSOFF", "f");
    e.on(e.b, "ONCLICKED", "c");
    e.on(e.b, "ONRELEASED", "r");
    // disabled: findAt skips it, nothing at all
    e.call(e.b, "DISABLE");
    e.move(5, 5);
    e.press(true);
    e.press(false);
    CHECK(e.logged() == "");
    // focused, then disabled: leaving gives no ONFOCUSOFF (the focus off loop wants it enabled)
    e.call(e.b, "ENABLE");
    e.move(6, 6);
    CHECK(e.logged() == "F");
    e.call(e.b, "DISABLEBUTVISIBLE");
    e.move(50, 50);
    CHECK(e.logged() == "F");
    CHECK(e.b->focused);
    // the right button (CHotSpot::OnRButtonDown 0x10004147) only sets the focus flag: the
    // popup (CMC_Button::onControlPopup 0x10006b09) does nothing. leaving then gives a bare
    // ONFOCUSOFF with no ONFOCUSON before it
    e.call(e.b, "ENABLE");
    e.b->focused = false;
    auto& in = e.eng.input();
    in.onRButtonDown(5, 5);
    CHECK(e.b->focused);
    CHECK(e.logged() == "F");
    in.onMouseMove(e.eng.canvas(), 60, 60);
    CHECK(e.logged() == "Ff");
}

TEST_CASE("BUTTON active cursor: CHotSpot::OnMouseMove 0x10004598 begins it, focus off ends it") {
    ButtonEnv e;
    auto& in = e.eng.input();
    CHECK(in.cursorShape == engine::CursorMain);
    e.move(5, 5);
    CHECK(in.cursorShape == engine::CursorActive);
    e.move(50, 5);
    CHECK(in.cursorShape == engine::CursorMain);
    // CHotSpot+0x31 off: no cursor change
    e.b->cursorEnabled = false;
    e.move(5, 5);
    CHECK(in.cursorShape == engine::CursorMain);
    e.b->cursorEnabled = true;
    // MOUSE^LOCKACTIVECURSOR(TRUE) keeps the main one (CWindow::lockActiveCursor 0x1000768f)
    auto* m = e.make<objects::Mouse>("M");
    e.move(50, 5);
    script::runText("M^LOCKACTIVECURSOR(TRUE)", e.ctx);
    e.move(5, 5);
    CHECK(in.cursorShape == engine::CursorMain);
    script::runText("M^LOCKACTIVECURSOR(FALSE)", e.ctx);
    e.move(6, 5);
    CHECK(in.cursorShape == engine::CursorActive);
    (void)m;
}

TEST_CASE("BUTTON^ENABLEDRAGGING / DISABLEDRAGGING: +0xa5, the default unit drags the graphic") {
    ButtonEnv e;
    auto* m = e.make<objects::Mouse>("M");
    e.on(e.b, "ONFOCUSON", "F");
    e.on(e.b, "ONCLICKED", "c");
    e.on(e.b, "ONRELEASED", "r");
    e.on(e.b, "ONSTARTDRAGGING", "s");
    e.on(e.b, "ONDRAGGING", "d");
    e.on(e.b, "ONENDDRAGGING", "e");
    e.on(m, "ONMOVE", "m");
    e.on(m, "ONRELEASE", "R");
    CHECK(e.call(e.b, "ENABLEDRAGGING").isNull());
    CHECK(e.b->draggable);
    auto& cv = e.eng.canvas();
    auto& u = e.eng.input().unit();
    e.move(5, 5);
    CHECK(e.logged() == "Fm");
    // press: CButton::OnClick 0x100a3b20 disables the button, shows the standard graphic and
    // hands it to CUnit6::onStartDragging 0x10006474 (priority 10000, ONSTARTDRAGGING with the
    // scene's dragged name set), then ONCLICKED; Force(true) still shows the click look
    e.press(true);
    CHECK(e.logged() == "Fmsc");
    CHECK(u.dragging);
    CHECK(u.draggedName == "STD");
    CHECK(cv.priority(e.std_) == 10000);
    CHECK(!e.b->btnEnabled);
    CHECK(e.std_->visible);
    CHECK(e.cl->visible);
    // moves: MOUSE (100002) first, then the unit (100000) moves the graphic, ONDRAGGING
    e.move(8, 9);
    CHECK(e.logged() == "Fmscmd");
    CHECK(e.std_->x == 3);
    CHECK(e.std_->y == 4);
    // release: MOUSE's ONRELEASE, then the unit ends it: priority back, CButton::Enable(true),
    // ONENDDRAGGING and the name cleared. the button itself never sees the release
    e.press(false);
    CHECK(e.logged() == "FmscmdRe");
    CHECK(!u.dragging);
    CHECK(u.draggedName == "");
    CHECK(cv.priority(e.std_) == 0);
    CHECK(e.b->btnEnabled);
    CHECK(e.b->pressed);  // no Force(false) came
    CHECK(e.std_->x == 3);
    // DISABLEDRAGGING: a plain click again
    e.log->setRaw(Value::ofStr(""));
    CHECK(e.call(e.b, "DISABLEDRAGGING").isNull());
    CHECK(!e.b->draggable);
    e.move(5, 5);
    e.press(true);
    e.press(false);
    CHECK(e.logged().find('s') == std::string::npos);
    CHECK(e.logged().find("cr") != std::string::npos);
}

TEST_CASE("BUTTON dragging: other buttons refuse clicks while the unit drags") {
    ButtonEnv e;
    auto* other = e.make<objects::Button>("O");
    other->setActiveRect({20, 0, 30, 10});
    e.call(other, "ENABLE");
    e.on(other, "ONCLICKED", "o");
    e.on(other, "ONRELEASED", "O");
    e.call(e.b, "ENABLEDRAGGING");
    e.move(5, 5);
    e.press(true);
    auto& u = e.eng.input().unit();
    CHECK(u.dragging);
    // released over the other button: its OnLButtonUp 0x100a39a0 sees the drag and returns 0
    e.move(25, 5);
    e.press(false);
    CHECK(e.logged() == "");
    CHECK(!u.dragging);
}

TEST_CASE("BUTTON^ACCENT: accent 0x100033c3 -> CButton::Accent 0x10006b6d, the hit area becomes the graphic") {
    InputEnv e;
    auto* img = e.image("ACC");
    auto* b = e.make<objects::Button>("B");
    b->setActiveRect({0, 0, 10, 10});
    CHECK(e.call(b, "ACCENT", {Value::ofStr("ACC")}).isNull());
    CHECK(b->gfxAccent == img);
    CHECK(b->gfxDrag == img);
    CHECK(b->gfx == img);
    CHECK(b->rect.x1 == 0);  // CHotSpot::Set 0x10004070 empties the rect
    CHECK(b->btnRect.x1 == 10);
    CHECK(!b->ignoreAlpha);  // second argument defaults to FALSE
    script::runText("B^ACCENT(\"ACC\",TRUE)", e.ctx);
    CHECK(b->ignoreAlpha);
    // an unknown name leaves no hit area at all
    script::runText("B^ACCENT(\"NOPE\")", e.ctx);
    CHECK(b->gfx == nullptr);
    CHECK(b->gfxAccent == nullptr);
}

TEST_CASE("BUTTON^SETONMOVE / SETONCLICK: 0x1000533f / 0x1000479b, put on the canvas hidden") {
    InputEnv e;
    auto* mv = e.image("MV");
    auto* cl = e.image("CL");
    auto* b = e.make<objects::Button>("B");
    auto& cv = e.eng.canvas();
    CHECK(e.call(b, "SETONMOVE", {Value::ofStr("MV")}).isNull());
    CHECK(b->gfxOnMove == mv);
    CHECK(cv.contains(mv));
    CHECK(!mv->visible);
    CHECK(e.call(b, "SETONCLICK", {Value::ofStr("CL")}).isNull());
    CHECK(b->gfxOnClick == cl);
    CHECK(cv.contains(cl));
    CHECK(!cl->visible);
    // an unknown name keeps the old graphic (CButton::SetOnMove 0x10003eef only takes non null)
    script::runText("B^SETONMOVE(\"NOPE\")", e.ctx);
    CHECK(b->gfxOnMove == mv);
    script::runText("B^SETONCLICK(\"NOPE\")", e.ctx);
    CHECK(b->gfxOnClick == cl);
}

TEST_CASE("BUTTON^SETPRIORITY / GETPRIORITY: CHotSpot +0x38, or the graphic's canvas priority") {
    InputEnv e;
    auto* img = e.image("IMG");
    auto* b = e.make<objects::Button>("B");
    b->setActiveRect({0, 0, 10, 10});
    CHECK(e.call(b, "SETPRIORITY", {Value::ofInt(7)}).isNull());
    Value v = e.call(b, "GETPRIORITY");
    CHECK(v.type == VType::Int);
    CHECK(v.i == 7);
    // bound to a graphics object (getPriority 0x100019dd): the canvas priority wins
    e.eng.canvas().put(img, 33);
    script::runText("B^ACCENT(\"IMG\")", e.ctx);
    CHECK(e.call(b, "GETPRIORITY").i == 33);
    script::runText("B^SETPRIORITY(9)", e.ctx);
    CHECK(e.call(b, "GETPRIORITY").i == 33);
    CHECK(b->prio == 9);
}

TEST_CASE("BUTTON^GETSTD / GETONMOVE / GETONCLICK: getGraphicsObjectName, UNKNOWN when unset") {
    InputEnv e;
    e.image("S1");
    e.image("M1");
    e.image("C1");
    auto* b = e.make<objects::Button>("B");
    Value v = e.call(b, "GETSTD");
    CHECK(v.type == VType::Str);
    CHECK(v.s == "UNKNOWN");
    CHECK(e.call(b, "GETONMOVE").s == "UNKNOWN");
    CHECK(e.call(b, "GETONCLICK").s == "UNKNOWN");
    script::runText("B^SETSTD(\"S1\")", e.ctx);
    script::runText("B^SETONMOVE(\"M1\")", e.ctx);
    script::runText("B^SETONCLICK(\"C1\")", e.ctx);
    CHECK(e.call(b, "GETSTD").s == "S1");
    CHECK(e.call(b, "GETONMOVE").s == "M1");
    CHECK(e.call(b, "GETONCLICK").s == "C1");
}

TEST_CASE("BUTTON^SYN: CButton::SYN 0x100053a8, +0xa6 = TestHit at the CDXMouse point +0x10 / +0x14") {
    ButtonEnv e;
    auto& in = e.eng.input();
    in.mouseMoved(50, 50);
    e.flush();
    CHECK(e.call(e.b, "SYN").isNull());
    CHECK(!e.b->synHit);
    // the cursor alone does not move the point, the tick's new move entry does
    in.mouseMoved(5, 5);
    e.call(e.b, "SYN");
    CHECK(!e.b->synHit);
    in.tick();
    e.call(e.b, "SYN");
    CHECK(e.b->synHit);
    // a later move of the same pass only moves the queued entry
    in.mouseMoved(50, 50);
    in.tick();
    e.call(e.b, "SYN");
    CHECK(e.b->synHit);
    in.mouseMoved(5, 5);
    e.flush();
    // focus off sets it, focus on clears it
    in.mouseMoved(50, 50);
    e.call(e.b, "SYN");
    e.flush();
    CHECK(e.b->synHit);
    in.mouseMoved(6, 5);
    e.flush();
    CHECK(!e.b->synHit);
}

TEST_CASE("BUTTON sounds: SetOnMove / SetOnClick sounds, the click one plays from OnClick and Force") {
    ButtonEnv e;
    auto snd = std::make_unique<objects::Sound>(&e.scene, nullptr);
    snd->setName("SND");
    auto* s = static_cast<objects::Sound*>(e.scene.adopt(std::move(snd)));
    auto pcm = std::make_shared<audio::Pcm>();
    pcm->samples.assign(22050, 0);
    s->player()->setData(pcm);
    e.on(s, "ONSTARTED", "S");
    e.b->setOnMove(nullptr, "SND");
    e.b->setOnClick(nullptr, "SND");
    CHECK(e.b->gfxOnMove == e.mv);  // a null graphic keeps the old one
    // the move sound plays once per focus (CHotSpotButton+0x48)
    e.move(5, 5);
    CHECK(e.logged() == "S");
    e.move(6, 5);
    CHECK(e.logged() == "S");
    // the click sound: CButton::OnClick 0x100a3b20 and Force(true) 0x1000240f both play it
    e.press(true);
    CHECK(e.logged() == "SSS");
    e.press(false);
    // leaving stops a move sound still playing
    e.move(7, 5);
    CHECK(s->player()->isPlaying());
    e.move(50, 50);
    CHECK(!s->player()->isPlaying());
    // LockSound (+0x6e) silences both
    e.log->setRaw(Value::ofStr(""));
    e.b->soundLocked = true;
    e.move(5, 5);
    e.press(true);
    e.press(false);
    CHECK(e.logged() == "");
}

TEST_CASE("BUTTON from the cnv: createButton 0x10001276") {
    InputEnv e;
    auto* std_ = e.image("STD");
    auto* mv = e.image("MV");
    auto* drag = e.image("DRG");
    auto* acc = e.image("ACC");
    auto snd = std::make_unique<objects::Sound>(&e.scene, nullptr);
    snd->setName("SND");
    e.scene.adopt(std::move(snd));
    script::CnvElement el;
    el.name = "B";
    el.props = {{"TYPE", "BUTTON"},    {"GFXSTANDARD", "STD"}, {"GFXONMOVE", "MV"}, {"SNDONMOVE", "SND"},
                {"SNDONCLICK", "XX"},  {"DRAGGABLE", "TRUE"},  {"DRAG", "DRG"},     {"ENABLE", "TRUE"},
                {"ACCENT", "ACC"},     {"PRIORITY", "4"}};
    auto bo = std::make_unique<objects::Button>(&e.scene, &el);
    auto* b = static_cast<objects::Button*>(e.scene.adopt(std::move(bo)));
    CHECK(b->gfxStd == std_);
    CHECK(b->gfxOnMove == mv);
    CHECK(!mv->visible);
    // SNDONMOVE is the move and the click sound, SNDONCLICK is never read
    CHECK(b->sndOnMove == "SND");
    CHECK(b->sndOnClick == "SND");
    CHECK(b->draggable);
    // without RECT CButton::Set makes the standard graphic the dragged one, over DRAG; then
    // ACCENT takes both and the hit area
    CHECK(b->gfxDrag == acc);
    CHECK(b->gfx == acc);
    CHECK(b->btnEnabled);
    CHECK(b->hideStdOnMove);
    CHECK(b->prio == 4);
    CHECK(b->unitBound);
    (void)drag;
}

// ---- signal flags (CMC_Object+0x34) ---------------------------------------------

TEST_CASE("KEYBOARD signal flag: kept after REMOVEBEHAVIOUR, gone with REMOVEALLBEHAVIOURS") {
    InputEnv e;
    auto* k = e.make<objects::Keyboard>("K");
    auto& in = e.eng.input();
    auto b = std::make_unique<objects::Behaviour>(&e.scene, "BD", "{LOG^SET([LOG+\"d\"]);}");
    b->init();
    e.scene.adopt(std::move(b));
    script::runText("K^ADDBEHAVIOUR(\"ONKEYDOWN\",\"BD\")", e.ctx);
    script::runText("K^REMOVEBEHAVIOUR(\"ONKEYDOWN\")", e.ctx);
    // removeBehaviour 0x10003e77 leaves the flag: the latest key is still stored
    in.key(0x1e, true);
    e.flush();
    CHECK(e.logged() == "");
    CHECK(e.call(k, "GETLATESTKEY").s == "A");
    // so does removeBehaviourForce 0x10006082
    script::runText("K^ADDBEHAVIOUR(\"ONKEYDOWN\",\"BD\")", e.ctx);
    script::runText("K^REMOVEBEHAVIOURFORCE(\"ONKEYDOWN\")", e.ctx);
    in.key(0x30, true);
    e.flush();
    CHECK(e.call(k, "GETLATESTKEY").s == "B");
    // removeAllBehaviours 0x10002cd9 clears the flags and frees the names, so a behaviour
    // added afterwards gets no flag and never runs
    script::runText("K^REMOVEALLBEHAVIOURS()", e.ctx);
    script::runText("K^ADDBEHAVIOUR(\"ONKEYDOWN\",\"BD\")", e.ctx);
    in.key(0x2e, true);
    e.flush();
    CHECK(e.logged() == "");
    CHECK(e.call(k, "GETLATESTKEY").s == "B");
}

TEST_CASE("MOUSE / KEYBOARD^ADDBEHAVIOUR: +0x26 is 0, handlers pile up; OVERIDESIGNALS(TRUE) replaces") {
    InputEnv e;
    auto* m = e.make<objects::Mouse>("M");
    auto* bt = e.make<objects::Button>("BT");
    for (const char* n : {"B1", "B2"}) {
        auto b = std::make_unique<objects::Behaviour>(&e.scene, n, std::string("{LOG^SET([LOG+\"") + n + "\"]);}");
        b->init();
        e.scene.adopt(std::move(b));
    }
    CHECK(!m->replaceHandlers);
    CHECK(bt->replaceHandlers);
    script::runText("M^ADDBEHAVIOUR(\"ONCLICK\",\"B1\")", e.ctx);
    script::runText("M^ADDBEHAVIOUR(\"ONCLICK\",\"B2\")", e.ctx);
    e.eng.input().onLButtonDown(e.eng.canvas(), 1, 1);
    CHECK(e.logged() == "B1B2");
    script::runText("M^OVERIDESIGNALS(TRUE)", e.ctx);
    CHECK(m->replaceHandlers);
    script::runText("M^ADDBEHAVIOUR(\"ONCLICK\",\"B1\")", e.ctx);
    e.eng.input().onLButtonDown(e.eng.canvas(), 1, 1);
    CHECK(e.logged() == "B1B2B1");
}

// ---- KEYBOARD, the rest -------------------------------------------------------

TEST_CASE("KEYBOARD^ENABLE: CMC_Keyboard::enable 0x10004ae8 sets +0x5d, the signals come back") {
    InputEnv e;
    auto* k = e.make<objects::Keyboard>("K");
    e.on(k, "ONKEYDOWN", "d");
    e.call(k, "DISABLE");
    auto& in = e.eng.input();
    in.key(0x1e, true);
    e.flush();
    CHECK(e.logged() == "");
    CHECK(e.call(k, "ENABLE").isNull());
    CHECK(k->enabled);
    in.key(0x30, true);
    e.flush();
    CHECK(e.logged() == "d");
}

TEST_CASE("KEYBOARD^SETAUTOREPEAT without an argument: the dll reads past the vector, FALSE here") {
    InputEnv e;
    auto* k = e.make<objects::Keyboard>("K");
    e.eng.input().autoRepeat = true;
    CHECK(e.call(k, "SETAUTOREPEAT").isNull());
    CHECK(!e.eng.input().autoRepeat);
}

TEST_CASE("KEYBOARD^GETLATESTKEYS: getLatestKeys 0x10004593 drains +0x60, which nothing fills") {
    InputEnv e;
    auto* k = e.make<objects::Keyboard>("K");
    e.on(k, "ONKEYDOWN", "d");
    e.eng.input().key(0x1e, true);
    e.flush();
    CHECK(k->latestKey == "A");
    CHECK(e.call(k, "GETLATESTKEYS", {Value::ofStr("ARR")}).isNull());
    CHECK(e.call(k, "GETLATESTKEYS", {Value::ofStr("ARR"), Value::ofBool(true)}).isNull());
}

TEST_CASE("KEYBOARD ONCHAR: CKeyboard::flushSignals 0x10007aef -> getChar 0x100055ce -> CMC_Keyboard::onChar") {
    InputEnv e;
    auto* k = e.make<objects::Keyboard>("K");
    auto& in = e.eng.input();
    // no ONCHAR behaviour: nothing, not even the latest key
    in.key(0x1e, true);
    e.flush();
    CHECK(k->latestKey == "");
    e.on(k, "ONCHAR", "c");
    e.on(k, "ONCHAR^x", "X");
    in.key(0x1e, false);
    in.key(0x30, true);  // b
    e.flush();
    CHECK(e.logged() == "c");
    CHECK(k->latestKey == "b");
    CHECK(k->latestChar == 'b');
    // the ^ variant first
    in.key(0x2d, true);  // x
    e.flush();
    CHECK(e.logged() == "cX");
    // order in a flush: key down, key up, then the characters
    e.on(k, "ONKEYDOWN", "d");
    e.on(k, "ONKEYUP", "u");
    in.key(0x30, false);
    in.key(0x2e, true);  // c
    e.flush();
    CHECK(e.logged() == "cXduc");
    CHECK(k->latestKey == "c");
    // the table: shift for capitals and <>?!, alt for the polish letters (CKeyboardLocal_polish)
    CHECK(engine::keyChar(0x1e, false, false, 0) == 'a');
    CHECK(engine::keyChar(0x1e, true, false, 0) == 'A');
    CHECK(engine::keyChar(0x1e, false, true, 0) == 0xb9);
    CHECK(engine::keyChar(0x1e, true, true, 0) == 0xa5);
    CHECK(engine::keyChar(0x2c, false, true, 0) == 0xbf);  // z
    CHECK(engine::keyChar(0x02, false, false, 0) == '1');
    CHECK(engine::keyChar(0x02, true, false, 0) == '!');
    CHECK(engine::keyChar(0x03, true, false, 0) == '2');
    CHECK(engine::keyChar(0x33, true, false, 0) == '<');
    CHECK(engine::keyChar(0x35, true, false, 0) == '?');
    CHECK(engine::keyChar(0x4e, false, false, 0) == '+');
    CHECK(engine::keyChar((int)0x8100044eu, false, false, 0) == '+');  // 0x100d520a
    CHECK(engine::keyChar(0x00, false, false, 0) == -1);
    CHECK(engine::keyChar(0x47, false, false, 0) == '7');
    CHECK(engine::keyChar(0x1a, false, false, 0) == '(');
    CHECK(engine::keyChar(0x39, false, false, 0) == ' ');
    CHECK(engine::keyChar(0x01, false, false, 0) == -1);   // ESC
    CHECK(engine::keyChar(0x1c, false, false, 0) == -1);   // ENTER
    // czech / hungarian swap y and z and only let letters through
    CHECK(engine::keyChar(0x15, false, false, 2) == 'z');
    CHECK(engine::keyChar(0x2c, true, false, 6) == 'Y');
    CHECK(!engine::keyCharAccepted('1', 2));
    CHECK(engine::keyCharAccepted('1', 0));
    // initLanguage 0x100d5fb0 reads the exe's CLanguageOSVer, the one the application keeps
    {
        engine::Application app(e.eng, nullptr, "APP");
        CHECK(in.language == app.language);
        script::Ctx actx;
        actx.cont = &app;
        script::Args a{Value::ofStr("0405")};
        int before = in.language;
        app.call(actx, "SETLANGUAGE", a);
        CHECK(in.language == before);  // no initLanguage again
    }
    // with auto repeat a held key types again on every flush
    e.log->setRaw(Value::ofStr(""));
    in.autoRepeat = true;
    in.key(0x2e, false);
    e.flush();
    in.key(0x30, true);
    e.flush();
    e.flush();
    CHECK(e.logged() == "udcdc");
}

// ---- MOUSE, the rest ----------------------------------------------------------

TEST_CASE("MOUSE^SHOW: CMC_Mouse::show 0x100037dd, only after this object's HIDE") {
    InputEnv e;
    auto& in = e.eng.input();
    auto* m = e.make<objects::Mouse>("M");
    CHECK(e.call(m, "SHOW").isNull());  // +0x64 starts 1: nothing
    CHECK(in.cursorCount == 0);
    e.call(m, "HIDE");
    CHECK(!in.cursorVisible);
    e.call(m, "SHOW");
    CHECK(in.cursorVisible);
    CHECK(m->shown);
}

TEST_CASE("MOUSE^ENABLE / DISABLE: 0x1000286a / 0x10002a59, +0x4c, CWindow+0x2a and the wait cursor") {
    InputEnv e;
    auto& in = e.eng.input();
    auto* m = e.make<objects::Mouse>("M");
    e.on(m, "ONCLICK", "c");
    CHECK(e.call(m, "DISABLE").isNull());
    CHECK(!m->enabled);
    CHECK(!in.mouseEnabled);
    CHECK(in.cursorShape == engine::CursorWait);  // BeginWaitCursor 0x10002077
    in.mouseButton(0, true);
    e.flush();
    CHECK(e.logged() == "");
    CHECK(e.call(m, "ENABLE").isNull());
    CHECK(m->enabled);
    CHECK(in.mouseEnabled);
    CHECK(in.cursorShape == engine::CursorMain);  // EndWaitCursor 0x10006bf4
    in.mouseButton(0, false);
    in.mouseButton(0, true);
    e.flush();
    CHECK(e.logged() == "c");
}

TEST_CASE("MOUSE^GETLASTCLICKPOSX / Y: 0x10001c03 / 0x10005362, +0x5c / +0x60, left presses only") {
    InputEnv e;
    auto& in = e.eng.input();
    auto* m = e.make<objects::Mouse>("M");
    Value v = e.call(m, "GETLASTCLICKPOSX");
    CHECK(v.type == VType::Int);
    CHECK(v.i == 0);
    in.mouseMoved(30, 40);
    in.mouseButton(0, true);
    e.flush();
    CHECK(e.call(m, "GETLASTCLICKPOSX").i == 30);
    CHECK(e.call(m, "GETLASTCLICKPOSY").i == 40);
    // stored before the signal checks, even with signals off
    e.call(m, "DISABLESIGNAL");
    in.mouseButton(0, false);
    in.mouseMoved(31, 41);
    in.mouseButton(0, true);
    e.flush();
    CHECK(e.call(m, "GETLASTCLICKPOSX").i == 31);
    // the right button does not set it
    in.mouseMoved(70, 80);
    in.mouseButton(1, true);
    e.flush();
    CHECK(e.call(m, "GETLASTCLICKPOSY").i == 41);
    CHECK(m->lastButton == 2);
}

TEST_CASE("MOUSE^SET: set 0x10006767 -> CMC_Mouse::set 0x10001aff, ARROW / WAIT / ACTIVE") {
    InputEnv e;
    auto& in = e.eng.input();
    auto* m = e.make<objects::Mouse>("M");
    CHECK(e.call(m, "SET", {Value::ofStr("WAIT")}).isNull());
    CHECK(in.cursorShape == engine::CursorWait);
    e.call(m, "SET", {Value::ofStr("ACTIVE")});
    CHECK(in.cursorShape == engine::CursorActive);
    e.call(m, "SET", {Value::ofStr("ARROW")});
    CHECK(in.cursorShape == engine::CursorMain);
    // CXString::equals 0x10002473 is case sensitive
    e.call(m, "SET", {Value::ofStr("wait")});
    CHECK(in.cursorShape == engine::CursorMain);
    // the active one is held back by lockActiveCursor, all by LockCursor
    in.lockActiveCursor(true);
    e.call(m, "SET", {Value::ofStr("ACTIVE")});
    CHECK(in.cursorShape == engine::CursorMain);
    e.call(m, "SET", {Value::ofStr("WAIT")});
    CHECK(in.cursorShape == engine::CursorWait);
    in.cursorLocked = true;
    e.call(m, "SET", {Value::ofStr("ARROW")});
    CHECK(in.cursorShape == engine::CursorWait);
}

TEST_CASE("MOUSE^SETPOSITION / MOVE: 0x10006bf9 / 0x100056e6, +0x54/+0x58 then SetCursorPos") {
    // the dll's way (BLOOMOO_STRICT=1); by default a warp with no move after it tells one (an intended exception,
    // test_ric_core.cpp "a warp with no move after it")
    struct Strict {
        bool was = objects::strictMode();
        Strict() { objects::strictMode() = true; }
        ~Strict() { objects::strictMode() = was; }
    } strict;
    InputEnv e;
    auto& in = e.eng.input();
    auto* m = e.make<objects::Mouse>("M");
    e.on(m, "ONMOVE", "m");
    CHECK(e.call(m, "SETPOSITION", {Value::ofInt(100), Value::ofInt(120)}).isNull());
    CHECK(e.call(m, "GETPOSX").i == 100);
    CHECK(e.call(m, "GETPOSY").i == 120);
    // only SetCursorPos (setPosition 0x100060d7): directinput gets no data from it, so no move
    // reaches the scripts and CDXMouse keeps its position (the traced original under wine
    // shows no ONMOVE after CUTSCENKI's MOUSE^SETPOSITION(50,550))
    int warped = -1;
    in.warpCursor = [&](int x, int) { warped = x; };
    CHECK(e.call(m, "SETPOSITION", {Value::ofInt(100), Value::ofInt(120)}).isNull());
    CHECK(warped == 100);
    CHECK(in.mouseX() == 0);
    e.flush();
    CHECK(e.logged() == "");
    CHECK(e.call(m, "MOVE", {Value::ofInt(5), Value::ofInt(-20)}).isNull());
    CHECK(e.call(m, "GETPOSX").i == 105);
    CHECK(e.call(m, "GETPOSY").i == 100);
    CHECK(warped == 105);
    CHECK(in.mouseY() == 0);
    // by default the warp's point is told as a move at the next poll
    objects::strictMode() = false;
    in.passBegins();
    CHECK(e.call(m, "SETPOSITION", {Value::ofInt(300), Value::ofInt(200)}).isNull());
    CHECK(in.mouseX() == 300);
    CHECK(in.mouseY() == 200);
    e.flush();
    CHECK(e.logged() == "m");
}

TEST_CASE("MOUSE^CLICK / MOUSERELEASE: click 0x10006028 / mouse_release 0x100021c6 call the window now") {
    ButtonEnv e;
    auto* m = e.make<objects::Mouse>("M");
    e.on(e.b, "ONCLICKED", "c");
    e.on(e.b, "ONRELEASED", "r");
    e.on(m, "ONCLICK", "C");
    e.on(m, "ONCLICK^RIGHT", "Q");
    e.on(m, "ONRELEASE^MIDDLE", "W");
    // on the button: CWindow::OnLButtonDown 0x10001d98 right away, no poll needed
    CHECK(e.call(m, "CLICK", {Value::ofInt(5), Value::ofInt(5)}).isNull());
    CHECK(e.logged() == "c");
    CHECK(e.call(m, "MOUSERELEASE", {Value::ofInt(5), Value::ofInt(5)}).isNull());
    CHECK(e.logged() == "cr");
    // the real cursor and the button state do not change
    CHECK(e.eng.input().mouseX() == 0);
    CHECK(!e.eng.input().buttonDown(0));
    // elsewhere, other buttons by name (case sensitive, unknown does nothing)
    script::runText("M^CLICK(50,50)", e.ctx);
    script::runText("M^CLICK(50,50,\"RIGHT\")", e.ctx);
    script::runText("M^MOUSERELEASE(50,50,\"MIDDLE\")", e.ctx);
    script::runText("M^CLICK(50,50,\"left\")", e.ctx);
    CHECK(e.logged() == "crCQW");
    CHECK(e.call(m, "GETLASTCLICKPOSX").i == 50);
}

TEST_CASE("MOUSE^ENABLESIGNAL / DISABLESIGNAL: +0x4d gates click and release, not ONMOVE") {
    InputEnv e;
    auto& in = e.eng.input();
    auto* m = e.make<objects::Mouse>("M");
    e.on(m, "ONMOVE", "m");
    e.on(m, "ONCLICK", "c");
    e.on(m, "ONRELEASE", "r");
    CHECK(e.call(m, "DISABLESIGNAL").isNull());
    CHECK(!m->signals);
    // CMC_Mouse::onMouseMove 0x10001bea looks at +0x4c only
    in.mouseMoved(3, 3);
    in.mouseButton(0, true);
    in.mouseButton(0, false);
    e.flush();
    CHECK(e.logged() == "m");
    CHECK(e.call(m, "ENABLESIGNAL").isNull());
    in.mouseMoved(4, 4);
    in.mouseButton(0, true);
    in.mouseButton(0, false);
    e.flush();
    CHECK(e.logged() == "mmcr");
}

TEST_CASE("MOUSE^SETCLIPRECT: setClipRect 0x10001b45 -> ClipCursor, all zero resets") {
    InputEnv e;
    auto& in = e.eng.input();
    auto* m = e.make<objects::Mouse>("M");
    in.mouseMoved(300, 300);
    e.flush();
    CHECK(e.call(m, "SETCLIPRECT", {Value::ofInt(10), Value::ofInt(20), Value::ofInt(110), Value::ofInt(220)}).isNull());
    CHECK(in.clipOn);
    // pulled inside right away, and kept there
    CHECK(in.mouseX() == 109);
    CHECK(in.mouseY() == 219);
    e.flush();
    CHECK(e.call(m, "GETPOSX").i == 109);
    in.mouseMoved(0, 50);
    CHECK(in.mouseX() == 10);
    CHECK(in.mouseY() == 50);
    script::runText("M^SETCLIPRECT(0,0,0,0)", e.ctx);
    CHECK(!in.clipOn);
    in.mouseMoved(0, 0);
    CHECK(in.mouseX() == 0);
}

TEST_CASE("MOUSE^LOCKACTIVECURSOR: 0x10007108 -> CWindow::lockActiveCursor 0x1000768f") {
    InputEnv e;
    auto& in = e.eng.input();
    auto* m = e.make<objects::Mouse>("M");
    in.beginWaitCursor();
    CHECK(e.call(m, "LOCKACTIVECURSOR", {Value::ofBool(true)}).isNull());
    CHECK(in.activeCursorLocked);
    CHECK(in.cursorShape == engine::CursorMain);  // EndWaitCursor first
    in.beginActiveCursor();
    CHECK(in.cursorShape == engine::CursorMain);
    e.call(m, "LOCKACTIVECURSOR", {Value::ofBool(false)});
    in.beginActiveCursor();
    CHECK(in.cursorShape == engine::CursorActive);
}

TEST_CASE("MOUSE^ISRBUTTONDOWN: isRButtonDown 0x10002cb1 is GetKeyState(VK_RBUTTON)") {
    InputEnv e;
    auto& in = e.eng.input();
    auto* m = e.make<objects::Mouse>("M");
    Value v = e.call(m, "ISRBUTTONDOWN");
    CHECK(v.type == VType::Bool);
    CHECK(!v.b);
    in.mouseButton(1, true);
    CHECK(e.call(m, "ISRBUTTONDOWN").b);
    e.call(m, "DISABLE");
    CHECK(e.call(m, "ISRBUTTONDOWN").b);
    in.mouseButton(1, false);
    CHECK(!e.call(m, "ISRBUTTONDOWN").b);
}

TEST_CASE("MOUSE^SETACTIVERECT: 0x10005ff1, counts unless x1 == x0 or y1 == y0, then IsInRect") {
    InputEnv e;
    auto& in = e.eng.input();
    auto* m = e.make<objects::Mouse>("M");
    e.on(m, "ONMOVE", "m");
    e.on(m, "ONCLICK", "c");
    CHECK(e.call(m, "SETACTIVERECT", {Value::ofInt(0), Value::ofInt(0), Value::ofInt(10), Value::ofInt(10)}).isNull());
    in.onMouseMove(e.eng.canvas(), 5, 5);
    in.onMouseMove(e.eng.canvas(), 10, 5);  // right edge excluded
    in.onLButtonDown(e.eng.canvas(), 20, 20);
    CHECK(e.logged() == "m");
    CHECK(e.call(m, "GETPOSX").i == 10);  // the position is stored anyway
    // an inverted rect is still a rect: nothing is inside
    script::runText("M^SETACTIVERECT(10,10,0,0)", e.ctx);
    in.onMouseMove(e.eng.canvas(), 5, 5);
    CHECK(e.logged() == "m");
    // a zero width one is the whole window
    script::runText("M^SETACTIVERECT(5,0,5,10)", e.ctx);
    in.onMouseMove(e.eng.canvas(), 500, 500);
    CHECK(e.logged() == "mm");
}

TEST_CASE("mouse listeners: CSortedVector by priority, the unit (100000) below MOUSE (100002)") {
    engine::ManualClock clk;
    engine::Input in(clk);
    in.unitInitialize();
    gfx::Canvas cv;
    std::string log;
    struct L : engine::MouseListener {
        std::string* log;
        std::string tag;
        bool stop = false;
        bool onMouseMove(int, int) override { return *log += tag, stop; }
    };
    L a, b, c;
    a.log = b.log = c.log = &log;
    a.tag = "a";
    b.tag = "b";
    c.tag = "c";
    in.addMouseListener(&a, 5);
    in.addMouseListener(&b, 200000);
    in.addMouseListener(&c, 5);  // after the equal one, so heard before it
    in.addMouseListener(&c, 7);  // already in: ignored
    in.onMouseMove(cv, 1, 1);
    CHECK(log == "bca");
    // a dragging unit swallows the move for everything below it
    log.clear();
    in.unit().dragging = true;
    in.onMouseMove(cv, 1, 1);
    CHECK(log == "b");
    in.unit().dragging = false;
}

TEST_CASE("seedMouse: the position only, no event comes of it") {
    engine::ManualClock clock;
    engine::Input in(clock);
    in.seedMouse(400, 411);
    CHECK(in.mouseX() == 400);
    CHECK(in.mouseY() == 411);
    gfx::Canvas canvas;
    in.flush(canvas);
    CHECK(in.mouseX() == 400);
    // the one script warp that follows is kept back, once
    CHECK(in.seedWaiting());
    CHECK(in.takeSeed());
    CHECK_FALSE(in.seedWaiting());
    CHECK_FALSE(in.takeSeed());
}

// ---- CDXMouse::tick 0x100d42b0: the point a button entry takes ------------------

TEST_CASE("CDXMouse::tick: a press takes +0x10 / +0x14, written only by the move that queues the entry") {
    InputEnv e;
    auto& in = e.eng.input();
    auto* m = e.make<objects::Mouse>("M");
    e.on(m, "ONMOVE", "m");
    e.on(m, "ONCLICK^LEFT", "c");
    e.on(m, "ONRELEASE^LEFT", "r");
    auto pass = [&] {
        in.tick();
        e.flush();
    };
    // nothing moved yet: the ctor's 0, 0
    in.mouseButton(0, true);
    pass();
    CHECK(e.call(m, "GETLASTCLICKPOSX").i == 0);
    CHECK(e.call(m, "GETLASTCLICKPOSY").i == 0);
    in.mouseButton(0, false);
    pass();
    // a move, a press and more moves in one pass: one move entry, the press after it at the
    // cursor of the tick (where the last move left it), not where it was pressed
    e.log->setRaw(Value::ofStr(""));
    in.mouseMoved(20, 20);
    in.mouseButton(0, true);
    in.mouseMoved(25, 25);
    in.mouseMoved(30, 31);
    pass();
    CHECK(e.logged() == "mc");
    CHECK(e.call(m, "GETPOSX").i == 30);
    CHECK(e.call(m, "GETLASTCLICKPOSX").i == 30);
    CHECK(e.call(m, "GETLASTCLICKPOSY").i == 31);
    CHECK(in.dxPointX() == 30);
    // a release first, then a move and a press: the release is queued before the move entry
    // and keeps the point of the last pass that queued a move; the press after the move takes
    // the new one
    e.log->setRaw(Value::ofStr(""));
    in.mouseButton(0, false);
    in.mouseMoved(70, 80);
    in.mouseButton(0, true);
    pass();
    CHECK(e.logged() == "rmc");
    CHECK(e.call(m, "GETPOSX").i == 70);
    CHECK(e.call(m, "GETLASTCLICKPOSX").i == 70);
    // a press with no move in its pass: the point of the last pass with a move
    in.mouseButton(0, false);
    pass();
    in.mouseButton(0, true);
    pass();
    CHECK(e.call(m, "GETLASTCLICKPOSX").i == 70);
    CHECK(e.call(m, "GETLASTCLICKPOSY").i == 80);
    in.mouseButton(0, false);
    pass();
    // a tap (a move, then the press, same pass): the tap's point
    in.mouseMoved(5, 6);
    in.mouseButton(0, true);
    pass();
    CHECK(e.call(m, "GETLASTCLICKPOSX").i == 5);
    CHECK(e.call(m, "GETLASTCLICKPOSY").i == 6);
}

TEST_CASE("CDXMouse::tick: the press of a pass with moves before and after it is at the tick's cursor") {
    ButtonEnv e;
    e.on(e.b, "ONCLICKED", "c");
    auto& in = e.eng.input();
    // the cursor over the button, a pass
    in.mouseMoved(5, 5);
    in.tick();
    e.flush();
    CHECK(e.b->focused);
    // pressed, then moved off within the pass: the press entry comes first, at 5, 5, so the
    // button is clicked; the move entry after it takes the focus off
    in.mouseButton(0, true);
    in.mouseMoved(50, 50);
    in.tick();
    e.flush();
    CHECK(e.logged() == "c");
    CHECK(!e.b->focused);
    in.mouseButton(0, false);
    in.tick();
    e.flush();
    // moved onto the button, pressed there and moved off, one pass: the move entry and the press
    // both at the tick's cursor 60, 60, off the button: no click
    e.log->setRaw(Value::ofStr(""));
    in.mouseMoved(5, 5);
    in.mouseButton(0, true);
    in.mouseMoved(60, 60);
    in.tick();
    e.flush();
    CHECK(e.logged() == "");
    CHECK(!e.b->focused);
}

TEST_CASE("CWindow::Tick 0x101010d0: the CKeyboard poller (made first by CWindow's init) flushes before the CDXMouse") {
    InputEnv e;
    auto& in = e.eng.input();
    auto* k = e.make<objects::Keyboard>("K");
    auto* m = e.make<objects::Mouse>("M");
    e.on(k, "ONKEYDOWN", "k");
    e.on(k, "ONKEYUP", "u");
    e.on(m, "ONMOVE", "m");
    e.on(m, "ONCLICK^LEFT", "c");
    // the mouse events come first in the pass, the key ones are still heard first
    in.mouseMoved(3, 4);
    in.mouseButton(0, true);
    in.key(0x1e, true);
    in.tick();
    e.flush();
    CHECK(e.logged() == "kmc");
    // a key flush held back by its 10 ms gate leaves the mouse alone
    e.log->setRaw(Value::ofStr(""));
    in.key(0x1e, false);
    in.mouseButton(0, false);
    in.mouseMoved(5, 5);
    in.tick();
    in.flush(e.eng.canvas());  // the same ms as the last key flush
    CHECK(e.logged() == "m");
    e.flush();
    CHECK(e.logged() == "mu");
}

TEST_CASE("CUnit6 done 0x10028000 / initialize 0x10027de0: +0x80, +0x58 and the unit's mouse listener") {
    ButtonEnv e;
    e.on(e.b, "ONFOCUSON", "F");
    e.on(e.b, "ONCLICKED", "c");
    auto& in = e.eng.input();
    auto& u = in.unit();
    gfx::Canvas& cv = e.eng.canvas();
    // the ctor 0x10027b50 leaves both flags clear and registers nothing
    {
        engine::ManualClock clk;
        engine::Input fresh(clk);
        CHECK(!fresh.unit().active);
        CHECK(!fresh.unit().updated);
        fresh.unit().dragging = true;
        struct L : engine::MouseListener {
            bool heard = false;
            bool onMouseMove(int, int) override { return heard = true; }
        } l;
        fresh.addMouseListener(&l, 5);
        fresh.onMouseMove(cv, 1, 1);
        CHECK(l.heard);  // no unit above it to swallow the move
    }
    // done: the unit's button is out of findAt, the unit hears nothing
    u.dragging = true;
    in.unitDone();
    CHECK(!u.active);
    CHECK(!u.updated);
    CHECK(!u.dragging);
    CHECK(in.findAt(cv, 5, 5) == nullptr);
    in.onMouseMove(cv, 5, 5);
    in.onLButtonDown(cv, 5, 5);
    CHECK(e.logged() == "");
    CHECK(!e.b->focused);
    // initialize: active again and listening, but before the scene's first redraw OnFocusOn
    // 0x100a35f0 only signals (no on move look)
    in.unitInitialize();
    CHECK(u.active);
    CHECK(!u.updated);
    in.onMouseMove(cv, 6, 5);
    CHECK(e.logged() == "F");
    CHECK(!e.mv->visible);
    in.onMouseMove(cv, 50, 50);
    u.updated = true;
    in.onMouseMove(cv, 5, 5);
    CHECK(e.logged() == "FF");
    CHECK(e.mv->visible);
    // the listener is back once: a dragging unit swallows the move again
    in.unitInitialize();
    struct L : engine::MouseListener {
        int n = 0;
        bool onMouseMove(int, int) override { return ++n, false; }
    } l;
    in.addMouseListener(&l, 5);
    u.dragging = true;
    in.onMouseMove(cv, 50, 50);
    CHECK(l.n == 0);
    u.dragging = false;
    in.removeMouseListener(&l);
}
