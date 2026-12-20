// the debug overlay's right click menu (platform/ctxmenu.h, platform/debugmenu.h): open and close, its rows under the
// pointer, the one highlight rule, the inputs through one place, its look; the ANIMO it is for, and hide / show run
// as a script's ANIMO^HIDE / ^SHOW; the touch screen's two fingers held as its right click (gestures.h)
#include <doctest.h>

#include "engine/engine.h"
#include "engine/paths.h"
#include "engine/resources.h"
#include "gfx/canvas.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "platform/ctxmenu.h"
#include "platform/debugmenu.h"
#include "platform/gestures.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <algorithm>

using namespace bloomoo;
using platform::ContextMenu;
using platform::MenuEntry;
using platform::MenuInput;

namespace {

// three rows, the middle one cannot be picked; picks counted
struct Rows {
    std::vector<std::string> picked;
    std::vector<MenuEntry> make() {
        return {{"hide", true, [this] { picked.push_back("hide"); }},
                {"later", false, [this] { picked.push_back("later"); }},
                {"show", true, [this] { picked.push_back("show"); }}};
    }
};

ContextMenu menuWith(Rows& r) {
    ContextMenu m;
    m.entriesAt = [&r](int, int) { return r.make(); };
    return m;
}

}

TEST_CASE("context menu: opens at the pointer, its box 3 px round the text of each row, turned in at the edges") {
    Rows r;
    ContextMenu m = menuWith(r);
    CHECK(!m.handle({MenuInput::Move, 5, 5}));  // closed: nothing taken
    CHECK(m.handle({MenuInput::Open, 100, 200}));
    REQUIRE(m.isOpen());
    // "later": 5 letters, 6 px each less the last gap, 3 px each side; three rows of 3 + 7 + 3
    CHECK(m.box().x0 == 100);
    CHECK(m.box().y0 == 200);
    CHECK(m.box().x1 - m.box().x0 == 5 * 6 - 1 + 6);
    CHECK(m.box().y1 - m.box().y0 == 3 * 13);
    CHECK(m.rowAt(101, 201) == 0);
    CHECK(m.rowAt(101, 213) == 1);
    CHECK(m.rowAt(101, 238) == 2);
    CHECK(m.rowAt(101, 239) == -1);
    CHECK(m.rowAt(99, 201) == -1);
    // nothing lit until the mouse moves or a key comes
    CHECK(m.highlight() == -1);
    // by the right edge and the bottom: on the pointer's other side
    m.handle({MenuInput::Open, 790, 595});
    CHECK(m.box().x1 <= 800);
    CHECK(m.box().y1 <= 600);
    CHECK(m.box().x1 == 790);
    CHECK(m.box().y1 == 595);
    // no rows: no menu
    ContextMenu none;
    none.entriesAt = [](int, int) { return std::vector<MenuEntry>{}; };
    CHECK(!none.handle({MenuInput::Open, 10, 10}));
    CHECK(!none.isOpen());
}

TEST_CASE("context menu: the mouse lights the row under it, the keys take over until a real move, round the rows that can be picked") {
    Rows r;
    ContextMenu m = menuWith(r);
    m.handle({MenuInput::Open, 100, 100});
    m.handle({MenuInput::Move, 102, 102});
    CHECK(m.highlight() == 0);
    // over the row that cannot be picked: none lit
    m.handle({MenuInput::Move, 102, 115});
    CHECK(m.highlight() == -1);
    // off the menu: none
    m.handle({MenuInput::Move, 300, 300});
    CHECK(m.highlight() == -1);
    // a key from none: the first that can be picked; down skips the one that cannot, and goes round
    m.handle({MenuInput::Down});
    CHECK(m.highlight() == 0);
    m.handle({MenuInput::Down});
    CHECK(m.highlight() == 2);
    m.handle({MenuInput::Down});
    CHECK(m.highlight() == 0);
    m.handle({MenuInput::Up});
    CHECK(m.highlight() == 2);
    // a mouse event at the same point leaves the keys' one; a real move takes it back
    m.handle({MenuInput::Move, 300, 300});
    CHECK(m.highlight() == 2);
    m.handle({MenuInput::Move, 102, 102});
    CHECK(m.highlight() == 0);
}

