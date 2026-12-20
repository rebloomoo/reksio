// a game's menu in the launcher: the long press and the right click that open it (and pick nothing), the pane it
// shares with the settings (pointer, keys), the play clock and its place in the settings, the texts of its rows
#include "doctest.h"

#include "formats/font.h"
#include "gfx/surface.h"
#include "platform/gamepicker.h"
#include "platform/playtime.h"
#include "platform/settings.h"
#include "platform/tilemenu.h"
#include "saveroot.h"

#include <SDL3/SDL.h>
#include <unistd.h>

#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

using namespace bloomoo;
using namespace bloomoo::platform;

namespace {

std::optional<formats::FntFile> font() {
    std::ifstream in(std::filesystem::path(BLOOMOO_SOURCE_DIR) / "third_party/launcher-font/lato16.fnt", std::ios::binary);
    std::string d((std::istreambuf_iterator<char>(in)), {});
    return formats::loadFnt(d);
}

SDL_Event button(Uint32 type, Uint8 b, float x, float y, uint64_t ms) {
    SDL_Event e{};
    e.type = type;
    e.button.button = b;
    e.button.x = x, e.button.y = y;
    e.button.timestamp = ms * 1000000;
    return e;
}

}

TEST_CASE("tile menu: a press held on an art opens its menu and its lift picks nothing") {
    Picker p({false, false, true, true, true, true}, 800, 600);
    auto& a = p.layout().arts[4];
    float x = a.x + a.w / 2.f, y = a.y + a.h / 2.f;
    SUBCASE("held") {
        p.pointerMove(x, y);
        p.pointerDown(x, y, 1000);
        CHECK(p.tick(1000 + kLongPressMs - 1) == Picker::None);
        CHECK(p.tick(1000 + kLongPressMs) == Picker::Menu);
        CHECK(p.menu() == 4);
        // the lift on the same art: no game
        CHECK(p.pointerUp(x, y) == Picker::None);
        CHECK(p.tick(5000) == Picker::None);
    }
    SUBCASE("a short press picks as before") {
        p.pointerDown(x, y, 1000);
        CHECK(p.tick(1000 + kLongPressMs - 100) == Picker::None);
        CHECK(p.pointerUp(x, y) == Picker::Chosen);
    }
    SUBCASE("another contact landed while held (a finger beside a pen): no menu, the lift picks") {
        p.pointerDown(x, y, 1000);
        p.noLongPress();
        CHECK(p.tick(3000) == Picker::None);
        CHECK(p.pointerUp(x, y) == Picker::Chosen);
    }
    SUBCASE("moved off the art while held: no menu") {
        p.pointerDown(x, y, 1000);
        p.pointerMove(5, 5);
        CHECK(p.tick(3000) == Picker::None);
    }
    SUBCASE("the mouse: held, and the right button") {
        CHECK(p.handle(button(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, x, y, 200)) == Picker::None);
        CHECK(p.tick(200 + kLongPressMs) == Picker::Menu);
        CHECK(p.handle(button(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, x, y, 900)) == Picker::None);
        auto& b = p.layout().arts[2];
        CHECK(p.handle(button(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT, b.x + 5.f, b.y + 5.f, 1000)) == Picker::Menu);
        CHECK(p.menu() == 2);
        // grey arts have none
        auto& g = p.layout().arts[0];
        CHECK(p.handle(button(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT, g.x + 5.f, g.y + 5.f, 1100)) == Picker::None);
    }
}

