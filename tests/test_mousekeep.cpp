// the game's mouse kept with the pointer where the game does not hear it (platform/mousekeep.h): the
// box closing, magic ending, a state loading from the box. every position the game's mouse takes is recorded
#include <doctest.h>

#include "engine/game.h"
#include "engine/input.h"
#include "engine/state/container.h"
#include "engine/state/savestate.h"
#include "engine/timers.h"
#include "gfx/canvas.h"
#include "objects/behaviour.h"
#include "platform/mousekeep.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

using namespace bloomoo;
using platform::MouseKeep;
using platform::PointerLock;

namespace {
struct RicScope {
    const engine::GameProfile* was;
    RicScope() : was(engine::swapGame(&engine::gameRic)) {}
    ~RicScope() { engine::swapGame(was); }
};
struct Moves : engine::MouseListener {
    std::vector<std::pair<int, int>> seen;
    bool onMouseMove(int x, int y) override { return seen.push_back({x, y}), false; }
    bool onClick(int, int, int) override { return false; }
    bool onRelease(int, int, int) override { return false; }
    bool onDblClick(int, int) override { return false; }
};
// a pass of ric's loop: the exe's poll
struct Game {
    engine::ManualClock clk;
    engine::Input in{clk};
    gfx::Canvas cv;
    Moves moves;
    std::vector<std::pair<int, int>> warps;
    // every point the game's mouse was at, a pass at a time, when it changed
    std::vector<std::pair<int, int>> positions;
    Game() {
        in.addMouseListener(&moves, 5);
        in.warpCursor = [this](int x, int y) { warps.push_back({x, y}); };
    }
    void pass() {
        in.passBegins();
        in.pollMouseDirect(cv);
        std::pair<int, int> p{in.mouseX(), in.mouseY()};
        if (positions.empty() || positions.back() != p) positions.push_back(p);
    }
};
}

TEST_CASE("the box closes: the game's mouse to the pointer over it, as a move; magic gets its warp's point back") {
    RicScope ric;
    Game g;
    MouseKeep keep;
    g.in.mouseMoved(100, 200);
    g.pass();
    // the box opens, the pointer goes far over it: the game hears nothing
    CHECK_FALSE(keep.frame(g.in, {.box = true, .pointerKnown = true, .pointerX = 700, .pointerY = 500}));
    g.pass();
    CHECK(g.in.mouseX() == 100);
    g.moves.seen.clear();
    // it closes: the next pass has the game's mouse at the pointer, told as one move. the frame it closes in is
    // told so (app_main.cpp runs a pass in it before it shows a picture: ric's G_CURSOR comes from that pass's
    // ONMOVE)
    CHECK(keep.frame(g.in, {.box = false, .pointerKnown = true, .pointerX = 700, .pointerY = 500}));
    g.pass();
    CHECK(g.in.mouseX() == 700);
    CHECK(g.in.mouseY() == 500);
    CHECK(g.moves.seen == std::vector<std::pair<int, int>>{{700, 500}});
    CHECK(g.warps.empty());

    // in magic (recentring): the pointer back at the script's last SETPOSITION point, no move
    g.in.setCursorPos(400, 300);
    g.pass();
    g.moves.seen.clear();
    g.warps.clear();
    keep.frame(g.in, {.box = true, .recentred = true, .cursorX = 250, .cursorY = 260, .pointerKnown = true, .pointerX = 10, .pointerY = 10});
    keep.frame(g.in, {.box = false, .recentred = true, .cursorX = 250, .cursorY = 260, .pointerKnown = true, .pointerX = 10, .pointerY = 10});
    g.pass();
    CHECK(g.warps == std::vector<std::pair<int, int>>{{400, 300}});
    CHECK(g.in.mouseX() == 400);
    CHECK(g.moves.seen.empty());
}

TEST_CASE("magic ends: the pointer to the wand's last place, the next scene hears it there; strict: no move") {
    for (bool strict : {false, true}) {
        bool was = objects::strictMode();
        objects::strictMode() = strict;
        RicScope ric;
        Game g;
        MouseKeep keep;
        g.in.setCursorPos(400, 300);
        keep.frame(g.in, {.recentred = true, .cursorX = 613, .cursorY = 77});
        g.pass();
        g.moves.seen.clear();
        g.warps.clear();
        // the goto ARCADE: no longer recentred
        keep.frame(g.in, {.recentred = false, .pointerKnown = true, .pointerX = 400, .pointerY = 300});
        g.pass();
        if (strict) {
            CHECK(g.warps.empty());
            CHECK(g.moves.seen.empty());
            CHECK(g.in.mouseX() == 400);
        } else {
            CHECK(g.warps == std::vector<std::pair<int, int>>{{613, 77}});
            CHECK(g.moves.seen == std::vector<std::pair<int, int>>{{613, 77}});
            CHECK(g.in.mouseX() == 613);
        }
        objects::strictMode() = was;
    }
}

