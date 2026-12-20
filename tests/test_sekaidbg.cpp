// the debug overlay's Sekai layer (platform/overlay_sekai.h, objects/sekaistate_riwc.cpp): riwc's WORLD geoms drawn
// where World puts its graphics, nothing drawn and nothing asked with the overlay off, nothing of the game changed
#include <doctest.h>

#include "engine/game.h"
#include "engine/runtime.h"
#include "engine/statehash.h"
#include "objects/container.h"
#include "objects/world_riwc.h"
#include "platform/overlay.h"
#include "platform/overlay_sekai.h"
#include "platform/vfs.h"

#include <SDL3/SDL_timer.h>
#include "ode/ode.h"
#include "sekai/sekai.h"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <tuple>

using namespace bloomoo;
using platform::SekaiGeom;
using platform::SekaiLine;

namespace {

const double kIdentity[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};

bool inside(const SekaiLine& l, int w, int h) {
    auto in = [&](float x, float y) { return x >= -1.001f && y >= -1.001f && x <= w + 0.001f && y <= h + 0.001f; };
    return in(l.x0, l.y0) && in(l.x1, l.y1);
}

}  // namespace

TEST_CASE("sekai layer: each kind where the camera puts it, clipped, a trimesh's shared edges once") {
    platform::SekaiState st;
    st.offX = 100;
    st.offY = 500;
    // a box 20 x 4 x 10 at ode (50, 0, 30): screen x 140..160, y 465..475 (ode z up is screen up)
    const double boxPos[3] = {50, 0, 30};
    SekaiGeom box{};
    box.kind = SekaiGeom::Box;
    box.dynamic = true;
    box.enabled = true;
    box.pos = boxPos;
    box.R = kIdentity;
    box.size[0] = 20;
    box.size[1] = 4;
    box.size[2] = 10;
    st.geoms.push_back(box);
    // a square of two triangles, 100 wide, its diagonal shared by both
    static const double verts[] = {0, 0, 0, 100, 0, 0, 100, 0, 100, 0, 0, 100};
    static const int32_t idx[] = {0, 1, 2, 0, 2, 3};
    const double meshPos[3] = {0, 0, 0};
    SekaiGeom mesh{};
    mesh.kind = SekaiGeom::Trimesh;
    mesh.enabled = true;
    mesh.pos = meshPos;
    mesh.R = kIdentity;
    mesh.meshKey = verts;
    mesh.verts = verts;
    mesh.idx = idx;
    mesh.vcount = 4;
    mesh.tcount = 2;
    st.geoms.push_back(mesh);
    // a plane x = 300 crosses the whole screen
    SekaiGeom plane{};
    plane.kind = SekaiGeom::Plane;
    plane.enabled = true;
    plane.pos = meshPos;
    plane.R = kIdentity;
    plane.size[0] = 1;
    plane.size[3] = 300;
    st.geoms.push_back(plane);
    st.edges.push_back({0, 0, 10, 10, false});

    platform::SekaiShapes out;
    platform::sekaiLines(st, 800, 600, out);
    CHECK(out.geoms == 3);
    std::map<int, int> kinds;
    for (const SekaiLine& l : out.lines) {
        kinds[l.kind]++;
        CHECK(inside(l, 800, 600));
    }
    CHECK(kinds[SekaiLine::Box] == 12);
    CHECK(kinds[SekaiLine::Trimesh] == 5);  // four sides and the diagonal once
    CHECK(kinds[SekaiLine::Plane] == 1);
    CHECK(kinds[SekaiLine::Waypoint] == 1);
    float minX = 1e9, maxX = -1e9, minY = 1e9, maxY = -1e9;
    for (const SekaiLine& l : out.lines)
        if (l.kind == SekaiLine::Box) {
            CHECK(l.flags == SekaiLine::Dynamic);
            minX = std::min({minX, l.x0, l.x1});
            maxX = std::max({maxX, l.x0, l.x1});
            minY = std::min({minY, l.y0, l.y1});
            maxY = std::max({maxY, l.y0, l.y1});
        } else if (l.kind == SekaiLine::Plane) {
            CHECK(l.x0 == doctest::Approx(400));
            CHECK(l.x1 == doctest::Approx(400));
        } else if (l.kind == SekaiLine::Waypoint) {
            CHECK(l.flags == SekaiLine::Disabled);
            CHECK(l.x1 == doctest::Approx(110));  // sekai y up: 500 - 10
            CHECK(l.y1 == doctest::Approx(490));
        }
    CHECK(minX == doctest::Approx(140));
    CHECK(maxX == doctest::Approx(160));
    CHECK(minY == doctest::Approx(465));
    CHECK(maxY == doctest::Approx(475));
    // the camera moved half the screen away: the box is gone, nothing outside the screen is kept
    st.offX = -1000;
    platform::sekaiLines(st, 800, 600, out);
    for (const SekaiLine& l : out.lines) CHECK(l.kind != SekaiLine::Box);
}

