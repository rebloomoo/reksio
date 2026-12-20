// the dlls' blocking MessageBoxA as the in-game box (engine/msgbox.h, platform/msgbox.h):
// CWindow::QuitOnError's box of ric 0x100e1b30, riu 0x100a52f0 (CImage::Load 0x10028c50 passes the name alone) and
// risp 0x10063430 (its quit after the box), riu's CMC_Runner::msgBox 0x10062150; the box's pane and its own loop
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_core_ric.h"
#include "engine/game_core_risp.h"
#include "engine/msgbox.h"
#include "engine/runtime.h"
#include "engine/scene.h"
#include "engine/window_riu.h"
#include "formats/font.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/image.h"
#include "platform/msgbox.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <deque>
#include <filesystem>
#include <fstream>

using namespace bloomoo;

namespace {

struct Box {
    std::string text, caption;
    uint32_t type;
};

// the hook as the app's, recording each box; during: what the test looks at while it is up
struct HookScope {
    std::vector<Box> boxes;
    std::function<void()> during;
    HookScope() {
        engine::msgBoxHook() = [this](const std::string& t, const std::string& c, uint32_t ty) {
            boxes.push_back({t, c, ty});
            if (during) during();
            return engine::kIdOk;
        };
    }
    ~HookScope() { engine::msgBoxHook() = nullptr; }
};

// strict mode (enhanced mode off) or not for one test, as it was after
struct StrictScope {
    bool was;
    explicit StrictScope(bool on) : was(objects::strictMode()) { objects::strictMode() = on; }
    ~StrictScope() { objects::strictMode() = was; }
};

struct GameScope {
    const engine::GameProfile* was;
    explicit GameScope(const engine::GameProfile& g) : was(engine::swapGame(&g)) {}
    ~GameScope() { engine::swapGame(was); }
};

// the dll's bytes, cp1250
const std::string kBefore = "Wyst\xb9pi\xb3 b\xb3\xb9" "d krytyczny, plik: ", kAfter = " nie zosta\xb3 odnaleziony.";

platform::LauncherLook look() {
    platform::LauncherLook l;
    std::ifstream in(std::filesystem::path(BLOOMOO_SOURCE_DIR) / "third_party/launcher-font/lato16.fnt", std::ios::binary);
    std::string d((std::istreambuf_iterator<char>(in)), {});
    l.font = formats::loadFnt(d);
    for (auto& h : l.hand) {
        h.w = h.h = 4;
        h.px.assign(16, 0xffff);
    }
    return l;
}

}

TEST_CASE("messageBoxA: no hook gives IDOK at once; the hook's box is never made inside another") {
    CHECK(engine::messageBoxA("a", "b", 0) == engine::kIdOk);
    HookScope h;
    h.during = [&] { CHECK(engine::messageBoxA("inner", "", 0) == engine::kIdOk); };
    engine::messageBoxA("outer", "", 0);
    REQUIRE(h.boxes.size() == 1);
    CHECK(h.boxes[0].text == "outer");
}

TEST_CASE("QuitOnError's box text: the dll's cp1250 bytes around the text") {
    CHECK(engine::quitOnErrorBoxText("x.img") == kBefore + "x.img" + kAfter);
}

TEST_CASE("ric's CWindow::QuitOnError 0x100e1b30: code 2000's box, caption \"\", MB_ICONHAND; nothing stops") {
    StrictScope strict(true);
    HookScope h;
    engine::quitOnErrorRic(0, "x.img");
    engine::quitOnErrorRic(2001, "x.img");
    CHECK(h.boxes.empty());
    engine::quitOnErrorRic(2000, "x.img");
    REQUIRE(h.boxes.size() == 1);
    CHECK(h.boxes[0].text == kBefore + "x.img" + kAfter);
    CHECK(h.boxes[0].caption == "");
    CHECK(h.boxes[0].type == 0x10);
}