TEST_CASE("a state saved from the box keeps the game's point; loaded from it, the mouse changes once, to the saved point") {
    RicScope ric;
    // the running game: its mouse at 120,140, the box opens, the pointer over it at 690,30
    Game g;
    MouseKeep keep;
    g.in.mouseMoved(120, 140);
    g.pass();
    keep.frame(g.in, {.box = true, .pointerKnown = true, .pointerX = 690, .pointerY = 30});
    g.pass();
    // save: what state::save writes into state.json (the game's own mouse, the box's moves never reach it)
    engine::state::Meta saved;
    saved.hasMouse = true;
    saved.mouseX = g.in.mouseX();
    saved.mouseY = g.in.mouseY();
    CHECK(saved.mouseX == 120);
    CHECK(saved.mouseY == 140);

    // load from the box (a state saved before at 333,444): the box closes as it ends the game, no move to its pointer
    engine::state::Meta other;
    other.hasMouse = true;
    other.mouseX = 333;
    other.mouseY = 444;
    CHECK_FALSE(keep.frame(g.in, {.box = false, .leaving = true, .pointerKnown = true, .pointerX = 690, .pointerY = 30}));
    CHECK(g.in.mouseX() == 120);

    // the game that comes: the pointer warped before the start, then the state's input (the state's own point,
    // INPT), then state::placeMouse after the start: one change of the game's mouse, one warp target
    Game n;
    std::vector<std::pair<int, int>> pointer;  // where the system's pointer was put
    CHECK(MouseKeep::beforeStart(other, [&](int x, int y) { pointer.push_back({x, y}); }));
    n.in.placeMouse(333, 444);
    CHECK(engine::state::placeMouse(n.in, other));
    for (int i = 0; i < 3; i++) n.pass();
    CHECK(n.positions == std::vector<std::pair<int, int>>{{333, 444}});
    for (auto& w : n.warps) pointer.push_back(w);
    CHECK(pointer == std::vector<std::pair<int, int>>{{333, 444}, {333, 444}});

    // a state of before: no warp
    engine::state::Meta old;
    CHECK_FALSE(MouseKeep::beforeStart(old, [&](int, int) { FAIL("no warp"); }));
}

// a state loaded while magic ran, or a magic state loaded from another scene:
// each run of the game has a keep of its own (app_main.cpp), the state's
// point wins, the mouse changes once, to it, and the pointer is put only there
TEST_CASE("a state loaded from magic into a plain scene, and from a plain scene into magic: the saved point wins") {
    RicScope ric;
    engine::state::Meta st;
    st.hasMouse = true;
    st.mouseX = 333;
    st.mouseY = 444;
    // (a) the run that ends: magic, the wand at 613,77
    {
        Game old;
        MouseKeep oldKeep;
        old.in.setCursorPos(400, 300);
        oldKeep.frame(old.in, {.recentred = true, .cursorX = 613, .cursorY = 77});
        // the run that comes, in a plain scene, with a keep of its own
        Game n;
        MouseKeep keep;
        n.in.placeMouse(st.mouseX, st.mouseY);  // INPT
        CHECK(engine::state::placeMouse(n.in, st));
        for (int i = 0; i < 3; i++) {
            keep.frame(n.in, {.recentred = false, .pointerKnown = true, .pointerX = 333, .pointerY = 444});
            n.pass();
        }
        CHECK(n.positions == std::vector<std::pair<int, int>>{{333, 444}});
        CHECK(n.warps == std::vector<std::pair<int, int>>{{333, 444}});
        // the old run's keep carried over would have sent the pointer to that run's wand
        Game c;
        c.in.placeMouse(st.mouseX, st.mouseY);
        oldKeep.frame(c.in, {.recentred = false});
        CHECK(c.warps == std::vector<std::pair<int, int>>{{613, 77}});
    }
    // (b) into magic: the state's wand where it was (the script's VARICURSOR, restored with the scene), the game's
    // mouse at the state's point, nothing moved by the keep
    {
        Game n;
        MouseKeep keep;
        n.in.placeMouse(st.mouseX, st.mouseY);
        CHECK(engine::state::placeMouse(n.in, st));
        for (int i = 0; i < 3; i++) {
            keep.frame(n.in, {.recentred = true, .cursorX = 250, .cursorY = 260});
            n.pass();
        }
        CHECK(n.positions == std::vector<std::pair<int, int>>{{333, 444}});
        CHECK(n.warps == std::vector<std::pair<int, int>>{{333, 444}});
    }
}

