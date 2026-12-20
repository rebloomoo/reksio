// risp's WIOSKA10 on a phone: a tap on BUTTONKROLEWNA, then one on
// BUTTONPALISADA, left both hover arrows up and the arrow cursor over the exit. through the window procedure (risp
// 0x10060b50, riu 0x100a23d0): CHotSpot::OnLButtonUp (risp 0x10022d30: findAt, enabled, TestHit, +0x4a = 0, vt 0x28;
// riu 0x10027a10) takes the focus, OnMouseMove (risp 0x10022b00: the leave walk for enabled and focused hotspots
// only; findAt's hit: BeginActiveCursor 0x100622f0, a hotspot not focused: +0x4a = 1, vt 0x20, vt 0x54 focus on;
// riu 0x100277e0) gives it back on a move inside. a pointer that jumps from the released hotspot to the next leaves
// the first's focus off untold (the dll's own behaviour); a WM_MOUSEMOVE where it rests first, as the touch layer
// sends a pass after a finger's release (app_main.cpp), lets the first go when the pointer leaves
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/input.h"

using namespace bloomoo;

namespace {
struct Row {
    const engine::GameProfile* was;
    explicit Row(const engine::GameProfile* g) { was = engine::swapGame(g); }
    ~Row() { engine::swapGame(was); }
};

void pump(engine::Input& in, const gfx::Canvas& cv) {
    while (in.dispatchRiu(cv)) {
    }
}

// a pass's frame for WM_LBUTTONDOWN (one left press a frame, CWindow::Tick sets the byte)
void click(engine::Input& in, const gfx::Canvas& cv) {
    in.riuFrameRan = true;
    in.mouseButton(0, true);
    pump(in, cv);
    in.mouseButton(0, false);
    pump(in, cv);
}

void twoExits(const engine::GameProfile* g, bool restMove) {
    Row row(g);
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto& in = eng.input();
    auto& cv = eng.canvas();
    in.unitInitialize();
    in.unit().active = true;
    // WIOSKA10's rects
    engine::HotSpot krolewna, palisada;
    krolewna.enabled = palisada.enabled = true;
    krolewna.rect = {580, 300, 700, 500};
    palisada.rect = {650, 500, 730, 600};
    in.addHotSpot(&krolewna);
    in.addHotSpot(&palisada);
    // a tap: the move, a pass, the press and the release
    in.mouseMoved(640, 400);
    pump(in, cv);
    CHECK(krolewna.focused);
    CHECK(in.cursorShape == engine::CursorActive);
    click(in, cv);
    CHECK(!krolewna.focused);
    CHECK(in.cursorShape == engine::CursorMain);
    if (restMove) {
        // the window's WM_MOUSEMOVE where the pointer rests: the focus and the hand again
        in.mouseMoved(640, 400);
        pump(in, cv);
        CHECK(krolewna.focused);
        CHECK(in.cursorShape == engine::CursorActive);
    }
    // the next tap
    in.mouseMoved(690, 550);
    pump(in, cv);
    CHECK(palisada.focused);
    CHECK(in.cursorShape == engine::CursorActive);
    // without the move in place krolewna never had its focus off (its hover graphic stays up)
    CHECK(krolewna.focused == false);
    click(in, cv);
    CHECK(in.cursorShape == engine::CursorMain);
    if (restMove) {
        in.mouseMoved(690, 550);
        pump(in, cv);
        CHECK(palisada.focused);
        CHECK(in.cursorShape == engine::CursorActive);
    }
    in.removeHotSpot(&krolewna);
    in.removeHotSpot(&palisada);
}

// the focus off told or not: a hotspot whose focus off counts the calls
struct Counted : engine::HotSpot {
    int offs = 0;
    int onFocusOff(int, int) override {
        offs++;
        return 0;
    }
};

int focusOffs(const engine::GameProfile* g, bool restMove) {
    Row row(g);
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto& in = eng.input();
    auto& cv = eng.canvas();
    in.unitInitialize();
    in.unit().active = true;
    Counted a;
    a.enabled = true;
    a.rect = {580, 300, 700, 500};
    in.addHotSpot(&a);
    in.mouseMoved(640, 400);
    pump(in, cv);
    click(in, cv);
    if (restMove) {
        in.mouseMoved(640, 400);
        pump(in, cv);
    }
    in.mouseMoved(690, 550);
    pump(in, cv);
    in.removeHotSpot(&a);
    return a.offs;
}
}  // namespace

TEST_CASE("risp WIOSKA10: krolewna then palisada, with and without the move in place after the release") {
    twoExits(&engine::gameRisp, false);
    twoExits(&engine::gameRisp, true);
    CHECK(focusOffs(&engine::gameRisp, false) == 0);
    CHECK(focusOffs(&engine::gameRisp, true) == 1);
}

TEST_CASE("riu: the same through its window procedure") {
    twoExits(&engine::gameRiu, false);
    twoExits(&engine::gameRiu, true);
    CHECK(focusOffs(&engine::gameRiu, false) == 0);
    CHECK(focusOffs(&engine::gameRiu, true) == 1);
}
