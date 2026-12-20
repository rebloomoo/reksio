#include <doctest.h>

#include "platform/gestures.h"
#include "platform/video.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>

using namespace bloomoo::platform;

static std::string str(const std::vector<GestureEvent>& v) {
    std::string s;
    for (auto& e : v) {
        switch (e.type) {
        case GestureEvent::MouseMove: s += "m" + std::to_string(e.x) + "," + std::to_string(e.y) + " "; break;
        case GestureEvent::MouseDown: s += "D "; break;
        case GestureEvent::MouseUp: s += "U "; break;
        case GestureEvent::KeyDown: s += "+" + std::to_string(e.key) + " "; break;
        case GestureEvent::KeyUp: s += "-" + std::to_string(e.key) + " "; break;
        case GestureEvent::ToggleOverlay: s += "overlay "; break;
        case GestureEvent::EnterFullscreen: s += "fullscreen "; break;
        case GestureEvent::FastOn: s += "fast+ "; break;
        case GestureEvent::FastOff: s += "fast- "; break;
        case GestureEvent::ToggleDiag: s += "diag "; break;
        case GestureEvent::SaveBox: s += "savebox "; break;
        }
    }
    return s;
}

TEST_CASE("one finger tap is a click where it landed") {
    GestureClassifier g;
    g.down(1, 100, 50, 0);
    g.update(50);
    CHECK(g.take().empty());
    g.up(1, 102, 51, 80);
    CHECK(str(g.take()) == "m100,50 D U ");
}

TEST_CASE("the mouse goes under a finger as it lands, a second finger gives it back") {
    GestureClassifier g;
    g.moveOnLand = true;
    g.mouseBefore(7, 8);
    g.down(1, 100, 50, 0);
    CHECK(str(g.take()) == "m100,50 ");
    g.down(2, 200, 50, 20);
    CHECK(str(g.take()) == "m7,8 ");
}

TEST_CASE("the mouse follows a landed finger from its first pixel, a tap stays a click where it landed") {
    GestureClassifier g;
    g.moveOnLand = true;
    g.down(1, 100, 50, 0);
    g.take();
    g.move(1, 101, 50, 5);
    CHECK(str(g.take()) == "m101,50 ");
    g.up(1, 103, 50, 40);
    CHECK(str(g.take()) == "m100,50 D U m103,50 ");
}

TEST_CASE("one finger drag holds the button and follows") {
    GestureClassifier g;
    g.down(1, 100, 50, 0);
    g.move(1, 103, 50, 10);  // inside the slop
    CHECK(g.take().empty());
    g.move(1, 130, 60, 20);
    g.update(100);
    CHECK(g.take().empty());  // a second finger may still come
    g.update(150);
    CHECK(str(g.take()) == "m100,50 D m130,60 ");
    g.move(1, 140, 70, 160);
    g.up(1, 150, 70, 170);
    CHECK(str(g.take()) == "m140,70 m150,70 U ");
    // past landMs the press comes with the move itself, and a flick quicker than that is
    // still a drag from where it landed
    g.down(1, 100, 50, 1000);
    g.move(1, 103, 50, 1050);
    g.move(1, 120, 50, 1160);
    CHECK(str(g.take()) == "m100,50 D m120,50 ");
    g.up(1, 120, 50, 1170);
    g.down(1, 100, 50, 2000);
    g.move(1, 160, 50, 2030);
    g.up(1, 200, 50, 2060);
    CHECK(str(g.take()) == "m120,50 U m100,50 D m200,50 U ");
}

TEST_CASE("a fast drag on a landed press never pulls the hand back to the landing") {
    // the web game: the land presses the button where the finger landed, the hand follows every move. the drag's
    // decision at landMs once moved the hand back to the landing (and the game held it there for a pass)
    GestureClassifier g;
    g.moveOnLand = true;
    g.landEvents = true;
    g.down(1, 100, 50, 0);
    CHECK(g.take().size() == 2);  // the hand under it, and its land
    std::string seen;
    int lastX = 100;
    for (uint32_t t = 16, x = 140; t <= 320; t += 16, x += 40) {
        g.move(1, (float)x, 50, t);
        g.update(t);
        for (auto& e : g.take()) {
            if (e.type == GestureEvent::MouseMove) {
                CHECK(e.x >= lastX);  // never back
                lastX = e.x;
            }
            if (e.type == GestureEvent::MouseDown) seen += "D@" + std::to_string(e.x) + " ";
        }
    }
    CHECK(g.mode() == GestureClassifier::SingleActive);
    CHECK(seen == "D@500 ");  // at the 160 ms move, where the hand is
    g.up(1, 900, 50, 336);
    CHECK(str(g.take()) == "m900,50 U ");
    // a flick quicker than landMs: no move back either
    g.down(1, 100, 50, 1000);
    g.take();
    g.move(1, 200, 50, 1016);
    g.up(1, 300, 50, 1032);
    CHECK(str(g.take()) == "m200,50 D U ");
    // a tap stays a click where it landed
    g.down(1, 100, 50, 2000);
    g.take();
    g.move(1, 104, 50, 2016);
    g.up(1, 105, 50, 2032);
    CHECK(str(g.take()) == "m104,50 m100,50 D U m105,50 ");
}

TEST_CASE("one finger held still presses after the hold time") {
    GestureClassifier g;
    g.down(1, 10, 10, 0);
    g.update(149);
    CHECK(g.take().empty());
    g.update(150);
    CHECK(str(g.take()) == "m10,10 D ");
    g.up(1, 10, 10, 400);
    CHECK(str(g.take()) == "m10,10 U ");
}

TEST_CASE("two finger tap is space, never a click") {
    GestureClassifier g;
    g.down(1, 100, 100, 0);
    g.down(2, 200, 100, 30);
    g.up(1, 101, 100, 120);
    g.up(2, 200, 101, 130);
    CHECK(str(g.take()) == "+57 ");
    // held a few frames, so a press and release in one frame is never lost
    g.update(170);
    CHECK(g.take().empty());
    g.update(180);
    CHECK(str(g.take()) == "-57 ");
}

TEST_CASE("two finger drag is a joystick with diagonals and a dead zone") {
    GestureClassifier g;
    g.down(1, 100, 100, 0);
    g.down(2, 200, 100, 10);
    g.move(1, 110, 100, 20);  // midpoint moved 5: dead zone
    g.move(2, 210, 100, 20);
    CHECK(g.take().empty());
    CHECK(g.mode() == GestureClassifier::Joystick);
    g.move(1, 140, 100, 30);
    g.move(2, 240, 100, 30);  // midpoint +40 x: right
    CHECK(str(g.take()) == "+205 ");
    CHECK(g.mode() == GestureClassifier::Joystick);
    g.move(1, 140, 60, 40);
    g.move(2, 240, 60, 40);  // +40,-40: right and up
    CHECK(str(g.take()) == "+200 ");
    g.move(1, 100, 60, 50);
    g.move(2, 200, 60, 50);  // 0,-40: up only
    CHECK(str(g.take()) == "-205 ");
    g.move(1, 100, 100, 60);
    g.move(2, 200, 100, 60);  // back in the dead zone
    CHECK(str(g.take()) == "-200 ");
    g.move(1, 60, 100, 70);
    g.move(2, 160, 100, 70);
    CHECK(str(g.take()) == "+203 ");
    // one finger lifting keeps the joystick where it is; the other steers on from there
    g.up(1, 60, 100, 80);
    CHECK(g.take().empty());
    g.move(2, 350, 300, 90);  // stick 300,300 from 150,100: right and down
    CHECK(str(g.take()) == "-203 +205 +208 ");
    // only the last finger up lets go of it
    g.up(2, 350, 300, 100);
    CHECK(str(g.take()) == "-205 -208 ");
}

// a touch as it reaches the classifier on a phone: finger events come in batches once per
// frame, all stamped with the frame's time, and update runs after each batch
struct Touch {
    struct Ev {
        char kind;  // d m u
        int id;
        float x, y;
        uint32_t t;
    };
    std::vector<Ev> evs;
    Touch& d(int id, float x, float y, uint32_t t) { return evs.push_back({'d', id, x, y, t}), *this; }
    Touch& m(int id, float x, float y, uint32_t t) { return evs.push_back({'m', id, x, y, t}), *this; }
    Touch& u(int id, float x, float y, uint32_t t) { return evs.push_back({'u', id, x, y, t}), *this; }
    // a finger sliding from a to b over [t0, t1], one move per frame
    Touch& slide(int id, float ax, float ay, float bx, float by, uint32_t t0, uint32_t t1) {
        for (uint32_t t = t0; t <= t1; t += 16) {
            float k = t1 > t0 ? float(t - t0) / float(t1 - t0) : 1;
            m(id, ax + (bx - ax) * k, ay + (by - ay) * k, t);
        }
        return *this;
    }
    // after each frame, with what that frame sent
    using Frame = std::function<void(const GestureClassifier&, const std::vector<GestureEvent>&)>;
    std::string run(GestureClassifier& g, uint32_t until, const Frame& each = nullptr) const {
        auto sorted = evs;
        std::stable_sort(sorted.begin(), sorted.end(), [](const Ev& a, const Ev& b) { return a.t < b.t; });
        std::string out;
        size_t i = 0;
        for (uint32_t frame = 1000; frame <= 1000 + until; frame += 16) {
            for (; i < sorted.size() && 1000 + sorted[i].t <= frame; i++) {
                auto& e = sorted[i];
                if (e.kind == 'd') g.down(e.id, e.x, e.y, frame);
                else if (e.kind == 'm') g.move(e.id, e.x, e.y, frame);
                else g.up(e.id, e.x, e.y, frame);
            }
            g.update(frame);
            auto sent = g.take();
            if (each) each(g, sent);
            out += str(sent);
        }
        return out;
    }
};

