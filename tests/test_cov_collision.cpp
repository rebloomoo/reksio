// CCollisionInspector (tick 0x100048c7) and the ONCOLLISION signals of ANIMO / IMAGE / VGO
#include <doctest.h>

#include "engine/collision.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/resources.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "objects/image.h"
#include "objects/variable.h"
#include "objects/vgo.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;

namespace {
// a plain graphics object for the inspector alone
struct Box : gfx::Drawable {
    gfx::Rect r;
    std::vector<uint8_t> alpha;
    int w = 0, h = 0;
    Box(int x0, int y0, int x1, int y1) : r{x0, y0, x1, y1}, w(x1 - x0), h(y1 - y0) {}
    bool isVisible() const override { return true; }
    void setVisible(bool) override {}
    gfx::Rect boundingBox() const override { return r; }
    void draw(gfx::Surface&) override {}
    void drawAt(gfx::Surface&, int, int) override {}
    int gfxWidth() const override { return w; }
    int gfxHeight() const override { return h; }
    const uint8_t* gfxAlpha() const override { return alpha.empty() ? nullptr : alpha.data(); }
    void move(int dx, int dy) { r = {r.x0 + dx, r.y0 + dy, r.x1 + dx, r.y1 + dy}; }
};

struct Recorder : engine::CollisionObserver {
    std::vector<std::tuple<int, gfx::Drawable*, gfx::Drawable*>> calls;
    void onCollision(gfx::Drawable* a, gfx::Drawable* b) override { calls.push_back({1, a, b}); }
    void onCollisionFinished(gfx::Drawable* a, gfx::Drawable* b) override { calls.push_back({2, a, b}); }
};

// one event WALK with one 10x10 frame at (0,0); alpha 255 when opaque, else all 0
std::shared_ptr<engine::AnnData> boxAnn(bool withAlpha = false, bool opaque = true) {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    formats::AnnImage im;
    im.w = im.h = 10;
    im.packed.w = im.packed.h = 10;
    im.packed.data.assign(200, 0);
    if (withAlpha) im.packed.alpha.assign(100, opaque ? 255 : 0);
    d->file.images.push_back(im);
    formats::AnnEvent e;
    e.name = "WALK";
    e.raw.assign(0x43, 0);
    e.raw[0x20] = 1;
    e.raw[0x36] = 0xff;
    e.imageIndex = {0};
    e.frames.resize(1);
    d->file.events.push_back(e);
    return d;
}

std::string logOn(const std::string& obj, const std::string& sig, const std::string& tag) {
    return obj + ":" + sig + "={LOG^SET([LOG+\"" + tag + "\"]);}";
}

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
    void img(const std::string& file, int w, int h) {
        auto d = std::make_shared<engine::ImgData>();
        d->bmp = std::make_shared<formats::Bitmap>();
        d->bmp->w = w;
        d->bmp->h = h;
        d->bmp->px.assign((size_t)w * h, 0);
        engine::Resources::Prepared p;
        p.imgs.push_back({platform::Vfs::normalize(engine::resolveFile(file, "T")), d});
        eng.resources().adopt(p);
        keep.push_back(d);
    }
    void load(const std::vector<std::string>& lines) {
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    std::string logged() const { return log->value().s; }
    void clear() { run("LOG^SET(\"\")"); }
    objects::Animo* animo(const std::string& n) { return static_cast<objects::Animo*>(scene.getObject(n)); }
};
}

