// the keys over the launcher's arts and over its panes' rows, and the one highlight rule of both (navgrid.h)
#include "doctest.h"

#include "formats/font.h"
#include "platform/gamepicker.h"
#include "platform/navgrid.h"

#include <SDL3/SDL.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace bloomoo;
using namespace bloomoo::platform;

namespace {

std::optional<formats::FntFile> font() {
    std::ifstream in(std::filesystem::path(BLOOMOO_SOURCE_DIR) / "third_party/launcher-font/lato16.fnt", std::ios::binary);
    std::string d((std::istreambuf_iterator<char>(in)), {});
    return formats::loadFnt(d);
}

SDL_Event keyEvent(SDL_Keycode k) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = k;
    return e;
}

SDL_Event motion(float x, float y) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = x, e.motion.y = y;
    return e;
}

// the middles of the launcher's three by two
std::vector<std::pair<int, int>> grid() {
    std::vector<std::pair<int, int>> m;
    for (auto& a : pickerLayout(6, 800, 600).arts) m.push_back({a.x + a.w / 2, a.y + a.h / 2});
    return m;
}

}

TEST_CASE("navgrid: the highlight is the mouse's until a key, the keys' until the pointer really moves") {
    HoverOwner o;
    CHECK_FALSE(o.keys());
    CHECK(o.mouseMove(10, 10));
    CHECK(o.mouseMove(10, 10));  // the mouse's: every move decides
    o.key();
    CHECK(o.keys());
    // the same point again (a move sent again, a pane rebuilt under a still pointer): the keys' still
    CHECK_FALSE(o.mouseMove(10, 10));
    CHECK(o.keys());
    // a real move: the mouse's again
    CHECK(o.mouseMove(11, 10));
    CHECK_FALSE(o.keys());
    o.key();
    o.mouseButton(11, 10);
    CHECK_FALSE(o.keys());
}

TEST_CASE("navgrid: the arts as the grid lies, the same row or column first, no wrap") {
    const auto m = grid();
    const std::vector<bool> all(6, true);
    // none lit: the first that can be picked
    CHECK(navSpatial(m, all, -1, NavDir::Down) == 0);
    CHECK(navSpatial(m, {false, false, false, true, true, true}, -1, NavDir::Up) == 3);
    CHECK(navSpatial(m, all, 0, NavDir::Right) == 1);
    CHECK(navSpatial(m, all, 1, NavDir::Right) == 2);
    CHECK(navSpatial(m, all, 2, NavDir::Right) == 2);
    CHECK(navSpatial(m, all, 0, NavDir::Left) == 0);
    CHECK(navSpatial(m, all, 1, NavDir::Down) == 4);
    CHECK(navSpatial(m, all, 4, NavDir::Up) == 1);
    CHECK(navSpatial(m, all, 5, NavDir::Down) == 5);
    // past what cannot be picked: the next of the row; up with nothing above stays
    const std::vector<bool> lower{false, false, false, true, true, true};
    CHECK(navSpatial(m, lower, 3, NavDir::Right) == 4);
    CHECK(navSpatial(m, lower, 4, NavDir::Up) == 4);
    // down with nothing under its column: the nearest of the row under it, the least aside
    const std::vector<bool> some{true, true, true, false, true, true};
    CHECK(navSpatial(m, some, 0, NavDir::Down) == 4);
    CHECK(navSpatial(m, {true, true, true, false, false, true}, 1, NavDir::Down) == 5);
}

TEST_CASE("navgrid: a pane's lines, a line of three buttons one stop, its column kept") {
    // 0 save state, 1 a slot's line (no button), 2..4 its load download delete, 5 a line, 6..8 its three, 9 exit
    const std::vector<int> line{0, 1, 2, 2, 2, 3, 4, 4, 4, 5};
    const std::vector<bool> button{true, false, true, true, true, false, true, true, true, true};
    int col = -1;
    CHECK(navLines(line, button, -1, NavDir::Up, col) == 0);
    CHECK(navLines(line, button, 1, NavDir::Down, col) == 0);
    col = -1;
    CHECK(navLines(line, button, 0, NavDir::Down, col) == 2);
    CHECK(col == 0);
    CHECK(navLines(line, button, 2, NavDir::Right, col) == 3);
    CHECK(col == 1);
    CHECK(navLines(line, button, 3, NavDir::Right, col) == 4);
    CHECK(navLines(line, button, 4, NavDir::Right, col) == 4);
    CHECK(col == 2);
    CHECK(navLines(line, button, 4, NavDir::Down, col) == 8);
    // over a line of one button and back: the column stays
    CHECK(navLines(line, button, 8, NavDir::Down, col) == 9);
    CHECK(col == 2);
    CHECK(navLines(line, button, 9, NavDir::Up, col) == 8);
    // round at the ends
    CHECK(navLines(line, button, 9, NavDir::Down, col) == 0);
    CHECK(navLines(line, button, 0, NavDir::Up, col) == 9);
    CHECK(navLines(line, button, 9, NavDir::Left, col) == 9);
    col = -1;
    CHECK(navLines(line, button, 3, NavDir::Up, col) == 0);
    CHECK(col == 1);
    CHECK(navLines(line, button, 0, NavDir::Down, col) == 3);
}