TEST_CASE("sekai layer: an entity's path from it to its target, a cross there, on to the end; a route round") {
    platform::SekaiState st;
    st.offX = 100;
    st.offY = 500;
    platform::SekaiPath path;
    path.fromX = 0, path.fromY = 0;
    path.pts = {{10, 0}, {10, 20}, {30, 20}};
    st.paths.push_back(path);
    platform::SekaiShapes out;
    platform::sekaiLines(st, 800, 600, out);
    CHECK(out.paths == 1);
    std::vector<SekaiLine> ls;
    for (const SekaiLine& l : out.lines)
        if (l.kind == SekaiLine::Path) ls.push_back(l);
    // to the target, its cross, then two legs
    REQUIRE(ls.size() == 5);
    CHECK(ls[0].x0 == doctest::Approx(100));
    CHECK(ls[0].y0 == doctest::Approx(500));
    CHECK(ls[0].x1 == doctest::Approx(110));
    CHECK(ls[0].y1 == doctest::Approx(500));
    CHECK(ls[1].x0 == doctest::Approx(106));
    CHECK(ls[1].x1 == doctest::Approx(114));
    CHECK(ls[3].x1 == doctest::Approx(110));
    CHECK(ls[3].y1 == doctest::Approx(480));  // sekai y up
    CHECK(ls[4].x1 == doctest::Approx(130));
    // drawn after every other kind
    CHECK(out.lines.back().kind == SekaiLine::Path);
    // a route on its second point: to it, its cross, then round all three legs
    st.paths[0].loop = true;
    st.paths[0].target = 1;
    platform::sekaiLines(st, 800, 600, out);
    int n = 0;
    for (const SekaiLine& l : out.lines) n += l.kind == SekaiLine::Path;
    CHECK(n == 6);
    // a target outside the points: nothing
    st.paths[0].target = 3;
    platform::sekaiLines(st, 800, 600, out);
    CHECK(out.paths == 0);
    for (const SekaiLine& l : out.lines) CHECK(l.kind != SekaiLine::Path);
}

#ifdef BLOOMOO_RIWC_DIR
namespace {

// Sekai's and ode's state the overlay may only read: every entity's position, every body's position, rotation and
// velocities, bytes as they are
uint64_t sekaiHash() {
    namespace s = riwc::sekai;
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](const void* p, size_t n) {
        const auto* b = static_cast<const uint8_t*>(p);
        for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ull;
    };
    if (const auto* list = s::g().objects)
        for (int32_t i = 0; i < list->count; i++) {
            const s::Entity* e = list->data[i];
            mix(e->pos, sizeof e->pos);
            if (const auto* b = reinterpret_cast<const riwc::ode::S_body250*>(e->body)) {
                mix(b->pos, sizeof b->pos);
                mix(b->R, sizeof b->R);
                mix(b->lvel, sizeof b->lvel);
                mix(b->avel, sizeof b->avel);
            }
        }
    return h;
}

}  // namespace