TEST_CASE("context menu: a click on a row picks it after the close, a click away closes it, escape too") {
    Rows r;
    ContextMenu m = menuWith(r);
    m.entriesAt = [&](int, int) {
        auto rows = r.make();
        // the action runs with the menu closed already
        rows[0].action = [&] {
            CHECK(!m.isOpen());
            r.picked.push_back("hide");
        };
        return rows;
    };
    m.handle({MenuInput::Open, 100, 100});
    // a lift with no press in the menu (the right button's, the opening touch's) picks nothing
    m.handle({MenuInput::Lift, 102, 102});
    CHECK(m.isOpen());
    CHECK(r.picked.empty());
    // the row that cannot be picked: pressed and lifted, nothing
    m.handle({MenuInput::Press, 102, 115});
    m.handle({MenuInput::Lift, 102, 115});
    CHECK(m.isOpen());
    CHECK(r.picked.empty());
    m.handle({MenuInput::Press, 102, 102});
    CHECK(m.highlight() == 0);
    m.handle({MenuInput::Lift, 102, 102});
    CHECK(!m.isOpen());
    CHECK(r.picked == std::vector<std::string>{"hide"});
    // a press away closes it, nothing picked; the lift after is no longer the menu's
    m.handle({MenuInput::Open, 100, 100});
    CHECK(m.handle({MenuInput::Press, 400, 400}));
    CHECK(!m.isOpen());
    CHECK(!m.handle({MenuInput::Lift, 400, 400}));
    CHECK(r.picked.size() == 1);
    // keys: down, down, enter picks the third; escape (Close) closes
    m.handle({MenuInput::Open, 100, 100});
    m.handle({MenuInput::Down});
    m.handle({MenuInput::Down});
    m.handle({MenuInput::Pick});
    CHECK(r.picked.back() == "show");
    m.handle({MenuInput::Open, 100, 100});
    m.handle({MenuInput::Pick});  // nothing lit: nothing
    CHECK(m.isOpen());
    m.handle({MenuInput::Close});
    CHECK(!m.isOpen());
    CHECK(r.picked.size() == 2);
}

TEST_CASE("context menu: every input goes through handle, a recording played back gives the same menu and picks") {
    Rows a, b;
    ContextMenu m = menuWith(a);
    std::vector<MenuInput> tape;
    std::vector<int> lit;
    m.recorded = [&](const MenuInput& in) { tape.push_back(in); };
    const std::vector<MenuInput> script = {{MenuInput::Open, 50, 60}, {MenuInput::Move, 52, 62}, {MenuInput::Down},
                                           {MenuInput::Down}, {MenuInput::Move, 52, 62}, {MenuInput::Up},
                                           {MenuInput::Pick}, {MenuInput::Open, 70, 80}, {MenuInput::Press, 1, 1}};
    for (auto& in : script) {
        m.handle(in);
        lit.push_back(m.highlight());
    }
    CHECK(tape.size() == script.size());
    ContextMenu again = menuWith(b);
    std::vector<int> lit2;
    for (auto& in : tape) {
        again.handle(in);
        lit2.push_back(again.highlight());
    }
    CHECK(lit == lit2);
    CHECK(a.picked == b.picked);
    // lit by the mouse (0), down twice round to 0, the same point leaves the keys', up: the third
    CHECK(a.picked == std::vector<std::string>{"show"});
    CHECK(!again.isOpen());
}