TEST_CASE("launcher picker: arrows light the arts as the mouse does, enter starts the lit one, a real move takes over") {
    Picker p(std::vector<bool>{false, false, false, true, true, true}, 800, 600);
    const auto& arts = p.layout().arts;
    // the mouse over nothing: nothing lit; an arrow lights the first that can be picked
    p.handle(motion(5, 5));
    CHECK(p.hover() == -1);
    CHECK(p.handle(keyEvent(SDLK_RIGHT)) == Picker::None);
    CHECK(p.hover() == 3);
    CHECK(p.keyDriven());
    CHECK(p.takeHoverEntered());
    p.handle(keyEvent(SDLK_RIGHT));
    CHECK(p.hover() == 4);
    p.handle(keyEvent(SDLK_UP));
    CHECK(p.hover() == 4);
    // a move to the same point leaves it; a real one over nothing: none lit
    p.handle(motion(5, 5));
    CHECK(p.hover() == 4);
    p.handle(motion(6, 5));
    CHECK(p.hover() == -1);
    CHECK_FALSE(p.keyDriven());
    // the mouse onto an art, then the keys go on from there
    p.handle(motion((float)arts[5].x + 10, (float)arts[5].y + 10));
    CHECK(p.hover() == 5);
    p.handle(keyEvent(SDLK_LEFT));
    CHECK(p.hover() == 4);
    // enter starts it, a key's pick (no point)
    CHECK(p.handle(keyEvent(SDLK_RETURN)) == Picker::Chosen);
    CHECK(p.chosen() == 4);
    CHECK(p.pickX() < 0);
    // nothing lit: enter starts nothing
    Picker q(std::vector<bool>(6, true), 800, 600);
    CHECK(q.handle(keyEvent(SDLK_RETURN)) == Picker::None);
    CHECK(q.handle(keyEvent(SDLK_KP_ENTER)) == Picker::None);
}

TEST_CASE("launcher panes: the keys light a row as the pointer does, one highlight, a real move over nothing none") {
    auto f = font();
    REQUIRE(f);
    int acted = -1;
    std::vector<ModalRow> rows;
    rows.push_back({"a", [] { return std::string("on"); }, [&] { acted = 0; }});
    rows.push_back({"told", [] { return std::string("x"); }, nullptr});
    rows.push_back({"b", [] { return std::string("1"); }, [&] { acted = 2; }});
    rows.push_back({"", [] { return std::string("2"); }, [&] { acted = 3; }});
    rows.back().beside = true;
    rows.push_back({"exit", nullptr, [&] { acted = 4; }, 0, kLauncherYellow});
    Modal m(*f, "settings", std::move(rows), 800, 600);
    m.open();
    // the pointer over nothing, then down: the first button
    m.pointer(0, 1, 1);
    CHECK(m.hover() == -1);
    m.key(SDLK_DOWN);
    CHECK(m.hover() == 0);
    CHECK(m.keyDriven());
    m.key(SDLK_DOWN);
    CHECK(m.hover() == 2);
    m.key(SDLK_RIGHT);
    CHECK(m.hover() == 3);
    m.key(SDLK_DOWN);
    CHECK(m.hover() == 4);
    m.key(SDLK_UP);
    CHECK(m.hover() == 3);
    // the same point again: the keys' still; a real move over nothing: none lit
    m.pointer(0, 1, 1);
    CHECK(m.hover() == 3);
    m.pointer(0, 2, 1);
    CHECK(m.hover() == -1);
    CHECK_FALSE(m.keyDriven());
    // onto a row: that one, the keys go on from it (up: its line's first column, round to the last line)
    const PickerRect r = m.rowAt(0);
    m.pointer(0, r.x + 4, r.y + 4);
    CHECK(m.hover() == 0);
    m.key(SDLK_UP);
    CHECK(m.hover() == 4);
    CHECK(m.key(SDLK_RETURN) == Modal::Acted);
    CHECK(acted == 4);
    // up from none is the first, as down is
    m.close();
    m.open();
    m.key(SDLK_UP);
    CHECK(m.hover() == 0);
}

TEST_CASE("launcher panes: rows under a list that scrolls stay put under its region") {
    auto f = font();
    REQUIRE(f);
    std::vector<ModalRow> rows;
    rows.push_back({"top", [] { return std::string("v"); }, [] {}});
    for (int i = 0; i < 10; i++) rows.push_back({"in " + std::to_string(i), [] { return std::string("v"); }, [] {}});
    rows.push_back({"under", nullptr, [] {}, 0, kLauncherYellow});
    Modal m(*f, "saves", std::move(rows), 800, 600);
    m.setList(1, 3 * kSettingsRowH, 11);
    m.open();
    const PickerRect l = m.listRect();
    CHECK(m.inList(10));
    CHECK_FALSE(m.inList(11));
    CHECK(m.maxScroll() == 10 * kSettingsRowH - 3 * kSettingsRowH);
    const PickerRect u = m.rowAt(11);
    CHECK(u.y == l.y + l.h);
    CHECK(u.y + u.h <= m.layout().pane.y + m.layout().pane.h);
    // scrolled: it stays where it is, and the keys reach it from the list's last row
    m.setScroll(m.maxScroll());
    CHECK(m.rowAt(11).y == u.y);
    m.setHover(10);
    m.key(SDLK_DOWN);
    CHECK(m.hover() == 11);
    CHECK(m.visible(11));
    // hit where it is
    m.pointer(0, u.x + 4, u.y + 4);
    CHECK(m.hover() == 11);
}