// the box's hover from the real pointer as it opens (after a load the game's mouse is the state's point;
// the box lit the button there with the pointer elsewhere until a move)
TEST_CASE("the box opens at the real pointer, the game's mouse only without one") {
    RicScope ric;
    Game g;
    // a state's point
    g.in.placeMouse(500, 400);
    MouseKeep::Frame f;
    int x = 0, y = 0;
    // a finger, a scripted run: the game's mouse
    MouseKeep::boxPoint(f, g.in, x, y);
    CHECK(x == 500);
    CHECK(y == 400);
    // a mouse in the window elsewhere: there
    f.pointerKnown = true, f.pointerX = 120, f.pointerY = 80;
    MouseKeep::boxPoint(f, g.in, x, y);
    CHECK(x == 120);
    CHECK(y == 80);
}

namespace {
// macos's pointer as sdl 3.4.18 drives it, for PointerLock's stubs: the system's pointer (where it is, shown or not)
// and sdl's own point. taking the lock warps the pointer to the window's centre while it is still shown and then
// hides it (SDL_cocoamouse.m :379, :392); letting go shows it where it is (:394), then warps it to sdl's point
// (SDL_mouse.c :1393); a warp in relative mode moves sdl's point alone (:1271-1283). every place it was seen at is kept
struct MacPointer {
    const float cx = 400, cy = 300;  // the window's centre
    bool relative = false, sdlVisible = true;
    float px = 100, py = 100;  // the system's pointer
    float sx = 100, sy = 100;  // sdl's point
    uint64_t clock = 1000;
    std::vector<std::string> calls;
    std::vector<std::pair<float, float>> seenAt;
    void seen() {
        if (!relative && sdlVisible && (seenAt.empty() || seenAt.back() != std::make_pair(px, py))) seenAt.push_back({px, py});
    }
    bool seenAtCentre() const {
        for (auto& p : seenAt)
            if (p.first == cx && p.second == cy) return true;
        return false;
    }
    // a relative move: sdl's point goes its own way, the pointer stays parked
    void moveLocked(float dx, float dy) { sx += dx, sy += dy; }
    // sdl's own let go (another app's focus: SDL_keyboard.c :370)
    void sdlLetsGo() {
        relative = false;
        seen();
        px = sx, py = sy;
        seen();
    }
    PointerLock::Ops ops() {
        PointerLock::Ops o;
        o.relative = [this](bool on) {
            calls.push_back(on ? "lock" : "release");
            if (on) {
                px = cx, py = cy;
                seen();
                relative = true;
            } else {
                sdlLetsGo();
            }
            return true;
        };
        o.warp = [this](float x, float y) {
            calls.push_back("warp");
            sx = x, sy = y;
            if (!relative) px = x, py = y, seen();
        };
        o.park = [this](float x, float y) {
            calls.push_back("park");
            px = x, py = y;
            seen();
        };
        o.visible = [this] { return sdlVisible; };
        o.hide = [this] {
            calls.push_back("hide");
            sdlVisible = false;
        };
        o.show = [this] {
            calls.push_back("show");
            sdlVisible = true;
            seen();
        };
        o.now = [this] { return clock; };
        return o;
    }
};
}

