// the window back after something else had the pointer (pointerback.h): another app's focus (alt tab),
// a system dialog, a pane gone, the game started again. one move at the real pointer goes in sdl's queue for whatever
// has the input (here the launcher's picker), none for a locked pointer (magic), and sdl's cursor is applied again as
// it is: hidden stays hidden for the first frame after it
#include <doctest.h>

#include "platform/filedialog.h"
#include "platform/gamepicker.h"
#include "platform/pointerback.h"

#include <SDL3/SDL.h>

#include <utility>

using namespace bloomoo::platform;

namespace {
int movesTaken(Picker* p, float wantX, float wantY) {
    SDL_Event e;
    int moves = 0;
    while (SDL_PollEvent(&e))
        if (e.type == SDL_EVENT_MOUSE_MOTION) {
            moves++;
            CHECK(e.motion.x == wantX);
            CHECK(e.motion.y == wantY);
            CHECK(e.motion.xrel == 0);
            CHECK(e.motion.yrel == 0);
            if (p) p->handle(e);
        }
    return moves;
}
}

TEST_CASE("pointer back: focus gained, one move at the pointer, the cursor as it was; a locked pointer none") {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    REQUIRE(SDL_Init(SDL_INIT_VIDEO));
    {
        SDL_Window* w = SDL_CreateWindow("test", 800, 600, SDL_WINDOW_HIDDEN);
        REQUIRE(w);
        setPointerWindow(w);
        Picker p({true, true, true, true, true, true}, 800, 600);
        auto& a = p.layout().arts[1];
        auto& b = p.layout().arts[3];
        p.pointerMove(a.x + a.w / 2.f, a.y + a.h / 2.f);
        REQUIRE(p.hover() == 1);
        SDL_PumpEvents();
        SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
        // the dummy driver has no system pointer: nothing to read, no move
        pointerBack({false, true});
        CHECK_FALSE(lastPointerBack().moved);
        CHECK(movesTaken(&p, 0, 0) == 0);
        // the pointer went over another art while another app had the focus
        const float px = b.x + b.w / 2.f, py = b.y + b.h / 2.f;
        setPointerQuery([&](float& x, float& y) { return x = px, y = py, true; });
        // the game hides the system's cursor (it draws its own): hidden on the first frame after it
        SDL_HideCursor();
        REQUIRE_FALSE(SDL_CursorVisible());
        const int before = lastPointerBack().count;
        pointerBack({false, true});
        CHECK(lastPointerBack().count == before + 1);
        CHECK(lastPointerBack().moved);
        CHECK(lastPointerBack().cursorApplied);
        CHECK_FALSE(lastPointerBack().raised);
        CHECK_FALSE(SDL_CursorVisible());
        CHECK(movesTaken(&p, px, py) == 1);
        CHECK(p.hover() == 3);
        // a cursor shown stays shown (the launcher's own arrow is the picture's, the system's hidden all the same)
        SDL_ShowCursor();
        pointerBack({false, true});
        CHECK(SDL_CursorVisible());
        CHECK(movesTaken(nullptr, px, py) == 1);
        SDL_HideCursor();
        // magic: a locked pointer's place means nothing, its cursor stays where the game has it
        pointerBack({false, false});
        CHECK_FALSE(lastPointerBack().moved);
        CHECK(lastPointerBack().cursorApplied);
        CHECK_FALSE(SDL_CursorVisible());
        CHECK(movesTaken(nullptr, px, py) == 0);
        // the focus back with the pointer outside the window (cmd-tab, the dock): no move, the game's mouse stays where
        // the pointer left the window
        for (auto [ox, oy] : {std::pair{-40.f, 300.f}, {900.f, 300.f}, {400.f, -25.f}, {400.f, 700.f}, {800.f, 599.f}}) {
            setPointerQuery([&](float& x, float& y) { return x = ox, y = oy, true; });
            pointerBack({false, true});
            CHECK_FALSE(lastPointerBack().moved);
            CHECK(lastPointerBack().cursorApplied);
            CHECK(movesTaken(&p, ox, oy) == 0);
        }
        // its last pixel row and column are inside
        setPointerQuery([&](float& x, float& y) { return x = 799.f, y = 599.f, true; });
        pointerBack({false, true});
        CHECK(lastPointerBack().moved);
        CHECK(movesTaken(nullptr, 799.f, 599.f) == 1);
        setPointerQuery([&](float& x, float& y) { return x = px, y = py, true; });
        // a dialog's answer: the same with the window raised first
        setDialogHook([](bool, const std::string&) { return std::string(); });
        auto ask = askOpenZip();
        REQUIRE(ask->take());
        CHECK(lastPointerBack().moved);
        CHECK(lastPointerBack().cursorApplied);
        CHECK_FALSE(SDL_CursorVisible());
        CHECK(movesTaken(nullptr, px, py) == 1);
        setDialogHook({});
        setPointerQuery({});
        setPointerWindow(nullptr);
        SDL_ShowCursor();
        SDL_DestroyWindow(w);
    }
    SDL_Quit();
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
}
