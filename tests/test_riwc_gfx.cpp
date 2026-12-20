// riwc's gfx family (RiWC-Patched/BlooMooDLL.dll: CGraphicsObject, CColor, CAnimo, CText6, CSimpleFont6,
// CMC_Mouse, CWindow, CPattern, CLanguageOSVer), driven with the riwc row made the running game. each case
// checks the riwc path against the dll and that the shared (rikn) path still does the other thing
#include <doctest.h>

#include "engine/dllmisc.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/input.h"
#include "engine/scene.h"
#include "engine/timers.h"
#include "formats/image.h"
#include "gfx/kernels.h"
#include "gfx/surface.h"
#include "objects/button.h"
#include "objects/container.h"
#include "objects/image.h"
#include "objects/misc.h"
#include "objects/pattern.h"
#include "script/cnv.h"

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace bloomoo;

namespace {
// the riwc row as the running game for one case, the one before it back after
struct AsRiwc {
    const engine::GameProfile* prev = engine::swapGame(&engine::gameRiwc);
    ~AsRiwc() { engine::swapGame(prev); }
};

// a font that records what the text redraw asks of it
struct RecFont : objects::SimpleFont {
    std::vector<std::string> log;
    int adv = 5;
    int drawLetter(gfx::Surface*, int x, int y, char, char cur) override {
        log.push_back("draw " + std::string(1, cur) + " " + std::to_string(x));
        return adv;
    }
    int getLetterWidth(char, char) const override { return 3; }
    int getRealLetterWidth(char) const override { return 4; }
    void setColor(int c) override {
        log.push_back("color " + std::to_string(c));
        objects::SimpleFont::setColor(c);
    }
    int height() const override { return 10; }
};

struct CountListener : engine::MouseListener {
    int clicks = 0;
    bool onClick(int, int, int) override {
        clicks++;
        return false;
    }
};
}

TEST_CASE("riwc gfx row: the profile's gfx entries are riwc's alone") {
    CHECK(engine::gameRiwc.pixelSizeAlways2);
    CHECK(engine::gameRiwc.colorConvert == engine::colorConvertRiwc);
    CHECK(engine::gameRiwc.textRedraw == engine::textRedrawRiwc);
    CHECK(engine::gameRiwc.frameOffset != nullptr);
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa}) {
        CHECK_FALSE(g->pixelSizeAlways2);
        CHECK(g->colorConvert == nullptr);
        CHECK(g->colorGetInBPP == nullptr);
        CHECK(g->textRedraw == nullptr);
        CHECK(g->fontRedraw == nullptr);
        CHECK_FALSE(g->frameOpacityOnlyWhenUnset);
        CHECK_FALSE(g->animoIsAtAbsolute);
        CHECK_FALSE(g->animoReleaseFalse);
        CHECK_FALSE(g->imageFileTgaBmp);
        CHECK_FALSE(g->textNoNbsp);
        CHECK_FALSE(g->textNoHypertext);
        CHECK_FALSE(g->fontClipThroughRedraw);
        CHECK_FALSE(g->buttonSetNoAlpha);
        CHECK_FALSE(g->mouseNoActiveRect);
        CHECK_FALSE(g->mouseListenerDuplicates);
        CHECK_FALSE(g->noSecondaryDisplay);
        CHECK_FALSE(g->noInitialUpdated);
        CHECK_FALSE(g->patternAddNoNullCheck);
    }
}

TEST_CASE("riwc CGraphicsObject::__get_pixel_size 0x1002a7e0: 2 for every depth") {
    CHECK(formats::pixelSize(24) == 3);
    CHECK(formats::pixelSize(32) == 4);
    CHECK(formats::pixelSize(8) == 1);
    CHECK(gfx::kernels::pixelSize(32) == 4);
    AsRiwc r;
    for (int bpp : {8, 15, 16, 24, 32, 0, -1}) {
        CHECK(formats::pixelSize(bpp) == 2);
        CHECK(gfx::kernels::pixelSize(bpp) == 2);
    }
    // __get_data_size 0x1002a7f0: pixel size * w * h
    CHECK(formats::dataSize(10, 3, 32) == 60);
}

