// riwcsweep4: the riwc rows of the last coverage sweep that differ from rikn / rikwa (RiWC-Patched/BlooMooDLL.dll,
// read with rea ghidra). each case runs the riwc row, and where the shared code does the other thing, rikn's too
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/xvalues.h"
#include "formats/font.h"
#include "gfx/canvas.h"
#include "objects/container.h"
#include "objects/misc.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace bloomoo;
using objects::Container;
using script::Value;

namespace {
struct AsRiwc {
    const engine::GameProfile* prev = engine::swapGame(&engine::gameRiwc);
    ~AsRiwc() { engine::swapGame(prev); }
};

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit Env(const std::vector<std::string>& lines) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    objects::Variable& var(const std::string& n) { return *dynamic_cast<objects::Variable*>(scene.getObject(n)); }
    Value riwc(const std::string& n, const std::string& m, script::Args a) {
        Value r;
        REQUIRE(engine::variableCallRiwc(var(n), m, a, r));
        return r;
    }
    Value shared(const std::string& n, const std::string& m, script::Args a) {
        return scene.getObject(n)->call(ctx, m, a);
    }
};

formats::Bitmap alphaBmp(int w, int h, std::initializer_list<std::pair<int, int>> set) {
    formats::Bitmap b;
    b.w = w;
    b.h = h;
    b.px.assign((size_t)w * h, 0);
    b.alpha.assign((size_t)w * h, 0);
    for (auto [x, y] : set) b.alpha[(size_t)y * w + x] = 0xff;
    return b;
}
}  // namespace

TEST_CASE("riwc power 0x100b79a0: no type test, the integer values through xp's _CIpow and _ftol") {
    AsRiwc rw;
    Env e({"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=3", "OBJECT=B", "B:TYPE=BOOL", "B:VALUE=FALSE"});
    CHECK(e.riwc("I", "POWER", {Value::ofInt(4)}).i == 81);
    CHECK(e.var("I").value().i == 81);
    // 81^-1 = 0.0123..., truncated
    CHECK(e.riwc("I", "POWER", {Value::ofInt(-1)}).i == 0);
    // a BOOL is worked on too (rikn's power gives null for it): its dword 0, 0^2 = 0
    CHECK(e.riwc("B", "POWER", {Value::ofInt(2)}).type == script::VType::Int);
}

TEST_CASE("riwc sqrt 0x100b7a10: fsqrt of the object's double, written back") {
    AsRiwc rw;
    Env e({"OBJECT=D", "D:TYPE=DOUBLE", "D:VALUE=2"});
    CHECK(e.riwc("D", "SQRT", {}).d == std::sqrt(2.0));
    CHECK(e.var("D").value().d == std::sqrt(2.0));
    e.var("D").setRaw(Value::ofDbl(-1.0));
    // a negative operand: the indefinite
    const double r = e.riwc("D", "SQRT", {}).d;
    uint64_t b;
    std::memcpy(&b, &r, 8);
    CHECK(b == 0xfff8000000000000ull);
}

TEST_CASE("riwc sgn 0x100b7a60: the double truncated by _ftol first, so a fraction is 0") {
    Env e({"OBJECT=D", "D:TYPE=DOUBLE", "D:VALUE=0.5"});
    CHECK(e.shared("D", "SGN", {}).i == 1);
    AsRiwc rw;
    CHECK(e.riwc("D", "SGN", {}).i == 0);
    e.var("D").setRaw(Value::ofDbl(-0.5));
    CHECK(e.riwc("D", "SGN", {}).i == 0);
    e.var("D").setRaw(Value::ofDbl(-2.0));
    CHECK(e.riwc("D", "SGN", {}).i == -1);
    e.var("D").setRaw(Value::ofDbl(7.0));
    CHECK(e.riwc("D", "SGN", {}).i == 1);
    // the object itself is not written
    CHECK(e.var("D").value().d == 7.0);
}

