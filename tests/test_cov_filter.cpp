// the conditions, expressions and filters family ("Conditions,
// expressions and filters"): each case is one difference of that section, built from the listings
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <functional>

#include "engine/engine.h"
#include "engine/paths.h"
#include "engine/resources.h"
#include "gfx/ilu.h"
#include "gfx/surface.h"
#include "gfx/wrap32.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/condition.h"
#include "objects/image.h"
#include "objects/container.h"
#include "objects/gfxref.h"
#include "objects/misc.h"
#include "objects/sequence.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace {

// runs fn in a child with strict mode on; true when it aborted (strictCrash)
bool strictStops(const std::function<void()>& fn) {
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st);
}

// image 0: 2x1 at (5,5), image 1: 3x2 at (0,0); event A shows 0, B shows 1
std::shared_ptr<engine::AnnData> twoImageAnn() {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    auto img = [&](int w, int h, int x, int y, std::vector<uint16_t> px) {
        formats::AnnImage im;
        im.w = w;
        im.h = h;
        im.x = x;
        im.y = y;
        im.packed.w = w;
        im.packed.h = h;
        for (uint16_t v : px) {
            im.packed.data.push_back((uint8_t)(v & 0xff));
            im.packed.data.push_back((uint8_t)(v >> 8));
        }
        d->file.images.push_back(im);
    };
    img(2, 1, 5, 5, {11, 22});
    img(3, 2, 0, 0, {1, 2, 3, 4, 5, 6});
    for (int i = 0; i < 2; i++) {
        formats::AnnEvent e;
        e.name = i ? "B" : "A";
        e.raw.assign(0x43, 0);
        e.raw[0x20] = 1;
        e.raw[0x36] = 0xff;
        e.imageIndex.push_back(i);
        e.frames.push_back({});
        d->file.events.push_back(e);
    }
    return d;
}

formats::Bitmap bmpOf(int w, int h, std::vector<uint16_t> px, std::vector<uint8_t> alpha = {}) {
    formats::Bitmap b;
    b.w = w;
    b.h = h;
    b.px = std::move(px);
    b.alpha = std::move(alpha);
    return b;
}

struct Scene {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    std::vector<std::shared_ptr<engine::AnnData>> keep;
    explicit Scene(std::vector<std::string> lines, std::function<void(Scene&)> before = nullptr) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        if (before) before(*this);
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    void provide(const std::string& file, std::shared_ptr<engine::AnnData> d) {
        engine::Resources::Prepared p;
        p.anns.push_back({engine::resolveFile(file, scene.fileDir()), d});
        eng.resources().adopt(p);
        keep.push_back(d);
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    objects::Animo* animo(const std::string& n) { return static_cast<objects::Animo*>(scene.getObject(n)); }
};

}  // namespace

TEST_CASE("difference 7: onPlayableTick N 0x1008d410 finds its record by the CAnimo, so a shared player is refiltered") {
    // A0 and A1 load P.ANN in one scene: CMC_Animo::load hands A1 the listed player A0 made, so
    // A1's +0x58 is A0's CAnimo. LINK("A1") makes a record whose +0x10 is that CAnimo; the frame
    // change notifies with that CAnimo's CPlayable, find(playable - 0x158) finds the record and
    // image 1 is rotated. the port matched the record's CMC object (A1) against the player (A0)
    // and left image 1 unrotated
    Scene s({"OBJECT=A0", "A0:TYPE=ANIMO", "A0:FILENAME=P.ANN", "A0:TOCANVAS=TRUE", "A0:VISIBLE=TRUE", "OBJECT=A1",
             "A1:TYPE=ANIMO", "A1:FILENAME=P.ANN", "A1:TOCANVAS=TRUE", "A1:VISIBLE=TRUE", "OBJECT=F",
             "F:TYPE=STATICFILTER", "F:ACTION=ROTATE"},
            [](Scene& x) { x.provide("P.ANN", twoImageAnn()); });
    auto* a0 = s.animo("A0");
    auto* a1 = s.animo("A1");
    REQUIRE(a0);
    REQUIRE(a1);
    REQUIRE(a1->player() == a0);
    s.run("A1^SETFRAME(\"A\",0)");
    s.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
    s.run("F^SETPROPERTY(\"ANGLE\",\"90\")");
    s.run("F^LINK(\"A1\")");
    CHECK(a0->imageW(0) == 1);
    CHECK(a0->imageH(0) == 2);
    s.run("A1^SETFRAME(\"B\",0)");
    // the image left is restored, the new one rotated: 3x2 {1..6} turned 90 degrees
    CHECK(a0->imageW(0) == 2);
    CHECK(a0->imageX(0) == 5);
    auto want = gfx::rotateFilter(bmpOf(3, 2, {1, 2, 3, 4, 5, 6}), 90, 0);
    REQUIRE(want.bmp.w == 2);
    REQUIRE(want.bmp.h == 3);
    CHECK(a0->imageW(1) == 2);
    CHECK(a0->imageH(1) == 3);
    REQUIRE(a0->currentBitmap());
    CHECK(a0->currentBitmap()->px == want.bmp.px);
    CHECK(a0->currentBitmap()->px == std::vector<uint16_t>{4, 1, 4, 5, 0, 5});
    s.run("F^UNLINK(\"A1\")");
    CHECK(a0->imageW(1) == 3);
    CHECK(a0->currentBitmap()->px == std::vector<uint16_t>{1, 2, 3, 4, 5, 6});
}