TEST_CASE("collision inspector: only queued (moved) objects are checked, the moved one first") {
    // CCollisionInspector::tick 0x100b1b00, onPositionChanged 0x10001c12, notify 0x10002da6
    engine::CollisionInspector ci;
    Recorder rec;
    ci.addNotifier(&rec);
    ci.addNotifier(&rec);  // addNotifier 0x10003a26: once
    Box a(0, 0, 10, 10), b(20, 0, 30, 10);
    ci.addMonitoredObject(&a, false);
    ci.addMonitoredObject(&b, false);
    // overlapping but nobody moved: nothing
    a.move(15, 0);
    ci.tick();
    CHECK(rec.calls.empty());
    ci.onPositionChanged(&a);
    ci.onPositionChanged(&a);
    ci.tick();
    REQUIRE(rec.calls.size() == 1);
    CHECK(rec.calls[0] == std::make_tuple(1, (gfx::Drawable*)&a, (gfx::Drawable*)&b));
    // both sides know
    CHECK(ci.find(&a)->with.size() == 1);
    CHECK(ci.find(&b)->with.size() == 1);
    CHECK((ci.find(&a)->flags & 1) == 0);
    // still touching: no new signal; b moving is b first
    ci.onPositionChanged(&b);
    ci.tick();
    CHECK(rec.calls.size() == 1);
    // only edges touching (zero area) is apart
    b.move(5, 0);  // b (25,0)-(35,10), a (15,0)-(25,10)
    ci.onPositionChanged(&b);
    ci.tick();
    REQUIRE(rec.calls.size() == 2);
    CHECK(rec.calls[1] == std::make_tuple(2, (gfx::Drawable*)&b, (gfx::Drawable*)&a));
    CHECK(ci.find(&a)->with.empty());
}

namespace {
struct GameScope {
    explicit GameScope(const char* g) { REQUIRE(engine::setGame(g)); }
    ~GameScope() { engine::setGame("rikn"); }
};
using Call = std::tuple<int, gfx::Drawable*, gfx::Drawable*>;
}

TEST_CASE("collision inspector RiKN: the outer index is lost after an active queued entry (N 0x100b1d1e)") {
    GameScope g("rikn");
    engine::CollisionInspector ci;
    Recorder rec;
    ci.addNotifier(&rec);
    Box a(0, 0, 10, 10), b(5, 0, 15, 10), c(100, 0, 110, 10), d(105, 0, 115, 10);
    for (Box* x : {&a, &b, &c, &d}) ci.addMonitoredObject(x, false);
    ci.onPositionChanged(&a);
    ci.onPositionChanged(&c);
    ci.tick();
    // a is checked, then the next index is the monitored count + 1: c is never looked at
    CHECK(rec.calls == std::vector<Call>{{1, &a, &b}});
    CHECK((ci.find(&a)->flags & 1) == 0);
    CHECK((ci.find(&c)->flags & 1) == 1);
    CHECK(ci.queue().empty());
    // c keeps flag 1, so onPositionChanged 0x10001c12 never queues it again
    ci.onPositionChanged(&c);
    ci.tick();
    CHECK(rec.calls.size() == 1);
    CHECK(ci.find(&c)->with.empty());
    // an inactive queued entry ahead of it does not lose the index (0x100b1d32 keeps ECX)
    engine::CollisionInspector c2;
    Recorder r2;
    c2.addNotifier(&r2);
    Box x(200, 0, 210, 10), e(0, 0, 10, 10), f(5, 0, 15, 10);
    c2.addMonitoredObject(&x, false);
    c2.addMonitoredObject(&e, false);
    c2.addMonitoredObject(&f, false);
    c2.removeMonitoredObject(&x);
    c2.onPositionChanged(&x);  // queued first, inactive
    c2.onPositionChanged(&e);
    c2.tick();
    CHECK(r2.calls == std::vector<Call>{{1, &e, &f}});
    CHECK(!c2.find(&x));
}

TEST_CASE("collision inspector RiKwA: every queued entry, a new contact told both ways (W 0x100b26bb, 0x100b26c3)") {
    GameScope g("rikwa");
    engine::CollisionInspector ci;
    Recorder rec;
    ci.addNotifier(&rec);
    Box a(0, 0, 10, 10), b(5, 0, 15, 10), c(100, 0, 110, 10), d(105, 0, 115, 10);
    for (Box* x : {&a, &b, &c, &d}) ci.addMonitoredObject(x, false);
    ci.onPositionChanged(&a);
    ci.onPositionChanged(&c);
    ci.tick();
    CHECK(rec.calls == std::vector<Call>{{1, &a, &b}, {1, &b, &a}, {1, &c, &d}, {1, &d, &c}});
    CHECK((ci.find(&c)->flags & 1) == 0);
    // the end is told once, the moved one first
    rec.calls.clear();
    a.move(-50, 0);
    ci.onPositionChanged(&a);
    ci.tick();
    CHECK(rec.calls == std::vector<Call>{{2, &a, &b}});
}

