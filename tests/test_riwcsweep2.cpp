// riwcsweep2: the RiWC-Patched/BlooMooDLL.dll rows of the last coverage sweep that differ from rikn's, unreachable
// in riwc but for the keyboard (reached through CWindow::domodal -> Tick): the 15 bit kernels and the depth dispatch, copyToCanvas, the 16 bit opacity
// blend, ToGrayScale, the depth conversion, Scale2x, the keyboard and CMC_Array mind. each case checks the riwc port
// against the listing and, where they differ, that rikn's code still does the other thing
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/input.h"
#include "gfx/gobject.h"
#include "gfx/kernels.h"
#include "gfx/surface.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

using namespace bloomoo;
namespace k = bloomoo::gfx::kernels;
using script::Value;

namespace {

struct Buf {
    std::vector<uint8_t> bytes;
    std::vector<uint8_t> alpha;
    k::Canvas c;
    Buf(int w, int h, int bpp) {
        bytes.assign((size_t)w * h * 2, 0);
        c.data = bytes.data();
        c.dataBytes = bytes.size();
        c.bpp = bpp;
        c.w = w;
        c.h = h;
    }
    void withAlpha(std::vector<uint8_t> a) {
        alpha = std::move(a);
        c.alpha = alpha.data();
        c.alphaBytes = alpha.size();
    }
    uint16_t p16(int i) const {
        uint16_t v;
        std::memcpy(&v, bytes.data() + i * 2, 2);
        return v;
    }
    void set16(int i, uint16_t v) { std::memcpy(bytes.data() + i * 2, &v, 2); }
};

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit Env(const std::vector<std::string>& lines) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
};

}

TEST_CASE("riwc __copy_alpha15 0x1002a8f0: the table blend without + 1 and clamp") {
    Buf s(1, 1, 15), d(1, 1, 15), d2(1, 1, 15);
    s.set16(0, 0x7fff);
    s.withAlpha({0x80});
    REQUIRE(k::copyAlpha15Riwc(s.c, d.c));
    // 31 * 128 >> 8 = 15 in each channel
    CHECK(d.p16(0) == (15 | 15 << 5 | 15 << 10));
    // rikn's: + 1
    REQUIRE(k::copyAlpha15(s.c, d2.c));
    CHECK(d2.p16(0) == (16 | 16 << 5 | 16 << 10));
}

TEST_CASE("riwc __copy / __copy_alpha / __copy_blend: the source depth only") {
    Buf s(1, 1, 16), d(1, 1, 32), d24(1, 1, 24);
    CHECK_FALSE(k::copyRiwc(s.c, d.c).has_value());       // __copy_bpp15_16, the destination not read
    CHECK_FALSE(k::copyAlphaRiwc(s.c, d24.c).has_value());  // __copy_alpha16
    CHECK(k::copyAlpha(s.c, d24.c) == std::optional<bool>(false));  // rikn: 16 onto 24 is false
    Buf s8(1, 1, 8);
    CHECK(k::copyRiwc(s8.c, d.c) == std::optional<bool>(false));
    CHECK(k::copyAlphaRiwc(s8.c, d.c) == std::optional<bool>(true));
    CHECK(k::copyBlendRiwc(s8.c, d.c, 0x80) == std::optional<bool>(true));
}

TEST_CASE("riwc copyToCanvas 0x1002a350: no plain copy onto alpha 0, riwc's 16 bit blend, the alphas added") {
    Buf s(1, 1, 16), d(1, 1, 16);
    s.set16(0, 0xffff);
    s.withAlpha({0x80});
    d.withAlpha({0});
    REQUIRE(k::copyToCanvasRiwc(s.c, d.c));
    CHECK(d.p16(0) == gfx::blendAlpha16Riwc(0, 0xffff, 0x80));
    CHECK(d.p16(0) != 0xffff);  // rikn copies onto alpha 0
    CHECK(d.alpha[0] == 0x80);
    // 0xff: copied, alpha 0xff
    Buf s2(1, 1, 16), d2(1, 1, 16);
    s2.set16(0, 0x1234);
    s2.withAlpha({0xff});
    d2.withAlpha({0x10});
    REQUIRE(k::copyToCanvasRiwc(s2.c, d2.c));
    CHECK(d2.p16(0) == 0x1234);
    CHECK(d2.alpha[0] == 0xff);
    // without a source alpha: the pixels copied and the destination alpha 0xff
    Buf s3(2, 1, 16), d3(2, 1, 16);
    s3.set16(0, 1);
    s3.set16(1, 2);
    d3.withAlpha({0, 0});
    REQUIRE(k::copyToCanvasRiwc(s3.c, d3.c));
    CHECK(d3.p16(0) == 1);
    CHECK(d3.p16(1) == 2);
    CHECK(d3.alpha[0] == 0xff);
    CHECK(d3.alpha[1] == 0xff);
}