// the lock let go before the pointer
// was put at the wand showed it where sdl had parked it; the box's hand drew at the game's mouse, magic's 400,300
TEST_CASE("magic's lock: the system's pointer never shown at the parked centre, the box's first hand at the wand") {
    const float wandX = 610, wandY = 140;
    SUBCASE("the order before: let go, then the warp to the wand: shown at the centre") {
        MacPointer mac;
        auto o = mac.ops();
        o.relative(true);
        mac.moveLocked(37, -12);
        o.relative(false);
        o.warp(wandX, wandY);
        CHECK(mac.seenAtCentre());
    }
    SUBCASE("taken hidden, let go with the pointer at the wand first, shown the frame after") {
        MacPointer mac;
        PointerLock lock(mac.ops());
        // magic starts: the cursor hidden a frame before the lock is taken (sdl's warp to the centre moves it hidden)
        CHECK_FALSE(lock.take(300, 200));
        CHECK(lock.holdsHidden());
        CHECK_FALSE(mac.sdlVisible);
        lock.frame();
        CHECK(lock.take(300, 200));
        CHECK(lock.locked());
        CHECK_FALSE(lock.holdsHidden());
        // the moves: sdl's point its own way, kept at the wand
        mac.moveLocked(37, -12);
        lock.follow(wandX, wandY);
        mac.moveLocked(-80, 5);
        CHECK(mac.sx == wandX - 80);
        lock.follow(wandX, wandY);  // (the same point: no warp)
        lock.follow(wandX + 1, wandY);
        lock.follow(wandX, wandY);
        // escape: the box up, the lock let go in that frame
        mac.clock = 5000;
        mac.calls.clear();
        CHECK(lock.release(wandX, wandY));
        CHECK_FALSE(lock.locked());
        // hidden over the let go, the window's ::ShowCursor waits a frame
        CHECK(lock.holdsHidden());
        CHECK_FALSE(mac.sdlVisible);
        CHECK(mac.px == wandX);
        CHECK(mac.py == wandY);
        lock.frame();
        CHECK(mac.sdlVisible);
        CHECK_FALSE(lock.holdsHidden());
        CHECK(mac.calls == std::vector<std::string>{"hide", "warp", "park", "release", "show"});
        // from the hide before the lock on, the pointer was seen once: at the wand, never at the centre
        CHECK_FALSE(mac.seenAtCentre());
        REQUIRE(mac.seenAt.size() == 1);
        CHECK(mac.seenAt.back() == std::make_pair(wandX, wandY));
        // the box's moves: none made before the let go (macos's carry the parked point), the warp's after it
        CHECK_FALSE(lock.boxTakes(4999));
        CHECK(lock.boxTakes(5000));
    }
    SUBCASE("another app's focus: sdl lets go by itself, at the wand followed; the lock's let go after it shows nothing new") {
        MacPointer mac;
        mac.sdlVisible = false;  // (hidden already: taken at once)
        PointerLock lock(mac.ops());
        REQUIRE(lock.take(300, 200));
        mac.sdlVisible = true;
        // the box's moves: none while locked
        CHECK_FALSE(lock.boxTakes(1u << 30));
        mac.moveLocked(55, 55);
        lock.follow(wandX, wandY);
        mac.sdlLetsGo();
        CHECK_FALSE(mac.seenAtCentre());
        CHECK(mac.px == wandX);
        CHECK(lock.release(wandX, wandY));
        lock.frame();
        CHECK_FALSE(mac.seenAtCentre());
        CHECK(mac.seenAt.back() == std::make_pair(wandX, wandY));
    }
    SUBCASE("the scene ends: let go at the wand last followed") {
        MacPointer mac;
        PointerLock lock(mac.ops());
        lock.take(0, 0);
        REQUIRE(lock.take(0, 0));
        lock.follow(wandX, wandY);
        float x = 0, y = 0;
        REQUIRE(lock.point(x, y));
        CHECK(lock.release(x, y));
        lock.frame();
        CHECK_FALSE(mac.seenAtCentre());
        CHECK(mac.seenAt.back() == std::make_pair(wandX, wandY));
    }
    SUBCASE("a lock no longer wanted before it was taken: its cursor shown again") {
        MacPointer mac;
        PointerLock lock(mac.ops());
        CHECK_FALSE(lock.take(0, 0));
        lock.cancelTake();
        CHECK(mac.sdlVisible);
        CHECK_FALSE(lock.holdsHidden());
        CHECK(mac.calls == std::vector<std::string>{"hide", "show"});
    }
    SUBCASE("the box's hand: at the wand from its first picture, not at the game's 400,300") {
        RicScope ric;
        Game g;
        // magic's ONMOVE warped the game's mouse to 400,300; the wand is elsewhere
        g.in.placeMouse(400, 300);
        MouseKeep::Frame f;
        f.recentred = true, f.cursorX = 610, f.cursorY = 140;
        f.pointerKnown = true, f.pointerX = 400, f.pointerY = 300;
        int x = 0, y = 0;
        MouseKeep::boxPoint(f, g.in, x, y);
        CHECK(x == 610);
        CHECK(y == 140);
        // the moves the box is handed after it opens: a locked one stamped before the let go (the parked centre) goes,
        // the warp's own (at the wand) is taken
        MacPointer mac;
        mac.sdlVisible = false;
        PointerLock lock(mac.ops());
        REQUIRE(lock.take(400, 300));
        mac.clock = 9000;
        REQUIRE(lock.release(610, 140));
        int handX = x, handY = y;
        const struct {
            uint64_t ts;
            int x, y;
        } moves[] = {{8990, 400, 300}, {9001, 610, 140}};
        bool first = true;
        for (auto& m : moves) {
            if (!lock.boxTakes(m.ts)) continue;
            handX = m.x, handY = m.y;
            if (first) {
                CHECK(handX == 610);
                CHECK(handY == 140);
                first = false;
            }
        }
        CHECK(handX == 610);
        CHECK(handY == 140);
    }
}

