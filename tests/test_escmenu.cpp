// escape in a game: the setting's three ways (esckey.h) and the desktop's game options box (gamebox.h)
#include "doctest.h"

#include "formats/font.h"
#include "formats/png.h"
#include "gfx/surface.h"
#include "platform/esckey.h"
#include "platform/gamebox.h"
#include "platform/games.h"
#include "platform/tilemenu.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace bloomoo;
using namespace bloomoo::platform;
using Ev = EscKey::Event;

namespace {

LauncherLook look() {
    LauncherLook l;
    std::ifstream in(std::filesystem::path(BLOOMOO_SOURCE_DIR) / "third_party/launcher-font/lato16.fnt", std::ios::binary);
    std::string d((std::istreambuf_iterator<char>(in)), {});
    l.font = formats::loadFnt(d);
    // a hand of 4 x 4 white
    for (auto& h : l.hand) {
        h.w = h.h = 4;
        h.px.assign(16, 0xffff);
    }
    return l;
}

}

TEST_CASE("escape: always is the setting, the box at once and nothing of it for the game") {
    CHECK(kEscMode == EscMode::Always);
    EscKey k;
    CHECK(k.mode() == EscMode::Always);
    CHECK(k.down(SDL_SCANCODE_ESCAPE, false, 1000));
    CHECK(k.take() == std::vector<Ev>{{Ev::OpenBox}});
    // the system's repeats and the release: taken, no key for the game
    CHECK(k.down(SDL_SCANCODE_ESCAPE, true, 1500));
    CHECK(k.up(SDL_SCANCODE_ESCAPE, 1600));
    k.update(5000);
    CHECK(k.take().empty());
    // the other keys are not its own
    CHECK_FALSE(k.down(SDL_SCANCODE_SPACE, false, 2000));
    CHECK_FALSE(k.up(SDL_SCANCODE_SPACE, 2010));
    CHECK_FALSE(k.down(SDL_SCANCODE_F2, false, 2000));
    CHECK(k.take().empty());
}

TEST_CASE("escape hold: a tap is the game's, press then release kTapMs on; a hold opens the box and gives it nothing") {
    EscKey k(EscMode::Hold);
    SUBCASE("tap") {
        CHECK(k.down(SDL_SCANCODE_ESCAPE, false, 1000));
        k.update(1000 + kHoldMs - 1);
        CHECK(k.take().empty());  // the press waits
        CHECK(k.up(SDL_SCANCODE_ESCAPE, 1200));
        CHECK(k.take() == std::vector<Ev>{{Ev::KeyDown, 0x01}});
        k.update(1200 + kTapMs - 1);
        CHECK(k.take().empty());
        k.update(1200 + kTapMs);
        CHECK(k.take() == std::vector<Ev>{{Ev::KeyUp, 0x01}});
        k.update(9000);
        CHECK(k.take().empty());
    }
    SUBCASE("a second tap before the first's release: that release first") {
        k.down(SDL_SCANCODE_ESCAPE, false, 1000);
        k.up(SDL_SCANCODE_ESCAPE, 1100);
        k.take();
        k.down(SDL_SCANCODE_ESCAPE, false, 1120);
        CHECK(k.take() == std::vector<Ev>{{Ev::KeyUp, 0x01}});
        k.up(SDL_SCANCODE_ESCAPE, 1200);
        CHECK(k.take() == std::vector<Ev>{{Ev::KeyDown, 0x01}});
    }
    SUBCASE("hold") {
        k.down(SDL_SCANCODE_ESCAPE, false, 1000);
        CHECK(k.down(SDL_SCANCODE_ESCAPE, true, 1300));
        k.update(1000 + kHoldMs);
        CHECK(k.take() == std::vector<Ev>{{Ev::OpenBox}});
        CHECK(k.down(SDL_SCANCODE_ESCAPE, true, 1600));
        CHECK(k.up(SDL_SCANCODE_ESCAPE, 2000));
        k.update(9000);
        CHECK(k.take().empty());
    }
    SUBCASE("a release whose press the box took") {
        CHECK(k.up(SDL_SCANCODE_ESCAPE, 1000));
        k.update(9000);
        CHECK(k.take().empty());
    }
}

