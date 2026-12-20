// the shape the window's cursor shows after each mouse step, as PIKLIB71 / PIKLib61 set it. both window procedures
// answer WM_SETCURSOR with 1 (riu 0x100a24ad CMP EBP,0x20 -> 0x100a24d1 MOV EAX,1; risp 0x10060b50 `return 1`), so
// windows never puts the class cursor back: a ::SetCursor stays until the dll's next one. CHotSpot::OnMouseMove (riu
// 0x100277e0, risp 0x10022b00): BeginActiveCursor on every move over a cursor hotspot, EndActiveCursor when a focused
// enabled one is left; OnLButtonDown (0x10027980 / 0x10022ca0) EndActiveCursor first; CHotSpot::Enable(false) (risp
// 0x100234d0) EndActiveCursor only for one without the focus; the scene's initialize (riu 0x10064710) BeginWait, then
// EndActive at its end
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

void walk(const engine::GameProfile* g) {
    Row row(g);
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto& in = eng.input();
    auto& cv = eng.canvas();
    in.unitInitialize();
    in.unit().active = true;
    engine::HotSpot h;
    h.enabled = true;
    h.rect = {100, 100, 200, 200};
    in.addHotSpot(&h);
    CHECK(in.cursorShape == engine::CursorMain);
    // enter: the hand, and it is set again on each move inside
    in.onMouseMove(cv, 150, 150);
    CHECK(in.cursorShape == engine::CursorActive);
    CHECK(h.focused);
    in.onMouseMove(cv, 160, 150);
    CHECK(in.cursorShape == engine::CursorActive);
    // leave: the main cursor
    in.onMouseMove(cv, 300, 300);
    CHECK(in.cursorShape == engine::CursorMain);
    CHECK(!h.focused);
    // in again, a press: EndActiveCursor first, the up takes the focus; the next move in sets the hand again
    in.onMouseMove(cv, 150, 150);
    in.onLButtonDown(cv, 150, 150);
    CHECK(in.cursorShape == engine::CursorMain);
    in.onLButtonUp(cv, 150, 150);
    CHECK(!h.focused);
    in.onMouseMove(cv, 151, 150);
    CHECK(in.cursorShape == engine::CursorActive);
    in.onMouseMove(cv, 300, 300);
    CHECK(in.cursorShape == engine::CursorMain);
    // a scene's load: the wait cursor, then the main one at its end
    in.onMouseMove(cv, 150, 150);
    CHECK(in.cursorShape == engine::CursorActive);
    in.beginWaitCursor();
    CHECK(in.cursorShape == engine::CursorWait);
    in.endWaitCursor();
    CHECK(in.cursorShape == engine::CursorMain);
    // the dll's own sticky case: a hotspot disabled while it has the focus keeps the hand (Enable(false) ends it only
    // for one without the focus, and the leave walk skips a disabled hotspot) until the next ::SetCursor
    in.onMouseMove(cv, 150, 150);
    CHECK(h.focused);
    h.enabled = false;
    in.onMouseMove(cv, 300, 300);
    CHECK(in.cursorShape == engine::CursorActive);
    in.setMainCursor();
    CHECK(in.cursorShape == engine::CursorMain);
    in.removeHotSpot(&h);
}
}  // namespace

TEST_CASE("riu: the cursor's shape through a hotspot's enter, move, leave, press and a load") { walk(&engine::gameRiu); }

// the S14_3_PODWORKO case (tap kretes, tap away, the hand stays): BUTTONKRET's hotspot. a move between the down and
// the up sets the hand again (CHotSpot::OnMouseMove 0x100277e0, BeginActiveCursor on any move over it), the up clears
// the focus (OnLButtonUp 0x10027a10, +0x3e = 0), and the leave walk takes focused hotspots only: the hand stays, in
// the dll as here. a click with no such move (a mouse, and a tap now: the touch layer's move goes a pass before the
// press, and a finger that has not moved makes no motion) ends with the arrow
TEST_CASE("riu S14_3_PODWORKO: a move between press and release keeps the hand; a plain click does not") {
    Row row(&engine::gameRiu);
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto& in = eng.input();
    auto& cv = eng.canvas();
    in.unitInitialize();
    in.unit().active = true;
    engine::HotSpot kret;
    kret.enabled = true;
    kret.rect = {600, 440, 690, 560};
    in.addHotSpot(&kret);
    // the old touch order: move and press, a move to the same point, the release; then a tap away
    in.onMouseMove(cv, 630, 480);
    in.onLButtonDown(cv, 630, 480);
    in.onMouseMove(cv, 630, 480);
    in.onLButtonUp(cv, 630, 480);
    CHECK(in.cursorShape == engine::CursorActive);
    CHECK(!kret.focused);
    in.onMouseMove(cv, 185, 379);
    in.onLButtonDown(cv, 185, 379);
    in.onLButtonUp(cv, 185, 379);
    CHECK(in.cursorShape == engine::CursorActive);
    // a click: move, press, release; then away
    in.setMainCursor();
    in.onMouseMove(cv, 630, 480);
    CHECK(in.cursorShape == engine::CursorActive);
    in.onLButtonDown(cv, 630, 480);
    in.onLButtonUp(cv, 630, 480);
    CHECK(in.cursorShape == engine::CursorMain);
    in.onMouseMove(cv, 185, 379);
    in.onLButtonDown(cv, 185, 379);
    in.onLButtonUp(cv, 185, 379);
    CHECK(in.cursorShape == engine::CursorMain);
    in.removeHotSpot(&kret);
}

TEST_CASE("risp: the cursor's shape through a hotspot's enter, move, leave, press and a load") { walk(&engine::gameRisp); }
