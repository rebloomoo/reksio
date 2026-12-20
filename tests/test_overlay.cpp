// the debug overlay on RTYPE's two thousand objects: it costs next to nothing and asks nothing of the game
#include <doctest.h>

#include "engine/game.h"
#include "engine/runtime.h"
#include "engine/statehash.h"
#include "gfx/canvas.h"
#include "gfx/debugfont.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/misc.h"
#include "objects/variable.h"
#include "platform/overlay.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <SDL3/SDL_timer.h>

#include <ctime>

// the time this thread ran, not the wall: the bound is on what compose costs, whatever else the machine does
static uint64_t threadNs() {
    timespec ts;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) != 0) return SDL_GetTicksNS();
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

#include <algorithm>
#include <filesystem>
#include <set>

#ifndef __has_feature
#define __has_feature(x) 0
#endif

using namespace bloomoo;

TEST_CASE("debug text and boxes far off the screen touch nothing and take no time") {
    gfx::Surface s;
    s.resize(800, 600);
    std::fill(s.px.begin(), s.px.end(), (uint16_t)0x1234);
    auto before = s.px;
    uint64_t t0 = SDL_GetTicks();
    for (int i = 0; i < 1000; i++) {
        gfx::drawDebugRect(s, {1000000, 1000000, 2000000, 2000000}, 0xffff);
        gfx::drawDebugRect(s, {-2000000, -5, -1000000, 5}, 0xffff);
        gfx::fillDebugRect(s, {900, -2000000, 2000000, -5}, 0xffff);
        gfx::drawDebugText(s, 1000000, 10, "ANNPRZESZKODY_700 1000000,10 p100", 0xffff);
        gfx::drawDebugText(s, 10, -1000, "ANNPRZESZKODY_700 10,-1000 p100", 0xffff);
    }
    CHECK(s.px == before);
    CHECK(SDL_GetTicks() - t0 < 200);
    gfx::drawDebugRect(s, {790, 590, 1000000, 1000000}, 0xffff);
    CHECK(s.px[(size_t)590 * 800 + 795] == 0xffff);
    CHECK(s.px[(size_t)595 * 800 + 790] == 0xffff);
}