TEST_CASE("difference 12 settled: resolveCondition N 0x1004f650 and resolveOperator N 0x1004f0a0 compare with strcmp") {
    // CXString::equals 0x10002473 is an inlined strcmp: "notequal" is no name, +0x8c keeps 1
    // (EQUAL), and "or" leaves the complex condition's 1 (AND)
    Scene s({"OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=1", "OBJECT=C", "C:TYPE=CONDITION", "C:OPERAND1=A",
             "C:OPERATOR=notequal", "C:OPERAND2=1", "OBJECT=N", "N:TYPE=CONDITION", "N:OPERAND1=A",
             "N:OPERATOR=NOTEQUAL", "N:OPERAND2=1", "OBJECT=X", "X:TYPE=COMPLEXCONDITION", "X:CONDITION1=C",
             "X:OPERATOR=or", "X:CONDITION2=N"});
    auto* c = static_cast<objects::Condition*>(s.scene.getObject("C"));
    auto* x = static_cast<objects::ComplexCondition*>(s.scene.getObject("X"));
    REQUIRE(c);
    REQUIRE(x);
    CHECK(c->opCode == 1);
    CHECK(x->opCode == 1);
    CHECK(s.run("C^CHECK(FALSE)").b);
    CHECK(!s.run("N^CHECK(FALSE)").b);
    CHECK(!s.run("X^CHECK(FALSE)").b);
}

TEST_CASE("difference 13: CMC_Condition::done N 0x100502c0 deletes the temp behaviour and both entries") {
    std::vector<std::string> lines = {"OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=1", "OBJECT=C", "C:TYPE=CONDITION",
                                      "C:OPERAND1=A", "C:OPERATOR=EQUAL", "C:OPERAND2=1"};
    Scene s(lines);
    auto* c = static_cast<objects::Condition*>(s.scene.getObject("C"));
    REQUIRE(c);
    CHECK(s.run("C^CHECK(FALSE)").b);
    c->done();
    // the entries are null: valid runs CMC_Behaviour_Entry::run on null (a crash in the dll)
    CHECK(!s.run("C^CHECK(FALSE)").b);
    CHECK(strictStops([&] {
        Scene t(lines);
        t.scene.getObject("C")->done();
        t.run("C^CHECK(FALSE)");
    }));
}

// ---- the static filter kernels, pixels worked out from the listings by hand -------------

TEST_CASE("difference 8: COLORCHANNEL N 0x100b6d60 masks by the window depth: 16 R 0xf800 G 0x07c0, else R 0x7c00 G 0x03c0") {
    auto b = bmpOf(1, 1, {0xffff}, {7});
    CHECK(gfx::colorChannelFilter(b, "R", 16).px[0] == 0xf800);
    CHECK(gfx::colorChannelFilter(b, "G", 16).px[0] == 0x07c0);
    CHECK(gfx::colorChannelFilter(b, "R", 15).px[0] == 0x7c00);
    CHECK(gfx::colorChannelFilter(b, "G", 15).px[0] == 0x03c0);
    CHECK(gfx::colorChannelFilter(b, "B", 15).px[0] == 0x001f);
    CHECK(gfx::colorChannelFilter(b, "RGB", 15).px[0] == 0x7fdf);
    CHECK(gfx::colorChannelFilter(b, "RGB", 15).alpha == std::vector<uint8_t>{7});
}

TEST_CASE("difference 9: GRAYSCALE N 0x100b77e0 grays a copy with ToGrayScale, pixel 0 kept") {
    // pixel 1: (1 + 0 + 31) / 3 = 10 in all three, green's low bit 0
    auto b = bmpOf(2, 1, {0xffff, (uint16_t)(31 << 11 | 1)}, {1, 2});
    auto g = gfx::grayScaleFilter(b, 16);
    CHECK(g.px == std::vector<uint16_t>{0xffff, (uint16_t)(10 | 10 << 6 | 10 << 11)});
    CHECK(g.alpha == b.alpha);
}