TEST_CASE("sekai layer on riwc's NUREK: drawn when on, the plain screen when off, the game untouched") {
    auto dir = std::filesystem::path(BLOOMOO_RIWC_DIR);
    if (!std::filesystem::exists(dir)) return;
    REQUIRE(engine::setGame("riwc"));
    struct Back {
        ~Back() { engine::setGame("rikn"); }
    } back;
    REQUIRE(platform::vfs().mount(dir.string()));
    auto save = std::filesystem::temp_directory_path() / "bloomoo_sekaidbg";
    std::filesystem::remove_all(save);
    platform::vfs().setSaveDir(save.string());
    engine::ManualClock clk;
    engine::Runtime rt(&clk);
    rt.startScene = "NUREK";
    REQUIRE(rt.boot());
    for (int i = 0; i < 200; i++) {
        clk.t += 17;
        REQUIRE(rt.frame(true));
    }
    REQUIRE(rt.currentScene());
    REQUIRE(rt.currentScene()->name() == "NUREK");
    // its WORLD on the real Sekai, with geoms on the screen
    platform::SekaiState st;
    bool found = false;
    for (objects::Object* o : rt.currentScene()->objects())
        if (objects::sekaiStateRiwc(o, &st)) {
            found = true;
            break;
        }
    REQUIRE(found);
    std::map<int, int> kinds;
    for (const SekaiGeom& g : st.geoms) kinds[g.kind]++;
    MESSAGE("geoms ", st.geoms.size(), ": boxes ", kinds[SekaiGeom::Box], ", spheres ", kinds[SekaiGeom::Sphere],
            ", capsules ", kinds[SekaiGeom::Capsule], ", trimeshes ", kinds[SekaiGeom::Trimesh], "; camera ", st.offX,
            ",", st.offY);
    CHECK(kinds[SekaiGeom::Trimesh] > 0);

    platform::DebugOverlay overlay;
    const uint64_t state = engine::stateHash(rt), sekai = sekaiHash();
    // off: the screen as the game drew it, nothing of Sekai asked
    const gfx::Surface& off = overlay.compose(rt);
    CHECK(off.px == rt.screen.px);
    // on: lines in the layer's colours where the screen had none of them
    overlay.mode = platform::DebugOverlay::All;
    const gfx::Surface& on = overlay.compose(rt);
    REQUIRE(on.px.size() == rt.screen.px.size());
    int red = 0;
    for (size_t i = (size_t)48 * on.w; i < on.px.size(); i++)
        if (on.px[i] != rt.screen.px[i] && on.px[i] == 0xf800) red++;
    MESSAGE("trimesh pixels ", red);
    CHECK(red > 100);
    // its cost on, the trimesh edges cached after the first look
    uint64_t t0 = SDL_GetTicksNS();
    for (int i = 0; i < 50; i++) overlay.compose(rt);
    MESSAGE("compose with the sekai layer ", (SDL_GetTicksNS() - t0) / 50 / 1000, " us");
    // an entity's path (the test's own points, Entity::path as FindPath fills it), bright yellow in every mode on,
    // over the boxes; nothing of it with the overlay off. the points are given back as they were
    {
        namespace sk = riwc::sekai;
        const auto* list = sk::g().objects;
        REQUIRE(list);
        REQUIRE(list->count > 0);
        sk::Entity* e = list->data[0];
        REQUIRE(e);
        const auto kept = e->path;
        sk::Vec3 pts[3];
        // on the screen whatever the camera: screen (200 + 40 i, 300 - 30 (i % 2))
        const float x = (float)(200 - st.offX), y = (float)(st.offY - 300);
        for (int i = 0; i < 3; i++) pts[i] = {{x + 40.0f * i, y + 30.0f * (i % 2), e->pos[2]}};
        e->path.data = pts;
        e->path.count = 3;
        e->path.cap = 3;
        const uint16_t yellow = 0xffe0;
        for (auto m : {platform::DebugOverlay::Outlines, platform::DebugOverlay::All, platform::DebugOverlay::AllHidden}) {
            overlay.mode = m;
            const gfx::Surface& s = overlay.compose(rt);
            int n = 0;
            for (size_t i = 0; i < s.px.size(); i++) n += s.px[i] == yellow && rt.screen.px[i] != yellow;
            MESSAGE("mode ", (int)m, ": path pixels ", n);
            CHECK(n > 60);
        }
        overlay.mode = platform::DebugOverlay::Off;
        CHECK(overlay.compose(rt).px == rt.screen.px);
        e->path = kept;
    }
    // and off again: the plain screen
    overlay.mode = platform::DebugOverlay::Off;
    CHECK(overlay.compose(rt).px == rt.screen.px);
    CHECK(engine::stateHash(rt) == state);
    CHECK(sekaiHash() == sekai);
    // the game runs on the same as before
    clk.t += 17;
    CHECK(rt.frame(true));
}

