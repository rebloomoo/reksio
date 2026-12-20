// not ported sweep, part 7: a LINK of a
// TEXT, CANVAS, PATTERN or VIRTUALGRAPHICSOBJECT onto a static or dynamic filter, WATER and WAVING
// on an ANIMO (its +0x44, the frame its last redraw drew). each case from the listings
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <functional>

#include "engine/engine.h"
#include "engine/resources.h"
#include "gfx/surface.h"
#include "objects/animo.h"
#include "objects/canvasobj.h"
#include "objects/container.h"
#include "objects/filter.h"
#include "objects/misc.h"
#include "objects/pattern.h"
#include "objects/vgo.h"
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

formats::Bitmap bmpOf(int w, int h, std::vector<uint16_t> px, std::vector<uint8_t> alpha = {}) {
    formats::Bitmap b;
    b.w = w;
    b.h = h;
    b.px = std::move(px);
    b.alpha = std::move(alpha);
    return b;
}

// image 0: 2x2 at (0,0), alpha 255
std::shared_ptr<engine::AnnData> oneImageAnn() {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    formats::AnnImage im;
    im.w = 2;
    im.h = 2;
    im.packed.w = 2;
    im.packed.h = 2;
    for (uint16_t v : {10, 20, 30, 40}) {
        im.packed.data.push_back((uint8_t)(v & 0xff));
        im.packed.data.push_back((uint8_t)(v >> 8));
    }
    im.packed.alpha = {255, 255, 255, 255};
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
    explicit Scene(std::vector<std::string> lines) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    template <class T>
    T* get(const std::string& n) {
        return dynamic_cast<T*>(scene.getObject(n));
    }
};

std::vector<std::string> statFilter(const std::string& action, std::vector<std::string> more) {
    std::vector<std::string> l = {"OBJECT=F", "F:TYPE=STATICFILTER", "F:ACTION=" + action};
    l.insert(l.end(), more.begin(), more.end());
    return l;
}

std::vector<std::string> dynFilter(const std::string& action, std::vector<std::string> more) {
    std::vector<std::string> l = {"OBJECT=F", "F:TYPE=FILTER", "F:ACTION=" + action};
    l.insert(l.end(), more.begin(), more.end());
    return l;
}

const std::vector<std::string> kCanvas = {"OBJECT=CV", "CV:TYPE=CANVAS", "CV:WIDTH=2", "CV:HEIGHT=1",
                                          "CV:ALPHA=FALSE", "CV:BACKGROUND=FALSE", "CV:PRIORITY=7"};
const std::vector<std::string> kPattern = {"OBJECT=P", "P:TYPE=PATTERN", "P:WIDTH=4", "P:HEIGHT=2", "P:GRIDX=1",
                                           "P:GRIDY=1", "P:LAYERS=1"};

}  // namespace

TEST_CASE("np7: static LINK of a CANVAS filters its CCanvas buffer (apply 0x1008cf40 other arm), UNLINK puts it back") {
    Scene s(statFilter("COLORCHANNEL", kCanvas));
    auto* cv = s.get<objects::CanvasObject>("CV");
    REQUIRE(cv);
    REQUIRE(cv->img.w == 2);
    cv->img.px = {0xffff, 0x1234};
    s.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
    s.run("F^SETPROPERTY(\"CHANNELS\",\"B\")");
    s.run("F^LINK(\"CV\")");
    // backup one 0x1008d670 kept the buffer, the kernel 0x100b6d60 a new one at +0x44
    CHECK(cv->img.px == std::vector<uint16_t>{0x001f, 0x0014});
    s.run("F^UNLINK(\"CV\")");
    CHECK(cv->img.px == std::vector<uint16_t>{0xffff, 0x1234});
    // CCanvas::Redraw 0x100b0570 clears +0x44 (vt 0x124) before it draws the children, so a filtered
    // buffer is gone at the next redraw
    s.run("F^LINK(\"CV\")");
    CHECK(cv->img.px == std::vector<uint16_t>{0x001f, 0x0014});
    cv->recompose();
    CHECK(cv->img.px == std::vector<uint16_t>{0, 0});
}

