// the launcher's settings pane: the close button against the title, the rows a desktop and a touch screen get,
// the hand kept under the pointer when the picture moves, and the paces of a page in the background
#include "doctest.h"

#include "formats/font.h"
#include "platform/gamepicker.h"
#include "platform/settings.h"
#include "platform/video.h"

#include <SDL3/SDL.h>
#include <unistd.h>

#include <algorithm>
#include <climits>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

using namespace bloomoo;
using namespace bloomoo::platform;

namespace {

std::optional<formats::FntFile> launcherFont() {
    std::ifstream in(std::filesystem::path(BLOOMOO_SOURCE_DIR) / "third_party/launcher-font/lato16.fnt", std::ios::binary);
    std::string d((std::istreambuf_iterator<char>(in)), {});
    return formats::loadFnt(d);
}

}

TEST_CASE("launcher settings: the close button's x as far down from the pane's top as the title's letters") {
    auto font = launcherFont();
    REQUIRE(font);
    // the first row with ink of "settings" in the font, worked out here on its own
    int top = INT_MAX;
    for (char c : std::string("settings")) {
        int i = font->find(c);
        REQUIRE(i >= 0);
        for (int yy = 0; yy < font->h; yy++)
            for (int xx = 0; xx <= font->glyphWidth(i) && font->glyphX(i) + xx < font->w; xx++)
                if (font->bmp.alpha[(size_t)yy * font->w + font->glyphX(i) + xx]) top = std::min(top, yy);
    }
    REQUIRE(top < font->h);
    for (size_t rows : {6u, 7u, 8u}) {
        SettingsLayout l = settingsLayout(*font, rows, 800, 600);
        int titleInk = l.titleY + top - l.pane.y, closeInk = l.close.y + kCloseIn - l.pane.y;
        CHECK(closeInk == titleInk);
        // 18 x 18 as before, 5 px further right than pane.x + pane.w - 32
        CHECK(l.close.w == 18);
        CHECK(l.close.h == 18);
        CHECK(l.close.x == l.pane.x + l.pane.w - 30);
        CHECK(l.pane.h == 56 + (int)rows * kSettingsRowH + 8);
    }
}

TEST_CASE("launcher settings: fullscreen is a desktop's row, the window's state both ways, kept") {
    // native is never a touch screen: the row is there (the web's touch screens leave it out, launcher_e2e)
    CHECK_FALSE(touchScreen());
    std::filesystem::path f = std::filesystem::temp_directory_path() / ("bloomoo-fs-" + std::to_string(::getpid()) + ".ini");
    setenv("BLOOMOO_SETTINGS", f.string().c_str(), 1);
    settings() = Settings{};
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    REQUIRE(SDL_Init(SDL_INIT_VIDEO));
    {
        setRendererChoice("software");
        Video v;
        REQUIRE(v.open(160, 120, "test"));
        auto pump = [] {
            SDL_PumpEvents();
            SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
        };
        pump();
        CHECK_FALSE(v.fullscreenNow());
        // the row's switch: the state, the setting and the file
        v.setFullscreen(!v.fullscreen());
        pump();
        CHECK(v.fullscreenNow());
        CHECK(settings().fullscreen);
        settings() = Settings{};
        loadSettings();
        CHECK(settings().fullscreen);
        // and back by F11's way (toggleFullscreen): the row reads the same state
        v.toggleFullscreen();
        pump();
        CHECK_FALSE(v.fullscreenNow());
        settings() = Settings{};
        loadSettings();
        CHECK_FALSE(settings().fullscreen);
        // only fullscreen of the window is kept
        std::ifstream in(f);
        std::string text((std::istreambuf_iterator<char>(in)), {});
        CHECK(text.find("fullscreen=0") != std::string::npos);
        CHECK(text.find("width") == std::string::npos);
        CHECK(text.find("size") == std::string::npos);
    }
    SDL_Quit();
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
    setRendererChoice("auto");
    std::filesystem::remove(f);
    unsetenv("BLOOMOO_SETTINGS");
    settings() = Settings{};
}

TEST_CASE("launcher: the hand goes back under the pointer when the picture moves") {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    REQUIRE(SDL_Init(SDL_INIT_VIDEO));
    {
        setRendererChoice("software");
        Video v;
        REQUIRE(v.open(800, 600, "test"));
        SDL_SetWindowSize(v.window(), 1000, 700);
        SDL_PumpEvents();
        v.updateLayout();
        PointerPlace at;
        int gx = 0, gy = 0;
        CHECK_FALSE(at.moved(v, gx, gy));  // the first place, nothing to follow
        const float wx = 10, wy = 350;    // a mouse on the left bar, still (the system's pointer there too)
        SDL_WarpMouseInWindow(v.window(), wx, wy);
        SDL_PumpEvents();
        at.mouse(wx, wy);
        CHECK_FALSE(at.moved(v, gx, gy));
        // where a move to that spot would put the hand now
        auto want = [&](float px, float py, int& x, int& y) {
            int ww = 0, wh = 0, pw = 0, ph = 0;
            SDL_GetWindowSize(v.window(), &ww, &wh);
            SDL_GetWindowSizeInPixels(v.window(), &pw, &ph);
            windowToPicture(px, py, ww, wh, pw, ph, 800, 600, v.scaling(), x, y);
        };
        std::vector<std::string> seen;
        for (Scaling s : {Scaling::Fit, Scaling::Stretch, Scaling::Integer}) {
            v.setScaling(s);
            v.updateLayout();
            REQUIRE(at.moved(v, gx, gy));
            int x = 0, y = 0;
            want(wx, wy, x, y);
            CHECK(gx == x);
            CHECK(gy == y);
            seen.push_back(std::to_string(gx) + "," + std::to_string(gy));
            CHECK_FALSE(at.moved(v, gx, gy));  // nothing moved since
        }
        MESSAGE("fit, stretch, integer: ", seen[0], " ", seen[1], " ", seen[2]);
        // the three places differ: the point the hand had would have been wrong in two of them
        CHECK(seen[0] != seen[1]);
        CHECK(seen[1] != seen[2]);
        // a resize
        SDL_SetWindowSize(v.window(), 1200, 700);
        SDL_PumpEvents();
        v.updateLayout();
        REQUIRE(at.moved(v, gx, gy));
        int x = 0, y = 0;
        want(wx, wy, x, y);
        CHECK(gx == x);
        CHECK(gy == y);
        CHECK(std::to_string(gx) + "," + std::to_string(gy) != seen[2]);
        // a finger has lifted: the hand keeps its point of the picture through a scaling, a resize and another
        // density, nothing to stay under
        at.finger(500, 350);
        v.setScaling(Scaling::Stretch);
        v.updateLayout();
        CHECK_FALSE(at.moved(v, gx, gy));
        SDL_SetWindowSize(v.window(), 900, 650);
        SDL_PumpEvents();
        v.updateLayout();
        CHECK_FALSE(at.moved(v, gx, gy));
        // a mouse again: followed again
        at.mouse(wx, wy);
        v.setScaling(Scaling::Fit);
        v.updateLayout();
        CHECK(at.moved(v, gx, gy));
    }
    SDL_Quit();
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
    setRendererChoice("auto");
}