#ifdef BLOOMOO_GAME_DIR
TEST_CASE("debug overlay on RTYPE: nothing grows, the readout is whole, the cost stays small") {
    auto dir = std::filesystem::path(BLOOMOO_GAME_DIR).parent_path() / "RiKwA-Patched";
    if (!std::filesystem::exists(dir)) return;
    REQUIRE(engine::setGame("rikwa"));
    struct Back {
        ~Back() { engine::setGame("rikn"); }
    } back;
    REQUIRE(platform::vfs().mount(dir.string()));
    auto save = std::filesystem::temp_directory_path() / "bloomoo_overlay_rtype";
    std::filesystem::remove_all(save);
    platform::vfs().setSaveDir(save.string());
    engine::ManualClock clk;
    engine::Runtime rt(&clk);
    rt.startScene = "RTYPE";
    REQUIRE(rt.boot());
    platform::DebugOverlay overlay;
    overlay.mode = platform::DebugOverlay::All;
    size_t count = 0;
    uint64_t composeNs = 0;
    int composes = 0;
    const uint64_t deadline = SDL_GetTicks() + 300000;
    for (int i = 0; i < 1500 && SDL_GetTicks() < deadline; i++) {
        clk.t += 17;
        REQUIRE(rt.frame(true));
        // arrows and fire, as a player would
        if (i % 40 == 0) rt.input().key(i % 80 ? 200 : 208, true);
        if (i % 40 == 20) rt.input().key(i % 80 > 40 ? 200 : 208, false);
        if (i % 10 == 0) rt.input().key(44, true);
        if (i % 10 == 5) rt.input().key(44, false);
        uint64_t t0 = threadNs();
        const gfx::Surface& s = overlay.compose(rt);
        composeNs += threadNs() - t0;
        composes++;
        CHECK(s.px[(size_t)47 * s.w + s.w - 10] == 0x2104);
        if (rt.currentScene() && rt.currentScene()->name() == "RTYPE" && i > 300) {
            if (!count) count = rt.canvas().items().size();
            CHECK(rt.canvas().items().size() == count);
        }
    }
    MESSAGE("objects ", count, ", compose ", composeNs / composes / 1000, " us, ", composes, " frames");
    CHECK(count > 1000);
    CHECK(composes == 1500);
    // a search per box took milliseconds here
#if !defined(__SANITIZE_ADDRESS__) && !__has_feature(address_sanitizer)
    CHECK(composeNs / composes < 1500000);
#endif
}
// CUTSCENKI reads its text with BEHNEXT -> SOBJACTION^SET -> ONBRUTALCHANGED -> BEHNEXT, one level of
// three more per row up to the next __wait__, in the dll too (no queue in onChange 0x10005457).
// it ends, and stays under the guard's 400; a browser's stack has to hold this much
TEST_CASE("cutscene before PIRACI level 1: the script's recursion is finite") {
    auto dir = std::filesystem::path(BLOOMOO_GAME_DIR).parent_path() / "RiKwA-Patched";
    if (!std::filesystem::exists(dir)) return;
    REQUIRE(engine::setGame("rikwa"));
    struct Back {
        ~Back() { engine::setGame("rikn"); }
    } back;
    REQUIRE(platform::vfs().mount(dir.string()));
    auto save = std::filesystem::temp_directory_path() / "bloomoo_cutscene_depth";
    std::filesystem::remove_all(save);
    platform::vfs().setSaveDir(save.string());
    engine::ManualClock clk;
    engine::Runtime rt(&clk);
    rt.startScene = "PIRACIMENU";
    REQUIRE(rt.boot());
    for (int i = 0; i < 700; i++) {
        clk.t += 17;
        REQUIRE(rt.frame(true));
        if (i == 120) rt.input().mouseMoved(470, 330);
        if (i == 130) rt.input().mouseButton(0, true);
        if (i == 135) rt.input().mouseButton(0, false);
    }
    MESSAGE("deepest ", objects::Behaviour::deepest());
    CHECK(rt.currentScene()->name() == "CUTSCENKI");
    CHECK(objects::Behaviour::deepest() >= 60);
    CHECK(objects::Behaviour::deepest() < 400);
}
#endif

TEST_CASE("the collision view draws on the copy only: a frame of it changes neither the state nor the picture") {
    std::string rikwa = std::string(BLOOMOO_GAME_DIR) + "/../RiKwA-Patched";
    if (!std::filesystem::is_directory(rikwa + "/dane")) return;
    REQUIRE(engine::setGame("rikwa"));
    struct Back {
        ~Back() { engine::setGame("rikn"); }
    } back;
    REQUIRE(platform::vfs().mount(rikwa));
    engine::ManualClock clock;
    engine::Runtime rt(&clock);
    rt.startScene = "PIRACI";
    REQUIRE(rt.boot());
    for (int i = 0; i < 30; i++) {
        clock.t += 17;
        rt.frames(1, 17);
    }
    platform::DebugOverlay o;
    o.mode = platform::DebugOverlay::All;
    uint64_t state = engine::stateHash(rt), picture = engine::screenHash(rt.screen);
    for (int i = 0; i < 40; i++) o.compose(rt);
    const gfx::Surface& shown = o.compose(rt);
    CHECK(engine::stateHash(rt) == state);
    CHECK(engine::screenHash(rt.screen) == picture);
    // the world's outline in blue, thin: no fill, no box
    size_t blue = 0;
    for (uint16_t p : shown.px) blue += p == 0x041f;
    CHECK(blue > 100);
    CHECK(blue < 40000);
}

