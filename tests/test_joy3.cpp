#include <doctest.h>

#include "platform/pointers.h"

#include <algorithm>

using namespace bloomoo::platform;

static int countOf(const std::vector<GestureEvent>& v, GestureEvent::Type t, int key = 0) {
    return (int)std::count_if(v.begin(), v.end(), [&](const GestureEvent& e) { return e.type == t && e.key == key; });
}

// the page saw a finger begin a touch with no other one down (web/joystick.js): fingers the classifier still
// holds then are of a touch whose lift never came, and go with what they held
TEST_CASE("joy3: a fresh touch drops the stale fingers of a joystick, its keys let go") {
    Pointers p;
    auto& g = p.gestures;
    g.down(1, 300, 300, 0);
    g.down(2, 340, 300, 10);
    REQUIRE(g.mode() == GestureClassifier::Joystick);
    for (int i = 1; i <= 10; i++) {
        g.move(1, 300 + 10 * i, 300, 20 + i * 16);
        g.move(2, 340 + 10 * i, 300, 20 + i * 16);
    }
    REQUIRE(g.joystick().keys == 2);
    g.take();
    p.freshTouch(400);
    auto ev = g.take();
    CHECK(countOf(ev, GestureEvent::KeyUp, 0xcd) == 1);
    CHECK(!g.joystick().engaged);
    CHECK(g.mode() == GestureClassifier::Idle);
    CHECK(g.fingerIds().empty());
    // the new touch is one of its own: one finger, one click
    g.down(3, 100, 100, 410);
    g.up(3, 100, 100, 450);
    ev = g.take();
    CHECK(countOf(ev, GestureEvent::MouseDown) == 1);
    CHECK(countOf(ev, GestureEvent::MouseUp) == 1);
}

TEST_CASE("joy3: nothing held, nothing dropped; a finger the page handed over is the page's to lift") {
    Pointers p;
    auto& g = p.gestures;
    p.freshTouch(0);
    CHECK(g.take().empty());
    // its lift may still be on its way here; the page lifts its own stale ones (dropStale)
    g.down(Pointers::pageFingerBase + 1, 300, 300, 10);
    g.down(2, 340, 300, 20);
    REQUIRE(g.mode() == GestureClassifier::Joystick);
    g.take();
    p.freshTouch(400);
    CHECK(g.mode() == GestureClassifier::Joystick);
    CHECK(g.fingerIds().size() == 2);
}