// NUREK's camera follows the diver up and down: a still geom's outline stays where the picture's background puts it,
// pass by pass. the overlay follows the runtime (drawn as the picture is composed, before the pass's MOVEOBJECTS moves
// the camera on) and puts what does not move by whole pixels, as the background goes (floor of the camera)
TEST_CASE("sekai layer on riwc's NUREK: a still mesh keeps its place on the scrolling picture") {
    auto dir = std::filesystem::path(BLOOMOO_RIWC_DIR);
    if (!std::filesystem::exists(dir)) return;
    REQUIRE(engine::setGame("riwc"));
    struct Back {
        ~Back() { engine::setGame("rikn"); }
    } back;
    REQUIRE(platform::vfs().mount(dir.string()));
    auto save = std::filesystem::temp_directory_path() / "bloomoo_sekaijit";
    std::filesystem::remove_all(save);
    platform::vfs().setSaveDir(save.string());
    engine::ManualClock clk;
    engine::Runtime rt(&clk);
    rt.startScene = "NUREK";
    REQUIRE(rt.boot());
    platform::DebugOverlay overlay;
    overlay.mode = platform::DebugOverlay::Outlines;
    overlay.follow(rt);
    // what the picture was composed of: the background's place and the camera then
    objects::Object* world = nullptr;
    platform::SekaiState st;
    int picBg = 0;
    double picOff = 0, picBkg = 0;
    const auto drawn = rt.composed;
    rt.composed = [&] {
        picBg = rt.canvas().backgroundY();
        if (world && objects::sekaiStateRiwc(world, &st)) picOff = st.offY, picBkg = st.bkgY;
        drawn();
    };
    for (int i = 0; i < 700; i++) {
        clk.t += 17;
        REQUIRE(rt.frame(true));
    }
    REQUIRE(rt.currentScene());
    for (objects::Object* o : rt.currentScene()->objects())
        if (objects::sekaiStateRiwc(o, nullptr)) world = o;
    REQUIRE(world);
    // per edge of a still trimesh or waypoint mesh (by its x and its height on the screen, the camera only goes up and down here): the
    // row its first end is drawn on plus the background's y. one number per edge when the overlay keeps to the picture.
    // old: the same edge as the overlay drew it before, on the camera after the pass, unrounded
    std::map<std::tuple<int, int, int>, std::pair<std::set<int>, std::vector<int>>> rows;
    double lo = 1e9, hi = -1e9;
    int ahead = 0;
    const int keys[] = {0xc8, 0xd0, 0xc8, 0xd0};
    for (int i = 0; i < 240; i++) {
        if (i % 60 == 0) {
            for (int k : keys) rt.input().key(k, false);
            rt.input().key(keys[i / 60], true);
        }
        clk.t += 17;
        REQUIRE(rt.frame(true));
        REQUIRE(objects::sekaiStateRiwc(world, &st));
        const double after = st.offY;
        lo = std::min(lo, picOff), hi = std::max(hi, picOff);
        ahead += after != picOff;
        const gfx::Surface& s = overlay.compose(rt);
        for (const SekaiLine& l : overlay.sekaiShapes().lines) {
            if ((l.kind != SekaiLine::Trimesh && l.kind != SekaiLine::Waypoint) || (l.flags & SekaiLine::Dynamic)) continue;
            if (std::min(l.y0, l.y1) < 2 || std::max(l.y0, l.y1) > s.h - 2 || std::min(l.x0, l.x1) < 2 ||
                std::max(l.x0, l.x1) > s.w - 2)
                continue;
            auto key = std::make_tuple((int)std::lround(l.x0 * 4), (int)std::lround(l.x1 * 4),
                                       (int)std::lround((l.y1 - l.y0) * 4));
            auto& r = rows[key];
            r.first.insert((int)l.y0 + picBg);
            const double fix = std::round(picOff + picBkg) - std::trunc(picBkg);
            r.second.push_back((int)(l.y0 + (after - fix)) + picBg);
        }
    }
    for (int k : keys) rt.input().key(k, false);
    // before: the same edges drawn on the camera after the pass, unrounded, against where they belong
    size_t edges = 0, steady = 0, looks = 0, off = 0;
    int worst = 0;
    std::map<int, int> by;
    for (auto& [k, r] : rows) {
        edges++;
        steady += r.first.size() == 1;
        for (int v : r.second) {
            const int e = v - *r.first.begin();
            looks++;
            off += e != 0;
            by[e]++;
            worst = std::max(worst, std::abs(e));
        }
    }
    std::string spread;
    for (auto& [e, n] : by) spread += " " + std::to_string(e) + ":" + std::to_string(n);
    MESSAGE("camera y ", lo, "..", hi, ", passes the camera moved after the picture ", ahead, "; still edges ", edges,
            ": in place ", steady, ". before: ", off, " of ", looks, " off, by up to ", worst, " px (px:looks", spread, ")");
    CHECK(hi - lo > 3);
    CHECK(ahead > 10);
    CHECK(edges >= 5);
    CHECK(steady == edges);
}
#endif