TEST_CASE("two finger taps as they land: staggered, quick, a little drift, all space") {
    // landing 0-130 ms apart, held 60-250 ms, lifted 0-60 ms apart, the first finger already
    // sliding a little before the second comes, both rolling a bit
    for (uint32_t gap : {0u, 30u, 50u, 80u, 130u})
        for (uint32_t hold : {60u, 90u, 120u, 250u})
            for (uint32_t liftGap : {0u, 30u, 60u})
                for (float early : {0.0f, 6.0f, 12.0f})
                    for (float roll : {0.0f, 10.0f, 22.0f}) {
                        CAPTURE(gap);
                        CAPTURE(hold);
                        CAPTURE(liftGap);
                        CAPTURE(early);
                        CAPTURE(roll);
                        GestureClassifier g;
                        Touch tc;
                        tc.d(1, 300, 300, 0);
                        if (early > 0) tc.m(1, 300 + early, 300 + early / 2, gap / 2);
                        tc.d(2, 400, 310, gap);
                        // both roll the same way, the midpoint stopping short of the dead zone
                        tc.m(1, 300 + early + roll, 300 + early / 2, gap + hold / 2);
                        tc.m(2, 400 + roll * 0.8f, 310, gap + hold / 2);
                        tc.u(1, 300 + early + roll, 300 + early / 2, gap + hold);
                        tc.u(2, 400 + roll * 0.8f, 310, gap + hold + liftGap);
                        CHECK(tc.run(g, 800) == "+57 -57 ");
                        CHECK(g.heldKeys() == 0);
                        CHECK(g.mode() == GestureClassifier::Idle);
                    }
}

TEST_CASE("two finger drags as they land: staggered, slow start, close fingers, all arrows") {
    struct Case {
        uint32_t gap;   // second finger after the first
        uint32_t rest;  // held still before moving
        float spread;   // fingers this far apart
        float early;    // the first finger already moved this much before the second landed
    };
    for (Case c : {Case{0, 0, 100, 0}, Case{40, 0, 100, 0}, Case{80, 0, 100, 0}, Case{60, 300, 100, 0},
                   Case{30, 0, 40, 0}, Case{70, 150, 35, 0}, Case{50, 0, 100, 12}, Case{80, 0, 60, 18}, Case{130, 0, 100, 14}}) {
        CAPTURE(c.gap);
        CAPTURE(c.rest);
        CAPTURE(c.spread);
        CAPTURE(c.early);
        GestureClassifier g;
        Touch tc;
        float x1 = 300 + c.early;
        tc.d(1, 300, 300, 0);
        if (c.early > 0) tc.slide(1, 300, 300, x1, 300, 16, c.gap - 1);
        tc.d(2, 300 + c.spread, 300, c.gap);
        // a slow start: 60 px right over 400 ms, the fingers not quite in step (one a frame
        // behind, the spread wobbling a few pixels)
        uint32_t t0 = c.gap + c.rest + 16, t1 = t0 + 400;
        tc.slide(1, x1, 300, x1 + 60, 304, t0, t1);
        tc.slide(2, 300 + c.spread, 300, 300 + c.spread + 54, 302, t0 + 16, t1 + 16);
        CHECK(tc.run(g, t1 + 16) == "+205 ");
        CHECK(g.mode() == GestureClassifier::Joystick);
        // turning down: down comes, right goes, letting go releases the rest
        Touch more;
        more.slide(1, x1 + 60, 304, x1 + 30, 400, 0, 160);
        more.slide(2, 300 + c.spread + 54, 302, 300 + c.spread + 24, 400, 0, 160);
        more.u(1, x1 + 30, 400, 200).u(2, 300 + c.spread + 24, 400, 210);
        std::string rest = more.run(g, 400);
        CHECK(rest.find("+208 ") != std::string::npos);
        CHECK(rest.find("-205 ") != std::string::npos);
        CHECK(rest.find('D') == std::string::npos);
        CHECK(rest.find("57") == std::string::npos);
        CHECK(g.heldKeys() == 0);
    }
}

TEST_CASE("joystick: the press comes with the move that leaves the dead zone") {
    GestureClassifier g;
    g.down(1, 300, 300, 0);
    g.down(2, 400, 300, 40);
    g.move(1, 320, 300, 60);
    g.move(2, 420, 300, 60);  // 20: still the dead zone
    CHECK(g.take().empty());
    g.move(1, 326, 300, 76);  // midpoint 23
    CHECK(g.take().empty());
    g.move(2, 426, 300, 76);  // 26
    CHECK(str(g.take()) == "+205 ");
}

TEST_CASE("two becoming three, four or five: the two finger input is cancelled cleanly") {
    {
        // a third finger right after: the three finger tap, no space
        GestureClassifier g;
        Touch tc;
        tc.d(1, 100, 100, 0).d(2, 160, 100, 40).d(3, 220, 100, 90);
        tc.u(1, 100, 100, 180).u(2, 160, 100, 190).u(3, 220, 100, 200);
        CHECK(tc.run(g, 500) == "overlay ");
    }
    {
        // a joystick already pressing when the third lands soon after: keys up, nothing more
        GestureClassifier g;
        Touch tc;
        tc.d(1, 100, 100, 0).d(2, 160, 100, 30);
        tc.m(1, 140, 100, 48).m(2, 200, 100, 48);
        tc.d(3, 260, 100, 100);
        tc.slide(1, 140, 100, 300, 100, 120, 300).slide(2, 200, 100, 360, 100, 120, 300);
        tc.u(1, 300, 100, 320).u(2, 360, 100, 320).u(3, 260, 100, 330);
        CHECK(tc.run(g, 600) == "+205 -205 ");
        CHECK(g.heldKeys() == 0);
    }
    {
        // a stray third finger long after: the joystick keeps going on the first two
        GestureClassifier g;
        Touch tc;
        tc.d(1, 100, 100, 0).d(2, 160, 100, 30);
        tc.slide(1, 100, 100, 160, 100, 60, 200).slide(2, 160, 100, 220, 100, 60, 200);
        tc.d(3, 300, 200, 500);
        tc.m(3, 320, 220, 520);
        tc.slide(1, 160, 100, 160, 180, 600, 700).slide(2, 220, 100, 220, 180, 600, 700);
        CHECK(tc.run(g, 720) == "+205 +208 ");
        CHECK(g.mode() == GestureClassifier::Joystick);
        CHECK(g.heldKeys() == 2);
        g.up(1, 160, 180, 1800);
        CHECK(g.heldKeys() == 2);
        g.up(2, 220, 180, 1810);
        g.up(3, 320, 220, 1820);
        CHECK(g.heldKeys() == 0);
    }
    {
        // three landing staggered and held: fast forward, no space, no keys, no overlay
        GestureClassifier g;
        Touch tc;
        tc.d(1, 100, 300, 0).d(2, 140, 300, 40).d(3, 180, 300, 80);
        for (int i = 1; i <= 3; i++) tc.u(i, 60.0f + 40 * i, 300, 600);
        CHECK(tc.run(g, 800) == "fast+ fast- ");
    }
    {
        // four landing staggered: not fast forward (that is three's), nothing for a short hold
        GestureClassifier g;
        Touch tc;
        tc.d(1, 100, 300, 0).d(2, 140, 300, 40).d(3, 180, 300, 80).d(4, 220, 300, 120);
        for (int i = 1; i <= 4; i++) tc.u(i, 60.0f + 40 * i, 300, 600);
        CHECK(tc.run(g, 800) == "");
    }
    {
        // five landing staggered and quick: the save box only
        GestureClassifier g;
        Touch tc;
        for (int i = 1; i <= 5; i++) tc.d(i, 60.0f + 40 * i, 300, (uint32_t)(i - 1) * 30);
        for (int i = 1; i <= 5; i++) tc.u(i, 60.0f + 40 * i, 300, 250 + (uint32_t)i * 10);
        CHECK(tc.run(g, 600) == "savebox ");
    }
}

TEST_CASE("one finger alone still clicks at once and drags from where it landed") {
    GestureClassifier g;
    Touch tap;
    tap.d(1, 100, 100, 0).u(1, 101, 100, 70);
    CHECK(tap.run(g, 200) == "m100,100 D U ");
    Touch drag;
    drag.d(1, 100, 100, 0).slide(1, 100, 100, 200, 100, 16, 300).u(1, 200, 100, 320);
    std::string s = drag.run(g, 400);
    CHECK(s.rfind("m100,100 D m", 0) == 0);
    CHECK(s.substr(s.size() - 11) == "m200,100 U ");
}

TEST_CASE("pinch out enters fullscreen once, the joystick stays on; pinch in does nothing") {
    GestureClassifier g;
    g.down(1, 300, 300, 0);
    g.down(2, 400, 300, 5);
    g.move(1, 280, 300, 10);
    g.move(2, 420, 300, 10);  // spread 100 -> 140, the midpoint where it was
    CHECK(str(g.take()) == "fullscreen ");
    CHECK(g.mode() == GestureClassifier::Joystick);
    // the midpoint moving later steers it
    g.move(1, 380, 300, 20);
    g.move(2, 520, 300, 20);
    CHECK(str(g.take()) == "+205 ");
    g.up(1, 0, 0, 30);
    g.up(2, 0, 0, 30);
    CHECK(str(g.take()) == "-205 ");

    g.down(1, 300, 300, 100);
    g.down(2, 400, 300, 105);
    g.move(1, 340, 300, 110);
    g.move(2, 360, 300, 110);  // spread 100 -> 20
    CHECK(g.take().empty());
    CHECK(g.mode() == GestureClassifier::Joystick);
    g.up(1, 0, 0, 120);
    g.up(2, 0, 0, 120);
    CHECK(g.take().empty());  // not a tap either: the fingers moved
    // a steering stick is no pinch, however the fingers spread
    GestureClassifier h;
    h.down(1, 300, 300, 200);
    h.down(2, 400, 300, 205);
    h.move(1, 340, 300, 210);
    h.move(2, 440, 300, 210);
    CHECK(str(h.take()) == "+205 ");
    h.move(2, 600, 300, 220);
    h.move(1, 240, 300, 220);
    CHECK(h.take().empty());
}