TEST_CASE("tile menu: the pane, the settings' own: buttons, lines that only tell, keys, closing") {
    auto f = font();
    REQUIRE(f);
    int acted = -1, hovers = 0, closes = 0, clicks = 0;
    // the order the sounds came in: h a hover, c a click, a the act
    std::string order;
    std::vector<ModalRow> rows{{"playtime", [] { return std::string("3h05m00s"); }, nullptr},
                               {"download save", [] { return std::string("download"); }, [&] { acted = 1, order += 'a'; }},
                               {"last played", [] { return std::string("2026-11-12 14:03"); }, nullptr},
                               {"load save", [] { return std::string("load"); }, [&] { acted = 3, order += 'a'; }}};
    Modal m(*f, "Reksio i Kapitan Nemo", rows, 800, 600);
    m.onHover = [&] { hovers++, order += 'h'; };
    m.onClick = [&] { clicks++, order += 'c'; };
    m.onClose = [&] { closes++; };
    CHECK(m.pointer(2, 400, 300) == Modal::None);
    m.open();
    // the same layout as the settings' of as many rows, the x as far down as this title's letters
    SettingsLayout s = settingsLayout(*f, 4, 800, 600);
    CHECK(m.layout().pane.x == s.pane.x);
    CHECK(m.layout().pane.h == s.pane.h);
    PickerRect r0 = m.rowAt(0), r1 = m.rowAt(1);
    SUBCASE("a line that tells has its value grey (190, 190, 190), a button's stays yellow") {
        gfx::Surface sc;
        sc.resize(800, 600);
        m.draw(sc);
        const uint16_t grey = (uint16_t)((190 >> 3) << 11 | (190 >> 2) << 5 | 190 >> 3);
        const uint16_t yellow = (uint16_t)((0xff >> 3) << 11 | (0xd0 >> 2) << 5 | 0x60 >> 3);
        auto count = [&](PickerRect r, uint16_t c) {
            int n = 0;
            // the right half: the value, never the label
            for (int y = r.y; y < r.y + r.h; y++)
                for (int x = r.x + r.w / 2; x < r.x + r.w; x++) n += sc.px[(size_t)y * 800 + x] == c;
            return n;
        };
        for (size_t i : {0, 2}) {
            CHECK(count(m.rowAt(i), grey) > 10);
            CHECK(count(m.rowAt(i), yellow) == 0);
        }
        for (size_t i : {1, 3}) {
            CHECK(count(m.rowAt(i), yellow) > 10);
            CHECK(count(m.rowAt(i), grey) == 0);
        }
    }
    SUBCASE("a line that tells is no button") {
        m.pointer(0, r0.x + 20, r0.y + 5);
        CHECK(m.hover() == -1);
        m.pointer(1, r0.x + 20, r0.y + 5);
        CHECK(m.pointer(2, r0.x + 20, r0.y + 5) == Modal::Took);
        CHECK(acted == -1);
        // no sound of either kind
        CHECK(order.empty());
        CHECK(m.key(SDLK_RETURN) == Modal::Took);
        CHECK(order.empty());
    }
    SUBCASE("a button: hovered with its sound, pressed with the click before its act") {
        m.pointer(0, r1.x + 20, r1.y + 5);
        CHECK(m.hover() == 1);
        CHECK(hovers == 1);
        m.pointer(1, r1.x + 20, r1.y + 5);
        CHECK(clicks == 0);
        CHECK(m.pointer(2, r1.x + 20, r1.y + 5) == Modal::Acted);
        CHECK(acted == 1);
        CHECK(order == "hca");
        // pressed again where it is: the click alone, no hover again
        m.pointer(1, r1.x + 20, r1.y + 5);
        m.pointer(2, r1.x + 20, r1.y + 5);
        CHECK(order == "hcaca");
    }
    SUBCASE("a tap on a button not hovered yet: its hover, then its click (rikn's ONFOCUSON, ONCLICKED)") {
        // a finger's press comes with no move before it: the press hovers, the lift clicks
        m.pointer(1, r1.x + 20, r1.y + 5);
        CHECK(order == "h");
        CHECK(m.pointer(2, r1.x + 20, r1.y + 5) == Modal::Acted);
        CHECK(order == "hca");
        // the launcher unhovers at a finger's lift: the next tap on the same button is hover and click again
        m.unhover();
        m.pointer(1, r1.x + 20, r1.y + 5);
        m.pointer(2, r1.x + 20, r1.y + 5);
        CHECK(order == "hcahca");
    }
    SUBCASE("the lift of the press that opened it does nothing") {
        CHECK(m.pointer(2, r1.x + 20, r1.y + 5) == Modal::Took);
        CHECK(acted == -1);
        CHECK(m.isOpen());
        CHECK(clicks == 0);
    }
    SUBCASE("keys: down and up over the buttons only, enter presses, escape closes") {
        CHECK(m.key(SDLK_DOWN) == Modal::Took);
        CHECK(m.hover() == 1);
        m.key(SDLK_DOWN);
        CHECK(m.hover() == 3);
        m.key(SDLK_DOWN);
        CHECK(m.hover() == 1);
        m.key(SDLK_UP);
        CHECK(m.hover() == 3);
        CHECK(order == "hhhh");
        CHECK(m.key(SDLK_RETURN) == Modal::Acted);
        CHECK(acted == 3);
        CHECK(order == "hhhhca");
        CHECK(m.key(SDLK_SPACE) == Modal::Acted);
        CHECK(order == "hhhhcaca");
        CHECK(m.key(SDLK_1) == Modal::Took);
        CHECK(m.key(SDLK_ESCAPE) == Modal::Closed);
        CHECK_FALSE(m.isOpen());
        CHECK(closes == 1);
        // escape closes with no click
        CHECK(clicks == 2);
    }
    SUBCASE("the x and a lift outside close it") {
        PickerRect c = m.layout().close;
        m.pointer(1, c.x + 9, c.y + 9);
        CHECK(m.pointer(2, c.x + 9, c.y + 9) == Modal::Closed);
        // the x is a button: its hover, its click
        CHECK(order == "hc");
        m.open();
        m.pointer(1, 5, 5);
        CHECK(m.pointer(2, 5, 5) == Modal::Closed);
        CHECK(closes == 2);
        // a lift outside: no click
        CHECK(order == "hc");
    }
}