TEST_CASE("collision inspector: inactive entries are skipped and dropped when queued") {
    // removeMonitoredObject 0x10005e34, addMonitoredObject 0x10002dc9
    engine::CollisionInspector ci;
    Recorder rec;
    ci.addNotifier(&rec);
    Box a(0, 0, 10, 10), b(5, 0, 15, 10);
    ci.addMonitoredObject(&a, false);
    ci.addMonitoredObject(&b, true);
    ci.removeMonitoredObject(&b);
    ci.onPositionChanged(&a);
    ci.tick();
    CHECK(rec.calls.empty());
    // b was not queued: it stays, inactive; adding again keeps its alpha choice
    REQUIRE(ci.find(&b));
    ci.addMonitoredObject(&b, false);
    CHECK(ci.find(&b)->active);
    CHECK(ci.find(&b)->alpha);
    // queued while inactive: gone after the tick
    ci.removeMonitoredObject(&b);
    ci.onPositionChanged(&b);
    ci.tick();
    CHECK(!ci.find(&b));
    // queued, then made inactive before the tick: dropped too
    ci.addMonitoredObject(&b, false);
    ci.onPositionChanged(&b);
    ci.removeMonitoredObject(&b);
    ci.tick();
    CHECK(!ci.find(&b));
}

TEST_CASE("collision inspector: with alpha, eight points of the moved rect against the other's alpha") {
    // checkAlphaCollision 0x10003620: corners and edge middles of A, B's alpha with B's width
    engine::CollisionInspector ci;
    Recorder rec;
    ci.addNotifier(&rec);
    Box a(0, 0, 4, 4), b(2, 2, 12, 12);
    b.alpha.assign(100, 0);
    ci.addMonitoredObject(&a, true);
    ci.addMonitoredObject(&b, false);
    // a's lower right corner (3,3) lies on b's (1,1): transparent
    ci.onPositionChanged(&a);
    ci.tick();
    CHECK(rec.calls.empty());
    b.alpha[1 * 10 + 1] = 1;
    ci.onPositionChanged(&a);
    ci.tick();
    CHECK(rec.calls.size() == 1);
    // the inside of a is not sampled: (2,2) of a is no sample point
    engine::CollisionInspector c2;
    Recorder r2;
    c2.addNotifier(&r2);
    Box p(0, 0, 9, 9), q(0, 0, 9, 9);
    q.alpha.assign(81, 0);
    q.alpha[2 * 9 + 2] = 255;
    c2.addMonitoredObject(&p, true);
    c2.addMonitoredObject(&q, false);
    c2.onPositionChanged(&p);
    c2.tick();
    CHECK(r2.calls.empty());
    q.alpha[4 * 9 + 8] = 255;  // (8, 4): the middle of the right edge
    c2.onPositionChanged(&p);
    c2.tick();
    CHECK(r2.calls.size() == 1);
    // B without an alpha plane never collides in the alpha test
    engine::CollisionInspector c3;
    Recorder r3;
    c3.addNotifier(&r3);
    Box s(0, 0, 4, 4), t(0, 0, 4, 4);
    c3.addMonitoredObject(&s, true);
    c3.addMonitoredObject(&t, false);
    c3.onPositionChanged(&s);
    c3.tick();
    CHECK(r3.calls.empty());
}

TEST_CASE("CANVAS_OBSERVER PASTE of an anchored ANIMO: drawn at p - anchor, left the anchor off (N 0x1004cce0)") {
    // getPosition 0x10017d60, setPosition 0x100145d0 / 0x100145a0 -> SetGlobalPosition 0x100a83c0
    Env e;
    e.load({"OBJECT=CO", "CO:TYPE=CANVAS_OBSERVER", "OBJECT=AN", "AN:TYPE=ANIMO"});
    e.animo("AN")->attach(boxAnn());
    e.eng.canvas().blankBackground();
    e.run("AN^SETANCHOR(2,1)");
    e.run("AN^SETPOSITION(10,10)");
    CHECK(e.run("AN^GETPOSITIONX()").i == 8);
    CHECK(e.run("AN^GETPOSITIONY()").i == 9);
    e.run("CO^PASTE(\"AN\",5,4)");
    gfx::Surface* b = e.eng.canvas().background();
    REQUIRE(b);
    auto at = [&](int x, int y) { return b->px[(size_t)y * b->w + x]; };
    CHECK(at(2, 3) == 0x0020);
    CHECK(at(3, 2) == 0x0020);
    CHECK(at(3, 3) == 0);
    CHECK(at(12, 12) == 0);
    CHECK(at(13, 12) == 0x0020);
    // the saved point (8, 9) went through SetGlobalPosition: the anchor is off again
    CHECK(e.run("AN^GETPOSITIONX()").i == 6);
    CHECK(e.run("AN^GETPOSITIONY()").i == 8);
}