TEST_CASE("three finger tap toggles the overlay, a slow one is fast forward instead") {
    GestureClassifier g;
    g.down(1, 10, 10, 0);
    g.down(2, 50, 10, 10);
    g.down(3, 90, 10, 20);
    g.update(100);
    g.up(1, 10, 10, 100);
    g.up(2, 50, 10, 100);
    g.up(3, 90, 10, 110);
    g.update(110);
    CHECK(str(g.take()) == "overlay ");
    g.down(1, 10, 10, 1000);
    g.down(2, 50, 10, 1010);
    g.down(3, 90, 10, 1020);
    g.update(1400);
    g.up(1, 10, 10, 1300);
    g.up(2, 50, 10, 1300);
    g.up(3, 90, 10, 1300);
    CHECK(str(g.take()) == "fast+ fast- ");
}

TEST_CASE("a second finger on a held press: the joystick at once, the button let go off the picture") {
    GestureClassifier g;
    g.down(1, 10, 10, 0);
    g.update(200);
    CHECK(str(g.take()) == "m10,10 D ");
    g.down(2, 60, 10, 250);
    CHECK(str(g.take()) == "m-1,-1 U ");
    CHECK(g.mode() == GestureClassifier::Joystick);
    CHECK(g.joystick().engaged);
    // the first finger's own drag too, and no click or space comes of lifting
    g.move(1, 12, 10, 260);
    g.up(2, 60, 10, 270);
    g.up(1, 12, 10, 280);
    CHECK(g.take().empty());
    CHECK(g.mode() == GestureClassifier::Idle);
    // a finger still only pending: nothing was pressed, nothing to let go
    g.down(1, 10, 10, 1000);
    g.down(2, 60, 10, 1050);
    CHECK(g.take().empty());
    CHECK(g.joystick().engaged);
}

TEST_CASE("two fingers are the joystick at once; a third close by in landMs makes it a three finger touch") {
    GestureClassifier g;
    g.down(1, 100, 100, 0);
    g.down(2, 160, 100, 10);
    CHECK(g.joystick().engaged);
    g.down(3, 220, 100, 60);
    CHECK_FALSE(g.joystick().engaged);
    CHECK(g.heldKeys() == 0);
    CHECK(g.mode() == GestureClassifier::Multi);
    g.up(1, 100, 100, 100);
    g.up(2, 160, 100, 100);
    g.up(3, 220, 100, 100);
    CHECK(str(g.take()) == "overlay ");
    // held: fast forward, no key or space on the way
    g.down(1, 100, 100, 1000);
    g.down(2, 160, 100, 1010);
    g.down(3, 220, 100, 1060);
    g.update(1400);
    CHECK(str(g.take()) == "fast+ ");
    CHECK(g.fast());
    g.up(1, 100, 100, 1500);
    g.up(2, 160, 100, 1500);
    g.up(3, 220, 100, 1500);
    CHECK(str(g.take()) == "fast- ");
    // a third after the window is space, as on any running joystick
    g.down(1, 100, 100, 2000);
    g.down(2, 160, 100, 2010);
    g.update(2200);
    g.down(3, 220, 100, 2300);
    g.up(3, 220, 100, 2350);
    CHECK(str(g.take()) == "+57 ");
}

TEST_CASE("a finger far from the steering ones holds space from landing to lifting") {
    SUBCASE("third finger, even inside the window, and lifted late") {
        GestureClassifier g;
        g.down(1, 100, 100, 0);
        g.down(2, 160, 100, 10);
        g.down(3, 700, 500, 20);  // far from both
        CHECK(str(g.take()) == "+57 ");
        CHECK(g.joystick().engaged);
        g.update(2000);
        CHECK(g.take().empty());  // still held
        g.move(3, 600, 500, 2100);
        JoystickState j = g.joystick();
        g.move(1, 100, 100, 2200);
        CHECK(g.joystick() == j);  // it does not steer
        g.up(3, 600, 500, 2300);
        g.update(2400);
        CHECK(str(g.take()) == "-57 ");
        g.move(1, 140, 100, 2500);
        g.move(2, 200, 100, 2500);
        CHECK(str(g.take()) == "+205 ");
    }
    SUBCASE("a quick one is still a press the game can see") {
        GestureClassifier g;
        g.down(1, 100, 100, 0);
        g.down(2, 160, 100, 10);
        g.update(300);
        g.down(3, 700, 500, 400);
        g.up(3, 700, 500, 410);
        CHECK(str(g.take()) == "+57 ");
        g.update(420);
        CHECK(g.take().empty());
        g.update(460);
        CHECK(str(g.take()) == "-57 ");
    }
    SUBCASE("one finger left: the same with a second") {
        GestureClassifier g;
        g.down(1, 100, 100, 0);
        g.down(2, 160, 100, 10);
        g.up(2, 160, 100, 700);
        g.down(3, 700, 500, 800);
        CHECK(str(g.take()) == "+57 ");
        JoystickState j = g.joystick();
        g.update(1500);
        CHECK(g.take().empty());
        CHECK(g.joystick() == j);
        g.up(3, 700, 500, 1600);
        g.update(1700);
        CHECK(str(g.take()) == "-57 ");
        CHECK(g.mode() == GestureClassifier::Joystick);
    }
    SUBCASE("the steering fingers lift first: it holds on, the stick stays, the last one up ends it") {
        GestureClassifier g;
        g.down(1, 100, 100, 0);
        g.down(2, 160, 100, 10);
        g.update(300);
        g.down(3, 700, 500, 400);
        CHECK(str(g.take()) == "+57 ");
        JoystickState j = g.joystick();
        g.up(1, 100, 100, 500);
        g.up(2, 160, 100, 510);
        g.move(3, 720, 500, 520);
        CHECK(g.joystick() == j);
        CHECK(g.mode() == GestureClassifier::Joystick);
        g.up(3, 720, 500, 600);
        g.update(700);
        CHECK(str(g.take()) == "-57 ");
        CHECK(g.mode() == GestureClassifier::Idle);
    }
}

TEST_CASE("on a running joystick a fourth finger and later ones are not there") {
    for (int lifted = 3; lifted <= 4; lifted++) {
        CAPTURE(lifted);
        GestureClassifier g;
        g.down(1, 100, 100, 0);
        g.down(2, 160, 100, 10);
        g.update(300);
        g.move(1, 140, 100, 310);
        g.move(2, 200, 100, 310);
        CHECK(str(g.take()) == "+205 ");
        JoystickState j = g.joystick();
        g.down(3, 180, 160, 400);  // a tap may be going on
        g.down(4, 220, 160, 420);
        g.down(5, 260, 160, 440);
        g.down(6, 300, 160, 460);
        CHECK(g.joystick() == j);
        CHECK(g.mode() == GestureClassifier::Joystick);
        CHECK(g.take().empty());
        if (lifted == 3) {
            g.up(3, 180, 160, 450);
            CHECK(str(g.take()) == "+57 ");  // the third's tap still counts
        }
        g.up(6, 300, 160, 470);
        g.up(5, 260, 160, 480);
        g.up(4, 220, 160, 490);
        if (lifted == 4) g.up(3, 180, 160, 495);
        g.update(600);
        CHECK(g.mode() == GestureClassifier::Joystick);
        CHECK(g.joystick() == j);
        g.take();
        CHECK(g.heldKeys() == 1);
        // nothing else came: no box, no overlay, no click at the end
        g.up(1, 140, 100, 700);
        g.up(2, 200, 100, 710);
        CHECK(str(g.take()) == "-205 ");
        CHECK(!g.fast());
    }
}

TEST_CASE("three fingers held fast forward until fewer than three are down, nothing else fires") {
    GestureClassifier g;
    g.down(1, 10, 10, 0);
    g.down(2, 50, 10, 5);
    g.down(3, 90, 10, 10);
    g.update(100);  // not yet: a quick tap is the overlay's, a fourth or fifth finger may come
    CHECK(g.take().empty());
    CHECK(!g.fast());
    g.update(200);  // still a tap's time
    CHECK(g.take().empty());
    g.update(270);
    CHECK(str(g.take()) == "fast+ ");
    CHECK(g.fast());
    // held for a while, moving: no joystick, no click, no size panel
    g.update(2000);
    g.move(1, 200, 200, 2000);
    g.move(2, 240, 200, 2000);
    g.update(4000);
    CHECK(g.take().empty());
    // one lifts: off; the two left are not a space tap and nothing else starts
    g.up(3, 90, 10, 4100);
    CHECK(str(g.take()) == "fast- ");
    CHECK(!g.fast());
    g.down(3, 90, 10, 4150);  // put back: fast forward does not start again
    g.update(4500);
    g.up(1, 200, 200, 4510);
    g.up(2, 240, 200, 4510);
    g.up(3, 90, 10, 4520);
    g.update(4600);
    CHECK(g.take().empty());
    CHECK(g.mode() == GestureClassifier::Idle);
    // three that did not land together (the third much later): no fast forward
    g.down(1, 10, 10, 5000);
    g.down(2, 50, 10, 5005);
    g.update(5300);
    g.down(3, 90, 10, 5400);
    g.update(6000);
    CHECK(!g.fast());
    CHECK(g.take().empty());
}

