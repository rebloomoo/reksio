// the launcher's enhanced mode: the setting and its file, strict mode as a runtime switch, the stop
// a crash point makes in a player's run (strictstop.h), and the settings rows' tips (a rest of the pointer, a long
// press) with the enhanced row among them
#include "doctest.h"

#include "audio/mixer.h"
#include "formats/font.h"
#include "objects/behaviour.h"
#include "platform/gamepicker.h"
#include "platform/games.h"
#include "platform/keymerge.h"
#include "platform/launcher.h"
#include "platform/settings.h"
#include "platform/strictstop.h"
#include "platform/video.h"

#include <SDL3/SDL.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <csignal>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <thread>

using namespace bloomoo;
using namespace bloomoo::platform;

namespace {

std::optional<formats::FntFile> launcherFont() {
    std::ifstream in(std::filesystem::path(BLOOMOO_SOURCE_DIR) / "third_party/launcher-font/lato16.fnt", std::ios::binary);
    std::string d((std::istreambuf_iterator<char>(in)), {});
    return formats::loadFnt(d);
}

bool lowercase(const std::string& t) {
    for (char c : t)
        if (std::isupper((unsigned char)c)) return false;
    return true;
}

struct Stopped {
    std::string text;
};

}

TEST_CASE("enhanced mode: on by default, kept in the settings file both ways") {
    CHECK(Settings{}.enhanced);
    CHECK(settingsFromText("").enhanced);
    Settings s;
    CHECK(settingsText(s).find("enhanced=1\n") != std::string::npos);
    s.enhanced = false;
    CHECK(settingsText(s).find("enhanced=0\n") != std::string::npos);
    CHECK_FALSE(settingsFromText(settingsText(s)).enhanced);
    CHECK(settingsFromText("enhanced=1\n").enhanced);
    // the page's json as the web reads it: a number per key; anything else leaves the default
    CHECK_FALSE(settingsFromText("enhanced=0\npauseUnfocused=1\n").enhanced);
    CHECK(settingsFromText("enhanced=x\n").enhanced);
    // the file on the desktop: written and read back
    std::filesystem::path f = std::filesystem::temp_directory_path() / ("bloomoo-enh-" + std::to_string(::getpid()) + ".ini");
    setenv("BLOOMOO_SETTINGS", f.string().c_str(), 1);
    settings() = Settings{};
    settings().enhanced = false;
    saveSettings();
    settings() = Settings{};
    loadSettings();
    CHECK_FALSE(settings().enhanced);
    std::filesystem::remove(f);
    unsetenv("BLOOMOO_SETTINGS");
    settings() = Settings{};
}

TEST_CASE("strict mode: a runtime switch, read each time (the readers keep no copy)") {
    const bool was = objects::strictMode();
    objects::strictMode() = false;
    CHECK(objects::guardsOn());
    objects::strictMode() = true;
    CHECK_FALSE(objects::guardsOn());
    objects::strictMode() = was;
}

