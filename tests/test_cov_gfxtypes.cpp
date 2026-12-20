// CANVAS, VIRTUALGRAPHICSOBJECT, GRBUFFER, PATTERN, SCROLL against their CMC_*_Runner in the dll
#include <doctest.h>

#include "engine/engine.h"
#include "engine/paths.h"
#include "engine/resources.h"
#include "formats/image.h"
#include "objects/behaviour.h"
#include "objects/canvasobj.h"
#include "objects/canvasobserver.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/gobjstate.h"
#include "objects/grbuffer.h"
#include "objects/image.h"
#include "objects/pattern.h"
#include "objects/scroll.h"
#include "objects/variable.h"
#include "objects/vgo.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <filesystem>

using namespace bloomoo;
using objects::Container;

namespace {

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::Variable* log;
    std::vector<std::shared_ptr<engine::ImgData>> keep;
    Env() {
        scene.setEngine(&eng);
        scene.dir = "T";
        ctx.cont = &scene;
        auto lv = std::make_unique<objects::Variable>(&scene, "LOG", script::VType::Str);
        log = static_cast<objects::Variable*>(scene.adopt(std::move(lv)));
    }
    // an IMG file in the resource cache: w x h at x, y, colours from `px` (or all c), alpha
    void img(const std::string& file, int w, int h, int x, int y, uint16_t c, std::vector<uint8_t> alpha = {},
             std::vector<uint16_t> px = {}) {
        auto d = std::make_shared<engine::ImgData>();
        d->x = x;
        d->y = y;
        d->bmp = std::make_shared<formats::Bitmap>();
        d->bmp->w = w;
        d->bmp->h = h;
        d->bmp->px = px.empty() ? std::vector<uint16_t>((size_t)w * h, c) : px;
        d->bmp->alpha = alpha;
        engine::Resources::Prepared p;
        std::string key = platform::Vfs::normalize(engine::resolveFile(file, "T"));
        // as read now: a file an earlier case saved under this name (CANVASOBSERVER^SAVE) would make it stale
        d->gen = platform::vfs().generation(key);
        p.imgs.push_back({key, d});
        eng.resources().adopt(p);
        keep.push_back(d);
    }
    void load(const std::vector<std::string>& lines) {
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    int i(const std::string& s) { return run(s).i; }
    bool b(const std::string& s) { return run(s).b; }
    std::string str(const std::string& s) { return run(s).s; }
    std::string logged() const { return log->value().s; }
    template <class T>
    T* get(const std::string& n) {
        return dynamic_cast<T*>(scene.getObject(n));
    }
    std::vector<script::Value>& arr(const std::string& n) { return get<objects::Array>(n)->items; }
};

std::string logOn(const char* t) { return std::string("{LOG^SET([LOG+\"") + t + "\"]);}"; }

std::vector<std::string> canvasDef(bool alpha, bool bkg, int w = 4, int h = 3) {
    return {"OBJECT=CV", "CV:TYPE=CANVAS", "CV:WIDTH=" + std::to_string(w), "CV:HEIGHT=" + std::to_string(h),
            std::string("CV:ALPHA=") + (alpha ? "TRUE" : "FALSE"), std::string("CV:BACKGROUND=") + (bkg ? "TRUE" : "FALSE"),
            "CV:PRIORITY=7"};
}

std::vector<std::string> plus(std::vector<std::string> a, const std::vector<std::string>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

std::vector<std::string> imageDef(const std::string& n, const std::string& file, bool visible = true) {
    return {"OBJECT=" + n, n + ":TYPE=IMAGE", n + ":FILENAME=" + file, n + std::string(":VISIBLE=") + (visible ? "TRUE" : "FALSE")};
}

}  // namespace

// ---- creation -----------------------------------------------------------------------------

TEST_CASE("gfx types: TYPE strings, type ids and creation phases from CMC_ObjectsContainer::resolve") {
    // resolve 0x100239c0 (CANVAS 0x7e4, PATTERN 0x7e5, SCROLL 0x7e6), resolveObjects 0x10004e21
    // (VIRTUALGRAPHICSOBJECT 0xbbd, GRBUFFER 0x7ea) with the graphics
    CHECK(engine::Engine::phaseOf("CANVAS") == 5);
    CHECK(engine::Engine::phaseOf("PATTERN") == 5);
    CHECK(engine::Engine::phaseOf("SCROLL") == 5);
    CHECK(engine::Engine::phaseOf("VIRTUALGRAPHICSOBJECT") == 4);
    CHECK(engine::Engine::phaseOf("GRBUFFER") == 4);
    Env e;
    e.load({"OBJECT=CV", "CV:TYPE=CANVAS", "OBJECT=P", "P:TYPE=PATTERN", "OBJECT=SC", "SC:TYPE=SCROLL", "OBJECT=V",
            "V:TYPE=VIRTUALGRAPHICSOBJECT", "OBJECT=G", "G:TYPE=GRBUFFER"});
    CHECK(e.scene.getObject("CV")->type() == 2020);
    CHECK(e.scene.getObject("P")->type() == 2021);
    CHECK(e.scene.getObject("SC")->type() == 2022);
    CHECK(e.scene.getObject("V")->type() == 3005);
    CHECK(e.scene.getObject("G")->type() == 2026);
}

TEST_CASE("getGraphicsObject / getGraphicsObjectName: CANVAS, PATTERN, VIRTUALGRAPHICSOBJECT answer by name") {
    // CMC_ObjectsContainer::getGraphicsObject 0x10001785 / getGraphicsObjectName 0x10003850,
    // types 0x7e4 / 0x7e5 (+0x4c) and 0xbbd (+0x54)
    Env e;
    e.load(plus(canvasDef(false, false), {"OBJECT=P", "P:TYPE=PATTERN", "OBJECT=V", "V:TYPE=VIRTUALGRAPHICSOBJECT"}));
    for (const char* n : {"CV", "P", "V"}) {
        gfx::Drawable* d = objects::graphicsObject(&e.scene, n);
        REQUIRE(d);
        CHECK(objects::graphicsObjectName(&e.scene, d, false) == n);
    }
}

// ---- CANVAS ---------------------------------------------------------------------------------

TEST_CASE("CANVAS properties: WIDTH, HEIGHT, ALPHA, BACKGROUND, PRIORITY; always on the screen") {
    // CMC_Canvas 0x1000602d -> create 0x100031a7 -> CCanvas 0x10004331
    Env e;
    e.load(canvasDef(true, true));
    auto* cv = e.get<objects::CanvasObject>("CV");
    REQUIRE(cv);
    CHECK(cv->img.w == 4);
    CHECK(cv->img.h == 3);
    CHECK(cv->img.hasAlpha());
    REQUIRE(cv->bkg);
    CHECK(cv->bkg->hasAlpha());
    REQUIRE(cv->children.size() == 1);
    CHECK(cv->children[0].d == nullptr);
    CHECK(cv->children[0].priority == -1);
    CHECK(e.eng.canvas().priority(cv) == 7);
    CHECK(cv->visible);
    CHECK(cv->x == 0);
    Env n;
    n.load({"OBJECT=CV", "CV:TYPE=CANVAS", "CV:WIDTH=2", "CV:HEIGHT=2"});
    auto* c2 = n.get<objects::CanvasObject>("CV");
    CHECK(!c2->img.hasAlpha());
    CHECK(!c2->bkg);
    CHECK(c2->children.empty());
    CHECK(n.eng.canvas().priority(c2) == 0);
}

TEST_CASE("CANVAS signals: the getBehavioursList set, ONINIT fires") {
    // getBehavioursList 0x10001a64
    Env e;
    e.load(plus(canvasDef(false, false), {std::string("CV:ONINIT=") + logOn("i")}));
    auto* cv = e.get<objects::CanvasObject>("CV");
    CHECK(cv->signalNames() ==
          std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL", "ONFOCUSON", "ONFOCUSOFF", "ONCLICK", "ONRELEASE"});
    CHECK(e.logged() == "i");
    CHECK(!cv->listening);
}

TEST_CASE("CANVAS ADD: sorted after equal priorities, each object once, IMAGE / TEXT remembered") {
    // add 0x10005e8e -> CMC_Canvas::add 0x10049800 -> CCanvas::add 0x1000641a
    Env e;
    e.img("A.IMG", 2, 2, 0, 0, 1);
    e.img("B.IMG", 2, 2, 0, 0, 1);
    e.load(plus(plus(plus(canvasDef(false, true), imageDef("IM1", "A.IMG")), imageDef("IM2", "B.IMG")),
                {"OBJECT=CV2", "CV2:TYPE=CANVAS", "CV2:WIDTH=1", "CV2:HEIGHT=1"}));
    auto* cv = e.get<objects::CanvasObject>("CV");
    e.run("CV^ADD(\"IM1\",5)");
    e.run("CV^ADD(\"IM2\",2)");
    e.run("CV^ADD(\"IM1\",1)");
    e.run("CV^ADD(\"CV2\")");
    e.run("CV^ADD(\"NOPE\")");
    REQUIRE(cv->children.size() == 4);
    CHECK(cv->children[0].d == nullptr);
    CHECK(cv->children[1].name == "CV2");
    CHECK(cv->children[1].priority == 0);
    CHECK(cv->children[2].name == "IM2");
    CHECK(cv->children[3].name == "IM1");
    CHECK(cv->children[3].priority == 5);
    // the remembered list takes repeats, a CANVAS is not kept
    CHECK(cv->stored == std::vector<std::string>{"IM1", "IM2", "IM1"});
}

TEST_CASE("CANVAS REMOVE: off the canvas, still remembered") {
    // remove 0x100067ee -> CCanvas::remove 0x10004aed
    Env e;
    e.img("A.IMG", 2, 2, 0, 0, 1);
    e.load(plus(canvasDef(false, true), imageDef("IM1", "A.IMG")));
    auto* cv = e.get<objects::CanvasObject>("CV");
    e.run("CV^ADD(\"IM1\")");
    e.run("CV^REMOVE(\"IM1\")");
    REQUIRE(cv->children.size() == 1);
    CHECK(cv->children[0].d == nullptr);
    CHECK(cv->stored == std::vector<std::string>{"IM1"});
}

TEST_CASE("CANVAS SHOW / HIDE: Visible on the CCanvas") {
    // run 0x10005240 cases 3 / 4 (Visible, vtable 0x7c)
    Env e;
    e.load(canvasDef(false, false));
    auto* cv = e.get<objects::CanvasObject>("CV");
    e.run("CV^HIDE()");
    CHECK(!cv->visible);
    CHECK(!cv->isVisible());
    e.run("CV^SHOW()");
    CHECK(cv->visible);
}

TEST_CASE("CANVAS SETPRIORITY: CRefreshScreen::SetPriority") {
    // setPriority 0x100042a0
    Env e;
    e.load(canvasDef(false, false));
    e.run("CV^SETPRIORITY(9)");
    CHECK(e.eng.canvas().priority(e.get<objects::CanvasObject>("CV")) == 9);
}

TEST_CASE("CANVAS SETPOSITION: the CCanvas position") {
    // setPosition 0x10003030
    Env e;
    e.load(canvasDef(false, false));
    e.run("CV^SETPOSITION(12,-3)");
    auto* cv = e.get<objects::CanvasObject>("CV");
    CHECK(cv->x == 12);
    CHECK(cv->y == -3);
    CHECK(cv->boundingBox().x0 == 12);
}

TEST_CASE("CANVAS MOVE: Move(int, int)") {
    // move 0x10003495
    Env e;
    e.load(canvasDef(false, false));
    e.run("CV^SETPOSITION(1,2)");
    e.run("CV^MOVE(3,-5)");
    CHECK(e.i("CV^GETPOSITIONX()") == 4);
    CHECK(e.i("CV^GETPOSITIONY()") == -3);
}

TEST_CASE("CANVAS GETPOSITIONX: getPosition().x") {
    // getPositionX 0x10002478
    Env e;
    e.load(canvasDef(false, false));
    CHECK(e.i("CV^GETPOSITIONX()") == 0);
    e.run("CV^SETPOSITION(7,8)");
    CHECK(e.i("CV^GETPOSITIONX()") == 7);
}

TEST_CASE("CANVAS GETPOSITIONY: getPosition().y") {
    // getPositionY 0x10006ab9
    Env e;
    e.load(canvasDef(false, false));
    e.run("CV^SETPOSITION(7,8)");
    CHECK(e.i("CV^GETPOSITIONY()") == 8);
}

TEST_CASE("CANVAS GETWIDTH / GETHEIGHT: Size of the CCanvas") {
    // getWidth 0x10002e50, getHeight 0x10003db9
    Env e;
    e.load(canvasDef(false, false, 6, 5));
    CHECK(e.i("CV^GETWIDTH()") == 6);
    CHECK(e.i("CV^GETHEIGHT()") == 5);
}

TEST_CASE("CANVAS CLEAR: every child off, the background layer kept but cleared") {
    // clear 0x10003b43: removeAll 0x1000146f, clear(true) 0x100038a5
    Env e;
    e.img("A.IMG", 2, 2, 0, 0, 1);
    e.load(plus(canvasDef(true, true), imageDef("IM1", "A.IMG")));
    auto* cv = e.get<objects::CanvasObject>("CV");
    e.run("CV^ADD(\"IM1\")");
    cv->bkg->px[0] = 5;
    cv->bkg->alpha[0] = 9;
    e.run("CV^CLEAR()");
    REQUIRE(cv->children.size() == 1);
    CHECK(cv->children[0].d == nullptr);
    CHECK(cv->bkg->px[0] == 0);
    CHECK(cv->bkg->alpha[0] == 0);
}

TEST_CASE("CANVAS CAPTURE: children flattened into the layer and taken off; TRUE deletes the IMAGE objects") {
    // capture 0x10003035 -> CMC_Canvas::capture 0x100498f0 -> CCanvas::capture 0x100b0890
    Env e;
    e.img("A.IMG", 2, 2, 1, 1, 0x1234);
    e.load(plus(canvasDef(false, true), imageDef("IM1", "A.IMG")));
    auto* cv = e.get<objects::CanvasObject>("CV");
    e.run("CV^SETPOSITION(30,30)");
    e.run("CV^SETOPACITY(100)");
    e.run("CV^ADD(\"IM1\")");
    e.run("CV^CAPTURE(FALSE)");
    CHECK(cv->bkg->px[1 * 4 + 1] == 0x1234);
    CHECK(cv->bkg->px[0] == 0);
    CHECK(cv->children.size() == 1);
    CHECK(cv->stored.empty());
    CHECK(e.scene.getObject("IM1"));
    // position and opacity come back
    CHECK(cv->x == 30);
    CHECK(cv->opacity == 100);
    e.run("CV^ADD(\"IM1\")");
    e.run("CV^CAPTURE()");
    CHECK(!e.scene.getObject("IM1"));
    e.eng.graveyard.clear();
    // no layer: the dll's final blit has no destination; here nothing happens
    Env n;
    n.load(canvasDef(false, false));
    n.run("CV^CAPTURE(FALSE)");
}

TEST_CASE("CANVAS SETOPACITY: SetOpacity, used by the blit to the screen") {
    // setOpacity 0x1000498a
    Env e;
    e.load(canvasDef(false, false));
    e.run("CV^SETOPACITY(128)");
    CHECK(e.get<objects::CanvasObject>("CV")->opacity == 128);
}

TEST_CASE("CANVAS SETASBUTTON: +0x56 button, +0x57 cursor defaulting to TRUE") {
    // setAsButton 0x10004a6b -> CMC_Canvas::setAsButton 0x10002c2a; both TRUE after create
    Env e;
    e.load(canvasDef(false, false));
    auto* cv = e.get<objects::CanvasObject>("CV");
    CHECK(cv->asButton);
    CHECK(cv->cursor);
    e.run("CV^SETASBUTTON(FALSE)");
    CHECK(!cv->asButton);
    CHECK(cv->cursor);
    e.run("CV^SETASBUTTON(TRUE,FALSE)");
    CHECK(cv->asButton);
    CHECK(!cv->cursor);
}

TEST_CASE("CANVAS mouse: ONCLICK^button before ONCLICK, focus on the bounding box, release needs ONFOCUSOFF") {
    // onClick 0x10004714, onMouseMove 0x10003c5b, onRelease 0x100055ec (tests +0x34[4]),
    // verifyBehaviour 0x10004719 registers the listener
    Env e;
    e.load(plus(canvasDef(false, false), {std::string("CV:ONCLICK^LEFT=") + logOn("l"),
                                          std::string("CV:ONCLICK=") + logOn("c"),
                                          std::string("CV:ONFOCUSON=") + logOn("n"),
                                          std::string("CV:ONFOCUSOFF=") + logOn("f"),
                                          std::string("CV:ONRELEASE=") + logOn("r")}));
    auto* cv = e.get<objects::CanvasObject>("CV");
    CHECK(cv->listening);
    CHECK(cv->onClick(0, 1, 1));
    CHECK(cv->onClick(2, 1, 1));
    CHECK(!cv->onClick(0, 9, 9));
    CHECK(e.logged() == "lc");
    e.run("LOG^SET(\"\")");
    cv->onMouseMove(1, 1);
    cv->onMouseMove(2, 2);
    cv->onMouseMove(50, 50);
    CHECK(e.logged() == "nf");
    e.run("LOG^SET(\"\")");
    CHECK(!cv->onRelease(0, 1, 1));
    CHECK(e.logged() == "r");
    e.run("LOG^SET(\"\")");
    e.run("CV^HIDE()");
    CHECK(!cv->onClick(0, 1, 1));
    e.run("CV^SHOW()");
    e.run("CV^SETASBUTTON(FALSE)");
    CHECK(!cv->onClick(0, 1, 1));
    CHECK(e.logged() == "");
    // ONRELEASE alone: the release test looks at the ONFOCUSOFF flag
    {
        // the cursor flag +0x57: BeginActiveCursor after ONFOCUSON, EndActiveCursor after
        // ONFOCUSOFF and after the click (0x10049a34 / 0x10049a6f / 0x10049bde)
        Env c;
        c.load(plus(canvasDef(false, false), {std::string("CV:ONCLICK=") + logOn("c"),
                                              std::string("CV:ONFOCUSON=") + logOn("n"),
                                              std::string("CV:ONFOCUSOFF=") + logOn("f")}));
        auto* cc = c.get<objects::CanvasObject>("CV");
        auto& in = c.eng.input();
        CHECK(in.cursorShape == engine::CursorMain);
        cc->onMouseMove(1, 1);
        CHECK(in.cursorShape == engine::CursorActive);
        cc->onClick(0, 1, 1);
        CHECK(in.cursorShape == engine::CursorMain);
        cc->onMouseMove(50, 50);
        in.cursorShape = engine::CursorWait;
        cc->onMouseMove(2, 2);
        CHECK(in.cursorShape == engine::CursorActive);
        cc->onMouseMove(50, 50);
        CHECK(in.cursorShape == engine::CursorMain);
        // SETASBUTTON(TRUE,FALSE): no cursor change at all
        c.run("CV^SETASBUTTON(TRUE,FALSE)");
        in.cursorShape = engine::CursorWait;
        cc->onMouseMove(1, 1);
        cc->onClick(0, 1, 1);
        cc->onMouseMove(50, 50);
        CHECK(in.cursorShape == engine::CursorWait);
        CHECK(c.logged() == "ncfnfncf");
    }
    Env r;
    r.load(plus(canvasDef(false, false), {std::string("CV:ONRELEASE=") + logOn("r")}));
    r.get<objects::CanvasObject>("CV")->onRelease(0, 1, 1);
    CHECK(r.logged() == "");
}

TEST_CASE("CANVAS ERASE: the object's alpha taken off the canvas and layer alpha, from its own corner") {
    // erase 0x1000324c -> CCanvas::erase 0x100b0950
    Env e;
    e.img("M.IMG", 2, 2, 0, 0, 0, {10, 20, 30, 40});
    e.load(plus(canvasDef(true, true), imageDef("M", "M.IMG")));
    auto* cv = e.get<objects::CanvasObject>("CV");
    std::fill(cv->bkg->alpha.begin(), cv->bkg->alpha.end(), 200);
    e.run("CV^ERASE(\"M\",1,1)");
    CHECK(cv->bkg->alpha[1 * 4 + 1] == 190);
    CHECK(cv->bkg->alpha[1 * 4 + 2] == 180);
    CHECK(cv->bkg->alpha[2 * 4 + 1] == 170);
    CHECK(cv->bkg->alpha[2 * 4 + 2] == 160);
    CHECK(cv->bkg->alpha[0] == 200);
    // clipped on the left: the object is still read from its first column
    std::fill(cv->bkg->alpha.begin(), cv->bkg->alpha.end(), 200);
    e.run("CV^ERASE(\"M\",-1,0)");
    CHECK(cv->bkg->alpha[0] == 190);
    CHECK(cv->bkg->alpha[4] == 170);
    CHECK(cv->bkg->alpha[1] == 200);
    // saturates at zero
    e.run("CV^ERASE(\"M\",0,0)");
    e.run("CV^ERASE(\"M\",0,0)");
    e.run("CV^ERASE(\"M\",0,0)");
    e.run("CV^ERASE(\"M\",0,0)");
    e.run("CV^ERASE(\"M\",0,0)");
    e.run("CV^ERASE(\"M\",0,0)");
    CHECK(cv->bkg->alpha[1] == 80);
    CHECK(cv->bkg->alpha[4 + 1] == 0);
    // no alpha anywhere: a null read in the dll, nothing here
    Env n;
    n.img("M.IMG", 2, 2, 0, 0, 0, {10, 20, 30, 40});
    n.load(plus(canvasDef(false, true), imageDef("M", "M.IMG")));
    n.run("CV^ERASE(\"M\",0,0)");
}

TEST_CASE("CANVAS DRAW: the object redrawn into the layer at x, y, hidden or not, then put back") {
    // draw 0x100067c6 -> CCanvas::draw 0x100b0be0
    Env e;
    e.img("A.IMG", 2, 2, 0, 0, 0x0f0f);
    e.load(plus(canvasDef(false, true), imageDef("IM1", "A.IMG", false)));
    auto* cv = e.get<objects::CanvasObject>("CV");
    e.run("CV^DRAW(\"IM1\",2,1)");
    CHECK(cv->bkg->px[1 * 4 + 2] == 0x0f0f);
    CHECK(cv->bkg->px[2 * 4 + 3] == 0x0f0f);
    CHECK(cv->bkg->px[0] == 0);
    auto* im = e.get<objects::Image>("IM1");
    CHECK(im->x == 0);
    CHECK(im->y == 0);
    // an alpha layer takes the copyToCanvas path: the drawn pixels become opaque
    Env a;
    a.img("A.IMG", 1, 1, 0, 0, 0x0f0f);
    a.load(plus(canvasDef(true, true), imageDef("IM1", "A.IMG")));
    a.run("CV^DRAW(\"IM1\",3,2)");
    auto* ca = a.get<objects::CanvasObject>("CV");
    CHECK(ca->bkg->alpha[2 * 4 + 3] == 0xff);
    CHECK(ca->bkg->alpha[0] == 0);
}

TEST_CASE("CANVAS SAVE: the buffer as an uncompressed PIK file at the canvas position; crop and scale") {
    // save 0x10002329 -> CGraphicsObject::Save 0x10003350 / 0x100070cc, Copy 0x100042fa,
    // crop 0x10003a03
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_cvsave";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("t");  // the game's folder the saves go into
    Env e;
    e.img("A.IMG", 2, 2, 1, 1, 0x1234, {255, 128, 64, 0});
    e.load(plus(canvasDef(true, false), imageDef("IM1", "A.IMG")));
    auto* cv = e.get<objects::CanvasObject>("CV");
    e.run("CV^ADD(\"IM1\")");
    e.run("CV^SETPOSITION(30,40)");
    cv->recompose();
    e.run("CV^SAVE(\"OUT.IMG\")");
    auto data = platform::vfs().read(engine::resolveFile("OUT.IMG", "T"));
    REQUIRE(data);
    REQUIRE(data->size() == 40 + 4 * 3 * 2 + 4 * 3);
    CHECK(data->compare(0, 3, "PIK") == 0);
    auto f = formats::loadImg(*data);
    REQUIRE(f);
    CHECK(f->packed.w == 4);
    CHECK(f->packed.h == 3);
    CHECK(f->x == 30);
    CHECK(f->y == 40);
    CHECK(f->packed.compression == 0);
    CHECK(f->bmp.px == cv->img.px);
    CHECK(f->bmp.alpha == cv->img.alpha);
    CHECK(f->bmp.px[1 * 4 + 1] == 0x1234);
    CHECK(f->bmp.alpha[1 * 4 + 2] == 128);
    // loaded back as an IMAGE
    e.load(imageDef("BACK", "OUT.IMG"));
    auto* back = e.get<objects::Image>("BACK");
    REQUIRE(back->bitmap());
    CHECK(back->x == 30);
    CHECK(back->bitmap()->px == cv->img.px);
    // a rect crops a copy; x1 / y1 below the size are raised to it
    e.run("CV^SAVE(\"CROP.IMG\",1,1,1,1,4,3)");
    auto c = formats::loadImg(*platform::vfs().read(engine::resolveFile("CROP.IMG", "T")));
    REQUIRE(c);
    CHECK(c->packed.w == 3);
    CHECK(c->packed.h == 2);
    CHECK(c->bmp.px[0] == 0x1234);
    CHECK(c->x == 30);
    // scale arguments without a rect land on the canvas itself
    e.run("CV^SAVE(\"S.IMG\",2,0.5)");
    CHECK(cv->scaleX == 2.0f);
    CHECK(cv->scaleY == 0.5f);
    platform::vfs().setSaveDir("");
    std::filesystem::remove_all(dir);
}

TEST_CASE("CANVAS GETNUMVISIBLEPIXELS: non-zero bytes of the layer's alpha") {
    // getNumVisiblePixels 0x10006a96
    Env e;
    e.load(canvasDef(true, true));
    auto* cv = e.get<objects::CanvasObject>("CV");
    CHECK(e.i("CV^GETNUMVISIBLEPIXELS()") == 0);
    cv->bkg->alpha[0] = 1;
    cv->bkg->alpha[5] = 200;
    cv->bkg->alpha[11] = 255;
    CHECK(e.i("CV^GETNUMVISIBLEPIXELS()") == 3);
    // without an alpha layer the dll reads through null; 0 here
    Env n;
    n.load(canvasDef(false, true));
    CHECK(n.i("CV^GETNUMVISIBLEPIXELS()") == 0);
}

TEST_CASE("CANVAS RECREATE: a fresh CCanvas, the remembered objects back at the new priority unless told not to") {
    // recreate 0x100076df -> create 0x100031a7
    Env e;
    e.img("A.IMG", 2, 2, 0, 0, 1);
    e.load(plus(canvasDef(true, false), imageDef("IM1", "A.IMG")));
    auto* cv = e.get<objects::CanvasObject>("CV");
    e.run("CV^ADD(\"IM1\")");
    e.run("CV^SETPOSITION(5,5)");
    e.run("CV^RECREATE(6,5,FALSE,TRUE,3,FALSE)");
    CHECK(cv->img.w == 6);
    CHECK(cv->img.h == 5);
    CHECK(!cv->img.hasAlpha());
    REQUIRE(cv->bkg);
    REQUIRE(cv->children.size() == 2);
    CHECK(cv->children[1].name == "IM1");
    CHECK(cv->children[1].priority == 3);
    CHECK(e.eng.canvas().priority(cv) == 3);
    CHECK(cv->x == 0);
    e.run("CV^RECREATE(2,2,FALSE,FALSE,0,TRUE)");
    CHECK(cv->children.empty());
    CHECK(cv->stored == std::vector<std::string>{"IM1"});
}

TEST_CASE("CANVAS drawing: cleared, children in their own coordinates, then the buffer at the canvas position") {
    // CCanvas::Redraw 0x10007b7b (clear(false), children, CGraphicsObject::Redraw)
    Env e;
    e.img("A.IMG", 2, 2, 1, 1, 0x1111);
    e.img("H.IMG", 1, 1, 0, 0, 0x2222, {128});
    e.load(plus(plus(canvasDef(false, false), imageDef("IM1", "A.IMG")), imageDef("H", "H.IMG")));
    e.run("CV^ADD(\"IM1\")");
    e.run("CV^SETPOSITION(10,10)");
    gfx::Surface s;
    s.resize(40, 40);
    s.fill(0x7777);
    e.eng.canvas().render(s);
    CHECK(s.px[11 * 40 + 11] == 0x1111);
    CHECK(s.px[10 * 40 + 10] == 0);
    CHECK(s.px[0] == 0x7777);
    // hidden children are skipped
    e.run("IM1^HIDE()");
    e.eng.canvas().render(s);
    CHECK(s.px[11 * 40 + 11] == 0);
    // into an alpha canvas: copyToCanvas, the first partial pixel copied with its alpha
    Env a;
    a.img("H.IMG", 1, 1, 0, 0, 0x2222, {128});
    a.load(plus(canvasDef(true, false), imageDef("H", "H.IMG")));
    a.run("CV^ADD(\"H\")");
    auto* ca = a.get<objects::CanvasObject>("CV");
    ca->recompose();
    CHECK(ca->img.px[0] == 0x2222);
    CHECK(ca->img.alpha[0] == 128);
}

// ---- VIRTUALGRAPHICSOBJECT ------------------------------------------------------------------

namespace {
std::vector<std::string> vgoDef() {
    return {"OBJECT=V", "V:TYPE=VIRTUALGRAPHICSOBJECT", "V:TOCANVAS=TRUE", "V:VISIBLE=TRUE", "V:PRIORITY=4"};
}
}

TEST_CASE("VIRTUALGRAPHICSOBJECT properties: TOCANVAS, VISIBLE, PRIORITY, MONITORCOLLISION, ASBUTTON; SOURCE and MASK only kept") {
    // CMC_VirtualGraphicsObject 0x100041ba
    Env e;
    e.img("A.IMG", 3, 2, 0, 0, 1);
    e.load(plus(imageDef("IM1", "A.IMG"),
                {"OBJECT=V", "V:TYPE=VIRTUALGRAPHICSOBJECT", "V:TOCANVAS=TRUE", "V:VISIBLE=FALSE", "V:PRIORITY=4",
                 "V:SOURCE=IM1", "V:MASK=IM1", "V:ASBUTTON=TRUE", "V:MONITORCOLLISION=TRUE"}));
    auto* v = e.get<objects::VirtualGfx>("V");
    REQUIRE(v);
    CHECK(e.eng.canvas().priority(v) == 4);
    CHECK(!v->visible);
    CHECK(v->sourceProp == "IM1");
    CHECK(v->maskProp == "IM1");
    CHECK(v->source == nullptr);
    CHECK(v->w == 0);
    CHECK(v->asButton);
    CHECK(v->cursor);
    // CMC_Scene::monitorCollisions 0x100036e8: monitored, +0x140 takes MONITORCOLLISIONALPHA
    CHECK(!v->collisions);
    REQUIRE(e.eng.collisions().find(v));
    CHECK(e.eng.collisions().find(v)->active);
    Env n;
    n.load({"OBJECT=V", "V:TYPE=VIRTUALGRAPHICSOBJECT"});
    CHECK(n.eng.canvas().priority(n.get<objects::VirtualGfx>("V")) == -1);
}

TEST_CASE("VIRTUALGRAPHICSOBJECT signals: ONINIT, ONDONE, ONSIGNAL; the mouse and collision handlers are empty") {
    // getBehavioursList 0x100075b8; onClick 0x10005d4e / onCollision 0x1000150f do nothing
    Env e;
    e.load(plus(vgoDef(), {std::string("V:ONINIT=") + logOn("i")}));
    CHECK(e.get<objects::VirtualGfx>("V")->signalNames() == std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL"});
    CHECK(e.logged() == "i");
}

TEST_CASE("VIRTUALGRAPHICSOBJECT SHOW / HIDE / ISVISIBLE: +0x154") {
    // show 0x10003913, run case 2, isVisible 0x100056c3
    Env e;
    e.load(vgoDef());
    e.run("V^HIDE()");
    CHECK(!e.b("V^ISVISIBLE()"));
    e.run("V^SHOW()");
    CHECK(e.b("V^ISVISIBLE()"));
}

TEST_CASE("VIRTUALGRAPHICSOBJECT SETPOSITION / GETPOSITIONX / GETPOSITIONY") {
    // setPosition 0x10001ee2, getPositionX 0x10004bba, getPositionY 0x1000459d
    Env e;
    e.load(vgoDef());
    e.run("V^SETPOSITION(5,-6)");
    CHECK(e.i("V^GETPOSITIONX()") == 5);
    CHECK(e.i("V^GETPOSITIONY()") == -6);
}

TEST_CASE("VIRTUALGRAPHICSOBJECT MOVE: Move(int, int)") {
    // move 0x100079fa
    Env e;
    e.load(vgoDef());
    e.run("V^SETPOSITION(5,6)");
    e.run("V^MOVE(-2,10)");
    CHECK(e.i("V^GETPOSITIONX()") == 3);
    CHECK(e.i("V^GETPOSITIONY()") == 16);
}

TEST_CASE("VIRTUALGRAPHICSOBJECT SETSOURCE: the size follows the source; without a mask it draws where it is") {
    // setSource 0x10002699 -> FUN_100d3cd0, size FUN_100d3720, redraw FUN_100d3920
    Env e;
    e.img("A.IMG", 3, 2, 4, 5, 0x3333);
    e.load(plus(imageDef("IM1", "A.IMG", false), vgoDef()));
    e.run("V^SETSOURCE(\"IM1\")");
    auto* v = e.get<objects::VirtualGfx>("V");
    CHECK(v->w == 3);
    CHECK(v->h == 2);
    e.run("V^SETPOSITION(20,20)");
    gfx::Surface s;
    s.resize(32, 32);
    e.eng.canvas().render(s);
    CHECK(s.px[5 * 32 + 4] == 0x3333);
    CHECK(s.px[20 * 32 + 20] == 0);
    e.run("V^SETSOURCE(\"NOPE\")");
    CHECK(v->w == 3);
}

TEST_CASE("VIRTUALGRAPHICSOBJECT SETMASK: source pixels from the mask's position, through its alpha, at x, y") {
    // setMask 0x10001569 -> FUN_100d3d30 (FUN_100d3d90 for an ANIMO), redraw FUN_100d3920
    Env e;
    std::vector<uint16_t> px(64);
    for (int k = 0; k < 64; k++) px[k] = (uint16_t)k;
    e.img("S.IMG", 8, 8, 0, 0, 0, {}, px);
    e.img("M.IMG", 2, 2, 2, 1, 0, {255, 0, 0, 128});
    e.load(plus(plus(imageDef("SRC", "S.IMG", false), imageDef("M", "M.IMG", false)), vgoDef()));
    e.run("V^SETSOURCE(\"SRC\")");
    e.run("V^SETMASK(\"M\")");
    CHECK(e.i("V^GETWIDTH()") == 2);
    CHECK(e.i("V^GETHEIGHT()") == 2);
    e.run("V^SETPOSITION(20,20)");
    gfx::Surface s;
    s.resize(32, 32);
    e.eng.canvas().render(s);
    CHECK(s.px[20 * 32 + 20] == 1 * 8 + 2);
    CHECK(s.px[20 * 32 + 21] == 0);
    CHECK(s.px[21 * 32 + 20] == 0);
    CHECK(s.px[21 * 32 + 21] == gfx::blendAlpha16(0, 2 * 8 + 3, 128));
    // a mask without an alpha channel is a null read in the dll: nothing drawn
    Env n;
    n.img("S.IMG", 8, 8, 0, 0, 0x4444);
    n.img("M.IMG", 2, 2, 0, 0, 0);
    n.load(plus(plus(imageDef("SRC", "S.IMG", false), imageDef("M", "M.IMG", false)), vgoDef()));
    n.run("V^SETSOURCE(\"SRC\")");
    n.run("V^SETMASK(\"M\")");
    n.run("V^SETPOSITION(20,20)");
    gfx::Surface t;
    t.resize(32, 32);
    n.eng.canvas().render(t);
    CHECK(t.px[20 * 32 + 20] == 0);
}

TEST_CASE("VIRTUALGRAPHICSOBJECT SETCLIPPING / CLEARCLIPPING: a rect, or an object's bounding box") {
    // setClipping 0x10005b0f, clearClipping 0x10007432
    Env e;
    e.img("A.IMG", 3, 2, 4, 5, 1);
    e.load(plus(imageDef("IM1", "A.IMG"), vgoDef()));
    auto* v = e.get<objects::VirtualGfx>("V");
    e.run("V^SETCLIPPING(1,2,3,4)");
    CHECK(v->clip.x0 == 1);
    CHECK(v->clip.y1 == 4);
    e.run("V^SETCLIPPING(\"IM1\")");
    CHECK(v->clip.x0 == 4);
    CHECK(v->clip.x1 == 7);
    CHECK(v->clip.y1 == 7);
    e.run("V^SETCLIPPING(\"NOPE\")");
    CHECK(v->clip.empty());
    e.run("V^SETCLIPPING(1,2,3,4)");
    e.run("V^CLEARCLIPPING()");
    CHECK(v->clip.x1 == 0);
}

TEST_CASE("VIRTUALGRAPHICSOBJECT GETWIDTH / GETHEIGHT: Width / Height ask the mask; the box is the smaller of both") {
    // getWidth 0x100016c2, getHeight 0x10005141 -> vtable 0xc4 / 0xc8 = FUN_100d36e0 / FUN_100d3700
    // (mask->Width / Height); the CGraphicsObject size +0x38 / +0x3c comes from FUN_100d3720
    Env e;
    e.img("A.IMG", 3, 9, 0, 0, 1);
    e.img("B.IMG", 5, 2, 0, 0, 1, std::vector<uint8_t>(10, 255));
    e.load(plus(plus(imageDef("IM1", "A.IMG"), imageDef("IM2", "B.IMG")), vgoDef()));
    auto* v = e.get<objects::VirtualGfx>("V");
    // no mask: a null call in the dll, 0 here
    CHECK(e.i("V^GETWIDTH()") == 0);
    e.run("V^SETSOURCE(\"IM1\")");
    CHECK(e.i("V^GETWIDTH()") == 0);
    CHECK(v->w == 3);
    e.run("V^SETMASK(\"IM2\")");
    CHECK(e.i("V^GETWIDTH()") == 5);
    CHECK(e.i("V^GETHEIGHT()") == 2);
    CHECK(v->w == 3);
    CHECK(v->h == 2);
}

TEST_CASE("VIRTUALGRAPHICSOBJECT CLONE: a plain CGraphicsObject copy, same box, nothing drawn") {
    // CMC_VirtualGraphicsObject::clone 0x10001852 -> CGraphicsObject::clone 0x10007a36 ->
    // CGraphicsObject(CWindow*, CGraphicsObject&) 0x100055ab, wrapped by 0x10005191
    Env e;
    e.img("A.IMG", 3, 2, 0, 0, 0x3333);
    e.img("B.IMG", 5, 2, 0, 0, 1, std::vector<uint8_t>(10, 255));
    e.load(plus(plus(imageDef("IM1", "A.IMG", false), imageDef("IM2", "B.IMG", false)), vgoDef()));
    e.run("V^SETSOURCE(\"IM1\")");
    e.run("V^SETMASK(\"IM2\")");
    e.run("V^SETPOSITION(7,8)");
    e.run("V^CLONE(1)");
    auto* c = e.get<objects::VirtualGfx>("V_1");
    REQUIRE(c);
    CHECK(c->plain);
    CHECK(e.i("V_1^GETWIDTH()") == 3);
    CHECK(e.i("V_1^GETPOSITIONX()") == 7);
    CHECK(e.eng.canvas().priority(c) == 4);
    CHECK(!c->asButton);
    // SETSOURCE on the copy writes past its end in the dll; nothing here
    e.run("V_1^SETSOURCE(\"IM1\")");
    CHECK(c->source == nullptr);
    gfx::Surface s;
    s.resize(16, 16);
    c->draw(s);
    CHECK(s.px[8 * 16 + 7] == 0);
}

TEST_CASE("VIRTUALGRAPHICSOBJECT ISNEAR: shared area in percent of the own box, at least the limit") {
    // isNear 0x10004c0a -> CGraphicsObject::isNear 0x100028dd / 0x10001dd9
    Env e;
    e.img("A.IMG", 4, 4, 0, 0, 1);
    e.img("B.IMG", 2, 2, 3, 3, 1);
    e.load(plus(plus(imageDef("IM1", "A.IMG"), imageDef("IM2", "B.IMG")), vgoDef()));
    CHECK(!e.b("V^ISNEAR(0,0,10,10,0)"));  // empty own box: NaN, never near
    CHECK(!e.b("V^ISNEAR(0,0,10,10,1)"));
    e.run("V^SETSOURCE(\"IM1\")");
    CHECK(e.b("V^ISNEAR(2,0,6,4,50)"));
    CHECK(!e.b("V^ISNEAR(2,0,6,4,51)"));
    CHECK(!e.b("V^ISNEAR(\"IM2\",25)"));
    CHECK(e.b("V^ISNEAR(\"IM2\",6)"));
    CHECK(!e.b("V^ISNEAR(\"NOPE\",6)"));
}

TEST_CASE("VIRTUALGRAPHICSOBJECT ISINSIDE: the bounding box") {
    // isInside 0x10003544 -> CGraphicsObject::isInside 0x100bb830
    Env e;
    e.img("A.IMG", 4, 4, 0, 0, 1);
    e.load(plus(imageDef("IM1", "A.IMG"), vgoDef()));
    e.run("V^SETSOURCE(\"IM1\")");
    e.run("V^SETPOSITION(10,10)");
    CHECK(e.b("V^ISINSIDE(10,13,FALSE)"));
    CHECK(!e.b("V^ISINSIDE(14,10,FALSE)"));
    // the alpha test reads +0xb0, null for a CVirtualGraphicsObject (strict: abort); the box decides
    CHECK(e.b("V^ISINSIDE(11,11,TRUE)"));
}

TEST_CASE("VIRTUALGRAPHICSOBJECT MONITORCOLLISION / REMOVEMONITORCOLLISION: the flag only, no signal") {
    // monitorCollision 0x10002cac, removeMonitorCollision 0x1000592a
    Env e;
    e.load(plus(vgoDef(), {std::string("V:ONSIGNAL=") + logOn("s")}));
    auto* v = e.get<objects::VirtualGfx>("V");
    e.run("V^MONITORCOLLISION(TRUE)");
    CHECK(v->collisions);
    REQUIRE(e.eng.collisions().find(v));
    CHECK(e.eng.collisions().find(v)->alpha);
    e.run("V^REMOVEMONITORCOLLISION()");
    CHECK(!v->collisions);
    // removeCollisionsMonitoring 0x10002626 is empty: the entry stays active
    CHECK(e.eng.collisions().find(v)->active);
    CHECK(e.logged() == "");
}

TEST_CASE("VIRTUALGRAPHICSOBJECT SETPRIORITY: CRefreshScreen::SetPriority") {
    // setPriority 0x100015f0
    Env e;
    e.load(vgoDef());
    e.run("V^SETPRIORITY(8)");
    auto* v = e.get<objects::VirtualGfx>("V");
    CHECK(e.eng.canvas().priority(v) == 8);
    CHECK(v->priority == 4);
}

TEST_CASE("VIRTUALGRAPHICSOBJECT INVALIDATE: a repaint, returns nothing") {
    // run case 18, Invalidate
    Env e;
    e.load(vgoDef());
    CHECK(e.run("V^INVALIDATE()").isNull());
}

TEST_CASE("VIRTUALGRAPHICSOBJECT SETASBUTTON: +0x5c always TRUE, +0x5d the second argument") {
    // setAsButton 0x100029c3
    Env e;
    e.load(vgoDef());
    auto* v = e.get<objects::VirtualGfx>("V");
    CHECK(!v->asButton);
    e.run("V^SETASBUTTON(FALSE,FALSE)");
    CHECK(v->asButton);
    CHECK(!v->cursor);
}

// ---- GRBUFFER ------------------------------------------------------------------------------

namespace {
struct GrEnv : Env {
    GrEnv(const std::string& destiny = "BACKGROUND") {
        img("A.IMG", 3, 2, 0, 0, 0x55);
        load(plus(imageDef("IM1", "A.IMG"), {"OBJECT=G", "G:TYPE=GRBUFFER", "G:SOURCE=IM1", "G:DESTINY=" + destiny,
                                             std::string("G:ONINIT=") + logOn("i")}));
        formats::Bitmap bg;
        bg.w = bg.h = 10;
        bg.px.assign(100, 7);
        eng.canvas().setBackground(bg);
    }
    uint16_t at(int x, int y) { return eng.canvas().background()->px[(size_t)y * 10 + x]; }
};
}

TEST_CASE("GRBUFFER properties: SOURCE and DESTINY, looked up in init, which fires no ONINIT") {
    // CMC_GrBuffer 0x10003904, init 0x10003990 (no CMC_Object::init call)
    GrEnv e;
    auto* g = e.get<objects::GrBuffer>("G");
    REQUIRE(g);
    CHECK(g->sourceName == "IM1");
    CHECK(g->destinyName == "BACKGROUND");
    CHECK(e.logged() == "");
    CHECK(g->signalNames() == std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL"});
}

TEST_CASE("GRBUFFER CREATE: first free slot, a backup of the destination, -1 unless it ends inside") {
    // create 0x1000391d -> CMC_GrBuffer::create 0x1005f3e0, createBackup 0x10002b58
    GrEnv e;
    auto* g = e.get<objects::GrBuffer>("G");
    CHECK(e.i("G^CREATE(2,3)") == 0);
    REQUIRE(g->entries[0]);
    CHECK(g->entries[0]->rect.x1 == 3);
    CHECK(g->entries[0]->backup == std::vector<uint16_t>(6, 7));
    CHECK(e.i("G^CREATE(7,3)") == -1);  // 10 <= 3 + 7
    CHECK(e.i("G^CREATE(6,3)") == 1);
    CHECK(e.i("G^CREATE(-1,0)") == -1);
    CHECK(e.i("G^CREATE(0,0,1,0,3,2)") == 2);
    CHECK(g->entries[2]->rect.x0 == 1);
    // no destination (no scene background): -1
    GrEnv n;
    n.eng.canvas().clearBackground();
    CHECK(n.i("G^CREATE(0,0)") == -1);
}

TEST_CASE("GRBUFFER DRAW: the source at the entry's point, clipped to the entry's rect") {
    // draw 0x10007aa4 -> CMC_GrBuffer::draw 0x1005f5d0
    GrEnv e;
    e.run("G^CREATE(2,3)");
    e.run("G^DRAW(0,TRUE)");
    CHECK(e.at(2, 3) == 0x55);
    CHECK(e.at(4, 4) == 0x55);
    CHECK(e.at(5, 3) == 7);
    e.run("G^CREATE(0,0,1,0,3,2)");
    e.run("G^DRAW(1,FALSE)");
    CHECK(e.at(0, 0) == 7);
    CHECK(e.at(1, 0) == 0x55);
    CHECK(e.at(2, 1) == 0x55);
    // an empty slot does nothing
    e.run("G^DRAW(5,FALSE)");
}

TEST_CASE("GRBUFFER UNDO: the backup back at the entry's point") {
    // undo 0x100014f1 -> CMC_GrBuffer::undo 0x10001e88
    GrEnv e;
    e.run("G^CREATE(2,3)");
    e.run("G^DRAW(0,FALSE)");
    e.run("G^UNDO(0,FALSE)");
    CHECK(e.at(2, 3) == 7);
    CHECK(e.at(4, 4) == 7);
    CHECK(e.get<objects::GrBuffer>("G")->entries[0]);
}

TEST_CASE("GRBUFFER FLUSH: optionally undone, then the slot freed") {
    // flush 0x1000701d -> CMC_GrBuffer::flush 0x1005faf0
    GrEnv e;
    auto* g = e.get<objects::GrBuffer>("G");
    e.run("G^CREATE(2,3)");
    e.run("G^DRAW(0,FALSE)");
    e.run("G^FLUSH(0,FALSE,FALSE)");
    CHECK(!g->entries[0]);
    CHECK(e.at(2, 3) == 0x55);
    e.run("G^CREATE(2,3)");
    e.run("G^FLUSH(0,TRUE,FALSE)");
    CHECK(e.at(2, 3) == 0x55);  // the new backup holds the stamp
    e.run("G^FLUSH(0,FALSE,FALSE)");  // empty slot: a null read in the dll, nothing here
    CHECK(e.i("G^CREATE(5,5)") == 0);
}

TEST_CASE("GRBUFFER FLUSHALL: every slot from the top down, optionally undone") {
    // flushAll 0x100073ec -> flush(-1, ...)
    GrEnv e;
    auto* g = e.get<objects::GrBuffer>("G");
    e.run("G^CREATE(2,3)");
    e.run("G^CREATE(3,3)");
    e.run("G^DRAW(0,FALSE)");
    e.run("G^DRAW(1,FALSE)");
    e.run("G^FLUSHALL(TRUE,FALSE)");
    CHECK(!g->entries[0]);
    CHECK(!g->entries[1]);
    // slot 1 is undone first, then slot 0 puts back what was there before both
    CHECK(e.at(3, 3) == 7);
    CHECK(e.at(5, 4) == 7);
}

TEST_CASE("GRBUFFER FINDAT: the highest slot whose point plus rect size holds the point") {
    // findAt 0x10001df2 -> CMC_GrBuffer::findAt 0x100030da, grbuffer__entry::isAt 0x10002559
    GrEnv e;
    e.run("G^CREATE(2,3)");
    CHECK(e.i("G^FINDAT(3,4)") == 0);
    CHECK(e.i("G^FINDAT(5,5)") == -1);
    e.run("G^CREATE(3,3)");
    CHECK(e.i("G^FINDAT(3,4)") == 1);
    CHECK(e.i("G^FINDAT(2,3)") == 0);
}

TEST_CASE("GRBUFFER other methods: run 0x10003184 has no default case, so CMC_Runner methods give nothing") {
    GrEnv e;
    CHECK(e.run("G^GETNAME()").isNull());
}

TEST_CASE("GRBUFFER DESTINY: a CANVAS lends its buffer") {
    Env e;
    e.img("A.IMG", 1, 1, 0, 0, 0x55);
    e.load(plus(plus(imageDef("IM1", "A.IMG"), canvasDef(false, false)),
                {"OBJECT=G", "G:TYPE=GRBUFFER", "G:SOURCE=IM1", "G:DESTINY=CV"}));
    CHECK(e.i("G^CREATE(1,1)") == 0);
    e.run("G^DRAW(0,FALSE)");
    CHECK(e.get<objects::CanvasObject>("CV")->img.px[1 * 4 + 1] == 0x55);
}

TEST_CASE("GRBUFFER DESTINY: an IMAGE is written in its own copy of the picture") {
    // CMC_GrBuffer::create 0x1005f3e0 / draw 0x10002d51: GetDataPtr / Width / Height of the destiny;
    // each CImage owns its buffer, here the shared picture is copied on the first write
    Env e;
    e.img("A.IMG", 1, 1, 0, 0, 0x55);
    e.img("D.IMG", 4, 4, 0, 0, 7);
    e.load(plus(plus(plus(imageDef("IM1", "A.IMG"), imageDef("DST", "D.IMG")), imageDef("OTHER", "D.IMG")),
                {"OBJECT=G", "G:TYPE=GRBUFFER", "G:SOURCE=IM1", "G:DESTINY=DST"}));
    CHECK(e.i("G^CREATE(2,1)") == 0);
    e.run("G^DRAW(0,FALSE)");
    CHECK(e.get<objects::Image>("DST")->bitmap()->px[1 * 4 + 2] == 0x55);
    // OTHER of the same file holds DST's CImage in the scene (CMC_Image::load N 0x100631c0)
    REQUIRE(e.get<objects::Image>("OTHER")->cimage() == e.get<objects::Image>("DST"));
    CHECK(e.get<objects::Image>("OTHER")->cimage()->bitmap()->px[1 * 4 + 2] == 0x55);
    e.run("G^UNDO(0,FALSE)");
    CHECK(e.get<objects::Image>("DST")->bitmap()->px[1 * 4 + 2] == 7);
}

// ---- PATTERN -------------------------------------------------------------------------------

namespace {
struct PatEnv : Env {
    PatEnv() {
        img("A.IMG", 4, 4, 0, 0, 0x1111);
        img("B.IMG", 4, 4, 0, 0, 0x2222);
        img("C.IMG", 4, 4, 0, 0, 0x3333, std::vector<uint8_t>(16, 100));
        load(plus(plus(plus(imageDef("IM1", "A.IMG"), imageDef("IM2", "B.IMG")), imageDef("IA", "C.IMG")),
                  {"OBJECT=P", "P:TYPE=PATTERN", "P:WIDTH=40", "P:HEIGHT=30", "P:GRIDX=10", "P:GRIDY=10",
                   "P:LAYERS=2", "P:TOCANVAS=TRUE", "P:PRIORITY=3", "P:VISIBLE=TRUE", "OBJECT=ARR", "ARR:TYPE=ARRAY",
                   std::string("P:ONCLICK=") + logOn("c")}));
        p = get<objects::PatternObject>("P");
        run("P^SETPOSITION(100,100)");
    }
    objects::PatternObject* p;
};
}

TEST_CASE("PATTERN properties: WIDTH / GRIDX columns, HEIGHT / GRIDY rows, LAYERS, TOCANVAS, PRIORITY, VISIBLE") {
    // CMC_Pattern 0x10005d7b -> CPattern 0x10005c40
    PatEnv e;
    CHECK(e.p->cols == 4);
    CHECK(e.p->rows == 3);
    CHECK(e.p->layers == 2);
    CHECK(e.eng.canvas().priority(e.p) == 3);
    CHECK(e.p->visible);
    CHECK(e.p->doneFirst());
    Env z;
    z.load({"OBJECT=P", "P:TYPE=PATTERN", "P:WIDTH=5", "P:HEIGHT=7", "P:LAYERS=1"});
    auto* q = z.get<objects::PatternObject>("P");
    CHECK(q->gridX == 1);
    CHECK(q->cols == 5);
    CHECK(q->rows == 7);
    CHECK(!q->visible);
    CHECK(z.eng.canvas().priority(q) == -1);
}

TEST_CASE("PATTERN has no pixel buffer: CPattern 0x100c63f0 gives CGraphicsObject 0x100bd0c0 data 0") {
    // +0x44 null (0x100c6429 XOR EDI,EDI / PUSH EDI), so GetDataPtr is null for the filters
    PatEnv e;
    CHECK(e.p->gobjData == nullptr);
    CHECK(objects::gobjData(e.p) == nullptr);
    int w = 0, h = 0;
    objects::gobjSize(e.p, w, h);
    CHECK(w == 40);
    CHECK(h == 30);
}

TEST_CASE("PATTERN done: removeAll, then CMC_Object::done fires ONDONE (0x100799a0 CALL 0x100066cc)") {
    Env e;
    e.load({"OBJECT=P", "P:TYPE=PATTERN", "P:WIDTH=4", "P:HEIGHT=2", "P:LAYERS=1", std::string("P:ONDONE=") + logOn("d")});
    auto* p = e.get<objects::PatternObject>("P");
    REQUIRE(p);
    CHECK(e.logged() == "");
    p->done();
    CHECK(e.logged() == "d");
}

TEST_CASE("PATTERN signals: the canvas set; ONCLICK on the pattern's box") {
    // getBehavioursList 0x1000573b, onClick 0x100056be, verifyBehaviour 0x1000185c
    PatEnv e;
    CHECK(e.p->signalNames() ==
          std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL", "ONFOCUSON", "ONFOCUSOFF", "ONCLICK", "ONRELEASE"});
    CHECK(e.p->listening);
    CHECK(e.p->onClick(0, 139, 129));
    CHECK(!e.p->onClick(0, 140, 100));
    CHECK(e.logged() == "c");
}

TEST_CASE("PATTERN ADD: alias, column, row, object, info [, layer]; a taken cell is replaced") {
    // add 0x10002ffe -> CPattern::add 0x100c7e30
    PatEnv e;
    e.run("P^ADD(\"a\",1,2,\"IM1\",7)");
    auto* c = e.p->cell(1, 2, 0);
    REQUIRE(c);
    CHECK(c->alias == "a");
    CHECK(c->info == 7);
    CHECK(c->gfxName == "IM1");
    e.run("P^ADD(\"b\",1,2,\"IM2\",0,1)");
    CHECK(e.p->cell(1, 2, 1)->alias == "b");
    e.run("P^ADD(\"c\",1,2,\"IM2\",0)");
    CHECK(e.p->cell(1, 2, 0)->alias == "c");
    CHECK(e.p->lists[0].size() == 1);
    e.run("P^ADD(\"x\",9,9,\"IM1\",0)");  // outside the grid: unchecked writes in the dll
    e.run("P^ADD(\"y\",0,0,\"NOPE\",0)");
    CHECK(e.p->lists[0].size() == 1);
}

TEST_CASE("PATTERN SETGRID: the cell size changes, the grid keeps its columns and rows") {
    // setGrid 0x10007009 -> CPattern::setGrid 0x1000206d
    PatEnv e;
    e.run("P^SETGRID(5,6)");
    CHECK(e.p->gridX == 5);
    CHECK(e.p->gridY == 6);
    CHECK(e.p->cols == 4);
}

TEST_CASE("PATTERN MOVE / SETPOSITION: the CGraphicsObject position") {
    // move 0x100027fc, setPosition 0x100025c7
    PatEnv e;
    CHECK(e.p->x == 100);
    e.run("P^MOVE(5,-5)");
    CHECK(e.p->x == 105);
    CHECK(e.p->y == 95);
    e.run("P^SETPOSITION(1,2)");
    CHECK(e.p->boundingBox().x0 == 1);
}

TEST_CASE("PATTERN GETGRAPHICSAT: top layer first, alpha above the limit, name or UNKNOWN") {
    // getGraphicsAt 0x10002bb2 -> CPattern::getGraphicsObject 0x100c6ce0
    PatEnv e;
    e.run("P^ADD(\"a\",1,0,\"IM1\",0)");
    CHECK(e.str("P^GETGRAPHICSAT(112,101,FALSE,FALSE)") == "IM1");
    CHECK(e.str("P^GETGRAPHICSAT(105,101,FALSE,FALSE)") == "UNKNOWN");
    auto* im = e.get<objects::Image>("IM1");
    CHECK(im->x == 0);
    e.run("P^ADD(\"b\",1,0,\"IM2\",0,1)");
    CHECK(e.str("P^GETGRAPHICSAT(112,101,FALSE,FALSE)") == "IM2");
    CHECK(e.str("P^GETGRAPHICSAT(112,101,FALSE,FALSE,0)") == "IM1");
    e.run("P^ADD(\"c\",2,0,\"IA\",0)");
    CHECK(e.str("P^GETGRAPHICSAT(121,101,FALSE,FALSE,0,100)") == "UNKNOWN");
    CHECK(e.str("P^GETGRAPHICSAT(121,101,FALSE,FALSE,0,99)") == "IA");
    // hidden objects need the first flag
    e.run("IM1^HIDE()");
    CHECK(e.str("P^GETGRAPHICSAT(112,101,FALSE,FALSE,0)") == "UNKNOWN");
    CHECK(e.str("P^GETGRAPHICSAT(112,101,TRUE,FALSE,0)") == "IM1");
    // skipping the alpha test returns before the object is moved back
    CHECK(e.str("P^GETGRAPHICSAT(112,101,TRUE,TRUE,0)") == "IM1");
    CHECK(im->x == 10);
}

TEST_CASE("PATTERN REMOVE: column, row [, layer] for an INTEGER, else every entry with that alias") {
    // remove 0x100028e2 -> CPattern::remove 0x100c78d0 / 0x10001163
    PatEnv e;
    e.run("P^ADD(\"a\",1,0,\"IM1\",0)");
    e.run("P^ADD(\"b\",1,0,\"IM1\",0,1)");
    e.run("P^REMOVE(1,0)");
    CHECK(!e.p->cell(1, 0, 0));
    CHECK(e.p->cell(1, 0, 1));
    e.run("P^REMOVE(1,0,1)");
    CHECK(!e.p->cell(1, 0, 1));
    e.run("P^ADD(\"d\",0,0,\"IM1\",0)");
    e.run("P^ADD(\"d\",1,0,\"IM1\",0)");
    e.run("P^ADD(\"e\",2,0,\"IM1\",0)");
    e.run("P^ADD(\"d\",0,0,\"IM1\",0,1)");
    e.run("P^REMOVE(\"d\")");
    // the entry right after a removed one is skipped
    CHECK(e.p->lists[0].size() == 2);
    CHECK(e.p->lists[0][0]->col == 1);
    CHECK(e.p->lists[1].empty());
}

TEST_CASE("PATTERN GETALIASAT: first hit, layers bottom up, alias or NULL") {
    // getAliasAt 0x10001f0a -> CPattern::getGraphicsObjectAlias 0x10007473
    PatEnv e;
    e.run("P^ADD(\"a\",1,0,\"IM1\",0)");
    e.run("P^ADD(\"b\",1,0,\"IM2\",0,1)");
    CHECK(e.str("P^GETALIASAT(112,101,FALSE,FALSE)") == "a");
    CHECK(e.str("P^GETALIASAT(100,101,FALSE,FALSE)") == "NULL");
    e.run("IM1^HIDE()");
    CHECK(e.str("P^GETALIASAT(112,101,FALSE,FALSE)") == "b");
}

TEST_CASE("PATTERN GETINFOAT: alias, column, row, width, height and centre into the array") {
    // getInfoAt 0x10006d7f -> CPattern::getEntryAt 0x1000326f
    PatEnv e;
    e.run("P^ADD(\"a\",1,0,\"IM1\",0)");
    e.run("P^GETINFOAT(112,101,FALSE,FALSE,\"ARR\")");
    auto& a = e.arr("ARR");
    REQUIRE(a.size() == 7);
    CHECK(a[0].s == "a");
    CHECK(a[1].i == 1);
    CHECK(a[2].i == 0);
    CHECK(a[3].i == 4);
    CHECK(a[4].i == 4);
    CHECK(a[5].i == 112);
    CHECK(a[6].i == 102);
    e.run("P^GETINFOAT(100,100,FALSE,FALSE,\"ARR\")");
    CHECK(a.size() == 7);
}

TEST_CASE("PATTERN GETALIASINFO: the first entry with the alias, same seven values") {
    // getAliasInfo 0x10002bfd -> CPattern::getAliasEntry 0x100018ca
    PatEnv e;
    e.run("P^ADD(\"a\",2,1,\"IM1\",0)");
    e.run("P^GETALIASINFO(\"a\",\"ARR\")");
    auto& a = e.arr("ARR");
    REQUIRE(a.size() == 7);
    CHECK(a[1].i == 2);
    CHECK(a[2].i == 1);
    CHECK(a[5].i == 122);
    CHECK(a[6].i == 112);
    e.run("P^GETALIASINFO(\"zz\",\"ARR\")");
    CHECK(a.size() == 7);
}

TEST_CASE("PATTERN GETCELLCORD: column and row appended, TRUE inside (edges included)") {
    // getCellCord 0x10005cbd
    PatEnv e;
    CHECK(e.b("P^GETCELLCORD(125,112,\"ARR\")"));
    auto& a = e.arr("ARR");
    REQUIRE(a.size() == 2);
    CHECK(a[0].i == 2);
    CHECK(a[1].i == 1);
    CHECK(!e.b("P^GETCELLCORD(99,100,\"ARR\")"));
    CHECK(a[2].i == 0);  // -1 / 10 rounds to zero
    CHECK(e.b("P^GETCELLCORD(140,130,\"ARR\")"));
    CHECK(a[4].i == 4);
}

TEST_CASE("PATTERN GETALIASATCELL: column, row [, layer], alias or NULL") {
    // getAliasAtCell 0x10001e4c -> CPattern::getEntryAtCell 0x10007955
    PatEnv e;
    e.run("P^ADD(\"a\",1,0,\"IM1\",0)");
    e.run("P^ADD(\"b\",1,0,\"IM1\",0,1)");
    CHECK(e.str("P^GETALIASATCELL(1,0)") == "a");
    CHECK(e.str("P^GETALIASATCELL(1,0,1)") == "b");
    CHECK(e.str("P^GETALIASATCELL(0,0)") == "NULL");
    CHECK(e.str("P^GETALIASATCELL(9,9)") == "NULL");
}

TEST_CASE("PATTERN drawing: every shown cell object at its cell corner, moved back afterwards") {
    // CPattern::Redraw 0x100063bb
    PatEnv e;
    e.run("P^ADD(\"a\",1,0,\"IM1\",0)");
    e.run("P^ADD(\"b\",0,2,\"IM2\",0,1)");
    gfx::Surface s;
    s.resize(200, 200);
    e.eng.canvas().render(s);
    CHECK(s.px[100 * 200 + 110] == 0x1111);
    CHECK(s.px[120 * 200 + 100] == 0x2222);
    CHECK(s.px[100 * 200 + 100] == 0);
    CHECK(e.get<objects::Image>("IM1")->x == 0);
    e.p->done();
    CHECK(e.p->lists[0].empty());
}

// ---- SCROLL --------------------------------------------------------------------------------

namespace {
struct ScrEnv : Env {
    ScrEnv() {
        img("A.IMG", 4, 4, 5, 5, 1);
        img("B.IMG", 4, 4, 45, 45, 1);
        load(plus(plus(imageDef("IM1", "A.IMG", false), imageDef("IM2", "B.IMG")),
                  {"OBJECT=SC", "SC:TYPE=SCROLL", "SC:VIEWPORT=0,0,20,20", std::string("SC:ONTOP=") + logOn("t"),
                   std::string("SC:ONBOTTOM=") + logOn("b"), std::string("SC:ONLEFT=") + logOn("l"),
                   std::string("SC:ONRIGHT=") + logOn("r")}));
        sc = get<objects::ScrollObject>("SC");
        im1 = get<objects::Image>("IM1");
        im2 = get<objects::Image>("IM2");
    }
    objects::ScrollObject* sc;
    objects::Image *im1, *im2;
};
}

TEST_CASE("SCROLL properties: VIEWPORT; the ONTOP / ONBOTTOM / ONLEFT / ONRIGHT signals never fire") {
    // CMC_Scroll 0x10004da9, getBehavioursList 0x100058df
    ScrEnv e;
    CHECK(e.sc->viewport.x0 == 0);
    CHECK(e.sc->viewport.x1 == 20);
    CHECK(e.sc->viewport.y1 == 20);
    e.run("SC^ADD(\"IM1\")");
    e.run("SC^SCROLLUP(100)");
    e.run("SC^SCROLLLEFT(100)");
    e.run("SC^SCROLLDOWN(300)");
    e.run("SC^SCROLLRIGHT(300)");
    CHECK(e.logged() == "");
    CHECK(e.sc->signalNames().size() == 7);
}

TEST_CASE("SCROLL ADD: inside the viewport shown and clipped, outside left as it is") {
    // add 0x100029fa -> CMC_Scroll::add 0x10006596
    ScrEnv e;
    e.run("SC^ADD(\"IM1\")");
    e.run("SC^ADD(\"IM2\")");
    CHECK(e.sc->items.size() == 2);
    CHECK(e.im1->visible);
    CHECK(e.im1->clip.x1 == 4);
    CHECK(e.im2->visible);
    CHECK(e.im2->clip.empty());
}

TEST_CASE("SCROLL REMOVE: out of the list, clipping cleared, visibility kept") {
    // remove 0x1000763a -> CMC_Scroll::remove 0x10007932
    ScrEnv e;
    e.run("SC^ADD(\"IM1\")");
    e.run("SC^REMOVE(\"IM1\")");
    CHECK(e.sc->items.empty());
    CHECK(e.im1->clip.empty());
    CHECK(e.im1->visible);
    e.run("SC^SCROLLUP(100)");
    CHECK(e.im1->y == 5);
}

TEST_CASE("SCROLL SCROLLUP: offset down by n, objects moved up, refitted") {
    // scrollUp 0x10003800 -> CMC_Scroll::scrollUp 0x10002658
    ScrEnv e;
    e.run("SC^ADD(\"IM1\")");
    e.run("SC^SCROLLUP(3)");
    CHECK(e.sc->scrollY == -3);
    CHECK(e.im1->y == 2);
    CHECK(e.im1->visible);
    e.run("SC^SCROLLUP(10)");
    CHECK(e.im1->y == -8);
    CHECK(!e.im1->visible);
}

TEST_CASE("SCROLL SCROLLDOWN: objects moved down, shown again once inside") {
    // scrollDown 0x100026ee -> CMC_Scroll::scrollDown 0x10004165
    ScrEnv e;
    e.run("SC^ADD(\"IM1\")");
    e.run("SC^SCROLLUP(20)");
    CHECK(!e.im1->visible);
    e.run("SC^SCROLLDOWN(15)");
    CHECK(e.sc->scrollY == -5);
    CHECK(e.im1->y == 0);
    CHECK(e.im1->visible);
    CHECK(e.im1->clip.y1 == 4);
}

TEST_CASE("SCROLL SCROLLLEFT: objects moved left") {
    // scrollLeft 0x10001c7b -> CMC_Scroll::scrollLeft 0x10002dfb
    ScrEnv e;
    e.run("SC^ADD(\"IM1\")");
    e.run("SC^SCROLLLEFT(7)");
    CHECK(e.sc->scrollX == -7);
    CHECK(e.im1->x == -2);
    CHECK(e.im1->clip.x0 == 2);
    CHECK(e.im1->visible);
}

TEST_CASE("SCROLL SCROLLRIGHT: objects moved right, hidden past the viewport") {
    // scrollRight 0x100051a5 -> CMC_Scroll::scrollRight 0x10007315
    ScrEnv e;
    e.run("SC^ADD(\"IM1\")");
    e.run("SC^SCROLLRIGHT(15)");
    CHECK(e.sc->scrollX == 15);
    CHECK(e.im1->x == 20);
    CHECK(!e.im1->visible);
}

TEST_CASE("SCROLL SETVIEWPORT: a new rect, every object refitted") {
    // setViewport 0x10005402 -> CMC_Scroll::setViewport 0x10007937
    ScrEnv e;
    e.run("SC^ADD(\"IM1\")");
    e.run("SC^ADD(\"IM2\")");
    e.run("SC^SETVIEWPORT(40,40,60,60)");
    CHECK(e.sc->viewport.x0 == 40);
    CHECK(!e.im1->visible);
    CHECK(e.im2->visible);
    CHECK(e.im2->clip.x0 == 0);
}

TEST_CASE("SCROLL MOVEVIEWPORT: the rect moved, objects refitted") {
    // moveViewport 0x100033d7 -> CMC_Scroll::moveViewport 0x1000709f
    ScrEnv e;
    e.run("SC^ADD(\"IM1\")");
    e.run("SC^ADD(\"IM2\")");
    e.run("SC^MOVEVIEWPORT(30,30)");
    CHECK(e.sc->viewport.x0 == 30);
    CHECK(e.sc->viewport.y1 == 50);
    CHECK(!e.im1->visible);
    CHECK(e.im2->visible);
    CHECK(e.im2->clip.x1 == 4);
}

TEST_CASE("SCROLL MOVE: viewport and objects together, nothing refitted") {
    // move 0x10003e3b -> CMC_Scroll::move 0x1000600f
    ScrEnv e;
    e.run("SC^ADD(\"IM1\")");
    e.run("SC^MOVE(100,0)");
    CHECK(e.sc->viewport.x0 == 100);
    CHECK(e.im1->x == 105);
    CHECK(e.im1->visible);
    e.run("SC^ADD(\"IM2\")");
    e.run("SC^MOVE(0,0)");
    CHECK(e.im2->x == 45);
}

TEST_CASE("SCROLL INVALIDATE: clipping reset and refitted") {
    // invalidate 0x10001b63 -> CMC_Scroll::invalidate 0x1000167c
    ScrEnv e;
    e.run("SC^ADD(\"IM1\")");
    e.im1->x = 100;
    CHECK(e.im1->visible);
    e.run("SC^INVALIDATE()");
    CHECK(!e.im1->visible);
    e.im1->x = 0;
    e.run("SC^INVALIDATE()");
    CHECK(e.im1->visible);
    CHECK(e.im1->clip.x1 == 4);
}

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#include <csignal>
namespace {
bool ctorAbortsStrict(const std::vector<std::string>& lines) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        objects::strictMode() = true;
        Env e;
        e.load(lines);
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}
}

TEST_CASE("the ctors' sizes: a negative CANVAS size or PATTERN count is a new[] that throws") {
    // CMC_Canvas::create 0x10049370 -> CGraphicsObject 0x100bce10; CPattern 0x100c63f0
    CHECK(ctorAbortsStrict({"OBJECT=CV", "CV:TYPE=CANVAS", "CV:WIDTH=-4", "CV:HEIGHT=3"}));
    CHECK(!ctorAbortsStrict({"OBJECT=CV", "CV:TYPE=CANVAS", "CV:WIDTH=4", "CV:HEIGHT=3"}));
    CHECK(ctorAbortsStrict({"OBJECT=P", "P:TYPE=PATTERN", "P:LAYERS=1", "P:WIDTH=-20", "P:GRIDX=10"}));
    // LAYERS of 0 or less is one layer (N 0x10079517): the columns are still allocated
    CHECK(!ctorAbortsStrict({"OBJECT=P", "P:TYPE=PATTERN", "P:LAYERS=-1"}));
    CHECK(ctorAbortsStrict({"OBJECT=P", "P:TYPE=PATTERN", "P:LAYERS=0", "P:WIDTH=-20", "P:GRIDX=10"}));
    Env e;
    e.load({"OBJECT=P", "P:TYPE=PATTERN", "P:LAYERS=-1"});
    CHECK(e.get<objects::PatternObject>("P")->layers == 1);
}

TEST_CASE("PATTERN LAYERS=0 is one layer: ADD into layer 0 lands (ric's DRAGON level patterns)") {
    // CMC_Pattern N 0x10079517 / W 0x100799a7 / riwc 0x10092d40 / ric 0x1008af50: layers <= 0 -> 1
    Env e;
    e.img("A.IMG", 4, 4, 0, 0, 0x1111);
    e.load(plus(imageDef("IM1", "A.IMG"), {"OBJECT=P", "P:TYPE=PATTERN", "P:WIDTH=40", "P:HEIGHT=30", "P:GRIDX=10",
                                           "P:GRIDY=10", "P:LAYERS=0"}));
    auto* p = e.get<objects::PatternObject>("P");
    CHECK(p->layers == 1);
    e.run("P^ADD(\"X\",1,2,\"IM1\",0)");
    CHECK(p->cell(1, 2, 0) != nullptr);
}

TEST_CASE("SCROLL VIEWPORT (CMC_Scroll 0x10087500): getPropertyRectValue, comma, blank or line separated") {
    Env e;
    e.load({"OBJECT=SC", "SC:TYPE=SCROLL", "SC:VIEWPORT=1 2,3 4"});
    auto* s = e.get<objects::ScrollObject>("SC");
    REQUIRE(s);
    CHECK(s->viewport.x0 == 1);
    CHECK(s->viewport.y0 == 2);
    CHECK(s->viewport.x1 == 3);
    CHECK(s->viewport.y1 == 4);
    // fewer than four: the missing ones read a null CXString (guard 0)
    Env f;
    f.load({"OBJECT=SC", "SC:TYPE=SCROLL", "SC:VIEWPORT=5,6"});
    CHECK(f.get<objects::ScrollObject>("SC")->viewport.x0 == 5);
    CHECK(f.get<objects::ScrollObject>("SC")->viewport.x1 == 0);
    CHECK(ctorAbortsStrict({"OBJECT=SC", "SC:TYPE=SCROLL", "SC:VIEWPORT=5,6"}));
}
#endif