TEST_CASE("riu's CWindow::QuitOnError 0x100a52f0: the box with the title; CImage::Load 0x10028c50 passes the name alone") {
    StrictScope strict(true);
    HookScope h;
    engine::quitOnErrorRiu(5, "a.img");
    CHECK(h.boxes.empty());
    objects::imageFileMissingRiu("a.img");
    REQUIRE(h.boxes.size() == 1);
    CHECK(h.boxes[0].text == kBefore + "a.img" + kAfter);
    CHECK(h.boxes[0].caption == "Reksio i Ufo");
    CHECK(h.boxes[0].type == 0x10);
}

TEST_CASE("risp's CWindow::QuitOnError 0x10063430: the box first, the quit only after it is closed (both modes)") {
    StrictScope strict(false);
    GameScope gs(engine::rispRow());
    engine::Runtime rt;
    HookScope h;
    bool quitWhileUp = true;
    h.during = [&] { quitWhileUp = rt.quitPosted; };
    CHECK(engine::quitOnErrorRisp(rt, 2000, 1, "a.ann"));
    REQUIRE(h.boxes.size() == 1);
    CHECK(h.boxes[0].text == kBefore + "a.ann" + kAfter);
    CHECK(h.boxes[0].caption == "ReksioPiraci");
    CHECK(h.boxes[0].type == 0x10);
    CHECK_FALSE(quitWhileUp);
    CHECK(rt.quitPosted);
    // another code: no box, and the type 1 still quits
    engine::Runtime rt2;
    CHECK(engine::quitOnErrorRisp(rt2, 5, 1, "a"));
    CHECK(h.boxes.size() == 1);
}

TEST_CASE("riu's CMC_Runner::msgBox 0x10062150: NAME (TYPE) and the value, MB_OK; the run waits in the box") {
    engine::GameProfile g = engine::game();
    g.runnerMsgBox = true;
    GameScope gs(g);
    StrictScope strict(true);
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto app = engine::loadApplication(eng, script::parseCnvLines({"OBJECT=APP", "APP:TYPE=APPLICATION"}));
    app->initialize(nullptr);
    eng.initObjects(eng.createObjects(app.get(), std::make_shared<script::CnvFile>(script::parseCnvLines(
                                                      {"OBJECT=VAR_1", "VAR_1:TYPE=INTEGER", "VAR_1:VALUE=3", "OBJECT=J",
                                                       "J:TYPE=INTEGER", "J:VALUE=0", "OBJECT=BH", "BH:TYPE=BEHAVIOUR",
                                                       "BH:CODE={VAR_1^MSGBOX();J^SET(5);}"}))));
    HookScope h;
    int jWhileUp = -1;
    h.during = [&] { jWhileUp = app->getObject("J")->value().toInt(); };
    script::Ctx ctx;
    ctx.cont = app.get();
    script::runText("BH^RUN()", ctx);
    REQUIRE(h.boxes.size() == 1);
    CHECK(h.boxes[0].caption == "VAR_1 (INTEGER)");
    CHECK(h.boxes[0].text == "3");
    CHECK(h.boxes[0].type == 0);
    // the next statement runs only after the box is closed
    CHECK(jWhileUp == 0);
    CHECK(app->getObject("J")->value().toInt() == 5);
}

TEST_CASE("msgBox of the other games: no box (rikn 0x1007ee30, rikwa 0x1007f2c0, riwc 0x1004c190, ric 0x100466c0)") {
    engine::GameProfile g = engine::game();
    g.runnerMsgBox = false;
    GameScope gs(g);
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto app = engine::loadApplication(eng, script::parseCnvLines({"OBJECT=APP", "APP:TYPE=APPLICATION"}));
    app->initialize(nullptr);
    eng.initObjects(eng.createObjects(app.get(), std::make_shared<script::CnvFile>(script::parseCnvLines({"OBJECT=I", "I:TYPE=INTEGER"}))));
    HookScope h;
    script::Ctx ctx;
    ctx.cont = app.get();
    script::runText("I^MSGBOX();", ctx);
    CHECK(h.boxes.empty());
}