TEST_CASE("tile menu: the play clock counts unpaused time and keeps it in the settings") {
    Settings was = settings();
    std::string file = (std::filesystem::temp_directory_path() / ("bloomoo-play-" + std::to_string(::getpid()) + ".ini")).string();
    setenv("BLOOMOO_SETTINGS", file.c_str(), 1);
    settings() = Settings{};
    {
        PlayClock off("rikn", false, 1700000000);
        off.tick(0, true);
        off.tick(60000, true);
    }
    CHECK(settings().play.empty());
    {
        PlayClock c("rikn", true, 1700000000);
        CHECK(settings().play["rikn"].last == 1700000000);
        uint64_t t = 1000;
        c.tick(t, true);
        for (int i = 0; i < 10; i++) c.tick(t += 500, true);   // 5 s
        for (int i = 0; i < 10; i++) c.tick(t += 500, false);  // paused: none
        c.tick(t += 500, true);                                // the frame it goes on at: none yet
        CHECK(c.countedMs() == 5000);
        c.tick(t += 3600000, true);                            // a machine asleep, a frozen page: none
        CHECK(c.countedMs() == 5000);
        for (int i = 0; i < 20; i++) c.tick(t += 500, true);   // 15 s: written once past 10
        CHECK(settings().play["rikn"].seconds == 10);
    }
    // the rest at the end
    CHECK(settings().play["rikn"].seconds == 15);
    loadSettings();
    CHECK(settings().play["rikn"].seconds == 15);
    CHECK(settings().play["rikn"].last == 1700000000);
    std::filesystem::remove(file);
    unsetenv("BLOOMOO_SETTINGS");
    settings() = was;
}

TEST_CASE("tile menu: the play clock counts only the frames of a running game") {
    Settings was = settings();
    std::string file = (std::filesystem::temp_directory_path() / ("bloomoo-playrun-" + std::to_string(::getpid()) + ".ini")).string();
    setenv("BLOOMOO_SETTINGS", file.c_str(), 1);
    settings() = Settings{};
    {
        PlayClock c("rikn", true, 1700000000);
        uint64_t t = 5000;
        // the time before the first frame (the start, its files) is not play
        c.tick(t, true);
        CHECK(c.countedMs() == 0);
        for (int i = 0; i < 60; i++) c.tick(t += 16, true);
        CHECK(c.countedMs() == 960);
        // a box open for 2 s, frames go on: none of it, nor the frame that ends it
        for (int i = 0; i < 125; i++) c.tick(t += 16, false);
        c.tick(t += 16, true);
        CHECK(c.countedMs() == 960);
        c.tick(t += 16, true);
        CHECK(c.countedMs() == 976);
        // a hidden page that stops: told, then no frame for a while, short or long
        for (uint64_t gone : {300u, 999u, 1000u, 20000u}) {
            int64_t before = c.countedMs();
            c.away();
            c.tick(t += gone, true);
            CHECK(c.countedMs() == before);
            c.tick(t += 24, true);
            CHECK(c.countedMs() == before + 24);
        }
        // a clock that went back counts nothing
        c.tick(t -= 500, true);
        CHECK(c.countedMs() == 976 + 4 * 24);
        c.tick(t += 4, true);
        CHECK(c.countedMs() == 976 + 4 * 24 + 4);
    }
    {
        // the longest gap that is still the game running, and the first that is not
        settings() = Settings{};
        PlayClock c("rikn", true, 1700000000);
        uint64_t t = 0;
        c.tick(t, true);
        c.tick(t += kPlayGapMs, true);
        CHECK(c.countedMs() == (int64_t)kPlayGapMs);
        c.tick(t += kPlayGapMs + 1, true);
        CHECK(c.countedMs() == (int64_t)kPlayGapMs);
        // the background with the pause off: a pass every 100 ms, all play
        for (int i = 0; i < 30; i++) c.tick(t += 100, true);
        CHECK(c.countedMs() == (int64_t)kPlayGapMs + 3000);
        // away, then a flush: nothing more goes in, nothing is lost
        c.away();
        flushPlayClock();
        CHECK(settings().play["rikn"].seconds == 4);
        c.tick(t += 60000, true);
        flushPlayClock();
        CHECK(settings().play["rikn"].seconds == 4);
    }
    std::filesystem::remove(file);
    unsetenv("BLOOMOO_SETTINGS");
    settings() = was;
}