TEST_CASE("the debug view holds no pointer to a walker: a script can delete it between two frames") {
    std::string rikwa = std::string(BLOOMOO_GAME_DIR) + "/../RiKwA-Patched";
    if (!std::filesystem::is_directory(rikwa + "/dane")) return;
    REQUIRE(engine::setGame("rikwa"));
    struct Back {
        ~Back() { engine::setGame("rikn"); }
    } back;
    REQUIRE(platform::vfs().mount(rikwa));
    engine::ManualClock clock;
    engine::Runtime rt(&clock);
    rt.startScene = "PIRACI";
    REQUIRE(rt.boot());
    clock.t += 17;
    rt.frames(1, 17);
    objects::Container* scene = rt.currentScene();
    REQUIRE(scene);
    auto walker = std::make_unique<objects::Container>(scene, "TESTWALKER", objects::TScene);
    auto map = std::make_unique<objects::MultiArray>(walker.get(), nullptr);
    map->setName("ARRMAPA");
    map->sizes = {4, 4};
    map->cells[0] = objects::Value::ofInt(1);
    walker->adopt(std::move(map));
    walker->adopt(std::make_unique<objects::Variable>(walker.get(), "IGRID", script::VType::Int));
    scene->adopt(std::move(walker));
    platform::DebugOverlay o;
    o.mode = platform::DebugOverlay::All;
    o.compose(rt);
    // the same name again: the old one is destroyed
    scene->adopt(std::make_unique<objects::Variable>(scene, "TESTWALKER", script::VType::Int));
    for (int i = 0; i < 3; i++) o.compose(rt);
}

TEST_CASE("mask areas: red hand red, orange hand magenta, others cyan, a platformer's graphics the world") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    scene.setEngine(&eng);
    auto* sel = static_cast<objects::Variable*>(scene.adopt(std::make_unique<objects::Variable>(&scene, "SFOCUSSEL", script::VType::Str)));
    auto handle = [&](const char* name, const char* code) {
        auto* b = static_cast<objects::Behaviour*>(scene.adopt(std::make_unique<objects::Behaviour>(&scene, std::string("B") + name, code)));
        b->init();
        sel->addHandler(std::string("ONCHANGED^") + name, b);
    };
    handle("ANNMASKA1", "{CURSOR^SET(\"ACTIVE\");}");
    handle("ANNMASKA2", "{CURSOR^SET(\"STD\");}");
    handle("ANNMASKA4", "{CURSOR^SET(\"EXIT\");}");
    scene.adopt(std::make_unique<objects::Behaviour>(&scene, "BFITMP7", "{CURSOR^SET(\"ACTIVE\");}"));
    handle("ANNMASKA5", "{@IF(\"X\",\"_\",\"1\",\"BFITMP7\",\"\");}");
    CHECK(platform::collisionColour(&scene, "ANNMASKA5") == 0xf81f);
    CHECK(platform::collisionColour(&scene, "ANNMASKA1") == 0xf81f);
    CHECK(platform::collisionColour(&scene, "ANNMASKA4") == 0xf800);
    CHECK(platform::collisionColour(&scene, "ANNMASKA2") == 0x07ff);
    CHECK(platform::collisionColour(&scene, "ANNMASKA3") == 0x07ff);
    CHECK(platform::collisionColour(&scene, "IMGWALL") == 0x041f);
    CHECK(platform::collisionColour(&scene, "ANNPUMASKA") == 0x041f);
}

TEST_CASE("the walls of a map: a blue line round the cells a walker can be on, none inside") {
    gfx::Surface s;
    s.resize(200, 100);
    std::fill(s.px.begin(), s.px.end(), (uint16_t)0);
    // cells 1 and 2 of the row at index 2, 20 pixels each, 4 cells a row; the first cell is off the screen
    std::map<long long, objects::Value> cells;
    cells[9] = objects::Value::ofInt(1);
    cells[10] = objects::Value::ofInt(1);
    cells[11] = objects::Value::ofInt(0);
    platform::drawWalkOutline(s, cells, 4, 20, 0, 0);
    auto at = [&](int x, int y) { return s.px[(size_t)y * s.w + x]; };
    CHECK(at(0, 30) == 0x041f);   // left
    CHECK(at(40, 30) == 0x041f);  // right, past the second
    CHECK(at(10, 20) == 0x041f);  // top
    CHECK(at(30, 40) == 0x041f);  // bottom
    CHECK(at(20, 30) == 0);       // no line between two cells it can be on
    CHECK(at(10, 30) == 0);       // nothing filled
    CHECK(at(50, 30) == 0);       // a cell of 0 draws nothing
    // moves with the scroll
    std::fill(s.px.begin(), s.px.end(), (uint16_t)0);
    platform::drawWalkOutline(s, cells, 4, 20, 10, 0);
    CHECK(at(30, 30) == 0x041f);
}