TEST_CASE("difference 9: BLUR N 0x100b69d0 halves the centre with the mean of the box, the border not written") {
    // 3x3, SIZE 3: only (1,1). eight 0xffff around a 0: red (0 + 248 / 8) >> 1 = 15, green
    // ((504 / 8) << 4 + 0) & 0x7e0 & 0xffe0 = 0x3e0, blue (248 / 8 + 0) >> 1 = 15
    std::vector<uint16_t> px(9, 0xffff);
    px[4] = 0;
    auto r = gfx::blurFilter(bmpOf(3, 3, px), 3, 16);
    CHECK(r.px[4] == 0x7bef);
    for (int i = 0; i < 9; i++)
        if (i != 4) CHECK(r.px[(size_t)i] == 0);
    // depth 15: shift 10, red mask 0x7c00, green 0x3e0 (five bits): 0xffff has green 31
    // ((31 * 8 / 8) << 4) & 0x3e0 = 0x1e0, red (31 >> 1) << 10 = 0x3c00
    auto q = gfx::blurFilter(bmpOf(3, 3, px), 3, 15);
    CHECK(q.px[4] == (uint16_t)(0x3c00 | 0x1e0 | 15));
    CHECK(strictStops([&] { gfx::blurFilter(bmpOf(3, 3, px), 1, 16); }));
}

TEST_CASE("difference 9: NEGATIVE N 0x100beef0 in place where alpha is set, the clip or the whole image") {
    auto b = bmpOf(3, 1, {0x0000, 0xffff, 0x1234}, {255, 1, 0});
    gfx::negativeFilter(b, gfx::Rect{}, 16);
    // 0: green (0xff << 5) & 0x7c0, red (0xff << 11) & 0xf800, blue 0x1f; 0xffff: 0; alpha 0 kept
    CHECK(b.px == std::vector<uint16_t>{0xffdf, 0x0000, 0x1234});
    auto c = bmpOf(2, 1, {0x0000, 0x0000}, {255, 255});
    gfx::negativeFilter(c, gfx::Rect{1, 0, 2, 1}, 15);
    CHECK(c.px == std::vector<uint16_t>{0x0000, 0x7fdf});
    CHECK(strictStops([] {
        auto n = bmpOf(1, 1, {0});
        gfx::negativeFilter(n, gfx::Rect{}, 16);
    }));
}

TEST_CASE("difference 9: SCALE N 0x100c10b0 takes the nearest pixel and alpha, BYCENTER moves by the halves") {
    auto r = gfx::scaleFilter(bmpOf(2, 1, {11, 22}, {1, 2}), 2.0, 1.0, true);
    CHECK(r.bmp.w == 4);
    CHECK(r.bmp.h == 1);
    CHECK(r.bmp.px == std::vector<uint16_t>{11, 11, 22, 22});
    CHECK(r.bmp.alpha == std::vector<uint8_t>{1, 1, 2, 2});
    CHECK(r.moveX == -1);
    CHECK(r.moveY == 0);
    auto h = gfx::scaleFilter(bmpOf(3, 2, {1, 2, 3, 4, 5, 6}, {1, 1, 1, 1, 1, 1}), 0.5, 0.5, false);
    // _ftol(1.5) = 1, _ftol(1.0) = 1
    CHECK(h.bmp.w == 1);
    CHECK(h.bmp.h == 1);
    CHECK(h.bmp.px == std::vector<uint16_t>{1});
    CHECK(h.moveX == 0);
    CHECK(strictStops([] { gfx::scaleFilter(bmpOf(1, 1, {1}), 1.0, 1.0, false); }));
}

namespace {
int seqRand() {
    static const int v[] = {5, 0, 4, 1};
    static int i = 0;
    return v[i++ % 4];
}
}  // namespace

TEST_CASE("difference 9: RANDOMJITTER N 0x100bf0f0 draws x then y, MAXJITTER / 2 - rand() % MAXJITTER") {
    auto p = gfx::randomJitterPoints(2, 1, 3, seqRand);
    REQUIRE(p.size() == 2);
    CHECK(p[0] == std::pair<int, int>{1 - 5 % 3, 1});
    CHECK(p[1] == std::pair<int, int>{1 - 4 % 3, 1 - 1});
}