TEST_CASE("riwc arcTan 0x100b7de0: fpatan(x, 1) times 57.29577950560105") {
    AsRiwc rw;
    Env e({"OBJECT=D", "D:TYPE=DOUBLE", "D:VALUE=0"});
    const double r = e.riwc("D", "ARCTAN", {Value::ofDbl(1.0)}).d;
    // 57.29577950560105 is 180 / 3.141592654, so not 45 on the dot
    CHECK(std::fabs(r - std::atan(1.0) * 57.29577950560105) < 1e-12);
    CHECK(r != 45.0);
    CHECK(e.var("D").value().d == r);
    CHECK(e.riwc("D", "ARCTAN", {Value::ofDbl(0.0)}).d == 0.0);
}

TEST_CASE("riwc findLetter 0x100d65f0: no @ / $ remap") {
    formats::FntFile f;
    f.letters = "<@>$";
    CHECK(f.find('@') == 0);
    CHECK(f.find('$') == 2);
    AsRiwc rw;
    CHECK(f.find('@') == 1);
    CHECK(f.find('$') == 3);
    CHECK(f.find('<') == 0);
}

TEST_CASE("riwc getKerning 0x100d68e0: one frame, a's opaque pixel ends the walk") {
    auto a = alphaBmp(4, 4, {{0, 0}});
    auto b = alphaBmp(4, 4, {{0, 1}});
    std::vector<int8_t> l{0, 0}, r{0, 0};
    CHECK(objects::SimpleFont::getKerning(0, a, 1, b, l, r) == 4);
    AsRiwc rw;
    // cols 3, 2, 1 clear, col 0 holds a's pixel: 3, the count so far
    CHECK(objects::SimpleFont::getKerning(0, a, 1, b, l, r) == 3);
    // b is never read: a frame without alpha does not matter
    formats::Bitmap none;
    auto e = alphaBmp(4, 4, {});
    CHECK(objects::SimpleFont::getKerning(0, e, 1, none, l, r) == 4);
}

TEST_CASE("riwc CBackgroundManager::Redraw 0x100d1600: mode 3 is mode 0's single blit") {
    auto run = [] {
        gfx::Canvas cv;
        cv.width = 4;
        cv.height = 4;
        gfx::Surface s;
        s.resize(6, 6);
        for (int i = 0; i < 36; i++) s.px[(size_t)i] = (uint16_t)(i + 1);
        cv.setBackgroundSurface(&s, 3, 3);
        CHECK(cv.scrollMode() == 3);
        gfx::Surface dst;
        dst.resize(4, 4);
        cv.drawBackground(dst);
        cv.clearBackground();
        return dst;
    };
    // wrapping both ways: rikn blits nothing
    gfx::Surface n = run();
    for (uint16_t v : n.px) CHECK(v == 0);
    AsRiwc rw;
    // riwc: the common rect (3, 3)-(6, 6) of the background at the region's corner
    gfx::Surface w = run();
    CHECK(w.px[0] == (uint16_t)(3 * 6 + 3 + 1));
    CHECK(w.px[(size_t)2 * 4 + 2] == (uint16_t)(5 * 6 + 5 + 1));
    CHECK(w.px[3] == 0);
}

TEST_CASE("riwcsweep4 row: the flags only on riwc's row, profile's tick through animTick") {
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa}) {
        CHECK_FALSE(g->seqCreatorFlagUnset);
        CHECK_FALSE(g->bkgMode3Single);
        CHECK_FALSE(g->fontFindNoRemap);
        CHECK_FALSE(g->fontKerningOneFrame);
        CHECK_FALSE(g->mouseListenersUngated);
    }
    CHECK(engine::profileTick(1000) == 1000);
    AsRiwc rw;
    CHECK(engine::game().mouseListenersUngated);
    CHECK(engine::game().seqCreatorFlagUnset);
    // GetTickCount's 15.625 ms step, unless a test step is set
    if (!std::getenv("BLOOMOO_TICKSTEP_MS")) CHECK(engine::profileTick(1000) == 1000);
    CHECK(engine::profileTick(10) == engine::game().animTick(10));
}