TEST_CASE("every highlighted object has a label in its outline's colour: name, place, event and file") {
    std::string rikwa = std::string(BLOOMOO_GAME_DIR) + "/../RiKwA-Patched";
    if (!std::filesystem::is_directory(rikwa + "/dane")) return;
    REQUIRE(engine::setGame("rikwa"));
    struct Back {
        ~Back() { engine::setGame("rikn"); }
    } back;
    REQUIRE(platform::vfs().mount(rikwa));
    engine::ManualClock clock;
    engine::Runtime rt(&clock);
    rt.startScene = "PIRACI";
    REQUIRE(rt.boot());
    for (int i = 0; i < 30; i++) {
        clock.t += 17;
        rt.frames(1, 17);
    }
    platform::DebugOverlay o;
    o.mode = platform::DebugOverlay::All;
    uint64_t state = engine::stateHash(rt);
    for (int i = 0; i < 40; i++) o.compose(rt);
    CHECK(engine::stateHash(rt) == state);
    size_t green = 0, world = 0, anims = 0;
    for (auto& l : o.labels()) {
        REQUIRE(l.lines.size() >= 3);
        CHECK(!l.lines[0].empty());
        CHECK(l.lines[1].find(" p") != std::string::npos);
        green += l.colour == 0x07e0;
        // PIRACI's walls and floors (IMGWALL, ANNPUMASKA...): the world's blue
        world += l.colour == 0x041f;
        // an animation: its event and its ann below
        if (l.lines.size() == 4) anims += l.lines[2] != "-" && l.lines[3] != "-";
    }
    MESSAGE("labels ", o.labels().size(), ": green ", green, ", world ", world, ", animations ", anims);
    CHECK(green > 0);
    CHECK(world > 0);
    CHECK(anims > 0);
}

TEST_CASE("the toggle goes off, outlines, all, all + hidden, off, the new mode's name a second on the picture") {
    platform::DebugOverlay o;
    CHECK(o.mode == platform::DebugOverlay::Off);
    CHECK(!o.on());
    CHECK(o.note().empty());
    o.tick(1000);
    const platform::DebugOverlay::Mode want[] = {platform::DebugOverlay::Outlines, platform::DebugOverlay::All,
                                                 platform::DebugOverlay::AllHidden, platform::DebugOverlay::Off,
                                                 platform::DebugOverlay::Outlines};
    const char* names[] = {"debug: outlines", "debug: all", "debug: all + hidden", "debug: off", "debug: outlines"};
    for (int i = 0; i < 5; i++) {
        o.toggle();
        CHECK(o.mode == want[i]);
        CHECK(o.on() == (want[i] != platform::DebugOverlay::Off));
        CHECK(o.texts() == (want[i] == platform::DebugOverlay::All || want[i] == platform::DebugOverlay::AllHidden));
        CHECK(o.showsHidden() == (want[i] == platform::DebugOverlay::AllHidden));
        CHECK(o.note() == names[i]);
    }
    // a second on, then gone
    o.tick(1999);
    CHECK(o.note() == "debug: outlines");
    o.tick(2000);
    CHECK(o.note().empty());
    // the checks' overlay keeps nothing (remember is the app's)
    CHECK(!o.remember);
}