TEST_CASE("riwc CColor::Convert 0x10018190 / GetInBPP 0x10018230: the model id where nothing converts") {
    engine::DllColor rgb;
    rgb.pixel = 0xff8040u << 8;  // bytes +0x11 0x40, +0x12 0x80, +0x13 0xff
    rgb.model = 4;
    engine::DllColor c565;
    c565.pixel = 0x1234;
    c565.model = 7;
    // the shared ones (rikn): the pixel
    CHECK(c565.convert(6) == 0x1234);
    CHECK(rgb.convert(5) == rgb.pixel);
    CHECK(c565.getInBPP(16) == 0x1234);
    CHECK(c565.getInBPP(15) == 0x1234);
    CHECK(rgb.getInBPP(32) == rgb.pixel);
    CHECK(rgb.getInBPP(8) == 8);
    const uint32_t r565 = rgb.getInBPP(16);
    AsRiwc r;
    // the same conversions where there is one
    CHECK(rgb.getInBPP(16) == r565);
    CHECK(rgb.convert(7) == r565);
    CHECK(c565.convert(7) == 0x1234);
    // the rest answer the model asked for
    CHECK(c565.convert(6) == 6);
    CHECK(rgb.convert(5) == 5);
    CHECK(c565.getInBPP(16) == 0x1234);  // Convert(7) of a model 7 colour: the pixel
    CHECK(c565.getInBPP(15) == 6);
    CHECK(c565.getInBPP(24) == 4);
    CHECK(c565.getInBPP(32) == 5);
    CHECK(rgb.getInBPP(24) == rgb.pixel);  // model 4 asked for model 4
    CHECK(rgb.getInBPP(32) == 5);
    CHECK(rgb.getInBPP(8) == 8);
    // operator== goes through Convert: a model 6 colour against a model 7 one compares 7
    engine::DllColor a;
    a.pixel = 7;
    a.model = 7;
    engine::DllColor b;
    b.pixel = 0x5555;
    b.model = 6;
    CHECK(engine::colorEqual(a, b));
}

TEST_CASE("riwc CGraphicsObject::Scale 0x10030520: the alpha rows nh apart") {
    formats::Bitmap b;
    b.w = 2;
    b.h = 2;
    b.px = {1, 2, 3, 4};
    b.alpha = {10, 20, 30, 40};
    gfx::scaleRiwc(b, 2.0, 1.0);
    REQUIRE(b.w == 4);
    REQUIRE(b.h == 2);
    CHECK(b.px == std::vector<uint16_t>{1, 1, 2, 2, 3, 3, 4, 4});
    // row 0 at 0..3, row 1 from 1 * nh = 2: it overwrites row 0's right half, 6 and 7 never written
    CHECK(b.alpha == std::vector<uint8_t>{10, 10, 30, 30, 40, 40, 0, 0});
    // square: the strides agree, the alpha as the pixels
    formats::Bitmap s;
    s.w = 2;
    s.h = 2;
    s.px = {1, 2, 3, 4};
    s.alpha = {10, 20, 30, 40};
    gfx::scaleRiwc(s, 1.0, 1.0);
    CHECK(s.alpha == std::vector<uint8_t>{10, 20, 30, 40});
    // no alpha plane: none made
    formats::Bitmap n;
    n.w = 3;
    n.h = 1;
    n.px = {5, 6, 7};
    gfx::scaleRiwc(n, 0.5, 3.0);
    CHECK(n.w == 1);
    CHECK(n.h == 3);
    CHECK(n.px == std::vector<uint16_t>{5, 5, 5});
    CHECK(n.alpha.empty());
}

TEST_CASE("riwc CText6::Redraw 0x100e1020: colour codes always set, the font colour not restored") {
    auto coll = std::make_shared<objects::FontCollection>();
    auto rec = std::make_unique<RecFont>();
    RecFont* f = rec.get();
    coll->addFont(std::move(rec));
    objects::TextLine t;
    t.font = coll;
    t.posX = 100;
    t.height = 10;
    objects::TextCode c0;
    c0.mode = 6;
    c0.color = 0;
    objects::TextCode c1;
    c1.mode = 2;
    c1.text = "ab";
    t.codes = {c0, c1};
    f->color = 77;
    t.redrawRiwc(nullptr);
    CHECK(f->log == std::vector<std::string>{"color 0", "draw a 100", "draw b 105"});
    // the clipped path: the second letter's box 5..9 cut to 5..7, a clip set for it
    f->log.clear();
    t.clip = {0, 0, 8, 10};
    t.codes = {c1};
    t.redrawRiwc(nullptr);
    CHECK(f->log == std::vector<std::string>{"draw a 100", "draw b 105"});
    CHECK(f->clip.x1 - f->clip.x0 == 0);
    // a letter wholly outside: getLetterWidth + 2
    f->log.clear();
    t.clip = {20, 0, 30, 10};
    t.redrawRiwc(nullptr);
    CHECK(f->log.empty());
}