TEST_CASE("np7: static NEGATIVE on a CANVAS works in its buffer; restore one deletes that same buffer") {
    // the canvas without ALPHA: NEGATIVE reads +0xb0 through null
    CHECK(strictStops([] {
        objects::strictMode() = false;
        Scene s(statFilter("NEGATIVE", kCanvas));
        objects::strictMode() = true;
        s.run("F^LINK(\"CV\")");
    }));
    std::vector<std::string> al = kCanvas;
    al[4] = "CV:ALPHA=TRUE";
    CHECK(strictStops([&] {
        objects::strictMode() = false;
        Scene s(statFilter("NEGATIVE", al));
        s.get<objects::CanvasObject>("CV")->img.alpha = {255, 255};
        objects::strictMode() = true;
        s.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
        s.run("F^LINK(\"CV\")");
        s.run("F^UNLINK(\"CV\")");
    }));
    Scene s(statFilter("NEGATIVE", al));
    auto* cv = s.get<objects::CanvasObject>("CV");
    cv->img.px = {0x0000, 0xffff};
    cv->img.alpha = {255, 255};
    s.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
    s.run("F^LINK(\"CV\")");
    // the green mask 0x7c0 drops green's low bit
    CHECK(cv->img.px == std::vector<uint16_t>{0xffdf, 0x0000});
    // the guard keeps the buffer that was negated
    s.run("F^UNLINK(\"CV\")");
    CHECK(cv->img.px == std::vector<uint16_t>{0xffdf, 0x0000});
}

TEST_CASE("np7: static LINK of a TEXT: GetDataPtr is null, a kernel reading it crashes, an empty one sets its size") {
    // the CMultilineText6's +0x44 is the CGraphicsObject(window) ctor's 0
    CHECK(strictStops([] {
        // a TEXT without a FONT reads a null font at creation: made with strict off
        objects::strictMode() = false;
        Scene s(statFilter("COLORCHANNEL", {"OBJECT=T", "T:TYPE=TEXT"}));
        objects::strictMode() = true;
        auto* t = s.get<objects::Text>("T");
        t->width = 3;
        t->height = 2;
        s.run("F^LINK(\"T\")");
    }));
    // BLUR reads only the rows and columns SIZE / 2 in from the edges: none of a 2x2 text
    CHECK_FALSE(strictStops([] {
        // a TEXT without a FONT reads a null font at creation: made with strict off
        objects::strictMode() = false;
        Scene s(statFilter("BLUR", {"OBJECT=T", "T:TYPE=TEXT"}));
        objects::strictMode() = true;
        auto* t = s.get<objects::Text>("T");
        t->width = 2;
        t->height = 2;
        s.run("F^LINK(\"T\")");
    }));
    Scene s(statFilter("BLUR", {"OBJECT=T", "T:TYPE=TEXT"}));
    auto* t = s.get<objects::Text>("T");
    t->width = 2;
    t->height = 2;
    s.run("F^LINK(\"T\")");
    // the kernel's new w * h buffer (its border never written) is the text's +0x44 now
    REQUIRE(t->gobjData);
    CHECK(t->gobjData->w == 2);
    CHECK(t->gobjData->px.size() == 4);
    // guarded: the crashing kernel does nothing
    Scene g(statFilter("COLORCHANNEL", {"OBJECT=T", "T:TYPE=TEXT"}));
    auto* gt = g.get<objects::Text>("T");
    gt->width = 3;
    gt->height = 2;
    g.run("F^LINK(\"T\")");
    CHECK_FALSE(gt->gobjData);
}