TEST_CASE("tile menu: the time played survives a kill after a checkpoint, and is not counted twice") {
    Settings was = settings();
    std::string file = (std::filesystem::temp_directory_path() / ("bloomoo-playkill-" + std::to_string(::getpid()) + ".ini")).string();
    setenv("BLOOMOO_SETTINGS", file.c_str(), 1);
    settings() = Settings{};
    saveSettings(false);
    {
        // a kill: the clock never ends (no flush at the end); what is in the file is what the next run reads
        auto* killed = new PlayClock("rikn", true, 1700000000);
        uint64_t t = 1000;
        killed->tick(t, true);
        for (int i = 0; i < 24; i++) killed->tick(t += 500, true);  // 12 s: the checkpoint at 10
        for (int i = 0; i < 40; i++) killed->tick(t += 500, false); // paused: no checkpoint, nothing counted
        settings() = Settings{};
        loadSettings();
        CHECK(settings().play["rikn"].seconds == 10);
        CHECK(settings().play["rikn"].last == 1700000000);
        // never deleted, as a killed process never runs its end; flushPlayClock no longer reaches it
        (void)killed;
    }
    {
        // a checkpoint, a flush from the page or a lifecycle event, more play, the end: each second once
        settings() = Settings{};
        PlayClock c("riwc", true, 1700000100);
        uint64_t t = 1000;
        c.tick(t, true);
        for (int i = 0; i < 24; i++) c.tick(t += 500, true);  // 12 s, 10 written
        flushPlayClock();                                     // 12
        CHECK(settings().play["riwc"].seconds == 12);
        flushPlayClock();
        CHECK(settings().play["riwc"].seconds == 12);
        for (int i = 0; i < 18; i++) c.tick(t += 500, true);  // 9 s more: under a checkpoint
        CHECK(settings().play["riwc"].seconds == 12);
    }
    CHECK(settings().play["riwc"].seconds == 21);
    settings() = Settings{};
    loadSettings();
    CHECK(settings().play["riwc"].seconds == 21);
    // the clock gone: nothing for a flush
    flushPlayClock();
    std::filesystem::remove(file);
    unsetenv("BLOOMOO_SETTINGS");
    settings() = was;
}

TEST_CASE("tile menu: play records in the settings' text") {
    Settings s;
    s.play["rikn"] = {12345, 1762950000};
    s.play["riwc"] = {0, 1762950001};
    std::string t = settingsText(s);
    CHECK(t.find("played.rikn=12345\n") != std::string::npos);
    CHECK(t.find("lastPlayed.riwc=1762950001\n") != std::string::npos);
    CHECK(t.find("played.riwc=") == std::string::npos);
    Settings b = settingsFromText(t + "played.ric=-5\nplayed.=7\nlastPlayed.rikwa=4102444800\n");
    CHECK(b.play["rikn"] == s.play["rikn"]);
    CHECK(b.play["riwc"] == s.play["riwc"]);
    CHECK(b.play.count("ric") == 0);
    CHECK(b.play.count("") == 0);
    // past 2038, a 64 bit number on every target
    CHECK(b.play["rikwa"].last == 4102444800LL);
    // the other settings read as before
    CHECK(b.aliasing == s.aliasing);
}