namespace {
// magic's MOUSE:ONMOVE (Magic.cnv:1305): the wand goes by the mouse's way from 400,300, kept in 0..800 / 0..600, and
// the mouse is put back (MOUSE^SETPOSITION(400,300)). its picture is 800 by 600: a wand at 800 or 600 is off it
struct MagicMove : engine::MouseListener {
    engine::Input& in;
    int wandX = 400, wandY = 300;
    explicit MagicMove(engine::Input& i) : in(i) {}
    bool onMouseMove(int x, int y) override {
        wandX = std::clamp(wandX + x - 400, 0, 800);
        wandY = std::clamp(wandY + y - 300, 0, 600);
        in.setCursorPos(400, 300);
        return false;
    }
    bool onClick(int, int, int) override { return false; }
    bool onRelease(int, int, int) override { return false; }
    bool onDblClick(int, int) override { return false; }
    bool offPicture() const { return wandX >= 800 || wandY >= 600; }
};
}

// the desktop: escape and a move read by the same poll. the box opened and the lock was let go before the frame's
// passes; the pass then ran the move's ONMOVE, whose MOUSE^SETPOSITION(400,300) warped the pointer, now free, to the
// window's centre, and the box's hand went with the warp's motion
TEST_CASE("magic's lock: a move read in escape's frame warps no free pointer to the centre") {
    RicScope ric;
    SUBCASE("the order before: let go, then the pass: the script's warp moves the pointer to the centre") {
        Game g;
        MagicMove magic(g.in);
        g.in.addMouseListener(&magic, 4);
        MacPointer mac;
        mac.sdlVisible = false;  // (ric hides the system's cursor: the lock is taken at once)
        auto o = mac.ops();
        g.in.warpCursor = [&](int x, int y) {
            g.warps.push_back({x, y});
            o.warp((float)x, (float)y);
        };
        g.in.setCursorPos(400, 300);
        g.pass();
        g.warps.clear();
        PointerLock lock(o);
        REQUIRE(lock.take(400, 300));
        g.in.hostWarpOff = true;
        // the poll: a move, escape. the box opens, the lock is let go at the wand, the script's warps the pointer's
        // again (hostWarpOff = want)
        g.in.mouseMoved(430, 310);
        REQUIRE(lock.release(400, 300));
        g.in.hostWarpOff = false;
        mac.sdlVisible = true;  // (the pointer as the box's hand follows it)
        mac.seen();
        // the frame's pass, the box up
        g.pass();
        CHECK(g.warps == std::vector<std::pair<int, int>>{{400, 300}});
        CHECK(magic.wandX == 430);
        CHECK(mac.px == mac.cx);
        CHECK(mac.py == mac.cy);
        CHECK(mac.seenAtCentre());
    }
    SUBCASE("the pass first, then the box and the let go at the wand it left; the scene's warps held off after it") {
        Game g;
        MagicMove magic(g.in);
        g.in.addMouseListener(&magic, 4);
        MacPointer mac;
        mac.sdlVisible = false;
        auto o = mac.ops();
        g.in.warpCursor = [&](int x, int y) {
            g.warps.push_back({x, y});
            o.warp((float)x, (float)y);
        };
        g.in.setCursorPos(400, 300);
        g.pass();
        g.warps.clear();
        PointerLock lock(o);
        CHECK_FALSE(lock.warpsHeld());
        REQUIRE(lock.take(400, 300));
        CHECK(lock.warpsHeld());
        g.in.hostWarpOff = lock.warpsHeld();
        // the poll: a move, escape, another move. the frame's pass runs them with the lock still on
        g.in.mouseMoved(430, 310);
        g.in.mouseMoved(450, 315);
        g.pass();
        CHECK(magic.wandX == 450);
        CHECK(magic.wandY == 315);
        CHECK(g.warps.empty());
        // the box opens at the wand as the pass left it, the lock let go there
        MouseKeep::Frame f;
        f.recentred = true, f.cursorX = magic.wandX, f.cursorY = magic.wandY;
        int bx = 0, by = 0;
        MouseKeep::boxPoint(f, g.in, bx, by);
        CHECK(bx == 450);
        CHECK(by == 315);
        REQUIRE(lock.release((float)magic.wandX, (float)magic.wandY));
        g.in.hostWarpOff = lock.warpsHeld();
        CHECK(g.in.hostWarpOff);
        mac.sdlVisible = true;
        mac.seen();
        // a pass with the box up (a game that goes on behind it, a move still to be told): its SETPOSITION moves the
        // game's point, not the pointer
        g.in.mouseMoved(410, 300);
        g.pass();
        CHECK(magic.wandX == 460);
        CHECK(g.in.mouseX() == 400);
        CHECK(g.warps.empty());
        CHECK(mac.px == 450);
        CHECK(mac.py == 315);
        CHECK_FALSE(mac.seenAtCentre());
        // the box closes: no warp back to 400,300 either, the lock is taken at the wand again
        MouseKeep keep;
        keep.frame(g.in, {.box = true, .recentred = true, .cursorX = magic.wandX, .cursorY = magic.wandY});
        mac.sdlVisible = false;
        REQUIRE(lock.take((float)magic.wandX, (float)magic.wandY));
        g.in.hostWarpOff = lock.warpsHeld();
        CHECK(keep.frame(g.in, {.box = false, .recentred = true, .cursorX = magic.wandX, .cursorY = magic.wandY}));
        g.pass();
        CHECK(g.warps.empty());
        // sdl's own let go after it (another app's focus): at the wand
        mac.sdlVisible = true;
        mac.sdlLetsGo();
        CHECK(mac.px == 460);
        CHECK_FALSE(mac.seenAtCentre());
        // magic ends: the next scene's warps are the pointer's
        REQUIRE(lock.release(460, 315));
        CHECK(lock.warpsHeld());
        lock.sceneLeft();
        CHECK_FALSE(lock.warpsHeld());
        g.in.hostWarpOff = lock.warpsHeld();
        g.in.setCursorPos(120, 130);
        CHECK(g.warps == std::vector<std::pair<int, int>>{{120, 130}});
    }
    SUBCASE("the close's warp to 400,300 as it was: sdl's point off the wand the lock just followed, its let go at the centre") {
        Game g;
        MacPointer mac;
        mac.sdlVisible = false;
        auto o = mac.ops();
        g.in.warpCursor = [&](int x, int y) { o.warp((float)x, (float)y); };
        g.in.setCursorPos(400, 300);
        PointerLock lock(o);
        MouseKeep keep;
        keep.frame(g.in, {.box = true, .recentred = true, .cursorX = 610, .cursorY = 140});
        REQUIRE(lock.take(610, 140));
        // (hostWarpOff left off, as a pointer whose warps are its own: the warp is made)
        CHECK(keep.frame(g.in, {.box = false, .recentred = true, .cursorX = 610, .cursorY = 140}));
        lock.follow(610, 140);  // (the wand has not moved: no warp of sdl's point)
        mac.sdlVisible = true;
        mac.sdlLetsGo();
        CHECK(mac.seenAtCentre());
    }
    SUBCASE("a lock never taken in the scene: the script's warps and the close's are the pointer's, as before") {
        PointerLock lock(MacPointer().ops());
        CHECK_FALSE(lock.warpsHeld());
        lock.sceneLeft();
        CHECK_FALSE(lock.warpsHeld());
    }
}