TEST_CASE("a fourth finger cancels the three finger tap, a joystick and a held button") {
    GestureClassifier g;
    // quick four finger tap: no fast forward at all, no overlay
    g.down(1, 10, 10, 0);
    g.down(2, 50, 10, 5);
    g.down(3, 90, 10, 10);
    g.down(4, 130, 10, 20);
    g.update(60);
    g.up(1, 10, 10, 60);
    g.up(2, 50, 10, 60);
    g.up(3, 90, 10, 60);
    g.up(4, 130, 10, 60);
    // four are the save box, as five
    CHECK(str(g.take()) == "savebox ");
    // a joystick in progress lets go of its keys
    g.down(1, 100, 100, 1000);
    g.down(2, 140, 100, 1005);
    g.move(1, 160, 100, 1050);
    g.move(2, 200, 100, 1050);
    CHECK(str(g.take()) == "+205 ");
    g.down(3, 240, 160, 1100);  // a third finger close by this soon after ends the joystick
    g.down(4, 280, 160, 1110);
    g.update(1260);
    g.update(3000);  // no fast forward and no size panel come of it either
    CHECK(str(g.take()) == "-205 ");
    g.cancel(3100);
    CHECK(g.take().empty());
    // a held press goes up, and the rest of the touch does nothing
    g.down(1, 10, 10, 4000);
    g.update(4200);
    CHECK(str(g.take()) == "m10,10 D ");
    g.down(2, 50, 10, 4300);
    g.down(3, 90, 10, 4310);
    g.down(4, 130, 10, 4320);
    CHECK(str(g.take()) == "m-1,-1 U ");
    g.update(6470);
    CHECK(g.take().empty());
    CHECK(!g.fast());
}

static void downAll(GestureClassifier& g, const int (&order)[5], uint32_t t0, uint32_t gap) {
    for (int i = 0; i < 5; i++) {
        g.down(order[i], 100.0f + 40 * order[i], 300, t0 + gap * i);
        g.update(t0 + gap * i);
    }
}
static void upAll(GestureClassifier& g, const int (&order)[5], uint32_t t0, uint32_t gap) {
    for (int i = 0; i < 5; i++) {
        g.up(order[i], 100.0f + 40 * order[i], 300, t0 + gap * i);
        g.update(t0 + gap * i);
    }
}

TEST_CASE("five finger tap opens the save box, never fast forward, overlay or a click") {
    const int orders[][5] = {{1, 2, 3, 4, 5}, {5, 4, 3, 2, 1}, {3, 1, 5, 2, 4}};
    for (auto& o : orders) {
        GestureClassifier g;
        downAll(g, o, 1000, 25);  // the last lands 100 ms after the first
        CHECK(!g.fast());
        const int lift[5] = {o[2], o[0], o[4], o[1], o[3]};
        upAll(g, lift, 1200, 20);
        CHECK(str(g.take()) == "savebox ");
        CHECK(g.mode() == GestureClassifier::Idle);
        // and a plain click after it
        g.down(9, 50, 50, 2000);
        g.up(9, 50, 50, 2050);
        CHECK(str(g.take()) == "m50,50 D U ");
    }
}

TEST_CASE("a touch beginning off the picture is no click, but can become a joystick") {
    GestureClassifier g;
    g.moveOnLand = true;
    g.landingOutside();
    g.down(1, 5, 5, 0);
    g.move(1, 50, 5, 200);
    g.update(400);
    g.up(1, 50, 5, 450);
    CHECK(g.take().empty());
    g.landingOutside();
    g.down(1, 5, 5, 1000);
    g.down(2, 60, 5, 1020);
    CHECK(g.joystick().engaged);
    g.up(1, 5, 5, 1040);
    g.up(2, 60, 5, 1060);
    g.update(1200);
    CHECK(str(g.take()) == "+57 -57 ");
}

TEST_CASE("wide hands: five finger taps at any spread, three at twice the room") {
    {
        GestureClassifier g;
        const float xs[5] = {10, 790, 400, 20, 780};
        for (int i = 0; i < 5; i++) g.down(i + 1, xs[i], i % 2 ? 590 : 10, (uint32_t)i * 20);
        for (int i = 0; i < 5; i++) g.up(i + 1, xs[i], i % 2 ? 590 : 10, 200 + (uint32_t)i * 10);
        CHECK(str(g.take()) == "savebox ");
    }
    {
        GestureClassifier g;
        g.down(1, 100, 300, 0);
        g.down(2, 400, 300, 20);
        g.down(3, 300, 10, 40);
        g.move(3, 300, 60, 60);  // past the slop, inside twice it
        for (int i = 1; i <= 3; i++) g.up(i, 300, 60, 100 + (uint32_t)i);
        CHECK(str(g.take()) == "overlay ");
    }
}

TEST_CASE("five fingers: slow, moved, held or a late fifth are not the save box") {
    const int o[5] = {1, 2, 3, 4, 5};
    {
        // held too long: nothing at all (five fingers held is not fast forward either)
        GestureClassifier g;
        downAll(g, o, 0, 20);
        g.update(400);
        upAll(g, o, 700, 10);
        CHECK(g.take().empty());
    }
    {
        // a finger slid: still the box, nothing about it minds distance
        GestureClassifier g;
        downAll(g, o, 0, 20);
        g.move(3, 300, 360, 120);
        upAll(g, o, 200, 10);
        CHECK(str(g.take()) == "savebox ");
    }
    {
        // three held into fast forward, then a fourth and a fifth: still fast forward, no
        // box; the fourth is a plain mouse, the fifth is ignored
        GestureClassifier g;
        for (int i = 1; i <= 3; i++) g.down(i, 40.0f * i, 300, (uint32_t)i * 10);
        g.update(300);
        CHECK(str(g.take()) == "fast+ ");
        g.down(4, 200, 300, 310);
        g.down(5, 240, 300, 320);
        g.update(330);
        CHECK(str(g.take()) == "m200,300 D ");
        CHECK(g.fast());
        g.up(5, 240, 300, 360);
        g.up(4, 200, 300, 362);
        CHECK(str(g.take()) == "m200,300 U ");
        g.update(2000);
        CHECK(g.take().empty());  // three still down
        g.up(1, 40, 300, 2010);
        CHECK(str(g.take()) == "fast- ");
        for (int i = 2; i <= 3; i++) g.up(i, 40.0f * i, 300, 2020);
        CHECK(g.take().empty());
    }
    {
        // a finger lifted within the wait: no fast forward from that touch, even put back
        GestureClassifier g;
        for (int i = 1; i <= 3; i++) g.down(i, 40.0f * i, 300, (uint32_t)i * 10);
        g.update(100);
        g.up(3, 120, 300, 120);
        g.update(200);
        CHECK(g.take().empty());
        g.down(3, 120, 300, 250);
        g.update(1000);
        CHECK(g.take().empty());
        CHECK(!g.fast());
        g.cancel(1100);
        CHECK(g.take().empty());
    }
    {
        // a press already held before the fingers came: it goes up, no box
        GestureClassifier g;
        g.down(1, 40, 300, 0);
        g.update(160);
        CHECK(str(g.take()) == "m40,300 D ");
        for (int i = 2; i <= 5; i++) g.down(i, 40.0f * i, 300, 160 + (uint32_t)i * 10);
        CHECK(str(g.take()) == "m-1,-1 U ");
        for (int i = 1; i <= 5; i++) g.up(i, 40.0f * i, 300, 300);
        CHECK(g.take().empty());
    }
}

TEST_CASE("three and four finger gestures are unchanged next to the five finger tap") {
    GestureClassifier g;
    // three finger tap, then a three finger hold, landing in other orders
    g.down(3, 90, 10, 0);
    g.down(1, 10, 10, 10);
    g.down(2, 50, 10, 20);
    g.update(50);
    g.up(2, 50, 10, 100);
    g.up(3, 90, 10, 110);
    g.up(1, 10, 10, 120);
    CHECK(str(g.take()) == "overlay ");
    g.down(2, 50, 10, 1000);
    g.down(3, 90, 10, 1010);
    g.down(1, 10, 10, 1020);
    g.update(2600);
    CHECK(str(g.take()) == "fast+ ");
    g.up(1, 10, 10, 2700);
    CHECK(str(g.take()) == "fast- ");
    g.up(2, 50, 10, 2700);
    g.up(3, 90, 10, 2700);
    CHECK(g.take().empty());
    // three held, a fourth and fifth landing a little later but before fast forward starts:
    // neither fast forward, the panel nor the box (too slow for it)
    g.down(1, 10, 10, 5000);
    g.down(2, 50, 10, 5010);
    g.down(3, 90, 10, 5020);
    g.update(5100);
    g.down(4, 130, 10, 5120);
    g.down(5, 170, 10, 5130);
    g.update(7000);
    for (int i = 1; i <= 5; i++) g.up(i, 0, 0, 7100);
    CHECK(g.take().empty());
    // four fingers held still: nothing, in any landing order
    const int o[4] = {4, 2, 1, 3};
    for (int i = 0; i < 4; i++) g.down(o[i], 40.0f * o[i], 300, 8000 + (uint32_t)i * 15);
    g.update(9545);
    for (int i = 1; i <= 4; i++) g.up(i, 0, 0, 9600);
    CHECK(g.take().empty());
}

#include "platform/video.h"

using bloomoo::platform::Scaling;

static std::string rectText(SDL_FRect r) {
    char b[64];
    std::snprintf(b, sizeof b, "%g,%g %gx%g", r.x, r.y, r.w, r.h);
    return b;
}