TEST_CASE("the box's pane: the caption as its title, the text broken to the pane, an OK button") {
    platform::LauncherLook l = look();
    REQUIRE(l.font);
    const std::string text = kBefore + "dane/game/a/very/long/path/to/an/image/that/does/not/exist/anywhere.img" + kAfter;
    platform::MsgBoxPane p(l, "Reksio i Ufo", text, 800, 600);
    CHECK(p.modal().title() == "Reksio i Ufo");
    const auto& rows = p.modal().rows();
    REQUIRE(rows.size() >= 3);
    std::string joined;
    for (size_t i = 0; i + 1 < rows.size(); i++) {
        CHECK(platform::launcherTextInk(*l.font, rows[i].label).w <= 600);
        CHECK_FALSE(rows[i].act);
        joined += rows[i].label;
    }
    // nothing of the text lost but the spaces at the breaks
    std::string flat;
    for (char c : text)
        if (c != ' ') flat += c;
    std::string got;
    for (char c : joined)
        if (c != ' ') got += c;
    CHECK(got == flat);
    CHECK(rows.back().value() == "OK");
    CHECK(rows.back().act);
    // the pane inside the picture
    CHECK(p.modal().layout().pane.y >= 0);
    CHECK(p.modal().layout().pane.y + p.modal().layout().pane.h <= 600);
    // the text's own line breaks
    CHECK(platform::MsgBoxPane::lines(*l.font, "a\r\nb\nc", 600) == std::vector<std::string>{"a", "b", "c"});
    CHECK(platform::MsgBoxPane::lines(*l.font, "", 600) == std::vector<std::string>{""});
    // a text of many lines stops at kMaxLines
    std::string many;
    for (int i = 0; i < 40; i++) many += "x\n";
    platform::MsgBoxPane m(l, "", many, 800, 600);
    CHECK(m.modal().rows().size() == platform::MsgBoxPane::kMaxLines + 1);
}

namespace {

SDL_Event key(Uint32 type, SDL_Scancode sc, bool repeat = false) {
    SDL_Event e{};
    e.type = type;
    e.key.scancode = sc;
    e.key.key = SDLK_A;
    e.key.down = type == SDL_EVENT_KEY_DOWN;
    e.key.repeat = repeat;
    return e;
}

SDL_Event button(Uint32 type, float x, float y) {
    SDL_Event e{};
    e.type = type;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x, e.button.y = y;
    return e;
}

// a loop on a list of frames of events: each poll round takes the next frame's
struct FakeWindow {
    std::deque<std::vector<SDL_Event>> frames;
    std::vector<SDL_Event> current, pushed;
    int presents = 0, sleeps = 0;
    bool inFrame = false;
    platform::MsgBoxLoop loop() {
        platform::MsgBoxLoop l;
        l.poll = [this](SDL_Event& e) {
            if (!inFrame) {
                if (frames.empty()) return false;
                current = frames.front();
                frames.pop_front();
                inFrame = true;
            }
            if (current.empty()) {
                inFrame = false;
                return false;
            }
            e = current.front();
            current.erase(current.begin());
            return true;
        };
        l.present = [this](const gfx::Surface&) { presents++; };
        l.toPicture = [](float x, float y, int& gx, int& gy) { gx = (int)x, gy = (int)y; };
        l.windowSize = [](int& w, int& h) { w = 800, h = 600; };
        l.sleep = [this](uint32_t) { sleeps++; };
        l.pushBack = [this](const SDL_Event& e) { pushed.push_back(e); };
        return l;
    }
};

}