namespace {
// macos's mouse moves as sdl 3.4.18 reads them in relative mode (SDL_cocoamouse.m Cocoa_HandleMouseEvent, :580-614),
// for the moves around a lock's take. a warp of the pointer makes no event; what it moved the pointer by is in the
// deltas of the next move made (Cocoa_HandleMouseWarp's own words, :652), and sdl takes it out of the first relative
// move it reads after the warp: the place it saw at the event before (lastMove) less the warp's point (lastWarp).
// the moves wait in the system's queue until sdl pumps them (read), each with the time it was made at
struct MacMoves {
    const float cx = 400, cy = 300;
    bool relative = false;
    float px = 100, py = 100;      // the system's pointer
    float sx = 100, sy = 100;      // sdl's point
    float pendX = 0, pendY = 0;    // what warps moved the pointer by since the last move made
    float lastMoveX = 100, lastMoveY = 100, lastWarpX = 0, lastWarpY = 0;
    bool seenWarp = false;
    uint64_t clock = 1000;
    struct Move {
        uint64_t t;
        float dx, dy;
    };
    std::vector<Move> queue;
    void warpTo(float x, float y) {
        pendX += x - px, pendY += y - py;
        px = x, py = y;
        lastWarpX = x, lastWarpY = y;
        seenWarp = true;
    }
    // the hand moves the mouse
    void hand(float dx, float dy) {
        queue.push_back({clock, dx + pendX, dy + pendY});
        pendX = pendY = 0;
        if (!relative) px += dx, py += dy;
    }
    // sdl pumps: the relative moves it tells, with their times
    std::vector<Move> read() {
        std::vector<Move> out;
        for (auto m : queue) {
            const bool seen = seenWarp;
            seenWarp = false;
            const float lx = lastMoveX, ly = lastMoveY;
            lastMoveX = px, lastMoveY = py;
            if (!relative) continue;
            if (seen) m.dx += lx - lastWarpX, m.dy += ly - lastWarpY;
            out.push_back(m);
        }
        queue.clear();
        return out;
    }
    PointerLock::Ops ops() {
        PointerLock::Ops o;
        o.relative = [this](bool on) {
            if (on) {
                warpTo(cx, cy);
                relative = true;
            } else {
                relative = false;
                warpTo(sx, sy);
            }
            return true;
        };
        o.warp = [this](float x, float y) {
            sx = x, sy = y;
            if (!relative) warpTo(x, y);
        };
        o.park = [this](float x, float y) { warpTo(x, y); };
        o.visible = [] { return false; };  // (ric hides the system's cursor)
        o.now = [this] { return clock; };
        return o;
    }
};
}