TEST_CASE("difference 9: displacementFilter N 0x100bc4a0 and WAVES N 0x100c1350") {
    // DENSITY 0: sine 0, every point (OFFSET, 0): pixel i takes i + 1, the last index is out
    auto pts = gfx::wavesPoints(3, 1, 4, 0.0, 1);
    REQUIRE(pts.size() == 3);
    CHECK(pts[0] == std::pair<int, int>{1, 0});
    auto b = bmpOf(3, 1, {7, 8, 9}, {1, 2, 3});
    auto w = gfx::displacementFilter(b, pts, true);
    CHECK(w.px == std::vector<uint16_t>{8, 9, 0});
    CHECK(w.alpha == std::vector<uint8_t>{2, 3, 3});
    // index 0 is not taken (0 < index): a point back to the first pixel leaves it unwritten
    auto z = gfx::displacementFilter(b, {{-1, 0}, {-1, 0}, {-1, 0}}, false);
    CHECK(z.px == std::vector<uint16_t>{0, 0, 8});
    CHECK(z.alpha == b.alpha);
    // amplitude 4, density 1: column 2 is sin(2) * 4 = 3.63..., _ftol 3
    auto s = gfx::wavesPoints(3, 2, 4, 1.0, 0);
    CHECK(s[1].second == 3);
    CHECK(s[2].second == 3);
    CHECK(s[5].second == 3);
    CHECK(s[0].second == 0);
}

// ---- CMC_StaticFilter and its runner -----------------------------------------------------

namespace {
struct FilterScene : Scene {
    objects::Animo* an = nullptr;
    objects::StaticFilter* f = nullptr;
    explicit FilterScene(const std::string& action, std::vector<std::string> extra = {})
        : Scene([&] {
              std::vector<std::string> l = {"OBJECT=AN", "AN:TYPE=ANIMO", "OBJECT=F", "F:TYPE=STATICFILTER",
                                            "F:ACTION=" + action};
              l.insert(l.end(), extra.begin(), extra.end());
              return l;
          }()) {
        an = animo("AN");
        f = static_cast<objects::StaticFilter*>(scene.getObject("F"));
        REQUIRE(an);
        REQUIRE(f);
        auto d = twoImageAnn();
        // image 0 gets an alpha plane, as the kernels with an alpha read need
        d->file.images[0].packed.alpha = {255, 0};
        an->attach(d);
        run("AN^SETFRAME(\"A\",0)");
    }
};
}  // namespace

TEST_CASE("difference 1: CMC_StaticFilter_Runner::run N 0x1008f410 answers every id but 1..3 with null") {
    FilterScene s("ROTATE");
    CHECK(s.run("F^GETNAME()").type == script::VType::None);
    s.run("F^ADDBEHAVIOUR(\"ONINIT\",\"X\")");
    CHECK(!s.f->hasHandler("ONINIT"));
}

TEST_CASE("difference 2: the ctor N 0x1008e5a0 makes all eight kinds, any other ACTION leaves +0x48 null") {
    CHECK(FilterScene("GRAYSCALE").f->kind == objects::StaticFilter::Kind::GrayScale);
    CHECK(FilterScene("BLUR").f->kind == objects::StaticFilter::Kind::Blur);
    CHECK(FilterScene("SCALE").f->kind == objects::StaticFilter::Kind::Scale);
    CHECK(FilterScene("NEGATIVE").f->kind == objects::StaticFilter::Kind::Negative);
    CHECK(FilterScene("RANDOMJITTER").f->kind == objects::StaticFilter::Kind::RandomJitter);
    CHECK(FilterScene("WAVES").f->kind == objects::StaticFilter::Kind::Waves);
    // operator== is case sensitive
    FilterScene low("rotate");
    CHECK(low.f->kind == objects::StaticFilter::Kind::None);
    low.run("F^LINK(\"AN\")");
    CHECK(low.an->imageW(0) == 2);
    CHECK(strictStops([] { FilterScene("rotate").run("F^LINK(\"AN\")"); }));
    CHECK(strictStops([] { FilterScene("rotate").run("F^UNLINK(\"AN\")"); }));
    CHECK(strictStops([] { FilterScene("NOSUCH").run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")"); }));
    // a name with no graphics object reads nothing through +0x48
    CHECK(!strictStops([] { FilterScene("NOSUCH").run("F^LINK(\"NOBODY\")"); }));
}

TEST_CASE("difference 3: setProperty N 0x1008efb0 reads both parameters with no argc test") {
    FilterScene s("ROTATE");
    s.run("F^SETPROPERTY(\"CANUNDO\")");
    CHECK(!s.f->canUndo);
    CHECK(strictStops([] { FilterScene("ROTATE").run("F^SETPROPERTY(\"CANUNDO\")"); }));
    CHECK(strictStops([] { FilterScene("ROTATE").run("F^LINK()"); }));
}