TEST_CASE("ANIMO ONCOLLISION: the moved animo only, SIG^EVENT^OTHER, then SIG^OTHER, then SIG") {
    // CMC_Animo::onCollision 0x100077f2 / onCollisionFinished 0x10006f46
    Env e;
    e.load({"OBJECT=AN", "AN:TYPE=ANIMO", logOn("AN", "ONCOLLISION^WALK^BN", "1"), logOn("AN", "ONCOLLISIONFINISHED", "F"),
            "OBJECT=BN", "BN:TYPE=ANIMO", logOn("BN", "ONCOLLISION", "b")});
    e.animo("AN")->attach(boxAnn());
    e.animo("BN")->attach(boxAnn());
    e.run("AN^MONITORCOLLISION(FALSE)");
    e.run("BN^MONITORCOLLISION(FALSE)");
    e.run("BN^SETPOSITION(100,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "");
    e.run("AN^SETPOSITION(95,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "1");
    e.run("AN^MOVE(-20,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "1F");
    // BN moving onto AN: BN's plain handler
    e.clear();
    e.run("BN^SETPOSITION(70,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "b");
}

TEST_CASE("ANIMO ONCOLLISIONFINISHED: the first try ends in its own name, not the other's (N 0x1002e80f, W 0x1002eb5f)") {
    Env e;
    e.load({"OBJECT=AN", "AN:TYPE=ANIMO", logOn("AN", "ONCOLLISIONFINISHED^WALK^AN", "s"),
            logOn("AN", "ONCOLLISIONFINISHED^WALK^BN", "x"), logOn("AN", "ONCOLLISIONFINISHED^BN", "o"),
            logOn("AN", "ONCOLLISION^WALK^AN", "y"), logOn("AN", "ONCOLLISION^WALK^BN", "c"), "OBJECT=BN",
            "BN:TYPE=ANIMO", "OBJECT=CN", "CN:TYPE=ANIMO", logOn("CN", "ONCOLLISIONFINISHED^WALK^BN", "x"),
            logOn("CN", "ONCOLLISIONFINISHED^BN", "q")});
    for (auto n : {"AN", "BN", "CN"}) e.animo(n)->attach(boxAnn());
    for (auto n : {"AN", "BN", "CN"}) e.run(std::string(n) + "^MONITORCOLLISION(FALSE)");
    // one move per tick: in RiKN a second queued entry would keep flag 1 (N 0x100b1d1e)
    e.run("BN^SETPOSITION(100,0)");
    e.eng.collisions().tick();
    e.run("CN^SETPOSITION(300,0)");
    e.eng.collisions().tick();
    // onCollision ends its first try in the other's name
    e.run("AN^SETPOSITION(95,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "c");
    // onCollisionFinished: ^WALK^AN, the own name
    e.run("AN^SETPOSITION(0,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "cs");
    // without ^WALK^<own name> the second try is ^<other>; ^WALK^<other> is never looked up
    e.clear();
    e.run("CN^SETPOSITION(95,0)");
    e.eng.collisions().tick();
    CHECK(e.eng.collisions().find(e.animo("CN"))->with.size() == 1);
    CHECK(e.logged() == "");
    e.run("CN^SETPOSITION(300,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "q");
}

TEST_CASE("ANIMO ONCOLLISION / ONCOLLISIONFINISHED without SIG^OTHER: this animo's name, then the other's (N 0x1002e5f0)") {
    // the CXArray gets getGraphicsObjectName(a) then (b): N 0x1002e643 / 0x1002e659, the same in
    // onCollisionFinished (N 0x1002e992 / 0x1002e9a7) and in W
    Env e;
    e.load({"OBJECT=AN", "AN:TYPE=ANIMO", "AN:ONCOLLISION={LOG^SET([LOG+$1+$2]);}",
            "AN:ONCOLLISIONFINISHED={LOG^SET([LOG+\"F\"+$1+$2]);}", "OBJECT=BN", "BN:TYPE=ANIMO"});
    for (auto n : {"AN", "BN"}) e.animo(n)->attach(boxAnn());
    for (auto n : {"AN", "BN"}) e.run(std::string(n) + "^MONITORCOLLISION(FALSE)");
    e.run("BN^SETPOSITION(100,0)");
    e.eng.collisions().tick();
    e.run("AN^SETPOSITION(95,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "ANBN");
    e.run("AN^SETPOSITION(0,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "ANBNFANBN");
}

TEST_CASE("ANIMO ONCOLLISION fallbacks: SIG^OTHER, then SIG") {
    // 0x100077f2: "ONCOLLISION^" + other, then onSignal("ONCOLLISION", [self, other])
    Env e;
    e.load({"OBJECT=AN", "AN:TYPE=ANIMO", logOn("AN", "ONCOLLISION^BN", "o"), logOn("AN", "ONCOLLISION", "p"),
            "OBJECT=BN", "BN:TYPE=ANIMO", "OBJECT=CN", "CN:TYPE=ANIMO"});
    for (auto n : {"AN", "BN", "CN"}) e.animo(n)->attach(boxAnn());
    for (auto n : {"AN", "BN", "CN"}) e.run(std::string(n) + "^MONITORCOLLISION(FALSE)");
    e.run("BN^SETPOSITION(100,0)");
    e.run("CN^SETPOSITION(200,0)");
    e.eng.collisions().tick();
    e.run("AN^SETPOSITION(95,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "o");
    e.run("AN^SETPOSITION(195,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "op");
    // REMOVEMONITORCOLLISION: no more signals
    e.run("AN^REMOVEMONITORCOLLISION()");
    e.run("AN^SETPOSITION(95,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "op");
}

TEST_CASE("ANIMO MONITORCOLLISION(TRUE): the moved animo's points against the other's frame alpha") {
    Env e;
    e.load({"OBJECT=AN", "AN:TYPE=ANIMO", logOn("AN", "ONCOLLISION", "c"), "OBJECT=BN", "BN:TYPE=ANIMO"});
    e.animo("AN")->attach(boxAnn());
    e.animo("BN")->attach(boxAnn(true, false));
    e.run("AN^MONITORCOLLISION(TRUE)");
    e.run("BN^MONITORCOLLISION(FALSE)");
    e.run("AN^SETPOSITION(5,5)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "");
    Env f;
    f.load({"OBJECT=AN", "AN:TYPE=ANIMO", logOn("AN", "ONCOLLISION", "c"), "OBJECT=BN", "BN:TYPE=ANIMO"});
    f.animo("AN")->attach(boxAnn());
    f.animo("BN")->attach(boxAnn(true, true));
    f.run("AN^MONITORCOLLISION(TRUE)");
    f.run("BN^MONITORCOLLISION(FALSE)");
    f.run("AN^SETPOSITION(5,5)");
    f.eng.collisions().tick();
    CHECK(f.logged() == "c");
}

TEST_CASE("IMAGE ONCOLLISION: MONITORCOLLISION property or method, SIG^OTHER then SIG") {
    // CMC_Image ctor 0x10004c14 (+0x68/+0x69), monitorCollision 0x10002e00, onCollision 0x10005abf,
    // onCollisionFinished 0x1000144c, SetPosition 0x100076f8 / Move 0x1000555b
    Env e;
    e.img("I.IMG", 10, 10);
    e.load({"OBJECT=IM", "IM:TYPE=IMAGE", "IM:FILENAME=I.IMG", "IM:MONITORCOLLISION=TRUE",
            logOn("IM", "ONCOLLISION^AN", "i"), logOn("IM", "ONCOLLISIONFINISHED", "f"), "OBJECT=AN", "AN:TYPE=ANIMO"});
    auto* im = static_cast<objects::Image*>(e.scene.getObject("IM"));
    REQUIRE(e.eng.collisions().find(im));
    // the property path: +0x140 = MONITORCOLLISIONALPHA, so SETPOSITION does not queue yet
    CHECK(!im->monitorCollisions);
    e.animo("AN")->attach(boxAnn());
    e.run("AN^MONITORCOLLISION(FALSE)");
    e.run("AN^SETPOSITION(100,0)");
    e.eng.collisions().tick();
    e.run("IM^SETPOSITION(95,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "");
    CHECK(e.eng.collisions().find(im)->with.empty());
    e.run("IM^MONITORCOLLISION(FALSE)");
    CHECK(im->monitorCollisions);
    e.run("IM^MOVE(1,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "i");
    e.run("IM^SETPOSITION(0,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "if");
    e.run("IM^REMOVEMONITORCOLLISION()");
    CHECK(!im->monitorCollisions);
    CHECK(!e.eng.collisions().find(im)->active);
}

TEST_CASE("VIRTUALGRAPHICSOBJECT collisions: monitored and tracked, its handlers are empty") {
    // CMC_VirtualGraphicsObject::onCollision 0x1000150f does nothing; the other side is not told
    Env e;
    e.load({"OBJECT=V", "V:TYPE=VIRTUALGRAPHICSOBJECT", "OBJECT=AN", "AN:TYPE=ANIMO", logOn("AN", "ONCOLLISION", "a")});
    auto* v = static_cast<objects::VirtualGfx*>(e.scene.getObject("V"));
    v->w = v->h = 10;
    e.animo("AN")->attach(boxAnn());
    e.run("AN^MONITORCOLLISION(FALSE)");
    e.run("V^MONITORCOLLISION(FALSE)");
    e.run("V^SETPOSITION(5,5)");
    e.eng.collisions().tick();
    REQUIRE(e.eng.collisions().find(v));
    CHECK(e.eng.collisions().find(v)->with.size() == 1);
    CHECK(e.logged() == "");
}

TEST_CASE("collision objects leave the inspector when destroyed") {
    Env e;
    e.load({"OBJECT=AN", "AN:TYPE=ANIMO", "OBJECT=BN", "BN:TYPE=ANIMO"});
    e.animo("AN")->attach(boxAnn());
    e.animo("BN")->attach(boxAnn());
    e.run("AN^MONITORCOLLISION(FALSE)");
    e.run("BN^MONITORCOLLISION(FALSE)");
    e.run("AN^SETPOSITION(1,1)");
    e.eng.collisions().tick();
    auto* bn = e.animo("BN");
    CHECK(e.eng.collisions().find(e.animo("AN"))->with.size() == 1);
    e.scene.removeObject(bn);
    CHECK(!e.eng.collisions().find(bn));
    CHECK(e.eng.collisions().find(e.animo("AN"))->with.empty());
    e.run("AN^SETPOSITION(2,2)");
    e.eng.collisions().tick();
}

TEST_CASE("IMAGE ONCOLLISION without SIG^OTHER: the moved image's name, then the other's") {
    // fixed; unreachable in RiKN/RiKwA: no IMAGE is monitored (MONITORCOLLISION and ...ALPHA FALSE in
    // every IMAGE element, no ^MONITORCOLLISION( on an IMAGE) and neither game has a plain ONCOLLISION
    // or ONCOLLISIONFINISHED handler. onCollision body 0x10062780 / 0x10062940 adds
    // getGraphicsObjectName(arg1, the moved image) to the array first, then the other's
    Env e;
    e.img("I.IMG", 10, 10);
    e.load({"OBJECT=IM", "IM:TYPE=IMAGE", "IM:FILENAME=I.IMG", "IM:ONCOLLISION={LOG^SET([LOG+$1+$2]);}",
            "IM:ONCOLLISIONFINISHED={LOG^SET([LOG+\"F\"+$1+$2]);}", "OBJECT=AN", "AN:TYPE=ANIMO"});
    e.animo("AN")->attach(boxAnn());
    e.run("AN^MONITORCOLLISION(FALSE)");
    e.run("AN^SETPOSITION(100,0)");
    e.run("IM^MONITORCOLLISION(FALSE)");
    e.eng.collisions().tick();
    e.run("IM^SETPOSITION(95,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "IMAN");
    e.run("IM^SETPOSITION(0,0)");
    e.eng.collisions().tick();
    CHECK(e.logged() == "IMANFIMAN");
}