TEST_CASE("np7: static ROTATE on a TEXT of no size: setSize, then CMultilineText6::Move 0x100c4b40 re-justifies") {
    Scene s(statFilter("ROTATE", {"OBJECT=T", "T:TYPE=TEXT"}));
    auto* t = s.get<objects::Text>("T");
    t->setJustify({10, 20, 30, 40}, objects::JRight, objects::JBottom);
    REQUIRE(t->posX == 30);
    REQUIRE(t->posY == 40);
    auto want = gfx::rotateFilter(bmpOf(0, 0, {}), 0, 0);
    s.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
    s.run("F^LINK(\"T\")");
    CHECK(t->width == want.bmp.w);
    CHECK(t->height == want.bmp.h);
    // the rect moved by the kernel's Move, the lines laid out on the new size
    CHECK(t->rect.x0 == 10 + want.moveX);
    CHECK(t->rect.y0 == 20 + want.moveY);
    CHECK(t->posX == t->rect.x1 - t->width);
    CHECK(t->posY == t->rect.y1 - t->height);
    // restore one: setSize and SetPosition (+0x7c / +0x80) of the backup, the rect stays moved
    s.run("F^UNLINK(\"T\")");
    CHECK(t->width == 0);
    CHECK(t->posX == 30);
    CHECK(t->posY == 40);
}

TEST_CASE("np7: static LINK of a PATTERN reads its null GetDataPtr (CPattern 0x100c63f0: data 0)") {
    // the pattern has no buffer: a kernel that reads a source pixel reads through null
    CHECK(strictStops([] {
        objects::strictMode() = false;
        Scene s(statFilter("COLORCHANNEL", kPattern));
        objects::strictMode() = true;
        s.run("F^SETPROPERTY(\"CHANNELS\",\"R\")");
        s.run("F^LINK(\"P\")");
    }));
    {
        Scene s(statFilter("COLORCHANNEL", kPattern));
        auto* p = s.get<objects::PatternObject>("P");
        REQUIRE(p);
        CHECK(p->gobjData == nullptr);
        s.run("F^SETPROPERTY(\"CHANNELS\",\"R\")");
        s.run("F^LINK(\"P\")");
        CHECK(p->gobjData == nullptr);
    }
    // a buffer a filter put at +0x44 earlier is filtered in place of it
    Scene s(statFilter("COLORCHANNEL", kPattern));
    auto* p = s.get<objects::PatternObject>("P");
    p->gobjData = std::make_shared<formats::Bitmap>();
    p->gobjData->w = 4;
    p->gobjData->h = 2;
    p->gobjData->px.assign(8, 0xffff);
    s.run("F^SETPROPERTY(\"CHANNELS\",\"R\")");
    s.run("F^LINK(\"P\")");
    CHECK(p->gobjData->px == std::vector<uint16_t>(8, 0xf800));
    // SCALE BYCENTER on such a buffer: setSize(2, 2), Move((4 - 2) / 2, 0)
    Scene u(statFilter("SCALE", kPattern));
    auto* q = u.get<objects::PatternObject>("P");
    q->gobjData = std::make_shared<formats::Bitmap>();
    q->gobjData->w = 4;
    q->gobjData->h = 2;
    q->gobjData->px.assign(8, 0);
    q->gobjData->alpha.assign(8, 0xff);
    u.run("F^SETPROPERTY(\"FACTORX\",\"0.5\")");
    u.run("F^SETPROPERTY(\"BYCENTER\",\"TRUE\")");
    u.run("F^LINK(\"P\")");
    CHECK(q->width == 2);
    CHECK(q->height == 2);
    CHECK(q->x == 1);
    CHECK(q->y == 0);
}

TEST_CASE("np7: static LINK of a VIRTUALGRAPHICSOBJECT reads its null GetDataPtr") {
    CHECK(strictStops([] {
        objects::strictMode() = false;
        Scene s(statFilter("GRAYSCALE", {"OBJECT=V", "V:TYPE=VIRTUALGRAPHICSOBJECT"}));
        auto* v = s.get<objects::VirtualGfx>("V");
        v->w = 2;
        v->h = 1;
        objects::strictMode() = true;
        s.run("F^LINK(\"V\")");
    }));
    // a VGO of no size (no source): nothing read, a 0 x 0 buffer set
    Scene s(statFilter("GRAYSCALE", {"OBJECT=V", "V:TYPE=VIRTUALGRAPHICSOBJECT"}));
    auto* v = s.get<objects::VirtualGfx>("V");
    s.run("F^LINK(\"V\")");
    REQUIRE(v->gobjData);
    CHECK(v->gobjData->px.empty());
}