TEST_CASE("scaling: where the picture goes in each mode") {
    using bloomoo::platform::pictureRect;
    auto at = [](int pw, int ph, Scaling m) { return rectText(pictureRect(pw, ph, 800, 600, m)); };
    // 2000x1400: integer 2x with bars all round, fit fills the height, stretch everything
    CHECK(at(2000, 1400, Scaling::Integer) == "200,100 1600x1200");
    CHECK(at(2000, 1400, Scaling::Fit) == "66,0 1867x1400");
    CHECK(at(2000, 1400, Scaling::Stretch) == "0,0 2000x1400");
    // exactly 2x: all three the same
    for (Scaling m : {Scaling::Integer, Scaling::Fit, Scaling::Stretch}) CHECK(at(1600, 1200, m) == "0,0 1600x1200");
    // smaller than the picture: integer has no whole multiple and falls back to fit
    CHECK(at(500, 500, Scaling::Integer) == "0,62 500x375");
    CHECK(at(500, 500, Scaling::Fit) == "0,62 500x375");
    CHECK(at(500, 500, Scaling::Stretch) == "0,0 500x500");
    CHECK(at(799, 600, Scaling::Integer) == "0,0 799x599");
    // odd sizes: centred on whole pixels, the odd one to the right and below
    CHECK(at(1001, 701, Scaling::Integer) == "100,50 800x600");
    CHECK(at(1001, 701, Scaling::Fit) == "33,0 935x701");
    CHECK(at(1001, 701, Scaling::Stretch) == "0,0 1001x701");
    // tall: bars above and below
    CHECK(at(1260, 2736, Scaling::Integer) == "230,1068 800x600");
    CHECK(at(1260, 2736, Scaling::Fit) == "0,895 1260x945");
}

TEST_CASE("scaling: a point of the window to the picture, over the bars too, at each density") {
    using bloomoo::platform::windowToPicture;
    int gx = 0, gy = 0;
    // a 1000x700 window at density d: the output is d times that
    auto map = [&](float wx, float wy, float d, Scaling m) {
        bool in = windowToPicture(wx, wy, 1000, 700, (int)(1000 * d), (int)(700 * d), 800, 600, m, gx, gy);
        return std::to_string(gx) + "," + std::to_string(gy) + (in ? "" : " out");
    };
    // density 1, integer 1x: bars on all four sides, 100 and 50 wide
    CHECK(map(100, 50, 1, Scaling::Integer) == "0,0");
    CHECK(map(10, 350, 1, Scaling::Integer) == "-90,300 out");
    CHECK(map(995, 350, 1, Scaling::Integer) == "895,300 out");
    CHECK(map(500, 5, 1, Scaling::Integer) == "400,-45 out");
    CHECK(map(500, 699, 1, Scaling::Integer) == "400,649 out");
    // density 1.5: 1500x1050, integer is still 1x of physical pixels, 350 and 225 of them around it
    CHECK(map(500, 350, 1.5f, Scaling::Integer) == "400,300");
    CHECK(map(0, 350, 1.5f, Scaling::Integer) == "-350,300 out");
    CHECK(map(1000, 0, 1.5f, Scaling::Integer) == "1150,-225 out");
    // density 2: 2000x1400, integer 2x (1600x1200 at 200,100)
    CHECK(map(100, 50, 2, Scaling::Integer) == "0,0");
    CHECK(map(0, 350, 2, Scaling::Integer) == "-100,300 out");
    CHECK(map(999, 699, 2, Scaling::Integer) == "899,649 out");
    // density 3: 3000x2100, integer 3x (2400x1800 at 300,150): the window's 1000 is 3000 physical
    CHECK(map(100, 50, 3, Scaling::Integer) == "0,0");
    CHECK(map(0, 0, 3, Scaling::Integer) == "-100,-50 out");
    CHECK(map(500, 350, 3, Scaling::Integer) == "400,300");
    // fit at each density: the same game point, the bars at the sides only (933x700 at 33)
    for (float d : {1.f, 1.5f, 2.f, 3.f}) {
        CHECK(map(500, 350, d, Scaling::Fit) == "400,300");
        CHECK(map(0, 350, d, Scaling::Fit) == "-29,300 out");
    }
    // stretch: no bars, each axis its own scale
    for (float d : {1.f, 1.5f, 2.f, 3.f}) {
        CHECK(map(0, 0, d, Scaling::Stretch) == "0,0");
        CHECK(map(999.9f, 699.9f, d, Scaling::Stretch) == "799,599");
        CHECK(map(500, 350, d, Scaling::Stretch) == "400,300");
    }
}

TEST_CASE("the default window: the display's scale, whole, less when it does not fit") {
    using bloomoo::platform::windowScaleFor;
    // a plain screen, a retina mac (2 pixels a point), 3x and 4x screens: 800x600 points, S times the pixels
    CHECK(windowScaleFor(1, 1, 1920, 1050, 800, 600) == 1);
    CHECK(windowScaleFor(2, 2, 1440, 875, 800, 600) == 2);
    CHECK(windowScaleFor(3, 3, 1280, 700, 800, 600) == 3);
    CHECK(windowScaleFor(4, 4, 1280, 700, 800, 600) == 4);
    // a scale of the content, pixels a point staying 1: the window grows in pixels
    CHECK(windowScaleFor(2, 1, 3840, 2100, 800, 600) == 2);
    // fractional: no scale, 800x600 pixels, the picture 1:1
    CHECK(windowScaleFor(1.1f, 1, 2560, 1400, 800, 600) == 1);
    CHECK(windowScaleFor(1.5f, 1, 2560, 1400, 800, 600) == 1);
    CHECK(windowScaleFor(1.6f, 1, 3840, 2100, 800, 600) == 1);
    CHECK(windowScaleFor(1.5f, 1.5f, 1700, 900, 800, 600) == 1);
    // the sizes in points: whole scales 800x600 points, fractional ones 800x600 pixels
    using bloomoo::platform::windowSizeFor;
    auto size = [](float scale, float density) {
        int w = 0, h = 0;
        windowSizeFor(scale, density, 100000, 100000, 800, 600, w, h);
        return std::to_string(w) + "x" + std::to_string(h);
    };
    CHECK(size(1, 1) == "800x600");
    CHECK(size(2, 2) == "800x600");
    CHECK(size(3, 3) == "800x600");
    CHECK(size(4, 4) == "800x600");
    CHECK(size(2, 1) == "1600x1200");
    CHECK(size(1.1f, 1) == "800x600");
    CHECK(size(1.6f, 1) == "800x600");
    CHECK(size(1.5f, 1.5f) == "533x400");
    CHECK(size(1.6f, 1.6f) == "500x375");
    // stepped down: 3x would be 2400x1800 pixels on a 1920x1040 area, 2x is 1600x1200, also too tall
    CHECK(windowScaleFor(3, 1, 1920, 1040, 800, 600) == 1);
    CHECK(windowScaleFor(3, 1, 2560, 1400, 800, 600) == 2);
    // never below 1, even where 1x does not fit
    CHECK(windowScaleFor(2, 1, 640, 480, 800, 600) == 1);
    CHECK(windowScaleFor(0.5f, 1, 1920, 1080, 800, 600) == 1);
}

TEST_CASE("scaling: the setting, never chosen is fit") {
    using bloomoo::platform::scalingFor;
    CHECK(scalingFor(-1) == Scaling::Fit);
    CHECK(scalingFor(0) == Scaling::Integer);
    CHECK(scalingFor(1) == Scaling::Fit);
    CHECK(scalingFor(2) == Scaling::Stretch);
    CHECK(scalingFor(7) == Scaling::Fit);
}

// css size x dpr 3 with ios landscape insets (notch sides 59-62, home indicator 21) or
// portrait (status bar on top, home indicator below)
TEST_CASE("fast forward: a fourth finger is a plain mouse, sped up; it ends with one of the three") {
    GestureClassifier g;
    g.down(1, 10, 10, 0);
    g.down(2, 50, 10, 5);
    g.down(3, 90, 10, 10);
    g.update(300);
    CHECK(str(g.take()) == "fast+ ");
    // a click
    g.down(4, 300, 200, 400);
    CHECK(str(g.take()) == "m300,200 D ");
    g.up(4, 300, 200, 450);
    CHECK(str(g.take()) == "m300,200 U ");
    CHECK(g.fast());
    // a drag
    g.down(5, 100, 100, 600);
    g.move(5, 140, 120, 620);
    g.move(5, 180, 140, 640);
    CHECK(str(g.take()) == "m100,100 D m140,120 m180,140 ");
    // one of the three lifts: fast forward ends, the mouse finger is let go with it
    g.up(2, 50, 10, 700);
    CHECK(str(g.take()) == "m180,140 U fast- ");
    CHECK(!g.fast());
    g.move(5, 200, 160, 720);
    g.up(5, 200, 160, 740);
    g.up(1, 10, 10, 750);
    g.up(3, 90, 10, 760);
    g.update(800);
    CHECK(g.take().empty());
    CHECK(g.heldKeys() == 0);
}

TEST_CASE("after a three finger tap or hold, one finger clicks again as usual") {
    GestureClassifier g;
    // tap (fingers lifted in any order, also the way a cancel arrives: one lift per finger)
    g.down(1, 10, 10, 0);
    g.down(2, 50, 10, 5);
    g.down(3, 90, 10, 10);
    g.up(2, 50, 10, 80);
    g.up(3, 90, 10, 90);
    g.up(1, 10, 10, 100);
    CHECK(str(g.take()) == "overlay ");
    CHECK(g.mode() == GestureClassifier::Idle);
    g.down(7, 100, 50, 500);
    g.up(7, 100, 50, 560);
    CHECK(str(g.take()) == "m100,50 D U ");
    // hold to fast forward, then a normal tap
    g.down(1, 10, 10, 1000);
    g.down(2, 50, 10, 1005);
    g.down(3, 90, 10, 1010);
    g.update(2600);
    g.up(1, 10, 10, 2700);
    g.up(2, 50, 10, 2700);
    g.up(3, 90, 10, 2700);
    CHECK(str(g.take()) == "fast+ fast- ");
    g.down(8, 200, 60, 3000);
    g.up(8, 200, 60, 3050);
    CHECK(str(g.take()) == "m200,60 D U ");
    // four held (nothing), then a normal tap
    for (int i = 1; i <= 4; i++) g.down(i, 40.0f * i, 10, 4000 + (uint32_t)i * 5);
    g.update(5600);
    for (int i = 1; i <= 4; i++) g.up(i, 40.0f * i, 10, 5700);
    CHECK(g.take().empty());
    g.down(8, 200, 60, 6000);
    g.up(8, 200, 60, 6050);
    CHECK(str(g.take()) == "m200,60 D U ");
    CHECK(!g.fast());
    CHECK(g.heldKeys() == 0);
}