TEST_CASE("strict stop: a crash point goes to the hook with its text; none set aborts as before") {
    const std::string t = objects::strictCrashText("CMC_Test::run 0x10001234");
    CHECK(t.rfind("the original crashes in CMC_Test::run 0x10001234 here", 0) == 0);
    // the hook (a player's run): called with the text on its own thread, the crash goes no further
    std::string got;
    objects::setStrictStopHook([&](const std::string& text) { throw Stopped{text}; });
    CHECK(objects::strictStopHooked());
    try {
        objects::strictCrash("CMC_Test::run 0x10001234");
    } catch (const Stopped& s) {
        got = s.text;
    }
    CHECK(got == t);
    // another thread's crash (a background decode): it waits there for good, the hook's thread stops at its next frame
    got.clear();
    std::atomic<bool> started{false};
    std::thread([&] {
        started = true;
        objects::strictCrash("CMC_Decode::frame 0x10005678");
    }).detach();
    while (!started) std::this_thread::yield();
    for (int i = 0; i < 2000 && got.empty(); i++) {
        try {
            objects::strictStopTake();
        } catch (const Stopped& s) {
            got = s.text;
        }
        if (got.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(got.rfind("the original crashes in CMC_Decode::frame 0x10005678 here", 0) == 0);
    objects::setStrictStopHook(nullptr);
    CHECK_FALSE(objects::strictStopHooked());
    // nothing left over: a take with no hook does nothing
    objects::strictStopTake();
    // no hook (the checks, BLOOMOO_STRICT=1): the abort the tests and tools know (rc 134 from a shell)
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    REQUIRE(pid >= 0);
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        objects::strictCrash("CMC_Test::run 0x10001234");
    }
    int st = 0;
    waitpid(pid, &st, 0);
    CHECK(WIFSIGNALED(st));
    CHECK(WTERMSIG(st) == SIGABRT);
}

TEST_CASE("strict stop: the box's text says what crashed and why the game ends") {
    const std::string strict = strictStopBoxText("the original crashes in x 0x1 here", true);
    CHECK(strict.find("the original crashes in x 0x1 here") != std::string::npos);
    CHECK(strict.find("enhanced mode is off") != std::string::npos);
    CHECK(lowercase(strict));
    const std::string both = strictStopBoxText("the original crashes in X 0x1 here", false);
    CHECK(both.find("enhanced mode") == std::string::npos);
    // back to the launcher only when the game came from it
    setStrictStopToLauncher(false);
    CHECK_FALSE(strictStopToLauncher());
    setStrictStopToLauncher(true);
    CHECK(strictStopToLauncher());
    setStrictStopToLauncher(false);
}

TEST_CASE("launcher tips: shown after the pointer rests on a row, at once by a long press whose lift presses nothing") {
    auto font = launcherFont();
    REQUIRE(font);
    int acted = 0;
    std::vector<ModalRow> rows;
    rows.push_back({"enhanced mode", [] { return std::string("on"); }, [&] { acted++; }});
    rows.back().tip = kEnhancedTip;
    rows.push_back({"no tip", [] { return std::string("on"); }, [&] { acted += 10; }});
    Modal m(*font, "settings", std::move(rows), 800, 600);
    m.open();
    m.tick(1000);
    const PickerRect r = m.rowAt(0);
    const int x = r.x + r.w / 2, y = r.y + r.h / 2;
    // the mouse onto the row: no tip yet, then after kTipMs
    m.pointer(0, x, y);
    CHECK(m.hover() == 0);
    CHECK(m.tipRow() == -1);
    m.tick(1000 + kTipMs - 1);
    CHECK(m.tipRow() == -1);
    m.tick(1000 + kTipMs);
    CHECK(m.tipRow() == 0);
    // under the row, inside the picture, its text broken into lines no wider than the box
    const PickerRect t = m.tipAt(0);
    CHECK(t.y >= r.y + r.h);
    CHECK(t.x >= 0);
    CHECK(t.x + t.w <= 800);
    CHECK(t.y + t.h <= 600);
    CHECK(m.tipLines(0).size() >= 2);
    // drawn over the pane: the tip's fill is in the picture there, not without it
    gfx::Surface s;
    s.resize(800, 600);
    m.draw(s);
    const uint16_t fill = (0x24 >> 3) << 11 | (0x30 >> 2) << 5 | (0x46 >> 3);
    CHECK(s.px[(size_t)(t.y + 2) * 800 + t.x + 2] == fill);
    // a click with the tip up acts as ever, even a slow one
    m.pointer(1, x, y);
    m.tick(1000 + 3 * kTipMs);
    CHECK_FALSE(m.longPressed());
    CHECK(m.pointer(2, x, y) == Modal::Acted);
    CHECK(acted == 1);
    // onto the row without a tip: none
    const PickerRect r1 = m.rowAt(1);
    m.pointer(0, r1.x + 4, r1.y + 4);
    m.tick(5000);
    CHECK(m.tipRow() == -1);
    // a touch: the finger's hover and press come together, the lift takes the hover away
    m.unhover();
    m.tick(6000);
    m.pointer(0, x, y);
    m.pointer(1, x, y);
    m.tick(6000 + kTipMs / 2);
    CHECK(m.tipRow() == -1);
    m.tick(6000 + kTipMs);
    CHECK(m.longPressed());
    CHECK(m.tipRow() == 0);
    // its lift presses nothing, and the tip stays up after the finger is gone
    CHECK(m.pointer(2, x, y) == Modal::Took);
    m.unhover();
    CHECK(acted == 1);
    CHECK_FALSE(m.longPressed());
    CHECK(m.tipRow() == 0);
    // the next tap takes it away and acts
    m.pointer(0, x, y);
    m.pointer(1, x, y);
    CHECK(m.tipRow() == -1);
    m.tick(6000 + kTipMs + 50);
    CHECK(m.pointer(2, x, y) == Modal::Acted);
    CHECK(acted == 2);
    // the keys' hover shows it too; closing takes it away
    m.unhover();
    m.tick(8000);
    m.key(SDLK_DOWN);
    CHECK(m.hover() == 0);
    m.tick(8000 + kTipMs);
    CHECK(m.tipRow() == 0);
    m.close();
    CHECK(m.tipRow() == -1);
    // a pane never ticked shows none (the shots, the game's boxes)
    std::vector<ModalRow> one;
    one.push_back({"enhanced mode", [] { return std::string("on"); }, [] {}});
    one.back().tip = kEnhancedTip;
    Modal n(*font, "settings", std::move(one), 800, 600);
    n.open();
    n.setHover(0);
    CHECK(n.tipRow() == -1);
}

#ifndef __EMSCRIPTEN__
// the launcher's own settings: the enhanced row on by default, its tip, every row that does something
// has a tip, all of them lowercase; the row's switch is written down at once
TEST_CASE("launcher settings: enhanced mode on by default with its tip; every row has a lowercase tip") {
    namespace fs = std::filesystem;
    const fs::path data = BLOOMOO_DATA_DIR;
    if (!fs::exists(data / "launcher")) {
        MESSAGE("no launcher files in " << data.string());
        return;
    }
    fs::path f = fs::temp_directory_path() / ("bloomoo-enhrow-" + std::to_string(::getpid()) + ".ini");
    setenv("BLOOMOO_SETTINGS", f.string().c_str(), 1);
    settings() = Settings{};
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    REQUIRE(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS));
    {
        Video video;
        REQUIRE(video.open(800, 600, "launcher", true));
        audio::Mixer mixer;
        std::vector<const Game*> games;
        for (auto& g : allGames()) games.push_back(&g);
        PickerOptions po;
        po.dataRoot = data.string();
        po.settingsOpen = true;
        int frame = 0;
        std::vector<std::string> labels, missing, upper;
        std::string enhancedValue, enhancedAfter, enhancedTip;
        std::function<void()> enhancedAct, exitAct;
        po.nextFrame = [&] {
            frame++;
            REQUIRE(frame < 50);
            if (frame == 3 && enhancedAct) enhancedAct();
            if (frame == 5 && exitAct) exitAct();
        };
        po.onFrame = [&](const Modal& m, const gfx::Surface&) {
            if (!m.isOpen()) return;
            for (auto& r : m.rows())
                if (r.label == "enhanced mode") {
                    if (enhancedValue.empty()) enhancedValue = r.value();
                    else enhancedAfter = r.value();
                    enhancedTip = r.tip;
                    enhancedAct = r.act;
                }
            if (!labels.empty()) return;
            for (auto& r : m.rows()) {
                labels.push_back(r.label);
                if (r.act && r.tip.empty()) missing.push_back(r.label);
                if (!lowercase(r.tip)) upper.push_back(r.label);
            }
            exitAct = m.rows().back().act;
        };
        CHECK(pickGame(video, mixer, games, po) == nullptr);
        CHECK(std::count(labels.begin(), labels.end(), std::string("enhanced mode")) == 1);
        CHECK(enhancedValue == "on");
        CHECK(enhancedAfter == "off");
        CHECK(enhancedTip == kEnhancedTip);
        CHECK(missing.empty());
        CHECK(upper.empty());
        CHECK_FALSE(settings().enhanced);
        settings() = Settings{};
        loadSettings();
        CHECK_FALSE(settings().enhanced);
    }
    SDL_Quit();
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
    fs::remove(f);
    unsetenv("BLOOMOO_SETTINGS");
    settings() = Settings{};
}
#endif