TEST_CASE("difference 9: the settings of the six kinds (0x1008ba30, 0x1008bf00, 0x1008bc80, 0x1008c0b0) and their ctors' values") {
    FilterScene b("BLUR");
    CHECK(b.f->blurSize == 3);
    b.run("F^SETPROPERTY(\"SIZE\",\"5\")");
    CHECK(b.f->blurSize == 5);
    b.run("F^SETPROPERTY(\"ANGLE\",\"5\")");
    CHECK(b.f->angle == 0);
    FilterScene sc("SCALE");
    sc.run("F^SETPROPERTY(\"FACTORX\",\"2.5\")");
    sc.run("F^SETPROPERTY(\"BYCENTER\",\"true\")");
    sc.run("F^SETPROPERTY(\"SMOOTH\",\"2\")");
    CHECK(sc.f->factorX == 2.5);
    CHECK(sc.f->factorY == 1.0);
    CHECK(sc.f->byCenter);
    CHECK(sc.f->scaleSmooth == 2);
    FilterScene j("RANDOMJITTER");
    CHECK(j.f->maxJitter == 3);
    FilterScene w("WAVES");
    CHECK(w.f->amplitude == 4);
    CHECK(w.f->density == 1.0);
    w.run("F^SETPROPERTY(\"OFFSET\",\"2\")");
    w.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
    CHECK(w.f->offset == 2);
    CHECK(w.f->canUndo);
}

TEST_CASE("difference 9: NEGATIVE linked to an ANIMO frame negates it in place; its backup is that buffer") {
    FilterScene s("NEGATIVE");
    s.run("F^LINK(\"AN\")");
    // image 0 {11, 22}, alpha {255, 0}: only the first pixel
    uint16_t n11 = 11;
    {
        formats::Bitmap one = bmpOf(1, 1, {11}, {255});
        gfx::negativeFilter(one, gfx::Rect{}, 16);
        n11 = one.px[0];
    }
    CHECK(s.an->currentBitmap()->px == std::vector<uint16_t>{n11, 22});
    // with CANUNDO the kept data pointer is the negated buffer: UNLINK's restore one deletes it
    // and puts it back (freed memory in the dll)
    FilterScene u("NEGATIVE");
    u.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
    u.run("F^LINK(\"AN\")");
    u.run("F^UNLINK(\"AN\")");
    CHECK(u.an->currentBitmap()->px == std::vector<uint16_t>{n11, 22});
    CHECK(strictStops([] {
        FilterScene t("NEGATIVE");
        t.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
        t.run("F^LINK(\"AN\")");
        t.run("F^UNLINK(\"AN\")");
    }));
}

TEST_CASE("difference 9: GRAYSCALE, BLUR and WAVES linked to an ANIMO, CANUNDO puts the frame back") {
    for (const char* k : {"GRAYSCALE", "BLUR", "WAVES", "SCALE"}) {
        FilterScene s(k);
        s.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
        s.run("F^LINK(\"AN\")");
        auto src = bmpOf(2, 1, {11, 22}, {255, 0});
        formats::Bitmap want;
        if (std::string(k) == "GRAYSCALE") want = gfx::grayScaleFilter(src, 16);
        else if (std::string(k) == "BLUR") want = gfx::blurFilter(src, 3, 16);
        else if (std::string(k) == "SCALE") want = gfx::scaleFilter(src, 1.0, 1.0, false).bmp;
        else want = gfx::displacementFilter(src, gfx::wavesPoints(2, 1, 4, 1.0, 0), true);
        CHECK(s.an->currentBitmap()->px == want.px);
        s.run("F^UNLINK(\"AN\")");
        CHECK(s.an->currentBitmap()->px == std::vector<uint16_t>{11, 22});
    }
}

TEST_CASE("SCALE SMOOTH 0x100c0dc0: the 565 bytes there and back, the table 0x10232500, iluImageParameter 0x1013f5a0") {
    CHECK(gfx::ilu::kSmoothTable[1] == 0x2602);
    CHECK(gfx::ilu::kSmoothTable[8] == 0x2609);
    // the same size: iluScale 0x1013f310 returns at once, every 565 value comes back
    auto same = gfx::ilu::smoothScale(bmpOf(2, 1, {0xffff, 0x1234}, {7, 9}), 2, 1, 5);
    CHECK(same.px == std::vector<uint16_t>{0xffff, 0x1234});
    CHECK(same.alpha == std::vector<uint8_t>{7, 9});
    // SMOOTH above 8 is held to 8 (Mitchell); no alpha comes back as none
    auto m = gfx::ilu::smoothScale(bmpOf(1, 1, {0x1234}), 1, 1, 40);
    CHECK(m.px == std::vector<uint16_t>{0x1234});
    CHECK(!m.hasAlpha());
    CHECK(gfx::ilu::filter() == gfx::ilu::kMitchell);
    gfx::ilu::imageParameter(gfx::ilu::kFilter, 0x260a);
    CHECK(gfx::ilu::filter() == gfx::ilu::kMitchell);
    CHECK(gfx::ilu::lastError() == 0x501);
}