TEST_CASE("riwc __copy_blend16 0x1002b620: red read with 0xf700") {
    // blue 31 -> 15, green 63 -> 31, red 0x1e -> 15 written << 0xb & 0xf700
    CHECK(gfx::blendOpacity16Riwc(0, 0xffff, 0x80) == (0x7000 | 31 << 5 | 15));
    CHECK(gfx::blendOpacity16(0, 0xffff, 0x80) == (15 << 11 | 31 << 5 | 15));
    CHECK(gfx::blendOpacity16Riwc(0x1234, 0xffff, 0) == 0x1234);
}

TEST_CASE("riwc ToGrayScale 0x10030200: red's low bit dropped") {
    gfx::Surface a, b;
    a.w = b.w = 2;
    a.h = b.h = 1;
    a.px = b.px = {0, 0x0802};
    gfx::toGrayScaleRiwc(a, 16);
    gfx::toGrayScale(b, 16);
    CHECK(a.px[1] == 0);  // (2 + 0 + 0) / 3
    CHECK(b.px[1] == (1 | 1 << 6 | 1 << 11));  // (2 + 0 + 1) / 3
}

TEST_CASE("riwc __get_convert_code 0x1002a810 / Convert 0x1002de70: no 32 bit source, the depth set anyway") {
    CHECK(formats::convertCodeRiwc(15, 16) == 1);
    CHECK(formats::convertCodeRiwc(16, 15) == 2);
    CHECK(formats::convertCodeRiwc(15, 15) == 3);
    CHECK(formats::convertCodeRiwc(32, 16) == 0);
    std::vector<uint8_t> d(16, 0xff);
    int bpp = 32;
    formats::convertStripRiwc(d, 2, 2, bpp, 16);
    CHECK(bpp == 16);
    CHECK(d == std::vector<uint8_t>(16, 0xff));
    // 15 to 16: green and red one bit up
    std::vector<uint8_t> e = {0xe0, 0x03, 0, 0, 0, 0, 0, 0};
    bpp = 15;
    formats::convertStripRiwc(e, 2, 2, bpp, 16);
    CHECK(bpp == 16);
    CHECK((e[0] | e[1] << 8) == 0x0780);  // (v & 0xffc0ffc0) << 1: the bit 0x20 dropped
}

TEST_CASE("Scale2x W 0x100bbaa0 = riwc 0x100306b0: every second pixel of every second row") {
    gfx::GraphicsObject g;
    g.w = 4;
    g.h = 2;
    g.data = gfx::heapNew(16, "test");
    for (int i = 0; i < 8; i++) gfx::heapWr16(g.data, i * 2, (uint16_t)i, "test");
    g.alpha = gfx::heapNew(8, "test");
    g.scale2x();
    CHECK(g.w == 2);
    CHECK(g.h == 1);
    CHECK(gfx::heapRd16(g.data, 0, "test") == 0);
    CHECK(gfx::heapRd16(g.data, 2, "test") == 2);
    REQUIRE(g.alpha != nullptr);
    CHECK(g.alpha->bytes.size() == 2);
    gfx::heapReset();
}

TEST_CASE("riwc CKeyboard tick 0x10035fb0 / flushSignals 0x100362c0: auto repeat in the tick, every list emptied") {
    engine::KeyboardRiwc kb;
    using R = engine::KeyboardRiwc::Record;
    std::vector<R> down{{0x1e, 0x80}}, up{{0x1e, 0}};
    kb.tick(&down, 1000);
    CHECK(kb.downs == std::vector<int>{0x1e});
    CHECK(kb.chars == std::vector<int>{0x1e});
    kb.tick(&down, 1199);  // 199 ms: not yet
    CHECK(kb.downs.size() == 1);
    kb.tick(&down, 1200);  // more than 199: the first repeat
    CHECK(kb.downs.size() == 2);
    kb.tick(&down, 1209);  // repeating: more than 9
    CHECK(kb.downs.size() == 2);
    kb.tick(&down, 1210);
    CHECK(kb.downs.size() == 3);
    kb.tick(&up, 1300);  // no removeKey: the presses stay
    CHECK(kb.ups == std::vector<int>{0x1e});
    CHECK(kb.downs.size() == 3);
    int downs = 0, ups = 0;
    std::vector<int> chars;
    kb.flush(true, false, false, [&](int) { downs++; }, [&](int) { ups++; }, [&](int c) { chars.push_back(c); });
    CHECK(downs == 3);
    CHECK(ups == 1);
    CHECK(chars == std::vector<int>{'a', 'a', 'a'});
    CHECK(kb.downs.empty());
    CHECK(kb.chars.empty());
    // auto repeat off: a held key's records add nothing
    kb.autoRepeat = false;
    kb.tick(&down, 2000);
    kb.tick(&down, 2500);
    CHECK(kb.downs.size() == 1);
}