TEST_CASE("context menu: black at 70% behind, the lit row #aaaaaa at 80%, a row that cannot be picked in grey") {
    Rows r;
    ContextMenu m = menuWith(r);
    gfx::Surface s;
    s.resize(800, 600);
    const uint16_t white = 0xffff;
    std::fill(s.px.begin(), s.px.end(), white);
    m.draw(s);  // closed: nothing
    CHECK(std::all_of(s.px.begin(), s.px.end(), [](uint16_t p) { return p == 0xffff; }));
    m.handle({MenuInput::Open, 100, 100});
    m.handle({MenuInput::Move, 101, 101});
    m.draw(s);
    auto rgb = [&](int x, int y) {
        const uint16_t p = s.px[(size_t)y * s.w + x];
        return std::array<int, 3>{(p >> 11) * 255 / 31, ((p >> 5) & 63) * 255 / 63, (p & 31) * 255 / 31};
    };
    // outside: untouched
    CHECK(s.px[(size_t)99 * 800 + 99] == white);
    // the margin of a row that is not lit: white at 30%
    for (int c : rgb(100, 115)) CHECK(std::abs(c - 77) <= 5);
    // the lit row's margin: #aaa at 80% over that (0.8 * 170 + 0.2 * 77 = 151)
    for (int c : rgb(100, 100)) CHECK(std::abs(c - 151) <= 5);
    // the text: white on the lit row, grey on the one that cannot be picked (somewhere in its row)
    bool whiteText = false, greyText = false;
    for (int y = 103; y < 110; y++)
        for (int x = 103; x < 130; x++) whiteText = whiteText || s.px[(size_t)y * 800 + x] == white;
    for (int y = 116; y < 123; y++)
        for (int x = 103; x < 130; x++) greyText = greyText || s.px[(size_t)y * 800 + x] == 0x8410;
    CHECK(whiteText);
    CHECK(greyText);
}

namespace {

// a 10 x 10 frame, its top left pixel see through
std::shared_ptr<engine::AnnData> squareAnn() {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    formats::AnnImage im;
    im.w = im.h = 10;
    im.packed.w = im.packed.h = 10;
    for (int i = 0; i < 100; i++) {
        im.packed.data.push_back(0x34);
        im.packed.data.push_back(0x12);
        im.packed.alpha.push_back(i == 0 ? 0 : 255);
    }
    d->file.images.push_back(im);
    formats::AnnEvent e;
    e.name = "A";
    e.raw.assign(0x43, 0);
    e.raw[0x20] = 1;
    e.raw[0x36] = 0xff;
    e.imageIndex.push_back(0);
    e.frames.push_back({});
    d->file.events.push_back(e);
    return d;
}

struct Scene {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    std::vector<std::shared_ptr<engine::AnnData>> anns;
    Scene() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        // a file each: one file's ANIMOs share a player (CMC_Animo::load)
        engine::Resources::Prepared p;
        for (const char* n : {"LOW", "HIGH", "HID", "CURSOR", "FL", "FL2"})
            anns.push_back(squareAnn()), p.anns.push_back({engine::resolveFile(std::string(n) + ".ANN", scene.fileDir()), anns.back()});
        eng.resources().adopt(p);
        // LOW and HIGH over each other, HID hidden over both, CURSOR the game's cursor on top, FL flushed when hidden,
        // its twin FL2 hidden by a script's line
        std::vector<std::string> lines;
        auto animo = [&](const char* n, int prio, const char* more = nullptr) {
            const std::string s = n;
            for (std::string l : {"OBJECT=" + s, s + ":TYPE=ANIMO", s + ":FILENAME=" + s + ".ANN", s + ":TOCANVAS=TRUE",
                                  s + ":VISIBLE=TRUE", s + ":PRIORITY=" + std::to_string(prio)})
                lines.push_back(l);
            if (more) lines.push_back(s + ":" + more);
        };
        animo("LOW", 3);
        animo("HIGH", 5);
        animo("HID", 7);
        animo("CURSOR", 9);
        animo("FL", 2, "FLUSHAFTERPLAYED=TRUE");
        animo("FL2", 2, "FLUSHAFTERPLAYED=TRUE");
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
        run("LOW^SETPOSITION(100,100)");
        run("HIGH^SETPOSITION(105,105)");
        run("HID^SETPOSITION(100,100)");
        run("CURSOR^SETPOSITION(300,300)");
        run("FL^SETPOSITION(200,200)");
        run("FL2^SETPOSITION(220,200)");
        for (const char* n : {"LOW", "HIGH", "HID", "CURSOR", "FL", "FL2"}) run(std::string(n) + "^PLAY(\"A\")");
        run("HID^HIDE()");
        // the frames decoded (the first ask starts it), as the overlay finds them
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    objects::Animo* animo(const std::string& n) { return static_cast<objects::Animo*>(scene.getObject(n)); }
};

}

