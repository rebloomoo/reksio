#pragma once
// CButton::clone's checks, for the rows that have their own (test_ric_btn2.cpp, test_riu_btn.cpp)
#include <doctest.h>

#include "engine/engine.h"
#include "objects/button.h"
#include "objects/container.h"
#include "objects/image.h"

namespace clonetest {
using namespace bloomoo;

// every member CButton::clone copies set off its ctor value, and the ones it leaves
inline void cloneSource(objects::Button& b, objects::Image* s, objects::Image* m, objects::Image* c) {
    b.id = 7;
    b.btnEnabled = true;
    b.controlFlags = 0x55;
    b.btnRect = {1, 2, 30, 40};
    b.x3c = 0x11;
    b.x40 = true;
    b.hotKey = "AB";
    b.hotKeyTyped = "A";
    b.hotKeyEnds = true;
    b.hotKeyRetCode = 9;
    b.pressed = true;
    b.frozen = true;
    b.soundLocked = true;
    b.deleteGfx = false;
    b.deleteSnd = true;
    b.hideStdOnMove = false;
    b.x74 = 0x74;
    b.stdPlays = b.movePlays = b.clickPlays = true;
    b.gfxStd = s;
    b.gfxOnMove = m;
    b.gfxOnClick = c;
    b.gfxAccent = m;
    b.gfxDrag = c;
    b.sndOnMove = "SM";
    b.sndOnClick = "SC";
    b.setArg = &b;
    b.playOnlyWhenSilence = true;
    b.draggable = true;
    // not copied: the click point, the SYN byte, the hotspot
    b.lastClickX = 3;
    b.lastClickY = 4;
    b.synHit = false;
    b.enabled = true;
    b.focused = true;
    b.rect = {1, 2, 30, 40};
    b.gfx = s;
    b.prio = 5;
    b.cursorEnabled = false;
    b.mcButton = &b;
}

// what rikn 0x100a40b0, ric 0x10015d10 and riu 0x10013860 all copy, and what none does
inline void checkCloned(const objects::Button& b, const objects::Button& k, objects::Image* s, objects::Image* m,
                        objects::Image* c) {
    CHECK(k.btnEnabled);
    CHECK(k.controlFlags == 0x55);
    CHECK(k.btnRect.x0 == 1);
    CHECK(k.btnRect.y0 == 2);
    CHECK(k.btnRect.x1 == 30);
    CHECK(k.btnRect.y1 == 40);
    CHECK(k.x3c == 0x11);
    CHECK(k.x40);
    CHECK(k.hotKey == "AB");
    CHECK(k.hotKeyTyped == "A");
    CHECK(k.hotKeyEnds);
    CHECK(k.hotKeyRetCode == 9);
    CHECK(k.pressed);
    CHECK(k.frozen);
    CHECK(k.soundLocked);
    CHECK(!k.deleteGfx);
    CHECK(k.deleteSnd);
    CHECK(!k.hideStdOnMove);
    CHECK(k.x74 == 0x74);
    // the graphics are the source's own objects, not copies
    CHECK(k.gfxStd == s);
    CHECK(k.gfxOnMove == m);
    CHECK(k.gfxOnClick == c);
    CHECK(k.gfxAccent == m);
    CHECK(k.gfxDrag == c);
    CHECK(k.sndOnMove == "SM");
    CHECK(k.sndOnClick == "SC");
    CHECK(k.setArg == &b);
    CHECK(k.playOnlyWhenSilence);
    CHECK(k.draggable);
    // the click point and the SYN byte stay the new CButton's
    CHECK(k.lastClickX == 0);
    CHECK(k.lastClickY == 0);
    CHECK(k.synHit);
    // the new CButton's own hotspot: no graphic, an empty rect, not enabled, not the source's
    CHECK(k.gfx == nullptr);
    CHECK(k.rect.x0 == k.rect.x1);
    CHECK(k.rect.y0 == k.rect.y1);
    CHECK(!k.enabled);
    CHECK(!k.focused);
    CHECK(k.prio == 0);
    CHECK(k.cursorEnabled);
    CHECK(k.mcButton == nullptr);
}

// BUTTON^CLONE's object: CMC_Button::clone makes it "cloned" in the source's container, with a registered hotspot
// of its own after the source's
inline objects::Button* cloneOf(objects::Button& b, objects::Container& scene, engine::Engine& eng) {
    const size_t spots = eng.input().hotSpots().size();
    auto* k = dynamic_cast<objects::Button*>(scene.adopt(b.cloneObject()));
    REQUIRE(k);
    CHECK(k != &b);
    CHECK(k->name() == "cloned");
    CHECK(k->hasCButton);
    REQUIRE(eng.input().hotSpots().size() == spots + 1);
    CHECK(eng.input().hotSpots().back() == static_cast<engine::HotSpot*>(k));
    return k;
}

}