#ifdef BLOOMOO_GAME_DIR
namespace {
// a w x h animation of one solid frame, every pixel opaque
std::shared_ptr<engine::AnnData> solidAnn(int w, int h) {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    formats::AnnImage im;
    im.w = im.packed.w = w;
    im.h = im.packed.h = h;
    im.packed.data.assign((size_t)w * h * 2, 0x55);
    im.packed.alpha.assign((size_t)w * h, 255);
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

// rikn's DOROZKA with three animations of the test's own on top: TROT turned, TSCA scaled, THID turned and hidden
struct TurnedScene {
    engine::ManualClock clock;
    engine::Runtime rt{&clock};
    script::Ctx ctx;
    objects::Animo *rot = nullptr, *sca = nullptr, *hid = nullptr;
    bool ok = false;
    TurnedScene() {
        if (!std::filesystem::is_directory(std::string(BLOOMOO_GAME_DIR) + "/dane")) return;
        REQUIRE(engine::setGame("rikn"));
        REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
        auto save = std::filesystem::temp_directory_path() / "bloomoo_overlay_turned";
        std::filesystem::remove_all(save);
        platform::vfs().setSaveDir(save.string());
        rt.startScene = "DOROZKA";
        REQUIRE(rt.boot());
        for (int i = 0; i < 30; i++) {
            clock.t += 17;
            rt.frames(1, 17);
        }
        objects::Container* scene = rt.currentScene();
        REQUIRE(scene);
        ctx.cont = scene;
        std::vector<std::string> lines;
        for (const char* n : {"TROT", "TSCA", "THID"}) {
            lines.push_back(std::string("OBJECT=") + n);
            lines.push_back(std::string(n) + ":TYPE=ANIMO");
        }
        for (const char* n : {"TFR", "TFH", "TFS"}) {
            lines.push_back(std::string("OBJECT=") + n);
            lines.push_back(std::string(n) + ":TYPE=STATICFILTER");
            lines.push_back(std::string(n) + (n[2] == 'S' ? ":ACTION=SCALE" : ":ACTION=ROTATE"));
        }
        rt.initObjects(rt.createObjects(scene, std::make_shared<script::CnvFile>(script::parseCnvLines(lines))));
        auto place = [&](const char* n, int x, int y) {
            auto* an = dynamic_cast<objects::Animo*>(scene->getObject(n));
            REQUIRE(an);
            an->attach(solidAnn(60, 24));
            script::runText(std::string(n) + "^SETFRAME(\"A\",0)", ctx);
            an->setGlobalPosition(x, y);
            an->setVisible(true);
            if (!rt.canvas().contains(an)) rt.canvas().put(an, 60000);
            return an;
        };
        rot = place("TROT", 200, 300);
        sca = place("TSCA", 400, 300);
        hid = place("THID", 600, 300);
        for (const char* f : {"TFR", "TFH", "TFS"}) script::runText(std::string(f) + "^SETPROPERTY(\"CANUNDO\",\"TRUE\")", ctx);
        // one filter, an angle a link, as the games' scripts do it: the filter's own setting is the last link's
        script::runText("TFR^SETPROPERTY(\"ANGLE\",30)", ctx);
        script::runText("TFR^LINK(\"TROT\")", ctx);
        script::runText("TFR^SETPROPERTY(\"ANGLE\",75)", ctx);
        script::runText("TFH^SETPROPERTY(\"ANGLE\",50)", ctx);
        script::runText("TFH^LINK(\"THID\")", ctx);
        script::runText("TFS^SETPROPERTY(\"FACTORX\",2.0)", ctx);
        script::runText("TFS^SETPROPERTY(\"FACTORY\",0.5)", ctx);
        script::runText("TFS^LINK(\"TSCA\")", ctx);
        hid->setVisible(false);
        ok = true;
    }
    ~TurnedScene() { engine::setGame("rikn"); }
    // the pixels the overlay draws for d alone: what its picture has that the one without d has not
    std::set<std::pair<int, int>> outlineOf(platform::DebugOverlay& o, objects::Animo* d, uint16_t colour) {
        gfx::Surface with = o.compose(rt);
        int prio = rt.canvas().priority(d);
        rt.canvas().remove(d);
        gfx::Surface without = o.compose(rt);
        rt.canvas().put(d, prio);
        std::set<std::pair<int, int>> out;
        for (int y = 0; y < with.h; y++)
            for (int x = 0; x < with.w; x++)
                if (with.px[(size_t)y * with.w + x] != without.px[(size_t)y * with.w + x]) {
                    CHECK(with.px[(size_t)y * with.w + x] == colour);
                    out.insert({x, y});
                }
        return out;
    }
};

// on the edge of what the graphic's own pixels cover: solid there, with an empty pixel beside it
bool onEdge(const objects::Animo* an, int x, int y) {
    return an->alphaAt(x, y) && (!an->alphaAt(x - 1, y) || !an->alphaAt(x + 1, y) || !an->alphaAt(x, y - 1) || !an->alphaAt(x, y + 1));
}
gfx::Rect boundsOf(const std::set<std::pair<int, int>>& pts) {
    gfx::Rect r{1 << 20, 1 << 20, 0, 0};
    for (auto& p : pts) {
        r.x0 = std::min(r.x0, p.first), r.y0 = std::min(r.y0, p.second);
        r.x1 = std::max(r.x1, p.first + 1), r.y1 = std::max(r.y1, p.second + 1);
    }
    return r;
}
}  // namespace

TEST_CASE("a turned graphic's outline is the edge of where its frame went, not the box around it") {
    TurnedScene t;
    if (!t.ok) return;
    platform::DebugOverlay o;
    o.mode = platform::DebugOverlay::Outlines;
    uint64_t state = engine::stateHash(t.rt), picture = engine::screenHash(t.rt.screen);
    o.compose(t.rt);
    CHECK(engine::stateHash(t.rt) == state);
    CHECK(engine::screenHash(t.rt.screen) == picture);
    const gfx::Rect box = t.rot->boundingBox();
    // turned by 30 degrees the frame is wider and higher than 60 x 24, the centre where it was
    CHECK(box.x1 - box.x0 > 60);
    CHECK(box.y1 - box.y0 > 24);
    auto line = t.outlineOf(o, t.rot, 0x07e0);
    REQUIRE(line.size() > 100);
    // every pixel of it on the turned frame's own edge, which the game drew with the same kernel
    for (auto& p : line) CHECK(onEdge(t.rot, p.first, p.second));
    // and none on the plain box where the frame is not: its corners and most of its sides are empty
    size_t onBox = 0;
    for (auto& p : line)
        onBox += p.first == box.x0 || p.first == box.x1 - 1 || p.second == box.y0 || p.second == box.y1 - 1;
    CHECK(onBox < 16);
    for (auto c : {std::pair{box.x0, box.y0}, std::pair{box.x1 - 1, box.y0}, std::pair{box.x0, box.y1 - 1}, std::pair{box.x1 - 1, box.y1 - 1}})
        CHECK(!line.count(c));
    // nor on the frame as it was before the filter: 60 x 24 about the same centre
    const int cx = (box.x0 + box.x1) / 2, cy = (box.y0 + box.y1) / 2;
    size_t onOld = 0;
    for (int x = cx - 30; x < cx + 30; x++) onOld += line.count({x, cy - 12}) + line.count({x, cy + 11});
    CHECK(onOld < 12);
    // the outline's bounds are the turned shape's
    const gfx::Rect b = boundsOf(line);
    o.compose(t.rt);
    bool found = false;
    for (auto& e : o.outlined())
        if (e.d == t.rot) {
            found = true;
            CHECK(e.colour == 0x07e0);
            CHECK(e.box.x0 == b.x0);
            CHECK(e.box.y0 == b.y0);
            CHECK(e.box.x1 == b.x1);
            CHECK(e.box.y1 == b.y1);
        }
    CHECK(found);
}

TEST_CASE("a scaled graphic's outline is its scaled frame") {
    TurnedScene t;
    if (!t.ok) return;
    platform::DebugOverlay o;
    o.mode = platform::DebugOverlay::Outlines;
    auto line = t.outlineOf(o, t.sca, 0x07e0);
    // 60 x 24 times 2 and 0.5: the edge of 120 x 12 where the game draws it
    const gfx::Rect b = boundsOf(line);
    CHECK(b.x1 - b.x0 == 120);
    CHECK(b.y1 - b.y0 == 12);
    CHECK(line.size() == 2 * 120 + 2 * 10);
    const gfx::Rect at = t.sca->boundingBox();
    CHECK(b.x0 == at.x0);
    CHECK(b.y0 == at.y0);
    for (auto& p : line) CHECK((p.first == b.x0 || p.first == b.x1 - 1 || p.second == b.y0 || p.second == b.y1 - 1));
    // nothing where the frame's 60 x 24 would end
    CHECK(!line.count({b.x0 + 59, b.y0 + 5}));
    CHECK(!line.count({b.x0 + 30, b.y0 + 23}));
}

TEST_CASE("outlines only and all: no hidden graphic; all + hidden: its outline and label dimmed") {
    TurnedScene t;
    if (!t.ok) return;
    platform::DebugOverlay o;
    CHECK(!t.hid->isVisible());
    const uint16_t dim = platform::DebugOverlay::dimmed(0x07e0);
    CHECK(dim != 0x07e0);
    auto boxedHidden = [&]() {
        for (auto& e : o.outlined())
            if (e.d == t.hid) return true;
        return false;
    };
    auto labelled = [&](const char* name) {
        for (auto& l : o.labels())
            if (l.lines[0] == name) return true;
        return false;
    };
    // outlines and all: the hidden one has no box, no outline and no label
    for (auto m : {platform::DebugOverlay::Outlines, platform::DebugOverlay::All}) {
        o.mode = m;
        // outlines: not a pixel of it (all's readout counts the objects, it differs without it)
        if (m == platform::DebugOverlay::Outlines) CHECK(t.outlineOf(o, t.hid, dim).empty());
        for (int i = 0; i < 40; i++) o.compose(t.rt);
        o.compose(t.rt);
        CHECK(!boxedHidden());
        CHECK(!labelled("THID"));
        for (auto& e : o.outlined()) CHECK(e.d->isVisible());
    }
    o.mode = platform::DebugOverlay::Outlines;
    for (int i = 0; i < 40; i++) o.compose(t.rt);
    {
        const gfx::Surface& s = o.compose(t.rt);
        CHECK(o.labels().empty());
        // the visible ones still outlined
        bool rot = false;
        for (auto& e : o.outlined()) rot |= e.d == t.rot;
        CHECK(rot);
        // no pixel the game's picture has not is the readout's back, a text's shadow or the readout's colours
        size_t back = 0, text = 0;
        for (size_t i = 0; i < s.px.size(); i++) {
            if (s.px[i] == t.rt.screen.px[i]) continue;
            back += s.px[i] == 0x2104;
            // the readout's white, yellow and cyan
            text += s.px[i] == 0xffff || s.px[i] == 0xffe0 || s.px[i] == 0x07ff;
        }
        CHECK(back == 0);
        CHECK(text == 0);
    }
    // all: the labels and the readout, still none for the hidden one
    o.mode = platform::DebugOverlay::All;
    for (int i = 0; i < 40; i++) o.compose(t.rt);
    {
        const gfx::Surface& s = o.compose(t.rt);
        CHECK(s.px[(size_t)47 * s.w + s.w - 10] == 0x2104);
        CHECK(labelled("TROT"));
        CHECK(labelled("TSCA"));
        CHECK(!labelled("THID"));
        for (auto& l : o.labels()) CHECK(l.colour != dim);
    }
    // all + hidden: hidden and turned, its edge in the dimmed green. its label and the others' moved ones differ too,
    // so only the dimmed pixels on its edge are counted
    o.mode = platform::DebugOverlay::AllHidden;
    {
        gfx::Surface with = o.compose(t.rt);
        int prio = t.rt.canvas().priority(t.hid);
        t.rt.canvas().remove(t.hid);
        gfx::Surface without = o.compose(t.rt);
        t.rt.canvas().put(t.hid, prio);
        size_t edge = 0;
        for (int y = 0; y < with.h; y++)
            for (int x = 0; x < with.w; x++) {
                const size_t i = (size_t)y * with.w + x;
                edge += with.px[i] != without.px[i] && with.px[i] == dim && onEdge(t.hid, x, y);
            }
        CHECK(edge > 100);
    }
    for (int i = 0; i < 40; i++) o.compose(t.rt);
    const gfx::Surface& s = o.compose(t.rt);
    CHECK(s.px[(size_t)47 * s.w + s.w - 10] == 0x2104);
    CHECK(boxedHidden());
    // each label at the top left of its outline's bounds, the turned shape's; a hidden one's in its dimmed colour
    int seen = 0;
    for (auto& e : o.outlined()) {
        if (e.d != t.rot && e.d != t.hid && e.d != t.sca) continue;
        const char* name = e.d == t.rot ? "TROT" : e.d == t.hid ? "THID" : "TSCA";
        for (auto& l : o.labels()) {
            if (l.lines[0] != name) continue;
            seen++;
            CHECK(l.colour == (e.d == t.hid ? dim : 0x07e0));
            CHECK(l.x == e.box.x0 + 2);
            CHECK(l.y >= e.box.y0 + 2);
            CHECK(l.y < e.box.y1 + 40);
        }
    }
    CHECK(seen == 3);
}
#endif

TEST_CASE("a tas run's key lines are drawn in the overlay's last mode only") {
    std::string rikwa = std::string(BLOOMOO_GAME_DIR) + "/../RiKwA-Patched";
    if (!std::filesystem::is_directory(rikwa + "/dane")) return;
    REQUIRE(engine::setGame("rikwa"));
    struct Back {
        ~Back() { engine::setGame("rikn"); }
    } back;
    REQUIRE(platform::vfs().mount(rikwa));
    engine::ManualClock clock;
    engine::Runtime rt(&clock);
    rt.startScene = "PIRACI";
    REQUIRE(rt.boot());
    for (int i = 0; i < 30; i++) {
        clock.t += 17;
        rt.frames(1, 17);
    }
    using O = platform::DebugOverlay;
    for (O::Mode m : {O::Outlines, O::All, O::AllHidden}) {
        O with, without;
        with.mode = without.mode = m;
        with.tasHelp = "f2 pause  f3 advance\nctrl+s write movie";
        const gfx::Surface a = with.compose(rt);
        const gfx::Surface b = without.compose(rt);
        CAPTURE((int)m);
        CHECK((a.px != b.px) == (m == O::AllHidden));
    }
}

TEST_CASE("the readout's lines go below the tas hud's (topInset): its first line moves down by the hud's height") {
    std::string rikwa = std::string(BLOOMOO_GAME_DIR) + "/../RiKwA-Patched";
    if (!std::filesystem::is_directory(rikwa + "/dane")) return;
    REQUIRE(engine::setGame("rikwa"));
    struct Back {
        ~Back() { engine::setGame("rikn"); }
    } back;
    REQUIRE(platform::vfs().mount(rikwa));
    engine::ManualClock clock;
    engine::Runtime rt(&clock);
    rt.startScene = "PIRACI";
    REQUIRE(rt.boot());
    for (int i = 0; i < 30; i++) {
        clock.t += 17;
        rt.frames(1, 17);
    }
    platform::DebugOverlay a, b;
    a.mode = b.mode = platform::DebugOverlay::All;
    b.topInset = 64;
    const gfx::Surface pa = a.compose(rt), pb = b.compose(rt);
    // the first line's 8 rows: at 4 without the inset, at 68 with it (the left 300 px, the scene's name)
    // (its white letters: what is under them is the picture's)
    size_t letters = 0, moved = 0;
    for (int y = 0; y < 8; y++)
        for (int x = 4; x < 300; x++)
            if (pa.px[(size_t)(4 + y) * pa.w + x] == 0xffff) {
                letters++;
                moved += pb.px[(size_t)(68 + y) * pb.w + x] == 0xffff;
            }
    CHECK(letters > 50);
    CHECK(moved == letters);
    // the readout's band (its lines, the scene's name and plansza among them) is under them, below the hud: nothing
    // but the band and its letters there, no label and no picture (2026-11-26: the band lay under the hud)
    const gfx::Rect band = b.readoutRect(pb.w);
    CHECK(band.y0 == 64);
    size_t other = 0;
    for (int y = band.y0; y < band.y1; y++)
        for (int x = 0; x < 300; x++) {
            const uint16_t p = pb.px[(size_t)y * pb.w + x];
            // (the band, the letters and their black edge)
            other += p != 0x2104 && p != 0xffff && p != 0xffe0 && p != 0x07ff && p != 0;
        }
    CHECK(other == 0);
    CHECK(pa.px != pb.px);
}