TEST_CASE("pictureRect: fitted to the whole canvas and centred, the notch side ignored") {
    using bloomoo::platform::pictureRect;
    // iphone air landscape, 912x420 css at dpr 3: full height, bars only at the sides
    SDL_FRect r = pictureRect(2736, 1260, 800, 600, Scaling::Fit);
    CHECK(r.x == 528);
    CHECK(r.y == 0);
    CHECK(r.w == 1680);
    CHECK(r.h == 1260);
    // the second phone, 951x669 css: full height too, centred (the status pill may overlap)
    r = pictureRect(2853, 2007, 800, 600, Scaling::Fit);
    CHECK(r.h == 2007);
    CHECK(r.w == 2676);
    CHECK(r.y == 0);
    CHECK(r.x == doctest::Approx((2853 - 2676) / 2.0).epsilon(0.01));
    // iphone air portrait 420x912: full width, centred
    r = pictureRect(1260, 2736, 800, 600, Scaling::Fit);
    CHECK(r.x == 0);
    CHECK(r.w == 1260);
    CHECK(r.h == 945);
    CHECK(r.y == doctest::Approx((2736 - 945) / 2.0).epsilon(0.01));
    // desktop: an exact 2x, and a 16:9 letterbox
    r = pictureRect(1600, 1200, 800, 600, Scaling::Fit);
    CHECK(r.x == 0);
    CHECK(r.w == 1600);
    r = pictureRect(1920, 1080, 800, 600, Scaling::Fit);
    CHECK(r.w == 1440);
    CHECK(r.x == 240);
}

TEST_CASE("toGame: a resize nothing was drawn at yet still maps through the centred picture") {
    // the cold start case: the window grows to the page before the first frame is shown, and
    // the input that queued up meanwhile must land where the picture will be
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    REQUIRE(SDL_Init(SDL_INIT_VIDEO));
    {
        bloomoo::platform::Video v;
        REQUIRE(v.open(800, 600, "t"));
        SDL_SetWindowSize(v.window(), 1100, 600);
        SDL_SyncWindow(v.window());
        int w = 0, h = 0;
        SDL_GetWindowSize(v.window(), &w, &h);
        REQUIRE(w == 1100);
        // picture 800x600 at x 150
        int gx = -1, gy = -1;
        CHECK(v.toGame(150, 0, gx, gy));
        CHECK(gx == 0);
        CHECK(gy == 0);
        CHECK(v.toGame(550, 300, gx, gy));
        CHECK(gx == 400);
        CHECK(gy == 300);
        CHECK_FALSE(v.toGame(10, 10, gx, gy));
        CHECK((gx == -140 && gy == 10));
        // the scaling setting moves the picture and the mapping with it
        v.setScaling(Scaling::Stretch);
        CHECK(v.toGame(1099, 300, gx, gy));
        CHECK((gx == 799 && gy == 300));
        v.setScaling(Scaling::Fit);
        CHECK(v.toGame(150, 0, gx, gy));
        CHECK(gx == 0);
        v.close();
    }
    SDL_Quit();
}

// what the page's overlay is told (web/joystick.js): engaged only while the touch is a
// joystick, and the keys it lights are the arrow keys the events held down
struct JoyWatch {
    int sent = 0;  // arrow keys down so far, from the events
    int engagedFrames = 0;
    int litFrames[16] = {};  // frames shown with each set of keys
    bool mismatch = false;
    std::string changes;  // "on " / "off ", one per change
    bool was = false;
    Touch::Frame fn() {
        return [this](const GestureClassifier& g, const std::vector<GestureEvent>& evs) {
            for (auto& e : evs) {
                int bit = e.key == 0xcb ? 1 : e.key == 0xcd ? 2 : e.key == 0xc8 ? 4 : e.key == 0xd0 ? 8 : 0;
                if (e.type == GestureEvent::KeyDown) sent |= bit;
                if (e.type == GestureEvent::KeyUp) sent &= ~bit;
            }
            JoystickState j = g.joystick();
            if (j.engaged != was) changes += j.engaged ? "on " : "off ";
            was = j.engaged;
            // nothing but the joystick holds arrow keys, so the two always agree
            if (j.keys != sent) mismatch = true;
            if (j.engaged) {
                engagedFrames++;
                litFrames[j.keys]++;
            }
        };
    }
};

TEST_CASE("joystick state: engaged for a drag only, keys are the ones sent, origin where it started") {
    {
        // a quick two finger tap is space, with the joystick on for that moment
        GestureClassifier g;
        JoyWatch w;
        Touch tc;
        tc.d(1, 100, 100, 0).d(2, 160, 100, 40).m(1, 110, 104, 80).u(1, 110, 104, 150).u(2, 160, 100, 160);
        CHECK(tc.run(g, 400, w.fn()) == "+57 -57 ");
        CHECK(w.engagedFrames > 0);
    }
    {
        // a pinch out is the fullscreen's, the midpoint wandering off later steers
        GestureClassifier g;
        JoyWatch w;
        Touch tc;
        tc.d(1, 300, 300, 0).d(2, 400, 300, 5);
        tc.slide(1, 300, 300, 240, 300, 20, 120).slide(2, 400, 300, 460, 300, 20, 120);
        tc.slide(1, 240, 300, 240, 450, 140, 300).slide(2, 460, 300, 460, 450, 140, 300);
        tc.u(1, 240, 450, 320).u(2, 460, 450, 320);
        CHECK(tc.run(g, 500, w.fn()).rfind("fullscreen ", 0) == 0);
        CHECK(w.engagedFrames > 0);
    }
    {
        // a drag: engaged once the midpoint leaves the dead zone, right then right and down,
        // gone the frame a finger lifts
        GestureClassifier g;
        JoyWatch w;
        Touch tc;
        tc.d(1, 100, 100, 0).d(2, 160, 100, 30);
        tc.slide(1, 100, 100, 180, 100, 50, 250).slide(2, 160, 100, 240, 100, 50, 250);
        tc.slide(1, 180, 100, 180, 180, 270, 450).slide(2, 240, 100, 240, 180, 270, 450);
        tc.u(1, 180, 180, 500).u(2, 240, 180, 520);
        bool first = false;
        auto watch = w.fn();
        tc.run(g, 700, [&](const GestureClassifier& gc, const std::vector<GestureEvent>& evs) {
            watch(gc, evs);
            JoystickState j = gc.joystick();
            if (j.engaged && !first) {
                // measured from the midpoint as the second finger lands
                CHECK(j.ox == doctest::Approx(130));
                CHECK(j.oy == doctest::Approx(100));
                first = true;
            }
        });
        CHECK(first);
        CHECK_FALSE(w.mismatch);
        CHECK(w.changes == "on off ");
        CHECK(w.litFrames[JoystickState::Right] > 0);
        CHECK(w.litFrames[JoystickState::Right | JoystickState::Down] > 0);
        CHECK_FALSE(g.joystick().engaged);
    }
    {
        // the staggered drags of the landing test: every one shows, and shows what it sends
        for (uint32_t gap : {0u, 60u, 140u}) {
            GestureClassifier g;
            JoyWatch w;
            Touch tc;
            tc.d(1, 100, 200, 0).d(2, 150, 200, gap);
            tc.slide(1, 100, 200, 100, 120, gap + 20, gap + 200).slide(2, 150, 200, 150, 120, gap + 20, gap + 200);
            tc.slide(1, 100, 120, 30, 120, gap + 220, gap + 400).slide(2, 150, 120, 80, 120, gap + 220, gap + 400);
            tc.u(2, 80, 120, gap + 420).u(1, 30, 120, gap + 430);
            tc.run(g, gap + 600, w.fn());
            CHECK_FALSE(w.mismatch);
            CHECK(w.changes == "on off ");
            CHECK(w.litFrames[JoystickState::Up] > 0);
            CHECK(w.litFrames[JoystickState::Up | JoystickState::Left] > 0);
        }
    }
    {
        // back inside the dead zone: still engaged, nothing lit, nothing held
        GestureClassifier g;
        g.down(1, 100, 100, 0);
        g.down(2, 200, 100, 10);
        g.move(1, 140, 100, 30);
        g.move(2, 240, 100, 30);
        CHECK(g.joystick().keys == JoystickState::Right);
        g.move(1, 100, 100, 60);
        g.move(2, 200, 100, 60);
        JoystickState j = g.joystick();
        CHECK(j.engaged);
        CHECK(j.keys == 0);
        CHECK(j.x == doctest::Approx(150));
        CHECK(g.heldKeys() == 0);
    }
    {
        // a third finger soon after or a cancel: gone with the keys
        for (int k = 0; k < 3; k++) {
            GestureClassifier g;
            g.down(1, 100, 100, 0);
            g.down(2, 200, 100, 10);
            g.move(1, 100, 40, 30);
            g.move(2, 200, 40, 30);
            CHECK(g.joystick().keys == JoystickState::Up);
            if (k == 0) {
                g.down(3, 300, 100, 100);
            } else if (k == 1) {
                g.down(3, 300, 100, 1000);  // a stray one leaves it running, a fourth too
                CHECK(g.joystick().engaged);
                g.down(4, 350, 100, 1010);
                CHECK(g.joystick().engaged);
                continue;
            } else {
                g.cancel(100);
            }
            CHECK_FALSE(g.joystick().engaged);
            CHECK(g.joystick().keys == 0);
            CHECK(g.heldKeys() == 0);
        }
    }
}