TEST_CASE("the box's loop: up until a click or a key; the lifts of presses from before it go back to the game") {
    platform::LauncherLook l = look();
    REQUIRE(l.font);
    gfx::Surface under;
    under.resize(800, 600);
    SUBCASE("a key closes it, a repeat does not, the key's lift is the box's") {
        FakeWindow w;
        w.frames = {{}, {key(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_A, true)}, {key(SDL_EVENT_KEY_UP, SDL_SCANCODE_B)}, {}, {key(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_A)}};
        platform::MsgBoxPane p(l, "", "t", 800, 600);
        auto loop = w.loop();
        CHECK(loop.run(p, under, 10, 10) == engine::kIdOk);
        CHECK(p.closed());
        CHECK(w.presents >= 4);
        // the lift of a key pressed before the box goes back to the game, nothing else
        REQUIRE(w.pushed.size() == 1);
        CHECK(w.pushed[0].type == SDL_EVENT_KEY_UP);
        CHECK(w.pushed[0].key.scancode == SDL_SCANCODE_B);
    }
    SDL_Event up = button(SDL_EVENT_MOUSE_BUTTON_UP, 5, 5), down = button(SDL_EVENT_MOUSE_BUTTON_DOWN, 5, 5);
    SUBCASE("the lift of the click that made it closes nothing; a whole click does") {
        FakeWindow w;
        w.frames = {{up}, {}, {down}, {}, {up}};
        platform::MsgBoxPane p(l, "", "t", 800, 600);
        auto loop = w.loop();
        loop.run(p, under, 10, 10);
        CHECK(p.closed());
        REQUIRE(w.pushed.size() == 1);
        CHECK(w.pushed[0].type == SDL_EVENT_MOUSE_BUTTON_UP);
    }
    SUBCASE("a tap closes it") {
        FakeWindow w;
        SDL_Event f{};
        f.type = SDL_EVENT_FINGER_DOWN;
        f.tfinger.fingerID = 7;
        f.tfinger.touchID = 3;
        f.tfinger.x = f.tfinger.y = 0.5f;
        SDL_Event g = f;
        g.type = SDL_EVENT_FINGER_UP;
        w.frames = {{f}, {}, {g}};
        platform::MsgBoxPane p(l, "", "t", 800, 600);
        auto loop = w.loop();
        loop.run(p, under, 10, 10);
        CHECK(p.closed());
        CHECK(w.pushed.empty());
    }
    SUBCASE("a quit ends it and goes back to the app's loop") {
        FakeWindow w;
        SDL_Event q{};
        q.type = SDL_EVENT_QUIT;
        w.frames = {{}, {q}};
        platform::MsgBoxPane p(l, "", "t", 800, 600);
        auto loop = w.loop();
        loop.run(p, under, 10, 10);
        CHECK(p.closed());
        REQUIRE(w.pushed.size() == 1);
        CHECK(w.pushed[0].type == SDL_EVENT_QUIT);
    }
    SUBCASE("the picture under it darkened, the pane over it") {
        under.fill(0xffff);
        platform::MsgBoxPane p(l, "cap", "t", 800, 600);
        const gfx::Surface& s = p.compose(under);
        CHECK(s.px[0] == ((0xffff >> 1) & 0x7bef));
        const auto& pane = p.modal().layout().pane;
        CHECK(s.px[(size_t)(pane.y + pane.h / 2) * 800 + pane.x + pane.w - 2] != s.px[0]);
    }
}

TEST_CASE("enhanced mode: no developer box of riu's msgBox, no QuitOnError box of ric or riu (the game goes on anyway)") {
    StrictScope strict(false);
    HookScope h;
    engine::quitOnErrorRic(2000, "x.img");
    objects::imageFileMissingRiu("a.img");
    CHECK(h.boxes.empty());
    engine::GameProfile g = engine::game();
    g.runnerMsgBox = true;
    GameScope gs(g);
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto app = engine::loadApplication(eng, script::parseCnvLines({"OBJECT=APP", "APP:TYPE=APPLICATION"}));
    app->initialize(nullptr);
    eng.initObjects(eng.createObjects(app.get(), std::make_shared<script::CnvFile>(script::parseCnvLines(
                                                      {"OBJECT=VAR_1", "VAR_1:TYPE=INTEGER", "VAR_1:VALUE=3", "OBJECT=J",
                                                       "J:TYPE=INTEGER", "J:VALUE=0", "OBJECT=BH", "BH:TYPE=BEHAVIOUR",
                                                       "BH:CODE={VAR_1^MSGBOX();J^SET(5);}"}))));
    script::Ctx ctx;
    ctx.cont = app.get();
    script::runText("BH^RUN()", ctx);
    CHECK(h.boxes.empty());
    CHECK(app->getObject("J")->value().toInt() == 5);
}