TEST_CASE("riwc CText6::setText 0x100e0ef0: no word table; CMultilineText6::setText 0x100c51e0: no &NBSP;") {
    {
        objects::TextLine t;
        t.setText("a b");
        CHECK(t.ht != nullptr);
    }
    AsRiwc r;
    objects::TextLine t;
    t.setText("a b");
    CHECK(t.ht == nullptr);
    objects::Text x(nullptr, nullptr);
    x.setText("x&NBSP;y");
    CHECK(x.text == "x&NBSP;y");
}

TEST_CASE("riwc CSimpleFont6: the letter clip through redraw's visible part, written back; no colour kept") {
    objects::SimpleFont f;
    f.bmp.w = 4;
    f.bmp.h = 2;
    f.bmp.px.assign(8, 0xffff);
    gfx::Surface dst;
    dst.resize(3, 3);
    f.x = 1;
    f.y = 0;
    f.clip = {};
    f.redrawRiwc(dst);
    // the visible part 0..2 x 0..2, written into the clip
    CHECK(f.clip.x0 == 0);
    CHECK(f.clip.x1 == 2);
    CHECK(f.clip.y1 == 2);
    CHECK(dst.px[1] == 0xffff);
    CHECK(dst.px[0] == 0);
    // an inverted clip draws nothing
    gfx::Surface d2;
    d2.resize(3, 3);
    f.clip = {3, 0, 1, 2};
    f.redrawRiwc(d2);
    CHECK(d2.px[1] == 0);
    AsRiwc r;
    f.color = 5;
    f.setColor(9);
    CHECK(f.color == 5);
    CHECK(f.bmp.px[0] == 9);
}

TEST_CASE("riwc CWindow::registerMouseListener 0x100eabb0: a second entry; remove takes the first") {
    engine::ManualClock clk;
    {
        engine::Input in(clk);
        CountListener l;
        in.addMouseListener(&l, 5);
        in.addMouseListener(&l, 5);
        in.onButton(4, 0, 0);
        CHECK(l.clicks == 1);
    }
    AsRiwc r;
    engine::Input in(clk);
    CountListener l;
    in.addMouseListener(&l, 5);
    in.addMouseListener(&l, 5);
    in.onButton(4, 0, 0);
    CHECK(l.clicks == 2);
    in.removeMouseListener(&l);
    in.onButton(4, 0, 0);
    CHECK(l.clicks == 3);
    in.removeMouseListener(&l);
    in.onButton(4, 0, 0);
    CHECK(l.clicks == 3);
}

TEST_CASE("riwc CMC_Mouse 0x10081c30: named MOUSE, no active rect, ONMOVE wants the signal switch") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    scene.setEngine(&eng);
    script::CnvElement e;
    e.name = "MYSZ";
    {
        objects::Mouse m(&scene, &e);
        CHECK(m.name() == "MYSZ");
        m.activeRect = {0, 0, 10, 10};
        m.onClick(1, 50, 50);
        CHECK(m.lastButton == 1);
    }
    AsRiwc r;
    objects::Mouse m(&scene, &e);
    CHECK(m.name() == "MOUSE");
    m.activeRect = {0, 0, 10, 10};
    m.onClick(1, 50, 50);
    CHECK(m.lastButton == 0);
}

TEST_CASE("riwc CLanguageOSVer 0x10037570: no 0422; getSubFolder 0x100377f0 up to SLO") {
    CHECK(engine::Application::languageFor("0422", 0) == 8);
    AsRiwc r;
    CHECK(engine::Application::languageFor("0422", 0) == 0);
    CHECK(engine::Application::languageFor("0415", 0) == 1);
    CHECK(engine::Application::languageFor("041B", 0) == 7);
    CHECK(engine::gameRiwc.languageFolderCount == 8);
    CHECK(std::string(engine::gameRiwc.languageFolders[7]) == "SLO");
    CHECK(std::string(engine::gameRiwc.languageFolders[1]) == "POL");
}