TEST_CASE("escape key mode: escape is the game's, F2 opens the box") {
    EscKey k(EscMode::Key);
    CHECK_FALSE(k.down(SDL_SCANCODE_ESCAPE, false, 1000));
    CHECK_FALSE(k.up(SDL_SCANCODE_ESCAPE, 1100));
    CHECK(k.down(kBoxKey, false, 1200));
    CHECK(k.take() == std::vector<Ev>{{Ev::OpenBox}});
    CHECK(k.down(kBoxKey, true, 1300));
    CHECK(k.up(kBoxKey, 1400));
    CHECK(k.take().empty());
}

TEST_CASE("game box: the page's rows in its order, escape and the x close it, drawn over the picture") {
    GameBox::forgetKept();
    const Game* g = findGame("rikn");
    if (!g) return;
    GameBox b(*g, look(), 800, 600);
    REQUIRE(b.ready());
    CHECK_FALSE(b.isOpen());
    auto& rows = b.modal()->rows();
    REQUIRE(rows.size() == 3);
    CHECK(rows[0].label == "download save");
    CHECK(rows[0].act);
    CHECK(rows[1].label == "load save");
    CHECK(rows[1].act);
    // the states, the page's semantic state here too (gamebox.h, stateslots.h)
    CHECK(rows[2].label == "save state");
    CHECK(rows[2].value() == "save");
    CHECK(rows[2].act);
    // no "load state" on the desktop: a slot loads by its own button
    CHECK(b.modal()->title() == "saves");

    gfx::Surface pic;
    pic.resize(800, 600);
    pic.px.assign(pic.px.size(), 0x07e0);
    // closed: the picture as it is
    CHECK(b.compose(pic).px == pic.px);
    b.open(1000, 10, 10);
    CHECK(b.isOpen());
    const gfx::Surface& shown = b.compose(pic);
    CHECK(shown.px != pic.px);
    // the darkened picture outside the pane, the hand at the pointer
    CHECK(shown.px[(size_t)300 * 800 + 5] != 0x07e0);
    CHECK(shown.px[(size_t)10 * 800 + 10] == 0xffff);
    // the keys: down goes to the first button, escape closes
    b.key(SDLK_DOWN);
    CHECK(b.modal()->hover() == 0);
    b.key(SDLK_ESCAPE);
    CHECK_FALSE(b.isOpen());
    // the x
    b.open(2000, 0, 0);
    auto c = b.modal()->layout().close;
    b.pointer(1, c.x + 9, c.y + 9);
    b.pointer(2, c.x + 9, c.y + 9);
    CHECK_FALSE(b.isOpen());
    // a press outside and its lift there close it too, as the launcher's panes
    b.open(3000, 0, 0);
    b.pointer(1, 5, 5);
    b.pointer(2, 5, 5);
    CHECK_FALSE(b.isOpen());
    CHECK_FALSE(b.endGame());

    // BLOOMOO_ESCMENU_SHOT=FILE: the box over the picture, for a look
    if (const char* f = std::getenv("BLOOMOO_ESCMENU_SHOT")) {
        b.open(4000, 420, 260);
        const gfx::Surface& s = b.compose(pic);
        std::string png = formats::encodePng(s.w, s.h, formats::toRgba(s.px, {}));
        if (FILE* o = std::fopen(f, "wb")) {
            std::fwrite(png.data(), 1, png.size(), o);
            std::fclose(o);
        }
    }
}

TEST_CASE("game box: no launcher files, no box") {
    GameBox::forgetKept();
    const Game* g = findGame("rikn");
    if (!g) return;
    GameBox b(*g, std::string("/nonexistent-bloomoo-data"), 800, 600);
    CHECK_FALSE(b.ready());
    b.open(1000, 0, 0);
    CHECK_FALSE(b.isOpen());
}