TEST_CASE("SCALE SMOOTH 1, LINEAR 0x10140c00: the cosine weight of (x / nw) * nw, 1 where it lands under x") {
    // 2x2 to 49x1: (x / 49) * 49 is below x for x = 1, 2, 4, 8, 16, 27, 32, so its fraction is nearly 1, the cosine
    // -1 and the weight 1: the right neighbour, which for x = 27 and 32 is the next row's first pixel
    auto r = gfx::ilu::smoothScale(bmpOf(2, 2, {0x0001, 0x0841, 0xf800, 0x07e0}), 49, 1, 1);
    REQUIRE(r.px.size() == 49);
    for (int x = 0; x < 49; x++) {
        uint16_t want = x <= 24 ? 0x0001 : 0x0841;
        if (x == 1 || x == 2 || x == 4 || x == 8 || x == 16) want = 0x0841;
        if (x == 27 || x == 32) want = 0xf800;
        CHECK(r.px[(size_t)x] == want);
    }
    // the same row from 2x1 reads one pixel past the image at x = 27 with that weight: it stops
    CHECK(strictStops([] { gfx::ilu::smoothScale(bmpOf(2, 1, {1, 2}), 49, 1, 1); }));
    // with weight 0 the byte past the end counts for nothing: 2x1 to 4x1 runs
    auto q = gfx::ilu::smoothScale(bmpOf(2, 1, {0x0001, 0xffff}, {3, 200}), 4, 1, 1);
    CHECK(q.px == std::vector<uint16_t>{0x0001, 0x0001, 0xffff, 0xffff});
    CHECK(q.alpha == std::vector<uint8_t>{3, 3, 200, 200});
}

TEST_CASE("SCALE SMOOTH 2, BILINEAR 0x101413b0: rows by y / nh, the last row by the linear weight") {
    // 2x2 to 2x4: row 1 is 0.75 of source row 0 and 0.25 of row 1 (fy = y / nh, not the source fraction),
    // row 2 is source row 1 (both rows 1), row 3 the last row
    auto r = gfx::ilu::smoothScale(bmpOf(2, 2, {0x0000, 0x0000, 0xffff, 0x0000}), 2, 4, 2);
    REQUIRE(r.px.size() == 8);
    // 0.25 of 0xf8, 0xfc, 0xf8: 62, 63, 62 -> 0x3800 | 0x1e0 | 7
    CHECK(r.px == std::vector<uint16_t>{0x0000, 0x0000, 0x39e7, 0x0000, 0xffff, 0x0000, 0xffff, 0x0000});
    // nh 0: nh - 1 wraps and the rows are written into an image of none
    CHECK(strictStops([] { gfx::ilu::smoothScale(bmpOf(2, 2, {0, 0, 0, 0}), 2, 0, 2); }));
}

TEST_CASE("SCALE SMOOTH 3..8, the zoom 0x101437b0 / 0x10143000 / 0x10142dc0: contributions, mirror, rounding") {
    // box (0x2604): t in (-0.5, 0.5], so 2 to 4 takes the left pixel at the half
    auto b = gfx::ilu::smoothScale(bmpOf(2, 1, {0x0000, 0xffff}), 4, 1, 3);
    CHECK(b.px == std::vector<uint16_t>{0x0000, 0x0000, 0xffff, 0xffff});
    // triangle (0x2605): column 1 is half of each, column 0 mirrors -1 to 1 with weight 0
    auto t = gfx::ilu::smoothScale(bmpOf(2, 1, {0x0000, 0xffff}), 4, 1, 4);
    // 124, 126, 124 -> 0x7800 | 0x3e0 | 0xf
    CHECK(t.px == std::vector<uint16_t>{0x0000, 0x7bef, 0xffff, 0xffff});
    // the filters at their points
    CHECK(gfx::ilu::filterBox(-0.5) == 0.0);
    CHECK(gfx::ilu::filterBox(0.5) == 1.0);
    CHECK(gfx::ilu::filterTriangle(-0.25) == 0.75);
    CHECK(gfx::ilu::filterBell(0.0) == 0.75);
    CHECK(gfx::ilu::filterBell(1.0) == 0.125);
    CHECK(gfx::ilu::filterBSpline(0.0) == doctest::Approx(2.0 / 3.0));
    CHECK(gfx::ilu::filterBSpline(1.0) == doctest::Approx(1.0 / 6.0));
    CHECK(gfx::ilu::filterLanczos3(0.0) == 1.0);
    CHECK(gfx::ilu::filterLanczos3(3.0) == 0.0);
    CHECK(gfx::ilu::filterLanczos3(1.0) == doctest::Approx(0.0).epsilon(1e-12));
    CHECK(gfx::ilu::filterMitchell(0.0) == doctest::Approx(8.0 / 9.0));
    CHECK(gfx::ilu::filterMitchell(-1.0) == doctest::Approx(1.0 / 18.0));
    CHECK(gfx::ilu::filterMitchell(2.0) == 0.0);
    // a width of 0: ilNewImage 0x10107150 makes it 1 wide with no bytes, the zoom writes past them
    CHECK(strictStops([] { gfx::ilu::smoothScale(bmpOf(2, 1, {1, 2}), 0, 1, 3); }));
}

