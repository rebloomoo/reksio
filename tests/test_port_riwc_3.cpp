// port-riwc-3: the STATICFILTER WAVES kernel on fsin 0x10032350,
// the VIRTUALGRAPHICSOBJECT testHit 0x100e8b30, CMC_SceneUpdate's file handler 0x100a2950 and the version's toString
// 0x100e8230
#include <doctest.h>

#include "engine/dllgap.h"
#include "engine/game.h"
#include "engine/runners_riwc_ric.h"
#include "engine/sceneupdate_riwc.h"
#include "gfx/surface.h"
#include "objects/container.h"
#include "objects/image.h"
#include "objects/vgo.h"
#include "objects/x87_math.h"

using namespace bloomoo;

namespace {
struct RiwcScope {
    const engine::GameProfile* was;
    RiwcScope() : was(engine::swapGame(&engine::gameRiwc)) {}
    ~RiwcScope() { engine::swapGame(was); }
};
}

TEST_CASE("port-riwc-3: WAVES 0x10032350 takes the fsin instruction, N's _CIsin stays for the others") {
    CHECK(engine::gameRiwc.staticWavesFsin);
    CHECK_FALSE(engine::gameRikn.staticWavesFsin);
    const int amp = 7, off = 3;
    const double dens = 0.37;
    auto pts = gfx::wavesPoints(40, 2, amp, dens, off, true);
    REQUIRE(pts.size() == 80);
    for (int row = 0; row < 2; row++)
        for (int col = 0; col < 40; col++) {
            const double arg = objects::x87::fmul((double)col, dens);
            const objects::x87::DD s = engine::fsinFcos(arg, false);
            const objects::x87::DD m =
                objects::x87::atPrecision(objects::x87::mul(s, {(double)amp, 0.0}), objects::x87::nowCw());
            CHECK(pts[(size_t)(row * 40 + col)].first == off);
            CHECK(pts[(size_t)(row * 40 + col)].second == objects::x87::ftol(m.h + m.l));
        }
}

TEST_CASE("port-riwc-3: the update version's toString 0x100e8230 and its parse 0x100e8030") {
    engine::UpdateVersion v = engine::UpdateVersion::parse("1.12.3.9");
    CHECK(v.v[0] == 1);
    CHECK(v.v[1] == 12);
    CHECK(v.v[2] == 3);
    CHECK(v.toString() == "1.12.b3");
    CHECK(engine::UpdateVersion::parse("4").toString() == "4.0.b0");
}

TEST_CASE("port-riwc-3: CMC_SceneUpdate's file handler 0x100a2950") {
    engine::SceneUpdate u(nullptr, false);
    engine::ReceivedFile idx{"INDEX.NET",
                             "DESCRIPTION=new scenes\nVERSION=2.1.5\nFILES=a.cnv, b.ann\nPACKED_SIZE=10\nDATA_SIZE=33\n"};
    CHECK(u.fileReceived(idx));
    CHECK(u.description == "new scenes");
    CHECK(u.hasIndexVersion);
    CHECK(u.indexVersion.v[0] == 2);
    CHECK(u.indexVersion.v[2] == 5);
    CHECK(u.names == std::vector<std::string>{"a.cnv", "b.ann"});
    CHECK(u.total == 10);
    CHECK(u.dataSize == 33);
    CHECK(u.done == 0);
    CHECK(u.getUpgradeProgress() == 0);
    // another file: written (refused here) and counted
    CHECK(u.fileReceived({"a.cnv", "abcd"}));
    CHECK(u.done == 4);
    CHECK(u.getUpgradeProgress() == 40);
    // reset 0x100a2840: the list and the version go
    u.reset();
    CHECK(u.names.empty());
    CHECK_FALSE(u.hasIndexVersion);
    CHECK(u.namesFreed);
}