TEST_CASE("web: § and ` are escape, by the physical key and by the character; the rest stay") {
    // the scancodes the browser's codes give: Backquote, IntlBackslash (a mac iso keyboard's § and `)
    CHECK(escAlias(SDL_SCANCODE_GRAVE, SDLK_UNKNOWN));
    CHECK(escAlias(SDL_SCANCODE_NONUSBACKSLASH, SDLK_UNKNOWN));
    // the characters wherever a layout has them
    CHECK(escAlias(SDL_SCANCODE_UNKNOWN, SDLK_GRAVE));
    CHECK(escAlias(SDL_SCANCODE_UNKNOWN, 0xa7));
    for (SDL_Scancode sc : {SDL_SCANCODE_ESCAPE, SDL_SCANCODE_A, SDL_SCANCODE_1, SDL_SCANCODE_BACKSLASH, SDL_SCANCODE_SPACE,
                            SDL_SCANCODE_F1})
        CHECK_FALSE(escAlias(sc, SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false)));
    // the event made escape, down and up; other events and keys untouched
    for (SDL_EventType t : {SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_UP}) {
        SDL_Event e{};
        e.type = t;
        e.key.scancode = SDL_SCANCODE_NONUSBACKSLASH;
        e.key.key = 0xa7;
        webEscAlias(e);
        CHECK(e.key.scancode == SDL_SCANCODE_ESCAPE);
        CHECK(e.key.key == SDLK_ESCAPE);
    }
    SDL_Event a{};
    a.type = SDL_EVENT_KEY_DOWN;
    a.key.scancode = SDL_SCANCODE_A;
    a.key.key = SDLK_A;
    webEscAlias(a);
    CHECK(a.key.scancode == SDL_SCANCODE_A);
    SDL_Event m{};
    m.type = SDL_EVENT_MOUSE_MOTION;
    webEscAlias(m);
    CHECK(m.type == SDL_EVENT_MOUSE_MOTION);
}

TEST_CASE("game box: \"exit to launcher\" at the very bottom, the launcher's exit game look, only with a launcher to go back to") {
    GameBox::forgetKept();
    const Game* g = findGame("rikn");
    if (!g) return;
    GameBox b(*g, look(), 800, 600);
    REQUIRE(b.ready());
    // none without a launcher (a game started by itself, --game)
    for (auto& r : b.modal()->rows()) CHECK(r.label != "exit to launcher");
    b.setLauncherBack(true);
    const auto& rows = b.modal()->rows();
    REQUIRE(rows.size() == 4);
    CHECK(rows.back().label == "exit to launcher");
    // as the launcher's "exit game": its label in the launcher's yellow, no value
    CHECK(rows.back().labelColor == kLauncherYellow);
    CHECK_FALSE(rows.back().value);
    CHECK(rows.back().act);
    CHECK_FALSE(rows.back().beside);
    // the keys: up from the first button goes round to it, enter presses it once
    b.open(1000, 0, 0);
    b.key(SDLK_DOWN);
    CHECK(b.modal()->hover() == 0);
    b.key(SDLK_UP);
    CHECK(b.modal()->hover() == 3);
    CHECK_FALSE(b.takeToLauncher());
    b.key(SDLK_RETURN);
    CHECK(b.takeToLauncher());
    CHECK_FALSE(b.takeToLauncher());
    // the mouse: a click on it the same
    b.close();
    b.open(2000, 0, 0);
    const PickerRect r = b.modal()->rowAt(3);
    b.pointer(0, r.x + 4, r.y + 4);
    CHECK(b.modal()->hover() == 3);
    b.pointer(1, r.x + 4, r.y + 4);
    b.pointer(2, r.x + 4, r.y + 4);
    CHECK(b.takeToLauncher());
    // and by its key, as the checks press rows
    b.press("toLauncher");
    CHECK(b.takeToLauncher());
    CHECK_FALSE(b.endGame());
}