TEST_CASE("debug menu: the topmost ANIMO under the pointer, the cursor and see through pixels left out, hidden ones in all + hidden") {
    Scene s;
    using platform::debugAnimoAt;
    REQUIRE(s.animo("LOW"));
    CHECK(debugAnimoAt(s.eng, 101, 101, false) == s.animo("LOW"));
    CHECK(debugAnimoAt(s.eng, 106, 106, false) == s.animo("HIGH"));
    // HIGH's see through top left pixel: LOW under it
    CHECK(debugAnimoAt(s.eng, 105, 105, false) == s.animo("LOW"));
    // the hidden one over them only when hidden ones count
    CHECK(debugAnimoAt(s.eng, 101, 101, true) == s.animo("HID"));
    // the game's cursor (CURSOR) is never one
    CHECK(debugAnimoAt(s.eng, 301, 301, false) == nullptr);
    // the background
    CHECK(debugAnimoAt(s.eng, 500, 500, false) == nullptr);
}

TEST_CASE("debug menu: hide / show as the script's ANIMO^HIDE / ^SHOW, the label as it is; the background has a row that cannot be picked") {
    Scene s;
    platform::DebugMenu dm(s.eng);
    auto& m = dm.menu;
    m.handle({MenuInput::Open, 106, 106});
    CHECK(dm.target() == s.animo("HIGH"));
    REQUIRE(m.entries().size() == 1);
    CHECK(m.entries()[0].label == "hide");
    m.handle({MenuInput::Down});
    m.handle({MenuInput::Pick});
    CHECK(!m.isOpen());
    CHECK(!s.animo("HIGH")->isVisible());
    CHECK(!s.run("HIGH^ISVISIBLE()").b);
    // hidden: the overlay's all + hidden mode reaches it, "show"
    dm.withHidden = true;
    m.handle({MenuInput::Open, 112, 112});
    CHECK(dm.target() == s.animo("HIGH"));
    CHECK(m.entries()[0].label == "show");
    m.handle({MenuInput::Down});
    m.handle({MenuInput::Pick});
    CHECK(s.animo("HIGH")->isVisible());
    // the game's own HIDE: a FLUSHAFTERPLAYED one is flushed (CAnimo6::hide 0x100031a2), the same as a script line's
    dm.withHidden = false;
    m.handle({MenuInput::Open, 201, 201});
    REQUIRE(dm.target() == s.animo("FL"));
    m.handle({MenuInput::Down});
    m.handle({MenuInput::Pick});
    s.run("FL2^HIDE()");
    for (const char* n : {"FL", "FL2"}) {
        CAPTURE(n);
        CHECK(!s.animo(n)->isVisible());
        CHECK(!s.animo(n)->loaded());
        CHECK(s.run(std::string(n) + "^GETFRAME()").i == -1);
        CHECK(!s.run(std::string(n) + "^ISPLAYING()").b);
    }
    // and its show loads the file again, as the script's
    CHECK(platform::debugSetShown(s.eng, s.animo("FL"), true));
    s.run("FL2^SHOW()");
    for (const char* n : {"FL", "FL2"}) {
        CAPTURE(n);
        CHECK(s.animo(n)->isVisible());
        CHECK(s.animo(n)->loaded());
        CHECK(s.run(std::string(n) + "^GETFRAME()").i == 0);
    }
    // the background: one row that cannot be picked
    m.handle({MenuInput::Open, 500, 500});
    CHECK(dm.target() == nullptr);
    REQUIRE(m.entries().size() == 1);
    CHECK(m.entries()[0].label == std::string(platform::kDebugMenuNothing));
    CHECK(!m.entries()[0].enabled);
    m.handle({MenuInput::Down});
    CHECK(m.highlight() == -1);
    m.handle({MenuInput::Close});
    // more rows from another builder (the tas work's), after the first
    bool ran = false;
    dm.addBuilder([&](engine::Engine&, objects::Animo* a, std::vector<MenuEntry>& out) {
        out.push_back({a ? "tas: on animo" : "tas: here", true, [&] { ran = true; }});
    });
    m.handle({MenuInput::Open, 106, 106});
    REQUIRE(m.entries().size() == 2);
    CHECK(m.entries()[1].label == "tas: on animo");
    m.handle({MenuInput::Open, 500, 500});
    REQUIRE(m.entries().size() == 1);
    CHECK(m.entries()[0].label == "tas: here");
    m.handle({MenuInput::Down});
    m.handle({MenuInput::Pick});
    CHECK(ran);
}