TEST_CASE("enhanced mode: the keyboard's held keys go up with the focus; the sound of a game going on in the background") {
    KeyMerge k;
    k.set(KeySource::Keyboard, 0xc8, true);   // up arrow
    k.set(KeySource::Keyboard, 0x39, true);   // space
    k.set(KeySource::Joystick, 0xcb, true);   // the stick's left: not the keyboard's
    k.set(KeySource::Keyboard, 0x1e, true);
    k.set(KeySource::Keyboard, 0x1e, false);  // let go before
    std::vector<int> told;
    k.eachHeld(KeySource::Keyboard, [&](int code) {
        if (k.set(KeySource::Keyboard, code, false)) told.push_back(code);
    });
    CHECK(told == std::vector<int>{0x39, 0xc8});
    CHECK_FALSE(k.holds(KeySource::Keyboard, 0xc8));
    CHECK(k.holds(KeySource::Joystick, 0xcb));
    // strict: quiet behind another window, as the original's buffers without DSBCAPS_GLOBALFOCUS
    CHECK(quietUnfocused(true, false, false));
    // enhanced: quiet only where the game stops (background pause) or a box holds it
    CHECK(quietUnfocused(false, true, false));
    CHECK(quietUnfocused(false, false, true));
    CHECK_FALSE(quietUnfocused(false, false, false));
}