TEST_CASE("SCALE SMOOTH through the filter: LINK of an IMAGE scales it by devil, BYCENTER moves by the halves") {
    FilterScene s("SCALE", {"OBJECT=IM", "IM:TYPE=IMAGE"});
    auto* im = static_cast<objects::Image*>(s.scene.getObject("IM"));
    REQUIRE(im);
    im->setBitmapRef(std::make_shared<formats::Bitmap>(bmpOf(2, 1, {0x0000, 0xffff})), true);
    s.run("F^SETPROPERTY(\"FACTORX\",\"2\")");
    s.run("F^SETPROPERTY(\"FACTORY\",\"1\")");
    s.run("F^SETPROPERTY(\"BYCENTER\",\"TRUE\")");
    s.run("F^SETPROPERTY(\"SMOOTH\",\"4\")");
    const int x0 = im->x;
    s.run("F^LINK(\"IM\")");
    CHECK(im->bitmap()->px == std::vector<uint16_t>{0x0000, 0x7bef, 0xffff, 0xffff});
    CHECK(im->x == x0 - 1);
}

TEST_CASE("difference 4: LINK of a graphics object that is no ANIMO: an IMAGE is filtered (the other kinds: test_cov_np7)") {
    FilterScene s("COLORCHANNEL", {"OBJECT=IM", "IM:TYPE=IMAGE", "OBJECT=T", "T:TYPE=TEXT"});
    auto* im = static_cast<objects::Image*>(s.scene.getObject("IM"));
    REQUIRE(im);
    im->setBitmapRef(std::make_shared<formats::Bitmap>(bmpOf(2, 1, {0xffff, 0x1234})), true);
    s.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
    s.run("F^SETPROPERTY(\"CHANNELS\",\"B\")");
    s.run("F^LINK(\"IM\")");
    CHECK(im->bitmap()->px == std::vector<uint16_t>{0x001f, 0x0014});
    s.run("F^UNLINK(\"IM\")");
    CHECK(im->bitmap()->px == std::vector<uint16_t>{0xffff, 0x1234});
}

TEST_CASE("difference 5: CANUNDO set after the LINK: UNLINK restores from arrays that were never made") {
    FilterScene s("ROTATE");
    s.run("F^SETPROPERTY(\"ANGLE\",\"90\")");
    s.run("F^LINK(\"AN\")");
    s.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
    s.run("F^UNLINK(\"AN\")");
    CHECK(s.an->imageW(0) == 1);  // nothing to restore from: the rotation stays
    CHECK(strictStops([] {
        FilterScene t("ROTATE");
        t.run("F^LINK(\"AN\")");
        t.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
        t.run("F^UNLINK(\"AN\")");
    }));
}

TEST_CASE("Open d: removeRecord N 0x1008d0e0 restores every marked frame only when the CAnimo's +0xc4 is 0") {
    // CURRENTFRAME FALSE marks every frame; a first image stored compressed (+0xc4 4, RLE)
    // makes restore all's third argument false: UNLINK leaves the frames filtered
    for (int comp : {0, 4}) {
        FilterScene s("ROTATE");
        auto d = twoImageAnn();
        d->file.images[0].packed.compression = comp;
        s.an->attach(d);
        s.run("AN^SETFRAME(\"A\",0)");
        CHECK(s.an->packState() == comp);
        s.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
        s.run("F^SETPROPERTY(\"CURRENTFRAME\",\"FALSE\")");
        s.run("F^SETPROPERTY(\"ANGLE\",\"90\")");
        s.run("F^LINK(\"AN\")");
        CHECK(s.an->imageW(0) == 1);
        CHECK(s.an->imageW(1) == 2);
        s.run("F^UNLINK(\"AN\")");
        CHECK(s.an->imageW(0) == (comp ? 1 : 2));
        CHECK(s.an->imageW(1) == (comp ? 2 : 3));
    }
}