TEST_CASE("joystick: runs until the last finger is up, one finger steers it, no jumps") {
    // the stick (what the overlay draws as the knob) at each step
    auto at = [](const GestureClassifier& g) {
        auto j = g.joystick();
        return std::to_string((int)j.x) + "," + std::to_string((int)j.y);
    };
    for (int first = 1; first <= 2; first++) {
        CAPTURE(first);
        GestureClassifier g;
        g.down(1, 100, 100, 0);
        g.down(2, 200, 100, 30);
        g.move(1, 140, 100, 40);
        g.move(2, 240, 100, 40);  // midpoint 190,100 from 150,100: right
        CHECK(str(g.take()) == "+205 ");
        CHECK(at(g) == "190,100");
        // either finger lifts: no jump, no key change, no click, still a joystick
        int keep = first == 1 ? 2 : 1;
        g.up(first, first == 1 ? 140 : 240, 100, 60);
        CHECK(g.take().empty());
        CHECK(g.joystick().engaged);
        CHECK(at(g) == "190,100");
        // the one left steers: up and to the left of the start
        float kx = keep == 1 ? 140 : 240;
        g.move(keep, kx - 90, 40, 80);  // stick 100,40 from 150,100: left and up
        CHECK(str(g.take()) == "+203 -205 +200 ");
        CHECK(at(g) == "100,40");
        // a finger back: still no jump, the two steer on together
        g.down(3, 160, 100, 100);
        CHECK(g.take().empty());
        CHECK(at(g) == "100,40");
        g.move(3, 200, 160, 110);
        g.move(keep, kx - 50, 100, 110);  // both +40,+60 from where they were
        CHECK(at(g) == "140,100");
        CHECK(str(g.take()) == "-203 -200 ");
        // the last finger up ends it, no click, no space
        g.up(keep, kx - 40, 100, 130);
        CHECK(g.joystick().engaged);
        g.up(3, 200, 160, 140);
        g.update(400);
        CHECK(!g.joystick().engaged);
        auto rest = g.take();
        for (auto& e : rest) CHECK(e.type != GestureEvent::MouseDown);
        CHECK(g.heldKeys() == 0);
    }
}

TEST_CASE("joystick: a quick third finger tap is space, the joystick goes on as it was") {
    // a joystick to the right on fingers 1 and 2, still held at 1300
    auto stickRight = [](GestureClassifier& g) {
        Touch tc;
        tc.d(1, 100, 100, 0).d(2, 160, 100, 30);
        tc.slide(1, 100, 100, 160, 100, 60, 200).slide(2, 160, 100, 220, 100, 60, 200);
        CHECK(tc.run(g, 300) == "+205 ");
        CHECK(g.mode() == GestureClassifier::Joystick);
    };
    // the joystick's centre and its stick
    auto at = [](const GestureClassifier& g) {
        auto j = g.joystick();
        return std::to_string((int)j.ox) + "," + std::to_string((int)j.oy) + " " + std::to_string((int)j.x) + "," +
               std::to_string((int)j.y) + " " + std::to_string(j.keys);
    };
    {
        // a tap: space down when it lifts, held 50 ms like the two finger tap's; the keys, the
        // centre and the stick stay as they were, and the joystick goes on
        GestureClassifier g;
        stickRight(g);
        std::string before = at(g);
        g.down(3, 300, 200, 1400);
        g.update(1400);
        g.move(3, 304, 198, 1450);
        g.update(1450);
        CHECK(g.take().empty());
        g.up(3, 304, 198, 1520);
        CHECK(str(g.take()) == "+57 ");
        CHECK(g.mode() == GestureClassifier::Joystick);
        CHECK(at(g) == before);
        g.update(1550);
        CHECK(g.take().empty());
        g.update(1570);
        CHECK(str(g.take()) == "-57 ");
        CHECK(at(g) == before);
        // the two fingers steer on, the last one up ends it, nothing else comes
        g.move(1, 160, 180, 2000);
        g.move(2, 220, 180, 2000);
        CHECK(str(g.take()) == "+208 ");
        g.up(1, 160, 180, 2100);
        CHECK(g.joystick().engaged);
        g.up(2, 220, 180, 2110);
        g.update(2300);
        CHECK(str(g.take()) == "-205 -208 ");
        CHECK(!g.joystick().engaged);
    }
    {
        // two taps, two spaces; never the overlay or the size panel, however long it all lasts
        GestureClassifier g;
        stickRight(g);
        g.down(3, 300, 200, 1400);
        g.up(3, 300, 200, 1480);
        g.update(1540);
        g.down(4, 320, 200, 1700);
        g.up(4, 320, 200, 1760);
        g.update(1820);
        g.update(4000);
        CHECK(str(g.take()) == "+57 -57 +57 -57 ");
        CHECK(g.mode() == GestureClassifier::Joystick);
        g.up(1, 160, 100, 4100);
        g.up(2, 220, 100, 4110);
        g.update(4400);
        CHECK(str(g.take()) == "-205 ");
    }
    for (int how = 0; how < 3; how++) {
        // held longer than a tap, moved, or still down when one of the two lifts (it steers
        // then): nothing, the joystick keeps going
        CAPTURE(how);
        GestureClassifier g;
        stickRight(g);
        std::string before = at(g);
        g.down(3, 300, 200, 1400);
        if (how == 0) {
            g.update(1700);
            g.up(3, 300, 200, 1950);
        } else if (how == 1) {
            g.move(3, 360, 200, 1450);
            g.up(3, 360, 200, 1480);
            CHECK(at(g) == before);
        } else {
            g.up(1, 160, 100, 1430);
            g.up(3, 300, 200, 1480);
        }
        g.update(2000);
        CHECK(g.take().empty());
        CHECK(g.mode() == GestureClassifier::Joystick);
        CHECK(g.heldKeys() == 1);
        CHECK(!g.fast());
    }
    {
        // a third finger within landMs of the second, before the joystick engaged, is still the
        // three finger touch that cancels it: keys up, no space, no overlay
        GestureClassifier g;
        Touch tc;
        tc.d(1, 100, 100, 0).d(2, 160, 100, 30);
        tc.m(1, 180, 100, 48).m(2, 240, 100, 48);
        tc.d(3, 260, 100, 100).u(3, 260, 100, 150);
        tc.u(1, 180, 100, 300).u(2, 240, 100, 310);
        CHECK(tc.run(g, 600) == "+205 -205 ");
    }
}

TEST_CASE("integer: whole multiples only, centred, fit below 1x") {
    using bloomoo::platform::pictureRect;
    SDL_FRect r = pictureRect(3000, 2000, 800, 600, Scaling::Integer);
    CHECK(r.w == 2400);
    CHECK(r.h == 1800);
    CHECK(r.x == 300);
    CHECK(r.y == 100);
    r = pictureRect(1599, 1199, 800, 600, Scaling::Integer);
    CHECK(r.w == 800);
    CHECK(r.x == 399);
    // no whole multiple fits: fit instead
    r = pictureRect(400, 300, 800, 600, Scaling::Integer);
    CHECK(r.w == 400);
    CHECK(r.x == 0);
    // the picture's own pixels map back whole
    r = pictureRect(1920, 1200, 800, 600, Scaling::Integer);
    CHECK(r.w == 1600);
    CHECK(r.x == 160);
}

TEST_CASE("the fullscreen keys") {
    using bloomoo::platform::isFullscreenKey;
    CHECK(isFullscreenKey(SDLK_F11, SDL_KMOD_NONE));
    CHECK(isFullscreenKey(SDLK_RETURN, SDL_KMOD_LALT));
    CHECK(isFullscreenKey(SDLK_RETURN, SDL_KMOD_RGUI));
    CHECK(isFullscreenKey(SDLK_KP_ENTER, SDL_KMOD_LGUI));
    CHECK_FALSE(isFullscreenKey(SDLK_RETURN, SDL_KMOD_NONE));
    CHECK_FALSE(isFullscreenKey(SDLK_SPACE, SDL_KMOD_LALT));
}

TEST_CASE("a pen and fingers share the mouse: the first to press has it") {
    using G = GestureEvent;
    MouseOwner m;
    // the pen first: a finger's click does not reach the mouse, its other gestures do
    CHECK(m.penMove());
    CHECK(m.penDown());
    CHECK_FALSE(m.finger(G::MouseMove));
    CHECK_FALSE(m.finger(G::MouseDown));
    CHECK_FALSE(m.finger(G::MouseUp));
    CHECK(m.finger(G::KeyDown));
    CHECK(m.penMove());
    CHECK(m.penUp());
    // the finger first: the pen waits, its lift is not one of the finger's
    CHECK(m.finger(G::MouseDown));
    CHECK_FALSE(m.penDown());
    CHECK_FALSE(m.penMove());
    CHECK_FALSE(m.penUp());
    CHECK(m.finger(G::MouseMove));
    CHECK(m.finger(G::MouseUp));
    // and both free again
    CHECK(m.penDown());
    CHECK(m.penUp());
    CHECK(m.finger(G::MouseDown));
    CHECK(m.finger(G::MouseUp));
    // a lift with no press goes nowhere
    CHECK_FALSE(m.finger(G::MouseUp));
    CHECK_FALSE(m.penUp());
}

