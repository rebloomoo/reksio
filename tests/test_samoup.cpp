// the touch screen's action key: riwc's SAMOCHODZIK presses up where every other scene has space
#include <doctest.h>

#include "engine/game.h"
#include "platform/gestures.h"

#include <string>

using namespace bloomoo;
using namespace bloomoo::platform;

static std::string keys(const std::vector<GestureEvent>& v) {
    std::string s;
    for (auto& e : v) {
        if (e.type == GestureEvent::KeyDown) s += "+" + std::to_string(e.key) + " ";
        if (e.type == GestureEvent::KeyUp) s += "-" + std::to_string(e.key) + " ";
    }
    return s;
}

TEST_CASE("action key: riwc's SAMOCHODZIK is up, its other scenes and the other games keep space") {
    REQUIRE(engine::gameRiwc.touchActionKey);
    CHECK(engine::gameRiwc.touchActionKey("SAMOCHODZIK") == 0xc8);
    CHECK(engine::gameRiwc.touchActionKey("SAMOLOCIK") == 0);
    CHECK(engine::gameRiwc.touchActionKey("PIESZO") == 0);
    CHECK(engine::gameRiwc.touchActionKey("LAS") == 0);
    CHECK(!engine::gameRikn.touchActionKey);
    CHECK(!engine::gameRikwa.touchActionKey);
}

TEST_CASE("action key: the two finger tap and the far finger press it instead of space") {
    SUBCASE("two finger tap") {
        GestureClassifier g;
        g.spaceKey = 0xc8;
        g.down(1, 100, 100, 0);
        g.down(2, 200, 100, 30);
        g.up(1, 101, 100, 120);
        g.up(2, 200, 101, 130);
        CHECK(keys(g.take()) == "+200 ");
        g.update(180);
        CHECK(keys(g.take()) == "-200 ");
    }
    SUBCASE("far finger, held from landing to lifting") {
        GestureClassifier g;
        g.spaceKey = 0xc8;
        g.down(1, 100, 100, 0);
        g.down(2, 160, 100, 10);
        g.down(3, 700, 500, 20);
        CHECK(keys(g.take()) == "+200 ");
        g.update(2000);
        CHECK(g.take().empty());
        g.up(3, 700, 500, 2100);
        g.update(2200);
        CHECK(keys(g.take()) == "-200 ");
    }
    SUBCASE("space by default") {
        GestureClassifier g;
        g.down(1, 100, 100, 0);
        g.down(2, 160, 100, 10);
        g.down(3, 700, 500, 20);
        CHECK(keys(g.take()) == "+57 ");
    }
    SUBCASE("changed while held: the key that went down comes up") {
        GestureClassifier g;
        g.down(1, 100, 100, 0);
        g.down(2, 160, 100, 10);
        g.down(3, 700, 500, 20);
        CHECK(keys(g.take()) == "+57 ");
        g.spaceKey = 0xc8;
        g.up(3, 700, 500, 100);
        g.update(200);
        CHECK(keys(g.take()) == "-57 ");
    }
}

// what the game is told of the classifier's keys, each source through the one merge (app_main.cpp's sendKey)
static std::string told(KeyMerge& m, const std::vector<GestureEvent>& v) {
    std::string s;
    for (auto& e : v) {
        if (e.type != GestureEvent::KeyDown && e.type != GestureEvent::KeyUp) continue;
        const bool down = e.type == GestureEvent::KeyDown;
        if (m.set(e.src, e.key, down)) s += (down ? "+" : "-") + std::to_string(e.key) + " ";
    }
    return s;
}

TEST_CASE("action key up with the joystick's up: one key down, one key up, the later lift lets go") {
    GestureClassifier g;
    KeyMerge m;
    g.spaceKey = 0xc8;
    g.down(1, 300, 300, 0);
    g.down(2, 360, 300, 10);
    g.update(300);
    g.take();
    // the joystick up
    g.move(1, 300, 200, 400);
    g.move(2, 360, 200, 400);
    CHECK(told(m, g.take()) == "+200 ");
    // a far finger: up is held already, nothing more
    g.down(3, 30, 590, 500);
    CHECK(told(m, g.take()).empty());
    CHECK(m.holds(KeySource::Action, 0xc8));
    g.up(3, 30, 590, 600);
    g.update(700);
    CHECK(told(m, g.take()).empty());  // the joystick still holds it
    CHECK(!m.holds(KeySource::Action, 0xc8));
    CHECK(m.holds(KeySource::Joystick, 0xc8));
    g.move(1, 300, 300, 800);
    g.move(2, 360, 300, 800);
    CHECK(told(m, g.take()) == "-200 ");
}

TEST_CASE("key merge: a key is down while any source holds it, each source lets go of its own only") {
    KeyMerge m;
    const int up = 0xc8, left = 0xcb;
    // the action button holds up, the stick sweeps: up through it, back, left
    CHECK(m.set(KeySource::PageButton, up, true));
    CHECK(!m.set(KeySource::PageStick, up, true));
    CHECK(!m.set(KeySource::PageStick, up, false));  // the stick leaves up: the button still holds it
    CHECK(m.holds(KeySource::PageButton, up));
    CHECK(!m.holds(KeySource::PageStick, up));
    CHECK(m.set(KeySource::PageStick, left, true));
    CHECK(m.set(KeySource::PageStick, left, false));
    CHECK(m.set(KeySource::PageButton, up, false));
    // the stick first, the button let go while the stick is up: held on, the stick's lift is the key up
    CHECK(m.set(KeySource::PageStick, up, true));
    CHECK(!m.set(KeySource::PageButton, up, true));
    CHECK(!m.set(KeySource::PageButton, up, false));
    CHECK(m.set(KeySource::PageStick, up, false));
    // the keyboard with the page's button, and the two finger joystick with it
    CHECK(m.set(KeySource::Keyboard, up, true));
    CHECK(!m.set(KeySource::PageButton, up, true));
    CHECK(!m.set(KeySource::Joystick, up, true));
    CHECK(!m.set(KeySource::Keyboard, up, false));
    CHECK(!m.set(KeySource::PageButton, up, false));
    CHECK(m.set(KeySource::Joystick, up, false));
    // a source alone goes through as it comes: the keyboard's keys are the game's to count
    CHECK(m.set(KeySource::Keyboard, up, true));
    CHECK(m.set(KeySource::Keyboard, up, true));
    CHECK(m.set(KeySource::Keyboard, up, false));
    CHECK(m.set(KeySource::Keyboard, up, false));
    // no key
    CHECK(m.set(KeySource::Keyboard, 0, true));
    CHECK(!m.holds(KeySource::Keyboard, 0));
}