TEST_CASE("port-riwc-3: the VIRTUALGRAPHICSOBJECT testHit 0x100e8b30") {
    objects::VirtualGfx v(nullptr, nullptr);
    {
        // rikn / rikwa: N 0x100d3fb0, no mask and no source: true too (dllports merge)
        const engine::GameProfile* was = engine::swapGame(&engine::gameRikn);
        CHECK(v.testHitOwn(0, 0, false) == 1);
        engine::swapGame(was);
    }
    RiwcScope riwc;
    // no mask and no source: true wherever the point is
    CHECK(v.testHitOwn(500, 500, false) == 1);
    // a mask 4 wide; the object 2 x 2 at (10, 20): the row is taken with the object's width
    v.x = 10;
    v.y = 20;
    v.w = 2;
    v.h = 2;
    v.maskIsFrame = true;
    v.maskFrame.w = 4;
    v.maskFrame.h = 2;
    v.maskFrame.px.assign(8, 0);
    v.maskFrame.alpha = {0, 0, 0xff, 0, 0, 0, 0, 0};
    // (10, 21): index (21 - 20) * 2 + 0 = 2, the mask's third byte of its first row
    CHECK(v.testHitOwn(10, 21, false) == 1);
    CHECK(v.testHitOwn(10, 20, false) == 0);
    // outside the bounding box
    CHECK(v.testHitOwn(12, 21, false) == 0);
    // riwc takes no skip flag: the alpha is read
    CHECK(v.testHitOwn(10, 20, true) == 0);
    CHECK(engine::gameRic.vgoTestHitRiwcRic);
    {
        // N 0x100d3fb0: the skip flag set, a point inside the box is a hit with no alpha read; outside still false
        const engine::GameProfile* was = engine::swapGame(&engine::gameRikn);
        CHECK(v.testHitOwn(10, 20, true) == 1);
        CHECK(v.testHitOwn(10, 20, false) == 0);
        CHECK(v.testHitOwn(10, 21, false) == 1);
        CHECK(v.testHitOwn(12, 21, true) == 0);
        engine::swapGame(was);
    }
}

TEST_CASE("ricrows: the VIRTUALGRAPHICSOBJECT pixel test ric 0x100dffd0 (vt 0x50 of 0x1010fb44) under ric's row") {
    const engine::GameProfile* was = engine::swapGame(&engine::gameRic);
    objects::Container scene{nullptr, "S", objects::TScene};
    auto io = std::make_unique<objects::Image>(&scene, nullptr);
    io->setName("SRC");
    auto* src = static_cast<objects::Image*>(scene.adopt(std::move(io)));
    auto b = std::make_shared<formats::Bitmap>();
    b->w = b->h = 2;
    b->px.assign(4, 0);
    b->alpha = {0xff, 0, 0xff, 0xff};
    src->setBitmapRef(b, true);
    src->x = 4;
    src->y = 6;
    objects::VirtualGfx v(&scene, nullptr);
    // no mask (+0x148) and no source (+0x140): MOV AL, 1 wherever the point is
    CHECK(v.testHitOwn(-9, 900, false) == 1);
    // a source alone: its own vt 0x50 with the point
    v.source = src;
    v.sourceName = "SRC";
    CHECK(v.testHitOwn(4, 6, false) == 1);
    CHECK(v.testHitOwn(5, 6, false) == 0);
    CHECK(v.testHitOwn(6, 6, false) == 0);
    // a mask: the box (IsInRect 0x100c70c0: x0 <= x < x1, y0 <= y < y1), then the mask's alpha at
    // (y - +0x80) * +0x38 - +0x7c + x; the source is not asked
    v.x = 10;
    v.y = 20;
    v.w = 2;
    v.h = 2;
    v.maskIsFrame = true;
    v.maskFrame.w = 4;
    v.maskFrame.h = 2;
    v.maskFrame.px.assign(8, 0);
    v.maskFrame.alpha = {0, 0, 0xff, 0, 0, 0, 0, 0};
    CHECK(v.testHitOwn(10, 21, false) == 1);
    CHECK(v.testHitOwn(10, 20, false) == 0);
    CHECK(v.testHitOwn(11, 21, false) == 0);
    CHECK(v.testHitOwn(12, 21, false) == 0);
    CHECK(v.testHitOwn(10, 22, false) == 0);
    CHECK(v.testHitOwn(9, 21, false) == 0);
    // the slot takes the point alone (RET 8): no skip flag, the alpha is read
    CHECK(v.testHitOwn(10, 20, true) == 0);
    engine::swapGame(was);
}

TEST_CASE("ricrows: the base CGraphStaticFilter kernel riwc 0x100a9c10 = ric 0x100a0ee0 (vt 0x24)") {
    // rikn 0x1008c5e0's listing: the graphics object's unpack (vt 0x2c) when it is packed (+0xc4 == 4), else no call
    engine::dllgap::GapObj g;
    std::vector<int> slots;
    g.vt = [&](int slot, const std::vector<uintptr_t>& args) -> uint32_t {
        CHECK(args.empty());
        slots.push_back(slot);
        return 0;
    };
    for (uint32_t c : {0u, 1u, 3u, 5u}) {
        g.dw[0xc4] = c;
        engine::dllgap::callWhenState4(g);
    }
    CHECK(slots.empty());
    g.dw[0xc4] = 4;
    engine::dllgap::callWhenState4(g);
    CHECK(slots == std::vector<int>{0x2c});
    // +0xc4 is the unpack's to change: the kernel writes nothing
    CHECK(g.u32(0xc4) == 4);
}