TEST_CASE("riwc CKeyboard::getChar 0x10036440: digits, letters and space only, no shift marks") {
    CHECK(engine::keyCharRiwc(0x1e, false, false, 1) == 'a');
    CHECK(engine::keyCharRiwc(0x1e, true, false, 1) == 'A');
    CHECK(engine::keyCharRiwc(0x0c, false, false, 1) == -1);
    CHECK(engine::keyChar(0x0c, false, false, 1) == '-');
    CHECK(engine::keyCharRiwc(0x02, true, false, 1) == '1');
    CHECK(engine::keyChar(0x02, true, false, 1) == '!');
    CHECK(engine::keyCharRiwc(0x39, false, false, 1) == ' ');
    CHECK(engine::keyCharRiwc(0x2c, false, false, 2) == 'y');  // czech: z and y swapped
}

TEST_CASE("riwc CMC_Array_Runner::mind 0x1004be90: a NaN element is taken") {
    Env e({"OBJECT=A", "A:TYPE=ARRAY"});
    auto& arr = *dynamic_cast<objects::Array*>(e.scene.getObject("A"));
    const double nan = std::numeric_limits<double>::quiet_NaN();
    arr.items = {Value::ofDbl(5.0), Value::ofDbl(nan), Value::ofDbl(7.0)};
    script::Args none;
    Value r;
    REQUIRE(engine::arrayCallRiwc(arr, "MIND", none, r));
    CHECK(r.d == 7.0);
    arr.items = {Value::ofDbl(5.0), Value::ofDbl(nan)};
    REQUIRE(engine::arrayCallRiwc(arr, "MIND", none, r));
    CHECK(std::isnan(r.d));
    // rikn's skips it
    arr.items = {Value::ofDbl(5.0), Value::ofDbl(nan), Value::ofDbl(7.0)};
    script::Args a;
    CHECK(e.scene.getObject("A")->call(e.ctx, "MIND", a).d == 5.0);
}

TEST_CASE("riwc keyboard through Input: tick and flush go through KeyboardRiwc (CWindow::Tick 0x100e9ae0)") {
    const engine::GameProfile* was = engine::swapGame(&engine::gameRiwc);
    engine::ManualClock clk;
    engine::Input in(clk);
    gfx::Canvas cv;
    struct L : engine::KeyListener {
        std::vector<int> downs, ups;
        std::string chars;
        void onKeyDown(int c) override { downs.push_back(c); }
        void onKeyUp(int c) override { ups.push_back(c); }
        void onChar(unsigned char c) override { chars += (char)c; }
    } l;
    in.addKeyListener(&l);
    auto model = [&]() { return static_cast<engine::KeyboardRiwc*>(in.keyboardModel.get()); };
    // a press: one record, one key down and its character at the flush, every list emptied
    clk.t = 1000;
    in.key(0x1e, true);
    in.tick();
    in.flush(cv);
    CHECK(l.downs == std::vector<int>{0x1e});
    CHECK(l.chars == "a");
    REQUIRE(model() != nullptr);
    CHECK(model()->downs.empty());
    CHECK(model()->ups.empty());
    CHECK(model()->chars.empty());
    // held: directinput gives no further record, so nothing more (rikn's flush fires a held key again with auto
    // repeat on)
    in.key(0x1e, true);
    clk.t = 1100;
    in.tick();
    in.flush(cv);
    CHECK(l.downs.size() == 1);
    // a further down record of the held key (a device that repeats): the tick's repeat, first after 199 ms, then
    // every 9 ms
    in.keyRecords.push_back({0x1e, true});
    clk.t = 1199;  // 199 ms after the press: not yet
    in.tick();
    in.flush(cv);
    CHECK(l.downs.size() == 1);
    in.keyRecords.push_back({0x1e, true});
    clk.t = 1200;
    in.tick();
    in.flush(cv);
    CHECK(l.downs.size() == 2);
    in.keyRecords.push_back({0x1e, true});
    clk.t = 1209;
    in.tick();
    in.flush(cv);
    CHECK(l.downs.size() == 2);
    in.keyRecords.push_back({0x1e, true});
    clk.t = 1210;
    in.tick();
    in.flush(cv);
    CHECK(l.downs.size() == 3);
    CHECK(l.chars == "aaa");
    // the release: key up, the lists empty
    in.key(0x1e, false);
    in.tick();
    in.flush(cv);
    CHECK(l.ups == std::vector<int>{0x1e});
    CHECK(model()->downs.empty());
    CHECK(model()->ups.empty());
    CHECK(model()->chars.empty());
    in.removeKeyListener(&l);
    engine::swapGame(was);
}
