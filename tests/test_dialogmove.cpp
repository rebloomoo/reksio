// a file dialog's answer taken: the window heard none of the pointer's moves under the system's dialog, so one move at
// the pointer goes in sdl's queue (filedialog.h dialogClosed) and whatever has the input takes it as
// any move: here the launcher's picker, whose hover is the row under the new pointer on the next frame
#include <doctest.h>

#include "platform/filedialog.h"
#include "platform/gamepicker.h"
#include "platform/video.h"

#include <SDL3/SDL.h>

using namespace bloomoo::platform;

TEST_CASE("a dialog's answer taken: one move at the pointer, the picker hovers what is under it") {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    REQUIRE(SDL_Init(SDL_INIT_VIDEO));
    {
        SDL_Window* w = SDL_CreateWindow("test", 800, 600, SDL_WINDOW_HIDDEN);
        REQUIRE(w);
        setDialogWindow(w);
        Picker p({true, true, true, true, true, true}, 800, 600);
        auto& a = p.layout().arts[2];
        auto& b = p.layout().arts[4];
        p.pointerMove(a.x + a.w / 2.f, a.y + a.h / 2.f);
        const int before = p.hover();
        CHECK(before == 2);
        SDL_PumpEvents();
        SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
        // the dialog: while it is up the pointer goes over another art, the window hears nothing of it
        const float px = b.x + b.w / 2.f, py = b.y + b.h / 2.f;
        setDialogPointerQuery([&](float& x, float& y) { return x = px, y = py, true; });
        for (bool cancel : {false, true}) {
            CAPTURE(cancel);
            setDialogHook([&](bool, const std::string&) { return cancel ? std::string() : std::string("/tmp/x.zip"); });
            auto ask = askOpenZip();
            p.pointerMove(a.x + a.w / 2.f, a.y + a.h / 2.f);
            REQUIRE(p.hover() == 2);
            REQUIRE(ask->take());
            // the next frame's events
            SDL_Event e;
            int moves = 0;
            while (SDL_PollEvent(&e))
                if (e.type == SDL_EVENT_MOUSE_MOTION) {
                    moves++;
                    CHECK(e.motion.x == px);
                    CHECK(e.motion.y == py);
                    CHECK(e.motion.xrel == 0);
                    p.handle(e);
                }
            CHECK(moves == 1);
            CHECK(p.hover() == 4);
            // taken once: no second move
            CHECK_FALSE(ask->take());
            int again = 0;
            while (SDL_PollEvent(&e)) again += e.type == SDL_EVENT_MOUSE_MOTION;
            CHECK(again == 0);
        }
        setDialogHook({});
        setDialogPointerQuery({});
        setDialogWindow(nullptr);
        SDL_DestroyWindow(w);
    }
    SDL_Quit();
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
}