TEST_CASE("difference 6: done N 0x1008c320 unlinks every record (restored), doneFirst true, ONINIT ONDONE ONSIGNAL") {
    FilterScene s("ROTATE");
    s.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
    s.run("F^SETPROPERTY(\"ANGLE\",\"90\")");
    s.run("F^LINK(\"AN\")");
    CHECK(s.an->imageW(0) == 1);
    s.f->done();
    CHECK(s.an->imageW(0) == 2);
    CHECK(s.f->records().empty());
    CHECK(s.f->doneFirst());
    CHECK(s.f->signalNames() == std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL"});
}

TEST_CASE("difference 17: CAnimo::GetAttachedChangeFilter N 0x10014020 reads the attached filter's +0x24c / +0x24a") {
    objects::Animo a(nullptr, nullptr);
    uintptr_t f = 9;
    a.setAttachedChangeFilter(true, 7);
    CHECK(!a.getAttachedChangeFilter(&f));
    CHECK(f == 0);
    a.setAttachedFilter(true, 5);
    CHECK(a.getAttachedChangeFilter(&f));
    CHECK(f == 5);
    CHECK(a.getAttachedFilter(&f));
    CHECK(f == 5);
}

TEST_CASE("wrap32: the dll's imul, add and sub at the 32 bit edge") {
    CHECK(wrap32::mul32(46340, 46340) == 2147395600);
    CHECK(wrap32::mul32(46341, 46341) == -2147479015);
    CHECK(wrap32::mul32(65536, 65536) == 0);
    CHECK(wrap32::mul32(-65536, -65536) == 0);
    CHECK(wrap32::add32(INT32_MAX, 1) == INT32_MIN);
    CHECK(wrap32::sub32(INT32_MIN, 1) == INT32_MAX);
    CHECK(!wrap32::newArrayOverflows(0x1fffffffu, 8));
    CHECK(wrap32::newArrayOverflows(0x20000000u, 8));
    CHECK(wrap32::loopCount(65536, 65536) == 4294967296ll);
    CHECK(wrap32::loopCount(-1, 5) == 0);
    CHECK(wrap32::loopCount(5, 0) == 0);
}

TEST_CASE("WAVES 0x100c1350 / RANDOMJITTER 0x100bf0f0: the points array is a 32 bit count") {
    CHECK(!gfx::pointsPastArray(4, 3, 4, 3));
    CHECK(gfx::pointsPastArray(3, 3, 4, 3));
    // a negative box: a huge unsigned count, the new[] size overflows
    CHECK(gfx::pointsPastArray(-900, 10, 100, 10));
    // 65537 * 65536 is 65536 in 32 bits: 300 * 300 points run past it
    CHECK(gfx::pointsPastArray(65537, 65536, 300, 300));
    CHECK(!gfx::pointsPastArray(65537, 65536, 256, 256));
    // count * 8 at the edge of 32 bits: 23170 * 23170 fits, 23171 * 23170 does not
    CHECK(!gfx::pointsPastArray(23170, 23170, 4, 3));
    CHECK(gfx::pointsPastArray(23171, 23170, 4, 3));
}

TEST_CASE("CGraphStaticFilter kernels on null data: each kernel's own size test") {
    using K = objects::StaticFilter::Kind;
    for (K k : {K::ColorChannel, K::GrayScale, K::Negative, K::Waves}) {
        CHECK(objects::StaticFilter::readsSource(k, 46340, 46340));
        CHECK(!objects::StaticFilter::readsSource(k, 0, 5));
        CHECK(!objects::StaticFilter::readsSource(k, 5, 0));
    }
    // 46341 * 46341 is negative in 32 bits: COLORCHANNEL's 0 < w * h fails, the others still read
    CHECK(!objects::StaticFilter::readsSource(K::ColorChannel, 46341, 46341));
    CHECK(objects::StaticFilter::readsSource(K::GrayScale, 46341, 46341));
    CHECK(objects::StaticFilter::readsSource(K::Negative, 46341, 46341));
    // 65536 * 65536 is 0: GRAYSCALE copies no byte, the loops still run
    CHECK(!objects::StaticFilter::readsSource(K::ColorChannel, 65536, 65536));
    CHECK(!objects::StaticFilter::readsSource(K::GrayScale, 65536, 65536));
    CHECK(objects::StaticFilter::readsSource(K::Negative, 65536, 65536));
}

TEST_CASE("CGraphicsObject::crop 0x100b7fc0: the buffer is a 32 bit count of the rect as given") {
    formats::Bitmap b;
    b.w = 2, b.h = 2;
    b.px = {1, 2, 3, 4};
    CHECK(!strictStops([&] { objects::gfxCrop(b, gfx::Rect{0, 0, 2, 2}); }));
    // -65536 * -65536 is 0 in 32 bits: the four pixels of the raised rect run past it
    CHECK(strictStops([&] { objects::gfxCrop(b, gfx::Rect{0, 0, -65536, -65536}); }));
    // -65536 * -32768 is 2^31: * 2 bytes overflows the new[]
    CHECK(strictStops([&] { objects::gfxCrop(b, gfx::Rect{0, 0, -65536, -32768}); }));
    CHECK(objects::gfxCrop(b, gfx::Rect{0, 0, -65536, -65536}).px == b.px);
}