TEST_CASE("np7: dynamic FADEIN on a TEXT sets its +0xf8 opacity through SetOpacity (vt 0x3c)") {
    Scene s(dynFilter("FADEIN", {"OBJECT=T", "T:TYPE=TEXT"}));
    auto* t = s.get<objects::Text>("T");
    s.run("F^SETPROPERTY(\"SPEED\",\"100\")");
    s.run("F^LINK(\"T\")");
    s.run("F^START(\"T\")");
    // the record's vt 0x28: e +8 = START 0, SetOpacity 0
    CHECK(t->opacity == 0);
    s.get<objects::Filter>("F")->filter()->tick();
    CHECK(t->opacity == 100);
}

TEST_CASE("np7: dynamic WATER on an ANIMO: +0x44 is the frame its last redraw drew, null before one") {
    // before the first redraw the environment's memcpy reads GetDataPtr null
    CHECK(strictStops([] {
        objects::strictMode() = false;
        Scene s(dynFilter("WATER", {"OBJECT=AN", "AN:TYPE=ANIMO"}));
        auto* an = s.get<objects::Animo>("AN");
        an->attach(oneImageAnn());
        s.run("AN^SETFRAME(\"A\",0)");
        objects::strictMode() = true;
        s.run("F^LINK(\"AN\")");
    }));
    Scene s(dynFilter("WATER", {"OBJECT=AN", "AN:TYPE=ANIMO"}));
    auto* an = s.get<objects::Animo>("AN");
    an->attach(oneImageAnn());
    s.run("AN^SETFRAME(\"A\",0)");
    REQUIRE(an->imageW() == 2);
    an->redrawState(0, 0);
    s.run("F^SETPROPERTY(\"FACTOR\",\"0\")");
    s.run("F^LINK(\"AN\")");
    REQUIRE(s.get<objects::Filter>("F")->filter()->records()[0]->orig == std::vector<uint16_t>{10, 20, 30, 40});
    // the frame's own buffer is written: FACTOR 0, each pixel its copy's
    s.run("F^START(\"AN\")");
    an->writableImage(0)->px = {1, 2, 3, 4};
    s.get<objects::Filter>("F")->filter()->tick();
    CHECK(an->imageBitmap(0)->px == std::vector<uint16_t>{10, 20, 30, 40});
}

TEST_CASE("np7: dynamic WAVING on an ANIMO: the wave goes to +0x44 only, the frame is drawn unchanged; the put back deletes the frame buffer") {
    Scene s(dynFilter("WAVING", {"OBJECT=AN", "AN:TYPE=ANIMO"}));
    auto* an = s.get<objects::Animo>("AN");
    an->attach(oneImageAnn());
    s.run("AN^SETFRAME(\"A\",0)");
    an->redrawState(0, 0);
    s.run("F^SETPROPERTY(\"AMPLITUDE\",\"2\")");
    s.run("F^LINK(\"AN\")");
    s.run("F^START(\"AN\")");
    auto* f = s.get<objects::Filter>("F")->filter();
    f->tick();
    // displacementFilter's new buffer is the animo's +0x44, the frame keeps its pixels
    REQUIRE(an->data44Own_);
    CHECK(an->gobjData44()->px == std::vector<uint16_t>{0, 40, 30, 0});
    CHECK(an->imageBitmap(0)->px == std::vector<uint16_t>{10, 20, 30, 40});
    // the next redraw puts the frame's buffer back at +0x44
    an->redrawState(0, 0);
    CHECK(an->gobjData44Frame() == 0);
    // count 10: e +0xc set, GetDataPtr (the frame's buffer) deleted
    CHECK(strictStops([&] {
        objects::strictMode() = false;
        objects::strictMode() = true;
        for (int i = 0; i < 10; i++) f->tick();
    }));
}