TEST_CASE("tile menu: playtime as Xs, Xm YYs, Xh YYm ZZs") {
    CHECK(playedText(0) == "0s");
    CHECK(playedText(-5) == "0s");
    CHECK(playedText(7) == "7s");
    CHECK(playedText(59) == "59s");
    CHECK(playedText(60) == "1m 00s");
    CHECK(playedText(61) == "1m 01s");
    CHECK(playedText(754) == "12m 34s");
    CHECK(playedText(3599) == "59m 59s");
    CHECK(playedText(3600) == "1h 00m 00s");
    CHECK(playedText(7260) == "2h 01m 00s");
    CHECK(playedText(11523) == "3h 12m 03s");
    CHECK(playedText(3600 * 100 + 305) == "100h 05m 05s");
}

TEST_CASE("tile menu: last played as yyyy-mm-dd hh:mm, local, 24 h; - when never") {
    const char* was = std::getenv("TZ");
    std::string keep = was ? was : "";
    setenv("TZ", "UTC", 1);
    tzset();
    CHECK(dateText(0) == "-");
    CHECK(dateText(-1) == "-");
    CHECK(dateText(1762950000) == "2025-11-12 12:20");
    CHECK(dateText(1762950000 + 6 * 3600) == "2025-11-12 18:20");
    CHECK(dateText(4102444800LL) == "2100-01-01 00:00");
    // local time: the same moment two hours east
    setenv("TZ", "UTC-2", 1);
    tzset();
    CHECK(dateText(1762950000 + 6 * 3600) == "2025-11-12 20:20");
    if (was) setenv("TZ", keep.c_str(), 1);
    else unsetenv("TZ");
    tzset();
}

TEST_CASE("tile menu: downloaded data in MB with one decimal") {
    CHECK(mbText(0) == "0.0 MB");
    CHECK(mbText(-2) == "0.0 MB");
    CHECK(mbText(5000) == "0.0 MB");
    CHECK(mbText(1536 * 1024) == "1.5 MB");
    CHECK(mbText(123456789) == "117.7 MB");
}

TEST_CASE("tile menu: the clear row while the size is counted") {
    // counting and nothing to show yet
    CHECK(clearText(-1, true) == "calculating...");
    CHECK(clearText(0, true) == "calculating...");
    CHECK(clearText(52000, true) == "calculating...");
    // the count on its way up
    CHECK(clearText(1536 * 1024, true) == "clear 1.5 MB");
    // counted (or the stored size): an empty cache says so
    CHECK(clearText(0, false) == "clear 0.0 MB");
    CHECK(clearText(1536 * 1024, false) == "clear 1.5 MB");
    // no cache in this browser
    CHECK(clearText(-2, false) == "clear 0.0 MB");
}

TEST_CASE("tile menu: the desktop's rows, playtime and last played that only tell, download and load, no clear") {
    const Game* g = findGame("rikn");
    if (!g) return;
    Settings keep = settings();
    settings().play["rikn"] = {3725, 1762950000};
    // save folders of the test's own: a disc's folder of this machine's would be a row more
    const std::string root = (std::filesystem::temp_directory_path() / ("bloomoo-tilerows-" + std::to_string(::getpid()))).string();
    setDesktopSaveRoot(root);
    struct Back {
        std::string root;
        ~Back() {
            setDesktopSaveRoot(bloomoo::tests::testSaveRoot());
            std::error_code ec;
            std::filesystem::remove_all(root, ec);
        }
    } back{root};
    TileMenu m(*g);
    m.tick(1000);
    auto rows = m.rows();
    REQUIRE(rows.size() == 4);
    CHECK(rows[2].label == "download save");
    CHECK(rows[2].value() == "save");
    CHECK(rows[2].act);
    CHECK(rows[3].label == "load save");
    CHECK(rows[3].value() == "load");
    CHECK(rows[3].act);
    CHECK(rows[0].label == "playtime");
    CHECK(rows[0].value() == "1h 02m 05s");
    CHECK_FALSE(rows[0].act);
    CHECK(rows[1].label == "last played");
    CHECK(rows[1].value().size() == 16);
    CHECK_FALSE(rows[1].act);
    settings().play.erase("rikn");
    CHECK(rows[0].value() == "0s");
    CHECK(rows[1].value() == "-");
    settings() = keep;
}