// the mouse moving as escape
// closes the box: a move made before the lock is taken again waits in the system's queue and sdl reads it after the
// lock's warps, as its first relative move
TEST_CASE("magic's lock: a move made before the take and read after it throws the wand nowhere") {
    RicScope ric;
    for (bool fixed : {false, true}) {
        CAPTURE(fixed);
        Game g;
        MagicMove magic(g.in);
        g.in.addMouseListener(&magic, 4);
        g.in.warpCursor = nullptr;
        g.in.setCursorPos(400, 300);
        g.pass();
        // the wand at 700,100 (the box up over it); the pointer, let go there, has gone to 100,500 over the box
        magic.wandX = 700, magic.wandY = 100;
        MacMoves mac;
        mac.px = mac.sx = 700, mac.py = mac.sy = 100;
        mac.hand(-600, 400);
        CHECK(mac.read().empty());
        PointerLock lock(mac.ops());
        MouseKeep::Relative rel;
        // the hand goes on (2,1), escape closes the box, the lock is taken at the wand, the hand goes on (3,1)
        mac.clock = 5000;
        mac.hand(2, 1);
        mac.clock = 5004;
        REQUIRE(lock.take(700, 100));
        CHECK(mac.px == 700);
        mac.clock = 5008;
        mac.hand(3, 1);
        // the next frame's poll reads both
        const auto moves = mac.read();
        REQUIRE(moves.size() == 2);
        // sdl's first: the way from the wand to where the pointer was, the lock's warps taken out of a move that
        // had none in; its second: the way back, nothing taken out
        CHECK(moves[0].dx == 2 - 600);
        CHECK(moves[0].dy == 1 + 400);
        CHECK(moves[1].dx == 3 + 600 - 2);
        CHECK(moves[1].dy == 1 - 400 - 1);
        int told = 0;
        for (auto m : moves) {
            float dx = m.dx, dy = m.dy;
            if (fixed && !lock.lockedMove(m.t, dx, dy)) continue;
            int gx = 0, gy = 0;
            if (!rel.step(dx, dy, g.in.mouseX(), g.in.mouseY(), 800, 600, gx, gy)) continue;
            g.in.mouseMoved(gx, gy);
            told++;
        }
        g.pass();
        if (!fixed) {
            // each kept inside the picture by itself: 400 - 598 stops at 0, 300 + 401 at 599, and the way back goes
            // on from there. the game's mouse ends 201 right of 400 and the wand goes off the right edge
            CHECK(told == 2);
            CHECK(magic.wandX == 800);
            CHECK(magic.offPicture());
        } else {
            // one move: the hand's 3,1 since the lock (the 2,1 before it was the box's)
            CHECK(told == 1);
            CHECK(magic.wandX == 703);
            CHECK(magic.wandY == 101);
            CHECK_FALSE(magic.offPicture());
        }
    }
    SUBCASE("the hand stops as the box closes: the move from before the take waits for the next, however late") {
        MacMoves mac;
        mac.px = mac.sx = 700, mac.py = mac.sy = 100;
        mac.hand(-600, 400);
        mac.read();
        PointerLock lock(mac.ops());
        mac.clock = 5000;
        mac.hand(2, 1);
        mac.clock = 5004;
        REQUIRE(lock.take(700, 100));
        auto moves = mac.read();
        REQUIRE(moves.size() == 1);
        float dx = moves[0].dx, dy = moves[0].dy;
        CHECK_FALSE(lock.lockedMove(moves[0].t, dx, dy));
        // escape and escape again with the hand still: let go, taken, no move read between
        mac.clock = 6000;
        REQUIRE(lock.release(700, 100));
        CHECK(mac.read().empty());
        mac.clock = 7000;
        REQUIRE(lock.take(700, 100));
        mac.clock = 7001;
        mac.hand(5, 6);
        moves = mac.read();
        REQUIRE(moves.size() == 1);
        // sdl's: the way back from the first take is still in it
        CHECK(moves[0].dx == 5 + 600 - 2);
        dx = moves[0].dx, dy = moves[0].dy;
        CHECK(lock.lockedMove(moves[0].t, dx, dy));
        CHECK(dx == 5);
        CHECK(dy == 6);
        // and nothing held after it
        mac.clock = 7002;
        mac.hand(1, 1);
        moves = mac.read();
        dx = moves[0].dx, dy = moves[0].dy;
        CHECK(lock.lockedMove(moves[0].t, dx, dy));
        CHECK(dx == 1);
        CHECK(dy == 1);
    }
    SUBCASE("a move of the free pointer read meanwhile (over the box): nothing held on") {
        MacMoves mac;
        mac.px = mac.sx = 700, mac.py = mac.sy = 100;
        mac.hand(-600, 400);
        mac.read();
        PointerLock lock(mac.ops());
        mac.clock = 5000;
        mac.hand(2, 1);
        mac.clock = 5004;
        REQUIRE(lock.take(700, 100));
        auto moves = mac.read();
        float dx = moves[0].dx, dy = moves[0].dy;
        CHECK_FALSE(lock.lockedMove(moves[0].t, dx, dy));
        mac.clock = 6000;
        REQUIRE(lock.release(700, 100));
        // the hand moves over the box: the pointer's own move, the warps in its deltas (the box goes by its place)
        mac.clock = 6100;
        mac.hand(-50, 20);
        CHECK(mac.read().empty());
        lock.freeMove();
        mac.clock = 7000;
        REQUIRE(lock.take(700, 100));
        mac.clock = 7001;
        mac.hand(5, 6);
        moves = mac.read();
        REQUIRE(moves.size() == 1);
        dx = moves[0].dx, dy = moves[0].dy;
        CHECK(lock.lockedMove(moves[0].t, dx, dy));
        CHECK(dx == 5);
        CHECK(dy == 6);
    }
    SUBCASE("moves made while locked go through as they are; none is held when no lock is on") {
        MacMoves mac;
        PointerLock lock(mac.ops());
        float dx = 4, dy = -3;
        CHECK(lock.lockedMove(0, dx, dy));  // (the lock asked for and not yet taken: the window's own moves)
        mac.clock = 5000;
        REQUIRE(lock.take(300, 200));
        dx = 4, dy = -3;
        CHECK(lock.lockedMove(5000, dx, dy));
        CHECK(dx == 4);
        CHECK(dy == -3);
    }
}