TEST_CASE("gestures: with the debug overlay on two fingers held still are a right click, the touch ends there") {
    using platform::GestureClassifier;
    using platform::GestureEvent;
    auto has = [](const std::vector<GestureEvent>& ev, GestureEvent::Type t) {
        return std::any_of(ev.begin(), ev.end(), [t](const GestureEvent& e) { return e.type == t; });
    };
    {
        GestureClassifier g;
        g.debugRightClicks = true;
        g.down(1, 100, 100, 0);
        g.down(2, 150, 100, 20);
        g.update(300);
        CHECK(!has(g.take(), GestureEvent::RightClick));
        g.update(20 + g.debugHoldMs);
        auto ev = g.take();
        REQUIRE(has(ev, GestureEvent::RightClick));
        for (auto& e : ev)
            if (e.type == GestureEvent::RightClick) CHECK((e.x == 100 && e.y == 100));
        CHECK(g.mode() == GestureClassifier::Dead);
        // nothing more: no second click, no tap's space at the lift
        g.update(2000);
        g.up(2, 150, 100, 2100);
        g.up(1, 100, 100, 2110);
        auto after = g.take();
        CHECK(!has(after, GestureEvent::RightClick));
        CHECK(!has(after, GestureEvent::KeyDown));
        CHECK(g.mode() == GestureClassifier::Idle);
    }
    {
        // a quick two finger tap is still space
        GestureClassifier g;
        g.debugRightClicks = true;
        g.down(1, 100, 100, 0);
        g.down(2, 150, 100, 20);
        g.update(100);
        g.up(1, 100, 100, 120);
        g.up(2, 150, 100, 130);
        auto ev = g.take();
        CHECK(!has(ev, GestureEvent::RightClick));
        CHECK(has(ev, GestureEvent::KeyDown));
    }
    {
        // fingers that moved (a joystick steering) make none
        GestureClassifier g;
        g.debugRightClicks = true;
        g.down(1, 100, 100, 0);
        g.down(2, 150, 100, 20);
        g.move(1, 160, 100, 100);
        g.move(2, 210, 100, 100);
        g.move(1, 100, 100, 200);
        g.move(2, 150, 100, 200);
        g.update(1000);
        CHECK(!has(g.take(), GestureEvent::RightClick));
    }
    {
        // the overlay off: a held joystick stays one
        GestureClassifier g;
        g.down(1, 100, 100, 0);
        g.down(2, 150, 100, 20);
        g.update(1000);
        CHECK(!has(g.take(), GestureEvent::RightClick));
        CHECK(g.mode() == GestureClassifier::Joystick);
    }
}