TEST_CASE("one finger left on the joystick: a quick tap of a second finger is space, nothing else") {
    GestureClassifier g;
    // two fingers into the joystick, going right
    g.down(1, 100, 100, 0);
    g.down(2, 200, 100, 10);
    g.move(1, 140, 100, 30);
    g.move(2, 240, 100, 30);
    CHECK(str(g.take()) == "+205 ");
    CHECK(g.mode() == GestureClassifier::Joystick);
    // one lifts: the other drives it, the key stays down
    g.up(1, 140, 100, 100);
    CHECK(g.take().empty());
    CHECK(g.mode() == GestureClassifier::Joystick);
    JoystickState before = g.joystick();
    CHECK(before.keys == JoystickState::Right);

    SUBCASE("the tap: space down and up, the stick and the keys as they were, no click") {
        g.down(3, 300, 200, 1000);
        g.move(3, 305, 202, 1020);  // a tap is never quite still
        CHECK(g.joystick() == before);
        g.up(3, 305, 202, 1060);
        CHECK(str(g.take()) == "+57 ");
        CHECK(g.mode() == GestureClassifier::Joystick);
        CHECK(g.joystick() == before);
        g.update(1200);
        CHECK(str(g.take()) == "-57 ");
        // the driving finger goes on from where it was
        g.move(2, 240, 60, 1300);
        CHECK(str(g.take()) == "+200 ");
        // and taps again
        g.down(4, 300, 200, 1400);
        g.up(4, 300, 200, 1450);
        CHECK(str(g.take()) == "+57 ");
        g.update(1600);
        CHECK(str(g.take()) == "-57 ");
        // the last finger up ends it
        g.up(2, 240, 60, 1700);
        CHECK(str(g.take()) == "-205 -200 ");
        CHECK(g.mode() == GestureClassifier::Idle);
    }
    SUBCASE("held too long: no space, it steers from then on, the stick does not jump") {
        g.down(3, 300, 200, 1000);
        g.update(1600);
        CHECK(g.take().empty());
        CHECK(g.joystick() == before);
        g.up(3, 300, 200, 1700);
        CHECK(g.take().empty());
        CHECK(g.joystick() == before);
    }
    SUBCASE("slid away: no space, it steers as a second finger does") {
        g.down(3, 300, 200, 1000);
        g.move(3, 320, 200, 1010);  // inside the slop: nothing moves
        CHECK(g.joystick() == before);
        g.move(3, 360, 200, 1020);  // past it: half of this move, the midpoint of two fingers
        CHECK(g.joystick().x == doctest::Approx(before.x + 20));
        g.up(3, 360, 200, 1060);
        auto rest = g.take();
        CHECK(str(rest).find("57") == std::string::npos);
        CHECK(g.mode() == GestureClassifier::Joystick);
    }
    SUBCASE("the driving finger lifts first: the other drives, no space") {
        g.down(3, 300, 200, 1000);
        g.up(2, 240, 100, 1020);
        CHECK(g.joystick() == before);
        CHECK(g.mode() == GestureClassifier::Joystick);
        g.up(3, 300, 200, 1060);
        CHECK(str(g.take()) == "-205 ");
    }
    SUBCASE("a third finger during the tap: the joystick stays") {
        g.down(3, 300, 200, 1000);
        g.down(4, 600, 400, 1010);
        CHECK(g.mode() == GestureClassifier::Joystick);
        CHECK(g.joystick() == before);
    }
}

TEST_CASE("the owner's joystick: held, a third finger's tap, either finger lifted, taps and holds after") {
    auto space = [](GestureClassifier& g, int64_t id, uint32_t t) {
        g.down(id, 200, 120, t);
        g.move(id, 203, 121, t + 20);
        JoystickState j = g.joystick();
        g.up(id, 203, 121, t + 60);
        CHECK(str(g.take()) == "+57 ");
        CHECK(g.joystick() == j);
        CHECK(g.mode() == GestureClassifier::Joystick);
        g.update(t + 150);
        CHECK(str(g.take()) == "-57 ");
    };
    for (int lifted = 1; lifted <= 2; lifted++) {
        CAPTURE(lifted);
        int keep = lifted == 1 ? 2 : 1;
        GestureClassifier g;
        g.down(1, 100, 100, 0);
        g.down(2, 200, 100, 30);
        // 1: two fingers, not moved, are the joystick at once
        CHECK(g.mode() == GestureClassifier::Joystick);
        g.update(300);
        CHECK(g.mode() == GestureClassifier::Joystick);
        CHECK(g.joystick().engaged);
        CHECK(g.take().empty());
        // 2: a third finger's tap, many of them, and one right after another
        space(g, 3, 400);
        space(g, 4, 600);
        space(g, 5, 720);
        // no fast forward, no overlay, no click came of it
        CHECK_FALSE(g.fast());
        // the joystick still works
        g.move(1, 140, 100, 900);
        g.move(2, 240, 100, 900);
        CHECK(str(g.take()) == "+205 ");
        JoystickState two = g.joystick();
        // 3: either one lifts: still the joystick, the other drives it
        g.up(lifted, lifted == 1 ? 140 : 240, 100, 1000);
        CHECK(g.take().empty());
        CHECK(g.joystick() == two);
        float kx = keep == 1 ? 140 : 240;
        g.move(keep, kx, 40, 1100);
        // straight up: the diagonal's right goes (diagonals are 20 degrees wide)
        CHECK(str(g.take()) == "-205 +200 ");
        JoystickState one = g.joystick();
        // 4: a second finger's tap, 5: as many as wanted
        space(g, 6, 1200);
        space(g, 7, 1400);
        space(g, 8, 1520);
        CHECK(g.joystick() == one);
        // 5: a second finger staying doesn't end it, and lifts again without a space
        g.down(9, 200, 120, 1700);
        g.update(2300);
        CHECK(g.mode() == GestureClassifier::Joystick);
        CHECK(g.joystick() == one);
        CHECK(g.take().empty());
        // now two drive, a third's tap is still space
        space(g, 10, 2400);
        g.up(9, 200, 120, 2600);
        CHECK(g.take().empty());
        CHECK(g.joystick() == one);
        // and it goes on with one
        space(g, 11, 2700);
        g.move(keep, kx, 100, 2900);
        CHECK(str(g.take()) == "+205 -200 ");
        // only the last finger up ends it, and no click comes of that
        g.up(keep, kx, 100, 3000);
        CHECK(str(g.take()) == "-205 ");
        CHECK(g.mode() == GestureClassifier::Idle);
    }
}

TEST_CASE("two fingers slowly tapped: still space though the joystick had begun") {
    GestureClassifier g;
    g.down(1, 100, 100, 0);
    g.down(2, 200, 100, 30);
    g.update(300);
    CHECK(g.mode() == GestureClassifier::Joystick);
    g.up(1, 100, 100, 400);
    g.up(2, 200, 100, 420);
    CHECK(str(g.take()) == "+57 ");
}

TEST_CASE("two fingers held long and lifted: no space") {
    GestureClassifier g;
    g.down(1, 100, 100, 0);
    g.down(2, 200, 100, 30);
    g.update(300);
    g.up(1, 100, 100, 900);
    g.up(2, 200, 100, 920);
    CHECK(g.take().empty());
}

TEST_CASE("two finger joystick: every degree, diagonals 20 wide round 45, 135, 225 and 315") {
    for (int deg = 0; deg < 360; deg++) {
        if (deg % 45 == 35 % 45 || deg % 90 == 35 || deg % 90 == 55) continue;  // the edges themselves
        GestureClassifier g;
        g.down(1, 350, 300, 0);
        g.down(2, 450, 300, 10);
        double r = deg * 3.14159265358979 / 180, dx = 100 * std::cos(r), dy = -100 * std::sin(r);
        g.move(1, (float)(350 + dx), (float)(300 + dy), 30);
        g.move(2, (float)(450 + dx), (float)(300 + dy), 30);
        auto ev = g.take();
        int keys = 0;
        for (auto& e : ev)
            if (e.type == GestureEvent::KeyDown) keys++;
        int inQuarter = deg % 90;
        bool diagonal = inQuarter > 35 && inQuarter < 55;
        INFO("degrees " << deg);
        CHECK(keys == (diagonal ? 2 : 1));
    }
}

// a cursor warp (MOUSE^SETPOSITION, Video::toWindow) and the pointer's motion back through windowToPicture: the
// same game pixel under every scaling, density and window size; a system that puts the pointer on whole points
// (or half points on a retina screen) lands at most one pixel off, which app_main.cpp takes as the warp's own motion
TEST_CASE("a warp's point comes back as the same game pixel, rounded to the window's points within one") {
    using namespace bloomoo::platform;
    const struct { int ww, wh; float d; } wins[] = {{800, 600, 1}, {1000, 700, 1}, {1000, 700, 2}, {1440, 900, 2},
                                                    {1512, 982, 2}, {1366, 768, 1}, {640, 480, 2}, {1179, 2556 / 3, 3}};
    for (auto m : {Scaling::Integer, Scaling::Fit, Scaling::Stretch})
        for (auto& w : wins) {
            const int pw = (int)(w.ww * w.d), ph = (int)(w.wh * w.d);
            for (int gy = 0; gy < 600; gy += 7)
                for (int gx = 0; gx < 800; gx += 9) {
                    float wx = 0, wy = 0;
                    pictureToWindow(gx, gy, w.ww, w.wh, pw, ph, 800, 600, m, wx, wy);
                    int bx = -1, by = -1;
                    windowToPicture(wx, wy, w.ww, w.wh, pw, ph, 800, 600, m, bx, by);
                    REQUIRE(bx == gx);
                    REQUIRE(by == gy);
                    for (float step : {1.0f, 1.0f / w.d}) {
                        windowToPicture(std::round(wx / step) * step, std::round(wy / step) * step, w.ww, w.wh, pw, ph, 800, 600, m, bx, by);
                        REQUIRE(std::abs(bx - gx) <= 1);
                        REQUIRE(std::abs(by - gy) <= 1);
                    }
                }
        }
}