namespace {
struct AlphaBox : gfx::Drawable {
    bool isVisible() const override { return true; }
    void setVisible(bool) override {}
    gfx::Rect boundingBox() const override { return {0, 0, 4, 4}; }
    void draw(gfx::Surface&) override {}
    void drawAt(gfx::Surface&, int, int) override {}
    bool hasAlpha() const override { return true; }
    uint8_t alphaAt(int, int) const override { return 0; }
};
}

TEST_CASE("riwc CGraphicsObject::testHit 0x10031890: the alpha test with no skip flag") {
    AlphaBox g;
    engine::HotSpot h;
    h.enabled = true;
    h.gfx = &g;
    h.ignoreAlpha = true;
    CHECK(h.testHit(1, 1));
    AsRiwc r;
    CHECK_FALSE(h.testHit(1, 1));
    h.ignoreAlpha = false;
    CHECK_FALSE(h.testHit(1, 1));
}

TEST_CASE("riwc CGraphicsObject::isNear 0x1002e2d0: a NaN ratio is near") {
    objects::Image img(nullptr, nullptr);
    // no picture: a 0 x 0 box, an empty common part, 0 * 100.0 / 0
    CHECK_FALSE(img.isNear({0, 0, 0, 0}, 50));
    AsRiwc r;
    CHECK(img.isNear({0, 0, 0, 0}, 50));
    CHECK(img.isNear({0, 0, 0, 0}, -5));
}

TEST_CASE("riwc CTarga::Load(CFile*) 0x100e09b0: 24 bit rows of w * 2 bytes, flipped, as 16 bit pixels") {
    AsRiwc r;
    std::string f(18, '\0');
    f[12] = 2;   // w 2
    f[14] = 2;   // h 2
    f[16] = 24;  // depth
    // 2 * w * h = 8 bytes: rows (1, 2) and (3, 4)
    for (uint16_t v : {1, 2, 3, 4}) f += std::string{(char)(v & 0xff), (char)(v >> 8)};
    formats::Bitmap b;
    formats::targaLoadRiwc(f, b);
    CHECK(b.w == 2);
    CHECK(b.h == 2);
    CHECK(b.px == std::vector<uint16_t>{3, 4, 1, 2});
    // a short file: the rest 0, then flipped
    formats::targaLoadRiwc(f.substr(0, 20), b);
    CHECK(b.px == std::vector<uint16_t>{0, 0, 1, 0});
    // 16 bit: the size, no pixels
    f[16] = 16;
    formats::targaLoadRiwc(f, b);
    CHECK(b.w == 2);
    CHECK(b.px.empty());
    // an id field: nothing
    f[0] = 1;
    formats::targaLoadRiwc(f, b);
    CHECK(b.w == 0);
}

TEST_CASE("riwc save handlers 0x1005c500 / 0x1005eb00: doubles into Scale, a NaN counts as 1.0") {
    formats::Bitmap b;
    b.w = 2;
    b.h = 1;
    b.px = {1, 2};
    engine::gameRiwc.observerSaveScaleDbl(b, 1.0, std::nan(""));
    CHECK(b.w == 2);
    engine::gameRiwc.observerSaveScaleDbl(b, 1.5, 1.0);
    CHECK(b.w == 3);
    // the canvas save deletes its own CCanvas without a crop
    CHECK(engine::gameRiwc.canvasSaveScaleDbl(b, 1.0, 1.0, false));
    CHECK_FALSE(engine::gameRiwc.canvasSaveScaleDbl(b, 1.0, 1.0, true));
}

TEST_CASE("riwc CAnimationManager GetTickCount: the 15.625 ms step") {
    auto t = engine::gameRiwc.animTick;
    REQUIRE(t != nullptr);
    CHECK(t(0) == 0);
    CHECK(t(15) == 0);
    CHECK(t(16) == 15);
    CHECK(t(31) == 15);
    CHECK(t(32) == 31);
    CHECK(t(1000) == 1000);
    CHECK(engine::gameRikn.animTick == nullptr);
}
