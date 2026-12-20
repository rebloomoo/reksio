// ANIMO runner methods against CMC_Animo_Runner / CAnimo in the dll
#include <doctest.h>

#include <cstring>
#include <functional>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/resources.h"
#include "engine/random.h"
#include "objects/animo.h"
#include "objects/canvasobserver.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/image.h"
#include "objects/scroll.h"
#include "objects/sequence.h"
#include "audio/pcm.h"
#include "objects/variable.h"
#include "platform/touchtoggle.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;

namespace {
void wr16(std::vector<uint8_t>& r, size_t o, uint16_t v) {
    r[o] = (uint8_t)(v & 0xff);
    r[o + 1] = (uint8_t)(v >> 8);
}

// images: 10x7 at (2,5), 20x9 at (-3,4), 4x3 at (0,0)
// events: WALK 0,1,2 (frame offsets (1,3) (0,0) (0,-2), frames named W0 W1 W2), LOOP 2,1,0,1
// looping 1..2, ONE 1, EMPTY
std::shared_ptr<engine::AnnData> testAnn() {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    auto img = [&](int w, int h, int x, int y) {
        formats::AnnImage im;
        im.w = w;
        im.h = h;
        im.x = x;
        im.y = y;
        d->file.images.push_back(im);
    };
    img(10, 7, 2, 5);
    img(20, 9, -3, 4);
    img(4, 3, 0, 0);
    struct Off {
        int dx, dy;
    };
    auto ev = [&](const char* name, std::vector<int> imgs, std::vector<Off> offs, int loopStart, int loopEnd,
                  std::vector<std::string> names = {}) {
        formats::AnnEvent e;
        e.name = name;
        e.raw.assign(0x43, 0);
        e.raw[0x20] = (uint8_t)imgs.size();
        wr16(e.raw, 0x26, (uint16_t)loopStart);
        wr16(e.raw, 0x28, (uint16_t)loopEnd);
        e.raw[0x36] = 0xff;
        for (size_t i = 0; i < imgs.size(); i++) {
            e.imageIndex.push_back(imgs[i]);
            formats::AnnFrameRef r;
            if (i < offs.size()) {
                r.dx = (int16_t)offs[i].dx;
                r.dy = (int16_t)offs[i].dy;
            }
            if (i < names.size()) {
                r.name = names[i];
                r.namePtr = 1;
            }
            e.frames.push_back(r);
        }
        d->file.events.push_back(e);
    };
    ev("WALK", {0, 1, 2}, {{1, 3}, {0, 0}, {0, -2}}, 0, 0, {"W0", "W1", "W2"});
    ev("LOOP", {2, 1, 0, 1}, {}, 1, 2);
    ev("ONE", {1}, {}, 0, 0);
    ev("EMPTY", {}, {}, 0, 0);
    return d;
}

// pixels: image 0 4x3 at (2,5) px 100..111, alpha 0 255 20 30 .. 110; image 1 2x2 at (0,0)
// px 7 8 9 7 without alpha; image 2 3x2 at (1,1) px 1..6, alpha 255 255 255 0 0 0
// events: A 0, B 1, C 2
std::shared_ptr<engine::AnnData> pixAnn() {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    auto img = [&](int w, int h, int x, int y, std::vector<uint16_t> px, std::vector<uint8_t> alpha) {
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
        im.packed.alpha = alpha;
        d->file.images.push_back(im);
    };
    img(4, 3, 2, 5, {100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111},
        {0, 255, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110});
    img(2, 2, 0, 0, {7, 8, 9, 7}, {});
    img(3, 2, 1, 1, {1, 2, 3, 4, 5, 6}, {255, 255, 255, 0, 0, 0});
    auto ev = [&](const char* name, int image) {
        formats::AnnEvent e;
        e.name = name;
        e.raw.assign(0x43, 0);
        e.raw[0x20] = 1;
        e.raw[0x36] = 0xff;
        e.imageIndex.push_back(image);
        e.frames.push_back({});
        d->file.events.push_back(e);
    };
    ev("A", 0);
    ev("B", 1);
    ev("C", 2);
    return d;
}

// a button: image 0 10x10 at (0,0), image 1 4x4 at (0,0); events ONNOEVENT, ONFOCUSON, ONFOCUSOFF
// one frame each, ONCLICK two frames
std::shared_ptr<engine::AnnData> buttonAnn() {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    for (int s : {10, 4}) {
        formats::AnnImage im;
        im.w = im.h = s;
        d->file.images.push_back(im);
    }
    auto ev = [&](const char* name, std::vector<int> imgs) {
        formats::AnnEvent e;
        e.name = name;
        e.raw.assign(0x43, 0);
        e.raw[0x20] = (uint8_t)imgs.size();
        e.raw[0x36] = 0xff;
        e.imageIndex = imgs;
        e.frames.resize(imgs.size());
        d->file.events.push_back(e);
    };
    ev("ONNOEVENT", {0});
    ev("ONFOCUSON", {0});
    ev("ONFOCUSOFF", {0});
    ev("ONCLICK", {1, 1});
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
    objects::Animo* an;
    explicit Env(bool withData = true, std::vector<std::string> extra = {},
                 std::function<void(Env&)> before = nullptr) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto lv = std::make_unique<objects::Variable>(&scene, "LOG", script::VType::Str);
        log = static_cast<objects::Variable*>(scene.adopt(std::move(lv)));
        if (before) before(*this);
        std::vector<std::string> lines = {"OBJECT=AN", "AN:TYPE=ANIMO", "AN:ONFRAMECHANGED={LOG^SET([LOG+\"c\"]);}",
                                          "AN:ONFINISHED={LOG^SET([LOG+\"f\"]);}"};
        lines.insert(lines.end(), extra.begin(), extra.end());
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
        an = static_cast<objects::Animo*>(scene.getObject("AN"));
        REQUIRE(an);
        if (withData) an->attach(testAnn());
        clear();
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    int i(const std::string& s) { return run(s).i; }
    std::string logged() const { return log->value().s; }
    void clear() { run("LOG^SET(\"\")"); }
    objects::Animo* animo(const std::string& n) { return static_cast<objects::Animo*>(scene.getObject(n)); }
    // a file the resources hand out without touching the disk
    void provide(const std::string& file, std::shared_ptr<engine::AnnData> d) {
        engine::Resources::Prepared p;
        p.anns.push_back({engine::resolveFile(file, scene.fileDir()), d});
        eng.resources().adopt(p);
        keep.push_back(d);
    }
    std::vector<std::shared_ptr<engine::AnnData>> keep;
};
}

TEST_CASE("ANIMO HIDE: only Visible(false), playing and the frame stay, no signal") {
    // CMC_Animo_Runner::hide 0x10030580 -> CAnimo6::hide 0x100031a2
    Env e;
    e.run("AN^SHOW()");
    e.run("AN^PLAY(\"WALK\")");
    e.run("AN^NEXTFRAME()");
    e.clear();
    auto r = e.run("AN^HIDE()");
    CHECK(r.type == script::VType::None);
    CHECK(!e.run("AN^ISVISIBLE()").b);
    CHECK(e.run("AN^ISPLAYING()").b);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 1);
    CHECK(e.logged() == "");
}

TEST_CASE("ANIMO GETPOSITIONY: no argument GetPosition (global + image + frame offset), any argument getPosition") {
    // getPositionY 0x10003562: vtable 0xd8 CAnimo::GetPosition 0x100063c0 / 0xd4 getPosition 0x10002171
    Env e;
    e.run("AN^SETPOSITION(10,20)");
    CHECK(e.i("AN^GETPOSITIONY()") == 20 + 5 + 3);
    CHECK(e.i("AN^GETPOSITIONY(1)") == 20);
    e.run("AN^SETFRAME(0,2)");
    CHECK(e.i("AN^GETPOSITIONY()") == 20 + 0 - 2);
    // no frame yet: GetPosition is (0,0), getPosition still the global one
    Env n(false);
    n.run("AN^SETPOSITION(10,20)");
    CHECK(n.i("AN^GETPOSITIONY()") == 0);
    CHECK(n.i("AN^GETPOSITIONY(0)") == 20);
}

TEST_CASE("ANIMO GETWIDTH: CGraphicsObject::Width, the current frame image's width") {
    // getWidth 0x10003f8a -> Width 0x10004b06 (+0x38, set by updateWithCurrentFrame 0x100015ff)
    Env e;
    CHECK(e.i("AN^GETWIDTH()") == 10);
    e.run("AN^SETFRAME(0,1)");
    CHECK(e.i("AN^GETWIDTH()") == 20);
    Env n(false);
    CHECK(n.i("AN^GETWIDTH()") == 0);
}

TEST_CASE("ANIMO GETHEIGHT: CGraphicsObject::Height, the current frame image's height") {
    // getHeight 0x10002360 -> Height 0x10004516 (+0x3c)
    Env e;
    CHECK(e.i("AN^GETHEIGHT()") == 7);
    e.run("AN^SETFRAME(0,2)");
    CHECK(e.i("AN^GETHEIGHT()") == 3);
    Env n(false);
    CHECK(n.i("AN^GETHEIGHT()") == 0);
}

TEST_CASE("ANIMO NEXTFRAME: CAnimo::Next, end stops with ONFINISHED, 0x800000 chains, loops wrap") {
    // nextFrame 0x1000533a -> vtable 0x160 CAnimo::Next 0x1000570e
    Env e;
    auto r = e.run("AN^NEXTFRAME()");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 1);
    CHECK(e.i("AN^GETFRAME()") == 1);
    e.run("AN^NEXTFRAME()");
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 2);
    CHECK(e.logged() == "cc");
    // last frame, no chaining flag: stop(true), the frame stays
    e.clear();
    e.run("AN^NEXTFRAME()");
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 2);
    CHECK(e.logged() == "f");
    // chaining flag: the next event if it has frames
    e.an->flags |= 0x800000;
    e.clear();
    e.run("AN^NEXTFRAME()");
    CHECK(e.i("AN^GETEVENTNUMBER()") == 1);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 0);
    CHECK(e.logged() == "c");
    // next event empty: the same frame is set again
    e.run("AN^SETFRAME(2,0)");
    e.clear();
    e.run("AN^NEXTFRAME()");
    CHECK(e.i("AN^GETEVENTNUMBER()") == 2);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 0);
    CHECK(e.logged() == "c");
    // loop 1..2, endless: past the loop end goes back to the loop start
    e.run("AN^SETFRAME(1,1)");
    e.run("AN^NEXTFRAME()");
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 2);
    e.run("AN^NEXTFRAME()");
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 1);
    // nothing loaded: no frame, nothing happens
    Env n(false);
    n.run("AN^NEXTFRAME()");
    CHECK(n.i("AN^GETFRAME()") == -1);
    CHECK(n.logged() == "");
}

TEST_CASE("ANIMO PREVFRAME: CAnimo::Prev, before frame 0 stops with ONFINISHED, loops wrap to the end") {
    // prevFrame 0x10005376 -> vtable 0x15c CAnimo::Prev 0x10002e5f
    Env e;
    e.run("AN^SETFRAME(0,2)");
    e.clear();
    auto r = e.run("AN^PREVFRAME()");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 1);
    e.run("AN^PREVFRAME()");
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 0);
    CHECK(e.logged() == "cc");
    e.clear();
    e.run("AN^PREVFRAME()");
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 0);
    CHECK(e.logged() == "f");
    // loop 1..2: below the loop start goes to the loop end
    e.run("AN^SETFRAME(1,2)");
    e.run("AN^PREVFRAME()");
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 1);
    e.run("AN^PREVFRAME()");
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 2);
}

TEST_CASE("ANIMO SETFPS: integer parameter, below 1 becomes 1") {
    // setFPS 0x100321e0 (thunk 0x10005718): +0x244 = max(1, value)
    Env e;
    auto r = e.run("AN^SETFPS(7)");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETFPS()") == 7);
    e.run("AN^SETFPS(0)");
    CHECK(e.i("AN^GETFPS()") == 1);
    e.run("AN^SETFPS(-5)");
    CHECK(e.i("AN^GETFPS()") == 1);
    e.run("AN^SETFPS(25)");
    CHECK(e.i("AN^GETFPS()") == 25);
}

TEST_CASE("ANIMO GETCURRFRAMEPOSY: the frame image's own y, no global or event offset") {
    // getCurrFramePositionY 0x10001258 -> getCurrFramePosition 0x100071e9 -> CFrame::GetPosition 0x10007158
    Env e;
    e.run("AN^SETPOSITION(10,20)");
    CHECK(e.i("AN^GETCURRFRAMEPOSY()") == 5);
    e.run("AN^SETFRAME(0,1)");
    CHECK(e.i("AN^GETCURRFRAMEPOSY()") == 4);
    Env n(false);
    CHECK(n.i("AN^GETCURRFRAMEPOSY()") == 0);
}

TEST_CASE("ANIMO GETCENTERY: GetPosition().y + Size().cy / 2") {
    // getCenterY 0x10032490 (thunk 0x10002248)
    Env e;
    e.run("AN^SETPOSITION(10,20)");
    CHECK(e.i("AN^GETCENTERY()") == 28 + 7 / 2);
    // always the drawn position, an argument changes nothing
    CHECK(e.i("AN^GETCENTERY(1)") == 28 + 3);
    e.run("AN^SETPOSITION(0,-40)");
    CHECK(e.i("AN^GETCENTERY()") == -32 + 3);
}

TEST_CASE("ANIMO GETNOE: number of events") {
    // getNOE 0x1000547f: +0x21c
    Env e;
    CHECK(e.i("AN^GETNOE()") == 4);
    Env n(false);
    CHECK(n.i("AN^GETNOE()") == 0);
}

TEST_CASE("ANIMO GETNOFINEVENT: 0 without argument, integer by index (-1 current), else by name") {
    // getNOFInEvent 0x1000113b -> GetNOFInEvent(int) 0x10004c78 / (CXString) 0x100044bc
    Env e;
    CHECK(e.i("AN^GETNOFINEVENT()") == 0);
    CHECK(e.i("AN^GETNOFINEVENT(0)") == 3);
    CHECK(e.i("AN^GETNOFINEVENT(1)") == 4);
    CHECK(e.i("AN^GETNOFINEVENT(3)") == 0);
    e.run("AN^SETFRAME(1,0)");
    CHECK(e.i("AN^GETNOFINEVENT(-1)") == 4);
    CHECK(e.i("AN^GETNOFINEVENT(\"one\")") == 1);
    CHECK(e.i("AN^GETNOFINEVENT(\"WALK\")") == 3);
    CHECK(e.i("AN^GETNOFINEVENT(\"nope\")") == 0);
}

TEST_CASE("ANIMO GETCFRAMEINEVENT: the frame index inside the current event") {
    // getCFrameInEvent 0x1000668b: +0x1ec
    Env e;
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 0);
    e.run("AN^SETFRAME(1,3)");
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 3);
    CHECK(e.i("AN^GETFRAME()") == 1);
}

TEST_CASE("ANIMO GETENDX: Width + GetPosition().x, or getPosition().x with an argument") {
    // getEndX 0x10003a0d
    Env e;
    e.run("AN^SETPOSITION(10,20)");
    CHECK(e.i("AN^GETENDX()") == 10 + 2 + 1 + 10);
    CHECK(e.i("AN^GETENDX(1)") == 10 + 10);
    e.run("AN^SETFRAME(0,1)");
    CHECK(e.i("AN^GETENDX()") == 10 - 3 + 20);
}

TEST_CASE("ANIMO GETENDY: Height + GetPosition().y, or getPosition().y with an argument") {
    // getEndY 0x10002f31
    Env e;
    e.run("AN^SETPOSITION(10,20)");
    CHECK(e.i("AN^GETENDY()") == 20 + 5 + 3 + 7);
    CHECK(e.i("AN^GETENDY(1)") == 20 + 7);
    e.run("AN^SETFRAME(0,2)");
    CHECK(e.i("AN^GETENDY()") == 20 - 2 + 3);
}

#include <sys/wait.h>
#include <unistd.h>
#include <csignal>
#include "objects/behaviour.h"
// runs fn in a child with strict mode on; true when it aborted (strictCrash)
static bool abortsInStrictMode(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);  // keep the FILE alive: strictCrash still prints to it
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}

TEST_CASE("ANIMO SHOW: CAnimo6::show loads a not yet loaded file on the same player, then Visible(true)") {
    // show 0x100033a5 -> CPlayable+0xa0 CAnimo6::show 0x1000609b -> CAnimo::Load(CXString) 0x100020bd
    std::shared_ptr<engine::AnnData> d = testAnn();
    Env e(false, {"AN:FILENAME=T.ANN", "AN:PRELOAD=FALSE"}, [&](Env& x) { x.provide("T.ANN", d); });
    CHECK(e.i("AN^GETNOE()") == 0);
    CHECK(!e.run("AN^ISVISIBLE()").b);
    e.run("AN^SETPOSITION(10,20)");
    auto r = e.run("AN^SHOW()");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETNOE()") == 4);
    CHECK(e.run("AN^ISVISIBLE()").b);
    // the position belongs to the player, which stays
    CHECK(e.i("AN^GETPOSITIONX(1)") == 10);
    CHECK(e.i("AN^GETFRAME()") == 0);
    // loaded already: nothing is reloaded, the frame stays
    e.run("AN^SETFRAME(0,2)");
    e.run("AN^HIDE()");
    e.run("AN^SHOW()");
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 2);
}

TEST_CASE("ANIMO HIDE with FLUSHAFTERPLAYED: CAnimo::Flush frees the frames, SHOW loads them again") {
    // hide 0x10005eac -> CAnimo6::hide 0x100031a2: releaseAfterUse -> CAnimo6::flush 0x100030df ->
    // CAnimo::Flush 0x100a7f40, then Visible(false)
    std::shared_ptr<engine::AnnData> d = testAnn();
    Env e(false, {"AN:FILENAME=T.ANN", "AN:FLUSHAFTERPLAYED=TRUE", "AN:VISIBLE=TRUE"},
          [&](Env& x) { x.provide("T.ANN", d); });
    CHECK(e.i("AN^GETNOE()") == 4);
    e.run("AN^SETPOSITION(10,20)");
    e.run("AN^PLAY(\"LOOP\")");
    e.run("AN^HIDE()");
    CHECK(!e.run("AN^ISVISIBLE()").b);
    CHECK(!e.an->loaded());
    CHECK(e.i("AN^GETNOE()") == 0);
    CHECK(e.i("AN^GETFRAME()") == -1);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == -1);
    CHECK(e.i("AN^GETPOSITIONX(1)") == 0);
    CHECK(!e.run("AN^ISPLAYING()").b);
    e.run("AN^SHOW()");
    CHECK(e.an->loaded());
    CHECK(e.i("AN^GETNOE()") == 4);
    CHECK(e.i("AN^GETFRAME()") == 0);
    // VISIBLE=FALSE runs hide() in the ctor: flushed right away
    Env f(false, {"AN:FILENAME=T.ANN", "AN:FLUSHAFTERPLAYED=TRUE"}, [&](Env& x) { x.provide("T.ANN", d); });
    CHECK(!f.an->loaded());
    // without the property the frames stay
    Env k(false, {"AN:FILENAME=T.ANN", "AN:VISIBLE=TRUE"}, [&](Env& x) { x.provide("T.ANN", d); });
    k.run("AN^HIDE()");
    CHECK(k.an->loaded());
}

TEST_CASE("ANIMO SETFPS without an argument: 1 by default, the dll's crash in strict mode") {
    // setFPS 0x10005718: getParameterInteger(0) 0x1000605f past the vector
    Env e;
    e.run("AN^SETFPS()");
    CHECK(e.i("AN^GETFPS()") == 1);
#ifndef _WIN32
    CHECK(abortsInStrictMode([&] { e.run("AN^SETFPS()"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^SETFPS(5)"); }));
#endif
}

TEST_CASE("ANIMO GETNOFINEVENT past the events: 0 by default, the dll's crash in strict mode") {
    // getNOFInEvent 0x1000113b -> GetNOFInEvent(int) 0x10004c78 reads +0x1dc unchecked
    Env e;
    CHECK(e.i("AN^GETNOFINEVENT(4)") == 0);
    CHECK(e.i("AN^GETNOFINEVENT(-2)") == 0);
#ifndef _WIN32
    CHECK(abortsInStrictMode([&] { e.run("AN^GETNOFINEVENT(4)"); }));
    CHECK(abortsInStrictMode([&] { e.run("AN^GETNOFINEVENT(-2)"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^GETNOFINEVENT(3)"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^GETNOFINEVENT(-1)"); }));
#endif
}

TEST_CASE("ANIMO PAUSE: CAnimo::Pause only while playing, no signal") {
    // pause 0x10004750 -> CAnimo::pause 0x10005bfa -> Pause 0x10006cbc (+0x238 0 -> 2)
    Env e;
    auto r = e.run("AN^PAUSE()");
    CHECK(r.type == script::VType::None);
    CHECK(e.an->state == 1);
    e.run("AN^PLAY(\"WALK\")");
    e.clear();
    e.run("AN^PAUSE()");
    CHECK(e.an->state == 2);
    CHECK(!e.run("AN^ISPLAYING()").b);
    CHECK(e.logged() == "");
}

TEST_CASE("ANIMO RESUME: CAnimo::Resume only from paused, no signal") {
    // resume 0x100051eb -> CAnimo::resume 0x10003b9d -> Resume 0x10004fc5 (+0x238 2 -> 0)
    Env e;
    e.run("AN^RESUME()");
    CHECK(e.an->state == 1);
    e.run("AN^PLAY(\"WALK\")");
    e.run("AN^PAUSE()");
    e.clear();
    auto r = e.run("AN^RESUME()");
    CHECK(r.type == script::VType::None);
    CHECK(e.run("AN^ISPLAYING()").b);
    CHECK(e.logged() == "");
}

TEST_CASE("ANIMO SETPOSITION: SetGlobalPosition, the anchor is subtracted") {
    // setPosition 0x10006efb -> CAnimo::setPosition 0x10001fe6 -> SetGlobalPosition 0x1000631b
    Env e;
    auto r = e.run("AN^SETPOSITION(10,20)");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETPOSITIONX(1)") == 10);
    CHECK(e.i("AN^GETPOSITIONY(1)") == 20);
    e.run("AN^SETANCHOR(3,4)");
    e.run("AN^SETPOSITION(10,20)");
    CHECK(e.i("AN^GETPOSITIONX(1)") == 7);
    CHECK(e.i("AN^GETPOSITIONY(1)") == 16);
}

TEST_CASE("ANIMO MOVE: CAnimo::Move adds to the global position, no anchor") {
    // move 0x1000500b -> vtable 0x6c CAnimo::Move 0x10002f68
    Env e;
    e.run("AN^SETANCHOR(3,4)");
    e.run("AN^SETPOSITION(10,20)");
    auto r = e.run("AN^MOVE(5,-6)");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETPOSITIONX(1)") == 12);
    CHECK(e.i("AN^GETPOSITIONY(1)") == 10);
}

TEST_CASE("ANIMO LOAD: same file keeps the player, another gets a fresh one, off the canvas without observer") {
    // load 0x10004692 -> CMC_Animo::load(name, true) 0x1002f070
    std::shared_ptr<engine::AnnData> t = testAnn(), u = pixAnn();
    Env e(false, {"AN:FILENAME=T.ANN", logOn("AN", "ONSTARTED", "s")}, [&](Env& x) {
        x.provide("T.ANN", t);
        x.provide("U.ANN", u);
    });
    CHECK(e.i("AN^GETNOE()") == 4);
    e.run("AN^SETPOSITION(10,20)");
    // equalsIgnoreCase on the file name: nothing happens
    auto r = e.run("AN^LOAD(\"t.ann\")");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETPOSITIONX(1)") == 10);
    // another file: a new player, position and state from scratch
    e.run("AN^LOAD(\"U.ANN\")");
    CHECK(e.i("AN^GETNOE()") == 3);
    CHECK(e.i("AN^GETPOSITIONX(1)") == 0);
    CHECK(e.run("AN^ISVISIBLE()").b);
    // not on the canvas: the new player has no CMC_Animo observer until PLAY(name) adds it
    e.clear();
    e.run("AN^PLAY()");
    CHECK(e.logged() == "");
    e.run("AN^PLAY(\"B\")");
    CHECK(e.logged() == "cs");
    // on the canvas the slot and priority survive and the observer is set
    e.eng.canvas().put(e.an, 7);
    e.run("AN^LOAD(\"T.ANN\")");
    CHECK(e.i("AN^GETPRIORITY()") == 7);
    e.clear();
    e.run("AN^PLAY()");
    CHECK(e.logged() == "cs");
}

TEST_CASE("ANIMO CLEARCLIPPING: SetClippingRect(0, 0, 0, 0), the bounding box is whole again") {
    // clearClipping 0x100025f9
    Env e;
    e.run("AN^SETCLIPPING(0,0,4,2)");
    auto r = e.run("AN^CLEARCLIPPING()");
    CHECK(r.type == script::VType::None);
    auto b = e.an->boundingBox();
    CHECK(b.x0 == 3);
    CHECK(b.y0 == 8);
    CHECK(b.x1 == 13);
    CHECK(b.y1 == 15);
}

TEST_CASE("CAnimo::GetBoundingBox (0x100ad0b0): the image is tested <= the count") {
    Env e;
    int n = e.an->numImages();
    REQUIRE(n > 0);
    e.an->image = n - 1;
    CHECK(e.an->boundingBox().x1 > e.an->boundingBox().x0);
    // +0x214 == +0x210 reads +0x228[count]: the empty rect, strictCrash
    e.an->image = n;
    auto b = e.an->boundingBox();
    CHECK(b.x0 == 0);
    CHECK(b.x1 == 0);
    CHECK(abortsInStrictMode([&] { e.an->boundingBox(); }));
    e.an->image = n + 1;
    CHECK(!abortsInStrictMode([&] { e.an->boundingBox(); }));
}

TEST_CASE("CAnimo::Set (0x100ad360): only img < count is tested, a negative one is a crash") {
    Env e;
    int n = e.an->numImages();
    REQUIRE(n > 0);
    e.an->set(n - 1, false);
    CHECK(e.an->image == n - 1);
    // img >= count: nothing, in the dll too
    e.an->set(n, false);
    CHECK(e.an->image == n - 1);
    CHECK(!abortsInStrictMode([&] { e.an->set(n, false); }));
    // negative: the dll writes it and updateWithCurrentFrame reads frames[-1]; guarded
    e.an->set(-1, false);
    CHECK(e.an->image == n - 1);
    CHECK(abortsInStrictMode([&] { e.an->set(-1, false); }));
}

TEST_CASE("ANIMO SETCLIPPING: four ints or another object's bounding box, relative to GetPosition") {
    // setClipping 0x10001af5; GetBoundingBox 0x10005c1d offsets the rect by GetPosition
    Env e(true, {"OBJECT=BN", "BN:TYPE=ANIMO"});
    e.run("AN^SETPOSITION(10,20)");
    auto r = e.run("AN^SETCLIPPING(1,2,4,6)");
    CHECK(r.type == script::VType::None);
    CHECK(e.an->clip.x0 == 1);
    CHECK(e.an->clip.y1 == 6);
    auto b = e.an->boundingBox();
    CHECK(b.x0 == 13 + 1);
    CHECK(b.y0 == 28 + 2);
    CHECK(b.x1 == 13 + 4);
    CHECK(b.y1 == 28 + 6);
    // the width is the frame's, untouched
    CHECK(e.i("AN^GETWIDTH()") == 10);
    // an object: its screen rect used as the relative one
    e.animo("BN")->attach(testAnn());
    e.run("BN^SETPOSITION(1,1)");
    e.run("AN^SETCLIPPING(\"BN\")");
    CHECK(e.an->clip.x0 == 4);
    CHECK(e.an->clip.y0 == 9);
    CHECK(e.an->clip.x1 == 14);
    CHECK(e.an->clip.y1 == 16);
    // a name that is no graphics object clears it
    e.run("AN^SETCLIPPING(\"NOPE\")");
    CHECK(e.an->clip.x1 == 0);
    CHECK(e.an->boundingBox().x1 == 23);
}

TEST_CASE("ANIMO PLAY: no argument restarts the current event, a name plays that event at frame 0") {
    // play 0x10007635: CPlayable::play -> CAnimo::play 0x100013c5 = Play(+0x220, 0, 15);
    // Play(CXString, 0, 15) 0x10001992 -> resolveEventName -> Play(_animoevent) 0x10003c01
    Env e(true, {logOn("AN", "ONSTARTED", "s")});
    e.run("AN^HIDE()");
    auto r = e.run("AN^PLAY(\"loop\")");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETEVENTNUMBER()") == 1);
    CHECK(e.run("AN^ISPLAYING()").b);
    CHECK(e.run("AN^ISVISIBLE()").b);
    // the frame first (ONFRAMECHANGED), then ONSTARTED
    CHECK(e.logged() == "cs");
    e.run("AN^NEXTFRAME()");
    e.clear();
    e.run("AN^PLAY()");
    CHECK(e.i("AN^GETEVENTNUMBER()") == 1);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 0);
    CHECK(e.logged() == "cs");
    // unknown names and empty events do nothing
    e.clear();
    e.run("AN^PLAY(\"NOPE\")");
    e.run("AN^PLAY(\"EMPTY\")");
    CHECK(e.logged() == "");
    CHECK(e.i("AN^GETEVENTNUMBER()") == 1);
}

TEST_CASE("ANIMO SETFRAME: two arguments event (int or getFrameNo name) and frame (int or name), else SetFrame") {
    // setFrame 0x10005777: SetEventFrame(int, int) 0x10007798 / (int, CXString) 0x10006edd,
    // one or no argument CAnimo::SetFrame 0x10002bf3 (raw image, no signal)
    Env e;
    auto r = e.run("AN^SETFRAME(0,2)");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 2);
    CHECK(e.logged() == "c");
    e.run("AN^SETFRAME(\"loop\",1)");
    CHECK(e.i("AN^GETEVENTNUMBER()") == 1);
    CHECK(e.i("AN^GETFRAME()") == 1);
    e.run("AN^SETFRAME(0,\"w1\")");
    CHECK(e.i("AN^GETEVENTNUMBER()") == 0);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 1);
    // a missing event name is event 0
    e.run("AN^SETFRAME(2,0)");
    e.run("AN^SETFRAME(\"NOPE\",2)");
    CHECK(e.i("AN^GETEVENTNUMBER()") == 0);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 2);
    e.clear();
    e.run("AN^SETFRAME(1)");
    CHECK(e.i("AN^GETFRAME()") == 1);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 2);
    CHECK(e.i("AN^GETWIDTH()") == 20);
    CHECK(e.logged() == "");
    e.run("AN^SETFRAME()");
    CHECK(e.i("AN^GETFRAME()") == 0);
    e.run("AN^SETFRAME(3)");
    CHECK(e.i("AN^GETFRAME()") == 0);
}

TEST_CASE("ANIMO STOP: Stop() while playing, ONFINISHED unless the argument is false") {
    // stop 0x100072d9 -> CAnimo::stop(bool) 0x1000248c (Stop 0x10006b81 -> StopNoNotify 0x100075d1)
    Env e;
    e.run("AN^PLAY(\"WALK\")");
    e.clear();
    auto r = e.run("AN^STOP()");
    CHECK(r.type == script::VType::None);
    CHECK(!e.run("AN^ISPLAYING()").b);
    CHECK(e.logged() == "f");
    e.run("AN^PLAY(\"WALK\")");
    e.clear();
    e.run("AN^STOP(FALSE)");
    CHECK(!e.run("AN^ISPLAYING()").b);
    CHECK(e.logged() == "");
    // not playing: the signal still fires
    e.run("AN^STOP(TRUE)");
    CHECK(e.logged() == "f");
}

TEST_CASE("ANIMO ISPLAYING: status 0, an argument also compares the current event name") {
    // isPlaying 0x10005f6a: CAnimo::isPlaying 0x10003f7b, then GetEventName equalsIgnoreCase
    Env e;
    CHECK(!e.run("AN^ISPLAYING()").b);
    CHECK(!e.run("AN^ISPLAYING(\"WALK\")").b);
    e.run("AN^PLAY(\"LOOP\")");
    CHECK(e.run("AN^ISPLAYING()").type == script::VType::Bool);
    CHECK(e.run("AN^ISPLAYING()").b);
    CHECK(e.run("AN^ISPLAYING(\"loop\")").b);
    CHECK(!e.run("AN^ISPLAYING(\"WALK\")").b);
    CHECK(e.run("AN^ISPLAYING(1)").b);
    CHECK(!e.run("AN^ISPLAYING(0)").b);
}

TEST_CASE("ANIMO GETPOSITIONX: no argument GetPosition, any argument getPosition") {
    // getPositionX 0x10001d02: vtable 0xd8 / 0xd4
    Env e;
    e.run("AN^SETPOSITION(10,20)");
    CHECK(e.i("AN^GETPOSITIONX()") == 10 + 2 + 1);
    CHECK(e.i("AN^GETPOSITIONX(0)") == 10);
    e.run("AN^SETFRAME(0,1)");
    CHECK(e.i("AN^GETPOSITIONX()") == 10 - 3);
    Env n(false);
    n.run("AN^SETPOSITION(10,20)");
    CHECK(n.i("AN^GETPOSITIONX()") == 0);
}

TEST_CASE("ANIMO GETFRAME: CAnimo::Current, the image index") {
    // getFrame 0x1000287e -> vtable 0x158 Current 0x100017f8 (+0x214)
    Env e;
    CHECK(e.i("AN^GETFRAME()") == 0);
    e.run("AN^SETFRAME(1,0)");
    CHECK(e.i("AN^GETFRAME()") == 2);
    Env n(false);
    CHECK(n.i("AN^GETFRAME()") == -1);
}

TEST_CASE("ANIMO GETFRAMENAME: current frame without arguments, -1 means current, a missing event name too") {
    // getFrameName 0x10003d9b -> CAnimo::getFrameName 0x10004ceb, GetEventNo(CXString) 0x100027c0
    Env e;
    CHECK(e.run("AN^GETFRAMENAME()").s == "W0");
    CHECK(e.run("AN^GETFRAMENAME()").type == script::VType::Str);
    e.run("AN^SETFRAME(0,2)");
    CHECK(e.run("AN^GETFRAMENAME()").s == "W2");
    CHECK(e.run("AN^GETFRAMENAME(0,1)").s == "W1");
    CHECK(e.run("AN^GETFRAMENAME(\"walk\",1)").s == "W1");
    CHECK(e.run("AN^GETFRAMENAME(\"NOPE\",0)").s == "W0");
    CHECK(e.run("AN^GETFRAMENAME(0,-1)").s == "W2");
    CHECK(e.run("AN^GETFRAMENAME(-1,1)").s == "W1");
    CHECK(e.run("AN^GETFRAMENAME(1,0)").s == "");
}

TEST_CASE("ANIMO SETFRAMENAME: the frame's name is replaced, on this player only") {
    // setFrameName 0x10005821: (GetEventNo(int) or getFrameNo(name), frame, strcpy'd name)
    Env e;
    auto r = e.run("AN^SETFRAMENAME(0,1,\"X1\")");
    CHECK(r.type == script::VType::None);
    CHECK(e.run("AN^GETFRAMENAME(0,1)").s == "X1");
    CHECK(e.an->data()->file.events[0].frames[1].name == "W1");
    e.run("AN^SETFRAMENAME(\"walk\",2,\"L0\")");
    CHECK(e.run("AN^GETFRAMENAME(0,2)").s == "L0");
    // a missing event name is event 0 (getFrameNo), -1 the current one
    e.run("AN^SETFRAMENAME(\"NOPE\",0,\"Z\")");
    CHECK(e.run("AN^GETFRAMENAME(0,0)").s == "Z");
    e.run("AN^SETFRAME(0,0)");
    e.run("AN^SETFRAMENAME(-1,2,\"Q\")");
    CHECK(e.run("AN^GETFRAMENAME(0,2)").s == "Q");
    // a frame without a name: the strcpy into its null pointer is skipped (strict mode crashes)
    e.run("AN^SETFRAMENAME(\"loop\",0,\"L0\")");
    CHECK(e.run("AN^GETFRAMENAME(1,0)").s == "");
    // the new name is found by frame name lookups
    e.run("AN^SETFRAME(0,\"x1\")");
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 1);
}

TEST_CASE("ANIMO GETFRAMENO: the image without arguments, else GetFrameNo(event, frame or exact name)") {
    // getFrameNo 0x100060b9: GetFrameNo() 0x10004cc8, (int, int) 0x10003ce2, (int, CXString) 0x10007973
    Env e;
    e.run("AN^SETFRAME(0,1)");
    CHECK(e.i("AN^GETFRAMENO()") == 1);
    e.run("AN^SETFRAME(1,0)");
    CHECK(e.i("AN^GETFRAMENO()") == 2);
    e.run("AN^SETFRAME(0,1)");
    CHECK(e.i("AN^GETFRAMENO(0,2)") == 2);
    CHECK(e.i("AN^GETFRAMENO(0,-1)") == 1);
    CHECK(e.i("AN^GETFRAMENO(0,-2)") == 0);
    CHECK(e.i("AN^GETFRAMENO(0,-3)") == 2);
    CHECK(e.i("AN^GETFRAMENO(\"LOOP\",-3)") == 3);
    // a missing event name is -1, the current event
    CHECK(e.i("AN^GETFRAMENO(\"NOPE\",-3)") == 2);
    CHECK(e.i("AN^GETFRAMENO(0,\"W2\")") == 2);
    CHECK(e.i("AN^GETFRAMENO(0,\"w2\")") == -1);
    CHECK(e.i("AN^GETFRAMENO(\"walk\",\"W1\")") == 1);
    CHECK(e.i("AN^GETFRAMENO(1,\"W1\")") == -1);
}

TEST_CASE("ANIMO GETEVENTNAME: current event, or the one integer argument, empty past the end") {
    // getEventName 0x10001a14 -> GetEventName 0x1000114f
    Env e;
    CHECK(e.run("AN^GETEVENTNAME()").s == "WALK");
    CHECK(e.run("AN^GETEVENTNAME(2)").s == "ONE");
    CHECK(e.run("AN^GETEVENTNAME(9)").s == "");
    e.run("AN^SETFRAME(1,0)");
    CHECK(e.run("AN^GETEVENTNAME(-1)").s == "LOOP");
    // two arguments: the current event
    CHECK(e.run("AN^GETEVENTNAME(2,0)").s == "LOOP");
}

TEST_CASE("ANIMO GETEVENTNUMBER: always the current event, a name argument changes nothing") {
    // getEventNumber 0x1000514b: the string is read, GetEventNo(int) gets +0x220
    Env e;
    CHECK(e.i("AN^GETEVENTNUMBER()") == 0);
    e.run("AN^SETFRAME(2,0)");
    CHECK(e.i("AN^GETEVENTNUMBER()") == 2);
    CHECK(e.i("AN^GETEVENTNUMBER(\"LOOP\")") == 2);
}

TEST_CASE("ANIMO ISNEAR: common area in percent of the own bounding box, near when the argument is not above") {
    // isNear 0x10004f98 -> CGraphicsObject::isNear(CGraphicsObject*, int) 0x100b90c0 / (CXRect, int) 0x100028dd
    Env e(true, {"OBJECT=BN", "BN:TYPE=ANIMO"});
    e.run("AN^SETPOSITION(10,20)");  // (13,28)-(23,35)
    auto r = e.run("AN^ISNEAR(13,28,18,35,50)");
    CHECK(r.type == script::VType::Bool);
    CHECK(r.b);
    CHECK(!e.run("AN^ISNEAR(13,28,18,35,51)").b);
    CHECK(e.run("AN^ISNEAR(0,0,5,5,0)").b);
    CHECK(!e.run("AN^ISNEAR(0,0,5,5,1)").b);
    CHECK(e.run("AN^ISNEAR(0,0,100,100,100)").b);
    e.animo("BN")->attach(testAnn());
    e.run("BN^SETPOSITION(15,20)");  // (18,28)-(28,35)
    CHECK(e.run("AN^ISNEAR(\"BN\",50)").b);
    CHECK(!e.run("AN^ISNEAR(\"BN\",51)").b);
    CHECK(!e.run("AN^ISNEAR(\"NOPE\",0)").b);
    // nothing to measure: 0 / 0 is not near
    Env n(false);
    CHECK(!n.run("AN^ISNEAR(0,0,5,5,0)").b);
}

TEST_CASE("ANIMO ISINSIDE: the current frame's own rect (left/top clamped to 0), alpha optional") {
    // isInside 0x1000750e -> CAnimo::isInside 0x100014c4 -> CGraphicsObject::isInside 0x100bb830
    Env e;
    e.run("AN^SETPOSITION(100,100)");
    auto r = e.run("AN^ISINSIDE(2,5,FALSE)");
    CHECK(r.type == script::VType::Bool);
    CHECK(r.b);
    CHECK(e.run("AN^ISINSIDE(11,11,FALSE)").b);
    CHECK(!e.run("AN^ISINSIDE(12,5,FALSE)").b);
    CHECK(!e.run("AN^ISINSIDE(1,5,FALSE)").b);
    CHECK(!e.run("AN^ISINSIDE(105,108,FALSE)").b);
    e.run("AN^SETFRAME(0,1)");  // 20x9 at (-3,4): (0,4)-(17,13)
    CHECK(e.run("AN^ISINSIDE(0,4,FALSE)").b);
    CHECK(!e.run("AN^ISINSIDE(-1,4,FALSE)").b);
    CHECK(e.run("AN^ISINSIDE(16,12,FALSE)").b);
    CHECK(!e.run("AN^ISINSIDE(17,12,FALSE)").b);
    Env p(false);
    p.an->attach(pixAnn());
    CHECK(!p.run("AN^ISINSIDE(2,5,TRUE)").b);
    CHECK(p.run("AN^ISINSIDE(3,5,TRUE)").b);
    CHECK(p.run("AN^ISINSIDE(2,5,FALSE)").b);
    Env n(false);
    CHECK(!n.run("AN^ISINSIDE(0,0,FALSE)").b);
}

TEST_CASE("ANIMO ISAT: the point minus GetPosition inside the frame's own rect, alpha by ClientCoords") {
    // isAt 0x10004c82 -> CAnimo6::isAt 0x10004665 -> CGraphicsObject::isAt 0x10001023
    Env e;  // drawn at (3,8), frame rect (2,5)-(12,12): x in [5,15), y in [13,20)
    auto r = e.run("AN^ISAT(5,13,FALSE)");
    CHECK(r.type == script::VType::Bool);
    CHECK(r.b);
    CHECK(!e.run("AN^ISAT(4,13,FALSE)").b);
    CHECK(e.run("AN^ISAT(14,19,FALSE)").b);
    CHECK(!e.run("AN^ISAT(15,19,FALSE)").b);
    CHECK(!e.run("AN^ISAT(3,8,FALSE)").b);
    Env p(false);
    p.an->attach(pixAnn());  // drawn (2,5), rect (2,5)-(6,8)
    CHECK(!p.run("AN^ISAT(4,10,TRUE)").b);
    CHECK(p.run("AN^ISAT(5,10,TRUE)").b);
    CHECK(p.run("AN^ISAT(4,10,FALSE)").b);
    CHECK(!p.run("AN^ISAT(3,10,FALSE)").b);
    Env n(false);
    CHECK(!n.run("AN^ISAT(0,0,FALSE)").b);
}

TEST_CASE("ANIMO PLAYRAND: CUnit6::addRandomPlayable, a 1 s tick counts down, then the run plays") {
    // playRand 0x10005c8b -> addRandomPlayable 0x10007252 -> CRandomPlayableEntry 0x100045d9,
    // CRandomPlayable::onTimer 0x10005d49, tick 0x1000538a, onPlayableFinished 0x100030ad
    Env e(true, {logOn("AN", "ONSTARTED", "s")});
    engine::seedRandom(7);
    int wait = engine::random(60 / 20) + 1;
    int target = engine::random(3 - 1);
    engine::seedRandom(7);
    auto r = e.run("AN^PLAYRAND(\"X\",20,3)");
    CHECK(r.type == script::VType::None);
    REQUIRE(e.an->randomEntries().size() == 1);
    auto& en = *e.an->randomEntries()[0];
    CHECK(en.countdown == wait);
    CHECK(en.target == target);
    CHECK(en.played == 0);
    CHECK(en.name == "X");
    e.run("AN^SETFRAME(2,0)");
    e.clear();
    for (int s = 1; s < wait; s++) {
        e.clk.t += 1000;
        e.eng.timers().poll();
    }
    CHECK(e.logged() == "");
    e.clk.t += 1000;
    e.eng.timers().poll();
    // a name: CPlayable::play(name) is stop(false) and play(), the current event restarts
    CHECK(e.run("AN^ISPLAYING()").b);
    CHECK(e.i("AN^GETEVENTNUMBER()") == 2);
    CHECK(e.logged() == "cs");
    CHECK(en.played == 1);
    // while it plays the countdown waits
    int before = en.countdown;
    e.clk.t += 1000;
    e.eng.timers().poll();
    CHECK(en.countdown == before);
    // finished: again in a second while the run lasts, else a new wait
    e.run("AN^STOP()");
    if (target > 1) CHECK(en.countdown == 1);
    else CHECK(en.played == 0);
}

TEST_CASE("ANIMO PLAYRAND: without a name random events (rand() % count, ten tries) play") {
    // tick 0x1000538a: rand() % +0x21c, Play(e, 0, 15) until IsPlaying
    Env e(false);
    e.an->attach(pixAnn());
    e.run("AN^PLAYRAND(\"\",60,1)");
    REQUIRE(e.an->randomEntries().size() == 1);
    CHECK(e.an->randomEntries()[0]->countdown == 1);
    CHECK(e.an->randomEntries()[0]->target == 0);
    e.clk.t += 1000;
    e.eng.timers().poll();
    CHECK(e.run("AN^ISPLAYING()").b);
    // the finish starts a new wait (played 1 is not below target 0)
    e.run("AN^STOP()");
    CHECK(e.an->randomEntries()[0]->played == 0);
    CHECK(e.an->randomEntries()[0]->countdown == 1);
}

TEST_CASE("CRandomPlayableEntry::tick (0x100dea80): no events is rand() % 0") {
    Env e(false);
    e.an->attach(pixAnn());
    e.run("AN^PLAYRAND(\"\",60,1)");
    REQUIRE(e.an->randomEntries().size() == 1);
    // Flush leaves +0x21c 0 and the entry in the list
    e.an->flush();
    REQUIRE(e.an->numEvents() == 0);
    CHECK(abortsInStrictMode([&] {
        e.clk.t += 1000;
        e.eng.timers().poll();
    }));
    e.clk.t += 1000;
    e.eng.timers().poll();
    CHECK(!e.run("AN^ISPLAYING()").b);
}

TEST_CASE("ANIMO MONITORCOLLISION: registered with the scene once, the flag set; the property path too") {
    // monitorCollision 0x10003edb -> CMC_Scene::monitorCollisions 0x100036e8, setMonitorCollisions(true)
    Env e;
    auto r = e.run("AN^MONITORCOLLISION(TRUE)");
    CHECK(r.type == script::VType::None);
    CHECK(e.an->monitorCollisions);
    CHECK(e.an->collisionMonitored());
    CHECK(e.an->collisionAlpha());
    // flag already set: the scene skips it, the alpha choice stays
    e.run("AN^MONITORCOLLISION(FALSE)");
    CHECK(e.an->collisionAlpha());
    // MONITORCOLLISION=TRUE alone: monitored, the flag takes MONITORCOLLISIONALPHA (false)
    Env p(true, {"AN:MONITORCOLLISION=TRUE"});
    CHECK(p.an->collisionMonitored());
    CHECK(!p.an->monitorCollisions);
    CHECK(!p.an->collisionAlpha());
    p.run("AN^MONITORCOLLISION(TRUE)");
    CHECK(p.an->monitorCollisions);
    CHECK(!p.an->collisionAlpha());
    Env q(true, {"AN:MONITORCOLLISIONALPHA=TRUE"});
    CHECK(q.an->monitorCollisions);
    CHECK(q.an->collisionAlpha());
}

TEST_CASE("ANIMO REMOVEMONITORCOLLISION: removeCollisionsMonitoring, setMonitorCollisions(false)") {
    // removeMonitorCollision 0x10005a60 -> CMC_Animo::removeCollisionsMonitoring 0x10005f51
    Env e;
    e.run("AN^MONITORCOLLISION(TRUE)");
    auto r = e.run("AN^REMOVEMONITORCOLLISION()");
    CHECK(r.type == script::VType::None);
    CHECK(!e.an->monitorCollisions);
    CHECK(!e.an->collisionMonitored());
    // the entry is only inactive until a tick drops it: MONITORCOLLISION finds it again and
    // keeps its alpha choice (addMonitoredObject 0x10002dc9)
    e.run("AN^MONITORCOLLISION(FALSE)");
    CHECK(e.an->collisionMonitored());
    CHECK(e.an->collisionAlpha());
}

TEST_CASE("ANIMO SETFORWARD: +0x23c = 0, the animation steps forward") {
    // setForward 0x10005ff6
    Env e;
    e.run("AN^SETFRAME(0,1)");
    e.an->reverse = true;
    auto r = e.run("AN^SETFORWARD()");
    CHECK(r.type == script::VType::None);
    CHECK(!e.an->reverse);
    e.an->step();
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 2);
}

TEST_CASE("ANIMO SETBACKWARD: +0x23c = 1, the animation steps back") {
    // setBackward 0x100044c6
    Env e;
    e.run("AN^SETFRAME(0,2)");
    auto r = e.run("AN^SETBACKWARD()");
    CHECK(r.type == script::VType::None);
    CHECK(e.an->reverse);
    e.an->step();
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 1);
}

TEST_CASE("ANIMO SETPRIORITY: CRefreshScreen::SetPriority, off the canvas nothing, +0x5c stays") {
    // setPriority 0x10004cfa
    Env e(true, {"AN:PRIORITY=3"});
    e.run("AN^SETPRIORITY(5)");
    CHECK(e.i("AN^GETPRIORITY()") == -1);
    e.eng.canvas().put(e.an, 1);
    auto r = e.run("AN^SETPRIORITY(5)");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETPRIORITY()") == 5);
    CHECK(e.an->priority == 3);
}

TEST_CASE("ANIMO GETPRIORITY: CRefreshScreen::GetPriority, -1 off the canvas") {
    // getPriority 0x10004728
    Env e(true, {"AN:TOCANVAS=TRUE", "AN:PRIORITY=12"});
    CHECK(e.i("AN^GETPRIORITY()") == 12);
    e.eng.canvas().remove(e.an);
    CHECK(e.i("AN^GETPRIORITY()") == -1);
}

TEST_CASE("ANIMO GETALPHA: the frame alpha byte, signed, local to GetPosition, 0 outside") {
    // getAlpha 0x10006398
    Env e(false);
    e.an->attach(pixAnn());  // drawn (2,5), 4x3
    CHECK(e.i("AN^GETALPHA(2,5)") == 0);
    CHECK(e.i("AN^GETALPHA(3,5)") == -1);
    CHECK(e.i("AN^GETALPHA(2,6)") == 40);
    CHECK(e.i("AN^GETALPHA(5,7)") == 110);
    CHECK(e.i("AN^GETALPHA(6,5)") == 0);
    CHECK(e.i("AN^GETALPHA(1,5)") == 0);
    e.run("AN^SETPOSITION(10,0)");
    CHECK(e.i("AN^GETALPHA(13,5)") == -1);
    // a frame without alpha
    e.run("AN^SETFRAME(1,0)");
    CHECK(e.i("AN^GETALPHA(10,0)") == 0);
}

TEST_CASE("ANIMO GETPIXEL: bounds by GetPosition, the index Width * y + x in screen coordinates") {
    // getPixel 0x10002202
    Env e(false);
    e.an->attach(pixAnn());
    e.run("AN^SETPOSITION(-2,-5)");  // drawn (0,0)
    CHECK(e.i("AN^GETPIXEL(0,0)") == 100);
    CHECK(e.i("AN^GETPIXEL(1,2)") == 109);
    CHECK(e.i("AN^GETPIXEL(4,0)") == 0);
    e.run("AN^SETPOSITION(-1,-5)");  // drawn (1,0): (1,0) is local (0,0) but reads index 1
    CHECK(e.i("AN^GETPIXEL(1,0)") == 101);
    CHECK(e.i("AN^GETPIXEL(0,0)") == 0);
}

TEST_CASE("ANIMO GETFPS: CAnimo::getFPS, +0x244") {
    // getFPS 0x1000319d -> CPlayable+0x7c getFPS 0x100071ee
    Env e(true, {"AN:FPS=9"});
    // attach takes the file's rate
    CHECK(e.i("AN^GETFPS()") == 15);
    e.run("AN^SETFPS(9)");
    CHECK(e.i("AN^GETFPS()") == 9);
    Env n(false, {"AN:FPS=9"});
    CHECK(n.i("AN^GETFPS()") == 9);
}

TEST_CASE("ANIMO MERGEALPHA: another object's alpha into the current frame at (x, y), the old area restored first") {
    // mergeAlpha 0x100040d9 -> CGraphicsObject::mergeAlpha 0x100bba60, restoreAlpha 0x10001bbd
    Env e(false, {"OBJECT=BN", "BN:TYPE=ANIMO"});
    e.an->attach(pixAnn());  // drawn (2,5)
    e.animo("BN")->attach(pixAnn());
    e.run("BN^SETFRAME(2,0)");  // 3x2 alpha 255 255 255 / 0 0 0
    auto r = e.run("AN^MERGEALPHA(1,1,\"BN\")");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETALPHA(3,6)") == -1);
    CHECK(e.i("AN^GETALPHA(5,6)") == -1);
    CHECK(e.i("AN^GETALPHA(3,7)") == 0);
    CHECK(e.i("AN^GETALPHA(2,6)") == 40);
    // the file data is not touched
    CHECK(e.an->data()->file.images[0].packed.alpha[5] == 50);
    e.run("AN^MERGEALPHA(0,0,\"BN\")");
    CHECK(e.i("AN^GETALPHA(3,7)") == 90);
    CHECK(e.i("AN^GETALPHA(2,5)") == -1);
    CHECK(e.i("AN^GETALPHA(2,6)") == 0);
    // at or past the frame size: only restored
    e.run("AN^MERGEALPHA(4,0,\"BN\")");
    CHECK(e.i("AN^GETALPHA(2,5)") == 0);
    CHECK(e.i("AN^GETALPHA(3,5)") == -1);
    CHECK(e.i("AN^GETALPHA(2,6)") == 40);
    // negative offsets take the other's lower right part
    e.run("AN^MERGEALPHA(-1,-1,\"BN\")");
    CHECK(e.i("AN^GETALPHA(2,5)") == 0);
    CHECK(e.i("AN^GETALPHA(3,5)") == 0);
    CHECK(e.i("AN^GETALPHA(4,5)") == 20);
    e.run("AN^MERGEALPHA(9,9,\"BN\")");
    CHECK(e.i("AN^GETALPHA(3,5)") == -1);
    e.run("AN^MERGEALPHA(0,0,\"NOPE\")");
    CHECK(e.i("AN^GETALPHA(3,5)") == -1);
}

TEST_CASE("ANIMO INVALIDATE: Invalidate(), nothing to see") {
    // invalidate 0x10001244 -> vtable 0x104
    Env e;
    auto r = e.run("AN^INVALIDATE()");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETFRAME()") == 0);
    CHECK(e.logged() == "");
}

TEST_CASE("ANIMO GETCURRFRAMEPOSX: the frame image's own x") {
    // getCurrFramePositionX 0x1000689d -> getCurrFramePosition 0x100071e9
    Env e;
    e.run("AN^SETPOSITION(10,20)");
    CHECK(e.i("AN^GETCURRFRAMEPOSX()") == 2);
    e.run("AN^SETFRAME(0,1)");
    CHECK(e.i("AN^GETCURRFRAMEPOSX()") == -3);
    Env n(false);
    CHECK(n.i("AN^GETCURRFRAMEPOSX()") == 0);
}

TEST_CASE("ANIMO GETCENTERX: GetPosition().x + Size().cx / 2") {
    // getCenterX 0x10003792
    Env e;
    e.run("AN^SETPOSITION(10,20)");
    CHECK(e.i("AN^GETCENTERX()") == 13 + 5);
    e.run("AN^SETFRAME(0,1)");
    CHECK(e.i("AN^GETCENTERX(1)") == 7 + 10);
    e.run("AN^SETPOSITION(-20,0)");
    CHECK(e.i("AN^GETCENTERX()") == -23 + 10);
}

TEST_CASE("ANIMO GETNOF: CAnimo::GetNOF, the number of images") {
    // getNOF 0x10007261 -> vtable 0x118 GetNOF 0x10005312 (+0x210)
    Env e;
    CHECK(e.i("AN^GETNOF()") == 3);
    Env n(false);
    CHECK(n.i("AN^GETNOF()") == 0);
}

TEST_CASE("ANIMO GETMAXWIDTH: the widest image") {
    // getMaxWidth 0x10003099 -> CAnimo6::GetMaxWidth 0x10005e3e
    Env e;
    CHECK(e.i("AN^GETMAXWIDTH()") == 20);
    Env n(false);
    CHECK(n.i("AN^GETMAXWIDTH()") == 0);
}

TEST_CASE("ANIMO GETMAXHEIGHT: the highest image") {
    // getMaxHeight 0x10007a68 -> CAnimo6::GetMaxHeight 0x100026da
    Env e;
    CHECK(e.i("AN^GETMAXHEIGHT()") == 9);
    Env n(false);
    CHECK(n.i("AN^GETMAXHEIGHT()") == 0);
}

TEST_CASE("ANIMO ISVISIBLE: +0x154") {
    // isVisible 0x100015c3
    Env e;
    CHECK(e.run("AN^ISVISIBLE()").type == script::VType::Bool);
    CHECK(!e.run("AN^ISVISIBLE()").b);
    e.run("AN^SHOW()");
    CHECK(e.run("AN^ISVISIBLE()").b);
    Env v(true, {"AN:VISIBLE=TRUE"});
    CHECK(v.run("AN^ISVISIBLE()").b);
}

TEST_CASE("ANIMO SETASBUTTON: +0x62 and +0x64, Play(ONNOEVENT), focus cleared") {
    // setAsButton 0x10003143 -> CMC_Animo::setAsButton 0x100048db
    Env e(false, {"OBJECT=BT", "BT:TYPE=ANIMO", logOn("BT", "ONFOCUSON", "on")});
    auto* bt = e.animo("BT");
    bt->attach(buttonAnn());
    CHECK(!bt->asButton);
    CHECK(bt->listening);
    bt->focused = true;
    auto r = e.run("BT^SETASBUTTON(TRUE,FALSE)");
    CHECK(r.type == script::VType::None);
    CHECK(bt->asButton);
    CHECK(!bt->activeCursor);
    CHECK(!bt->focused);
    CHECK(e.run("BT^GETEVENTNAME()").s == "ONNOEVENT");
    CHECK(e.run("BT^ISPLAYING()").b);
    e.eng.input().onMouseMove(e.eng.canvas(), 5, 5);
    CHECK(e.logged() == "on");
    e.run("BT^SETASBUTTON(FALSE,TRUE)");
    CHECK(!bt->asButton);
    CHECK(bt->activeCursor);
    e.clear();
    e.eng.input().onMouseMove(e.eng.canvas(), 50, 50);
    e.eng.input().onMouseMove(e.eng.canvas(), 5, 5);
    CHECK(e.logged() == "");
}

TEST_CASE("ANIMO as button: focus, click and release from the mouse listener (ASBUTTON)") {
    // CMC_Animo::verifyBehaviour 0x1002ddc0 registers it, onMouseMove 0x10001d52,
    // onClick 0x100058c1 / 0x100032b0, onRelease 0x10003869, onFoncusOn 0x10001f5a, onFocusOff 0x10005af1
    Env e(false, {"OBJECT=BT", "BT:TYPE=ANIMO", "BT:ASBUTTON=TRUE", logOn("BT", "ONFOCUSON", "on"),
                  logOn("BT", "ONFOCUSOFF", "off"), logOn("BT", "ONCLICK", "k"), logOn("BT", "ONRELEASE^LEFT", "r")});
    auto* bt = e.animo("BT");
    bt->attach(buttonAnn());
    e.run("BT^SETPOSITION(100,100)");
    auto& in = e.eng.input();
    auto& cv = e.eng.canvas();
    in.onMouseMove(cv, 105, 105);
    CHECK(e.run("BT^GETEVENTNAME()").s == "ONFOCUSON");
    CHECK(bt->focused);
    in.onMouseMove(cv, 106, 106);
    CHECK(e.logged() == "on");
    in.onMouseMove(cv, 50, 50);
    CHECK(e.run("BT^GETEVENTNAME()").s == "ONFOCUSOFF");
    CHECK(e.logged() == "onoff");
    in.onMouseMove(cv, 105, 105);
    in.onLButtonDown(cv, 105, 105);
    CHECK(e.run("BT^GETEVENTNAME()").s == "ONCLICK");
    CHECK(e.logged() == "onoffonk");
    // the ONCLICK frame is the 4x4 image: the button is that small now
    in.onLButtonUp(cv, 105, 105);
    CHECK(e.logged() == "onoffonk");
    in.onLButtonUp(cv, 102, 102);
    CHECK(e.logged() == "onoffonkr");
    // ONCLICK playing: the focus event is not played, the signal still is
    in.onMouseMove(cv, 50, 50);
    CHECK(e.run("BT^GETEVENTNAME()").s == "ONCLICK");
    CHECK(e.logged() == "onoffonkroff");
    // outside nothing
    e.clear();
    in.onLButtonDown(cv, 50, 50);
    in.onLButtonUp(cv, 50, 50);
    CHECK(e.logged() == "");
    // a paused scene does not listen
    e.eng.pauseScene(true);
    in.onMouseMove(cv, 105, 105);
    CHECK(e.logged() == "");
    e.eng.resumeScene(true);
    in.onMouseMove(cv, 102, 102);
    CHECK(e.logged() == "on");
}

TEST_CASE("ANIMO as button: the active cursor from onFoncusOn 0x1002eed0, onFocusOff 0x1002ef40, onClick 0x1002efb0") {
    Env e(false, {"OBJECT=BT", "BT:TYPE=ANIMO", "BT:ASBUTTON=TRUE", logOn("BT", "ONFOCUSON", "on"),
                  logOn("BT", "ONFOCUSOFF", "off"), logOn("BT", "ONCLICK", "k")});
    auto* bt = e.animo("BT");
    bt->attach(buttonAnn());
    e.run("BT^SETPOSITION(100,100)");
    auto& in = e.eng.input();
    auto& cv = e.eng.canvas();
    CHECK(bt->activeCursor);
    in.onMouseMove(cv, 105, 105);
    CHECK(in.cursorShape == engine::CursorActive);
    in.onMouseMove(cv, 50, 50);
    CHECK(in.cursorShape == engine::CursorMain);
    in.onMouseMove(cv, 105, 105);
    CHECK(in.cursorShape == engine::CursorActive);
    // the click ends it after ONCLICK starts
    in.onLButtonDown(cv, 105, 105);
    CHECK(e.run("BT^GETEVENTNAME()").s == "ONCLICK");
    CHECK(in.cursorShape == engine::CursorMain);
    // ONCLICK still playing: onFoncusOn returns before the cursor, onFocusOff still ends it
    in.onMouseMove(cv, 50, 50);
    in.cursorShape = engine::CursorWait;
    in.onMouseMove(cv, 102, 102);
    CHECK(in.cursorShape == engine::CursorWait);
    in.onMouseMove(cv, 50, 50);
    CHECK(in.cursorShape == engine::CursorMain);
    // +0x64 off: the cursor is left alone
    e.run("BT^SETASBUTTON(TRUE,FALSE)");
    in.cursorShape = engine::CursorWait;
    in.onMouseMove(cv, 105, 105);
    in.onLButtonDown(cv, 105, 105);
    in.onMouseMove(cv, 50, 50);
    CHECK(in.cursorShape == engine::CursorWait);
}

// riu's S21_0_WARSZTAT (a phone: the arrow over ANIMOKOTWICA after a tap, the pocket full): the anchor
// is an ANIMO with SETASBUTTON(TRUE,TRUE), ONFOCUSON={;} and an ONCLICK, its ann has PLAY only. the dll's hand for it
// comes from CMC_Animo::onFoncusOn alone (riu 0x1002e5b0, the only CMC_Animo caller of BeginActiveCursor 0x100a3d50),
// which onMouseMove (riu 0x1002df70) calls only while the focus (+0x50) is clear; onClick() (riu 0x1002e650) ends the
// active cursor and leaves +0x50 set. so after a click the arrow stays while the pointer rests or moves inside, for a
// mouse as for a finger, until it leaves and comes back or setAsButton (riu 0x1002e6a0) clears +0x50
TEST_CASE("ANIMO as button: after its click the arrow stays while the pointer rests inside") {
    struct Row {
        const engine::GameProfile* was;
        Row() { was = engine::swapGame(&engine::riuRow()); }
        ~Row() { engine::swapGame(was); }
    } row;
    Env e(false, {"OBJECT=BT", "BT:TYPE=ANIMO", "BT:ONFOCUSON={;}", logOn("BT", "ONCLICK", "k")});
    auto* bt = e.animo("BT");
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 16;
    formats::AnnImage im;
    im.w = im.h = 10;
    d->file.images.push_back(im);
    formats::AnnEvent ev;
    ev.name = "PLAY";
    ev.raw.assign(0x43, 0);
    ev.raw[0x20] = 1;
    ev.raw[0x36] = 0xff;
    ev.imageIndex = {0};
    ev.frames.resize(1);
    d->file.events.push_back(ev);
    bt->attach(d);
    e.run("BT^SETPOSITION(100,100)");
    e.run("BT^SETASBUTTON(TRUE,TRUE)");
    auto& in = e.eng.input();
    auto& cv = e.eng.canvas();
    // a tap as the touch layer gives it: the move, the press, the release, the move where the pointer rests
    in.onMouseMove(cv, 105, 105);
    CHECK(bt->focused);
    CHECK(in.cursorShape == engine::CursorActive);
    in.onLButtonDown(cv, 105, 105);
    CHECK(e.logged() == "k");
    CHECK(in.cursorShape == engine::CursorMain);
    in.onLButtonUp(cv, 105, 105);
    in.onMouseMove(cv, 105, 105);
    CHECK(bt->focused);
    CHECK(in.cursorShape == engine::CursorMain);
    in.onMouseMove(cv, 106, 105);
    CHECK(in.cursorShape == engine::CursorMain);
    // a second click there: no hand before it either
    in.onLButtonDown(cv, 106, 105);
    in.onLButtonUp(cv, 106, 105);
    CHECK(e.logged() == "kk");
    CHECK(in.cursorShape == engine::CursorMain);
    // out and back in: the hand again
    in.onMouseMove(cv, 50, 50);
    CHECK(!bt->focused);
    in.onMouseMove(cv, 105, 105);
    CHECK(in.cursorShape == engine::CursorActive);
    // the script's SETASBUTTON (the scene's pocket puts the thing back): the focus cleared, the next move inside
    // is a focus on
    in.onLButtonDown(cv, 105, 105);
    in.onLButtonUp(cv, 105, 105);
    CHECK(in.cursorShape == engine::CursorMain);
    e.run("BT^SETASBUTTON(TRUE,TRUE)");
    CHECK(!bt->focused);
    in.onMouseMove(cv, 105, 105);
    CHECK(in.cursorShape == engine::CursorActive);
}

TEST_CASE("ANIMO listener: registered at its PRIORITY (verifyBehaviour 0x1002ddc0, riu 0x1002cb40)") {
    // riu S21_0_WARSZTAT: PROJEKT 600, PRALKA 250, PIECYK 250 declared in that order. the sorted vector
    // (CSortedVector::add, riu 0x10090eb0 with the compare 0x100a57d0: before the first greater) walked from the end:
    // PROJEKT, then the later of the equal two
    Env e(false, {"OBJECT=PRJ", "PRJ:TYPE=ANIMO", "PRJ:PRIORITY=600", "PRJ:ASBUTTON=TRUE", logOn("PRJ", "ONFOCUSON", "j"),
                  "OBJECT=PRA", "PRA:TYPE=ANIMO", "PRA:PRIORITY=250", "PRA:ASBUTTON=TRUE", logOn("PRA", "ONFOCUSON", "a"),
                  "OBJECT=PIE", "PIE:TYPE=ANIMO", "PIE:PRIORITY=250", "PIE:ASBUTTON=TRUE", logOn("PIE", "ONFOCUSON", "e")});
    for (const char* n : {"PRJ", "PRA", "PIE"}) {
        e.animo(n)->attach(buttonAnn());
        e.animo(n)->setVisible(true);
    }
    e.eng.input().onMouseMove(e.eng.canvas(), 5, 5);
    CHECK(e.logged() == "jea");
}

TEST_CASE("ANIMO as button: without focus handlers the event plays but no focus is kept") {
    // onMouseMove 0x10001d52: +0x60 is only set when ONFOCUSON/ONFOCUSOFF handlers exist
    Env e(false, {"OBJECT=BT", "BT:TYPE=ANIMO", "BT:ASBUTTON=TRUE", logOn("BT", "ONCLICK^RIGHT", "k")});
    auto* bt = e.animo("BT");
    bt->attach(buttonAnn());
    CHECK(bt->listening);
    e.eng.input().onMouseMove(e.eng.canvas(), 5, 5);
    CHECK(e.run("BT^GETEVENTNAME()").s == "ONFOCUSON");
    CHECK(!bt->focused);
    // ONCLICK^RIGHT covers the ONCLICK flag: the left button finds no ONCLICK^LEFT nor ONCLICK
    e.eng.input().onLButtonDown(e.eng.canvas(), 5, 5);
    CHECK(e.logged() == "");
    e.eng.input().onButton(6, 2, 2);
    CHECK(e.logged() == "k");
    // no listener without any of the four handlers
    Env n(false, {"OBJECT=BT", "BT:TYPE=ANIMO", "BT:ASBUTTON=TRUE", logOn("BT", "ONFINISHED", "f")});
    n.animo("BT")->attach(buttonAnn());
    CHECK(!n.animo("BT")->listening);
    n.eng.input().onMouseMove(n.eng.canvas(), 5, 5);
    CHECK(n.run("BT^GETEVENTNAME()").s == "ONNOEVENT");
}

TEST_CASE("ANIMO as button: ADDBEHAVIOUR of a focus or click signal registers the listener") {
    // CMC_Object::addBehaviour 0x1000183e asks verifyBehaviour first
    Env e(false, {"OBJECT=BT", "BT:TYPE=ANIMO", "BT:ASBUTTON=TRUE", "OBJECT=BEH", "BEH:TYPE=BEHAVIOUR",
                  "BEH:CODE={LOG^SET([LOG+\"b\"]);}"});
    auto* bt = e.animo("BT");
    bt->attach(buttonAnn());
    CHECK(!bt->listening);
    e.run("BT^ADDBEHAVIOUR(\"ONRELEASE\",\"BEH\")");
    CHECK(bt->listening);
    e.eng.input().onLButtonUp(e.eng.canvas(), 5, 5);
    CHECK(e.logged() == "b");
}

TEST_CASE("ANIMO SETONFF: +0x63, true without an argument; the first image's own rect is the button") {
    // setOnFirstFrame 0x1000485e; onMouseMove takes GetFrame(getFirstFrame() = 0)
    Env e(false, {"OBJECT=BT", "BT:TYPE=ANIMO", "BT:ASBUTTON=TRUE", logOn("BT", "ONFOCUSON", "on")});
    auto* bt = e.animo("BT");
    bt->attach(buttonAnn());
    e.run("BT^SETPOSITION(100,100)");
    auto r = e.run("BT^SETONFF()");
    CHECK(r.type == script::VType::None);
    CHECK(bt->onFirstFrame);
    e.eng.input().onMouseMove(e.eng.canvas(), 105, 105);
    CHECK(e.logged() == "");
    e.eng.input().onMouseMove(e.eng.canvas(), 5, 5);
    CHECK(e.logged() == "on");
    e.run("BT^SETONFF(FALSE)");
    CHECK(!bt->onFirstFrame);
    Env p(false, {"AN:ONFIRSTFRAME=TRUE"});
    CHECK(p.an->onFirstFrame);
}

TEST_CASE("ANIMO SETOPACITY: SetOpacity(value % 257) as a byte") {
    // setOpacity 0x1000349a -> vtable 0x3c SetOpacity 0x100032dd (+0xf8)
    Env e;
    auto r = e.run("AN^SETOPACITY(128)");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETOPACITY()") == 128);
    e.run("AN^SETOPACITY(256)");
    CHECK(e.i("AN^GETOPACITY()") == 0);
    e.run("AN^SETOPACITY(300)");
    CHECK(e.i("AN^GETOPACITY()") == 43);
    e.run("AN^SETOPACITY(-1)");
    CHECK(e.i("AN^GETOPACITY()") == 255);
}

TEST_CASE("ANIMO GETOPACITY: +0xf8, the frame's opacity or the event's") {
    // getOpacity 0x10001d0c
    Env e;
    CHECK(e.i("AN^GETOPACITY()") == 255);
    auto d = testAnn();
    d->file.events[0].frames[1].opacity = 0x40;
    e.an->attach(d);
    e.run("AN^SETFRAME(0,1)");
    CHECK(e.i("AN^GETOPACITY()") == 0x40);
}

TEST_CASE("ANIMO SETVOLUME: (v - 800) * 3200 / 800, -10000 from -3100 down, on the frame sounds") {
    // setVolume 0x10007063 -> CAnimo6::setVolume 0x10002aea
    Env e;
    auto r = e.run("AN^SETVOLUME(800)");
    CHECK(r.type == script::VType::None);
    CHECK(e.an->soundVolume() == 0);
    e.run("AN^SETVOLUME(1000)");
    CHECK(e.an->soundVolume() == 800);
    e.run("AN^SETVOLUME(26)");
    CHECK(e.an->soundVolume() == -3096);
    e.run("AN^SETVOLUME(25)");
    CHECK(e.an->soundVolume() == -10000);
    e.run("AN^SETVOLUME(0)");
    CHECK(e.an->soundVolume() == -10000);
    // a frame sound gets it
    auto d = testAnn();
    d->file.events[0].frames[1].sound = "X.WAV";
    e.an->attach(d);
    e.run("AN^SETVOLUME(1000)");
    e.run("AN^PLAY(\"WALK\")");
    e.run("AN^NEXTFRAME()");
    REQUIRE(e.an->frameSound());
    CHECK(e.an->frameSound()->volume() == 800);
    e.run("AN^SETVOLUME(900)");
    CHECK(e.an->frameSound()->volume() == 400);
}

TEST_CASE("ANIMO SETPAN: (v - 400) * 3200 / 800 / 2, -10000 / 10000 past 3100") {
    // setPanning 0x10002135 -> CAnimo6::setPanning 0x10002ea0
    Env e;
    auto r = e.run("AN^SETPAN(400)");
    CHECK(r.type == script::VType::None);
    CHECK(e.an->soundPan() == 0);
    e.run("AN^SETPAN(1200)");
    CHECK(e.an->soundPan() == 1600);
    e.run("AN^SETPAN(0)");
    CHECK(e.an->soundPan() == -800);
    e.run("AN^SETPAN(1949)");
    CHECK(e.an->soundPan() == 3098);
    e.run("AN^SETPAN(1950)");
    CHECK(e.an->soundPan() == 10000);
    e.run("AN^SETPAN(-1150)");
    CHECK(e.an->soundPan() == -10000);
}

TEST_CASE("ANIMO SETFREQ: the value as it is") {
    // setFrequency 0x10005669 -> CAnimo6::setFrequency 0x10005e02
    Env e;
    auto r = e.run("AN^SETFREQ(22050)");
    CHECK(r.type == script::VType::None);
    CHECK(e.an->soundFrequency() == 22050);
}

TEST_CASE("ANIMO SETANCHOR: a named point of GetPosition + Size, exact case, else (x, y)") {
    // setAnchor 0x100066d1 -> vtable 0x74 setAnchor(CXPoint) 0x10004296 (+0x84/+0x88)
    Env e;
    e.run("AN^SETPOSITION(10,20)");  // drawn (13,28), 10x7
    auto anchor = [&](const std::string& n) {
        e.run("AN^SETANCHOR(\"" + n + "\")");
        return std::make_pair(e.an->anchorX, e.an->anchorY);
    };
    CHECK(anchor("CENTER") == std::make_pair(18, 31));
    CHECK(anchor("LEFTUPPER") == std::make_pair(13, 28));
    CHECK(anchor("RIGHTUPPER") == std::make_pair(23, 28));
    CHECK(anchor("LEFTLOWER") == std::make_pair(13, 35));
    CHECK(anchor("RIGHTLOWER") == std::make_pair(23, 35));
    CHECK(anchor("LEFT") == std::make_pair(13, 31));
    CHECK(anchor("RIGHT") == std::make_pair(23, 31));
    CHECK(anchor("TOP") == std::make_pair(18, 28));
    CHECK(anchor("BOTTOM") == std::make_pair(18, 35));
    CHECK(anchor("center") == std::make_pair(0, 0));
    auto r = e.run("AN^SETANCHOR(5,-6)");
    CHECK(r.type == script::VType::None);
    CHECK(e.an->anchorX == 5);
    CHECK(e.an->anchorY == -6);
    // the next SETPOSITION puts that point there
    e.run("AN^SETPOSITION(10,20)");
    e.run("AN^SETANCHOR(\"CENTER\")");
    int ax = e.an->anchorX;
    e.run("AN^SETPOSITION(10,20)");
    CHECK(e.i("AN^GETPOSITIONX(1)") == 10 - ax);
}

TEST_CASE("ANIMO GETANCHOR: vtable 0xa4 of the named object with x then y (ARRAY add, variable clear)") {
    // getAnchor 0x10003765
    Env e(true, {"OBJECT=ARR", "ARR:TYPE=ARRAY", "OBJECT=IV", "IV:TYPE=INTEGER", "IV:VALUE=5"});
    e.run("AN^SETANCHOR(3,-4)");
    auto r = e.run("AN^GETANCHOR(\"ARR\")");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("ARR^GETSIZE()") == 2);
    CHECK(e.i("ARR^GET(0)") == 3);
    CHECK(e.i("ARR^GET(1)") == -4);
    e.run("AN^GETANCHOR(\"IV\")");
    CHECK(e.i("IV^GET()") == 0);
    e.run("AN^GETANCHOR(\"NOPE\")");
}

TEST_CASE("ANIMO FLIPH: every frame's rows swapped (CGraphicsObject::FlipH), on this player only") {
    // flipH 0x10001578 -> CAnimo6::FlipH 0x100afb30 -> CGraphicsObject::FlipH 0x1000745f
    Env e(false);
    e.an->attach(pixAnn());
    e.run("AN^SETPOSITION(-2,-5)");
    auto r = e.run("AN^FLIPH()");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETPIXEL(0,0)") == 108);
    CHECK(e.i("AN^GETPIXEL(0,2)") == 100);
    CHECK(e.i("AN^GETPIXEL(1,1)") == 105);
    CHECK(e.i("AN^GETALPHA(0,0)") == 80);
    CHECK(e.i("AN^GETALPHA(1,2)") == -1);
    // other frames flip too
    e.run("AN^SETFRAME(1,0)");
    e.run("AN^SETPOSITION(0,0)");
    CHECK(e.i("AN^GETPIXEL(0,0)") == 9);
    CHECK(e.an->data()->file.images[0].packed.data[0] == 100);
    e.run("AN^FLIPH()");
    CHECK(e.i("AN^GETPIXEL(0,0)") == 7);
}

TEST_CASE("ANIMO FLIPV: every frame's rows mirrored (CGraphicsObject::FlipV)") {
    // flipV 0x100075b3 -> CAnimo6::FlipV 0x100afb70 -> CGraphicsObject::FlipV 0x10005e20
    Env e(false);
    e.an->attach(pixAnn());
    e.run("AN^SETPOSITION(-2,-5)");
    auto r = e.run("AN^FLIPV()");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETPIXEL(0,0)") == 103);
    CHECK(e.i("AN^GETPIXEL(3,0)") == 100);
    CHECK(e.i("AN^GETPIXEL(1,1)") == 106);
    CHECK(e.i("AN^GETALPHA(2,0)") == -1);
    CHECK(e.i("AN^GETALPHA(3,0)") == 0);
}

TEST_CASE("ANIMO RESETFLIPS: flipped frames are flipped back") {
    // resetFlip 0x10001f23 -> CAnimo6::resetFlips 0x100afbb0 -> CGraphicsObject::resetFlips 0x10006235
    Env e(false);
    e.an->attach(pixAnn());
    e.run("AN^SETPOSITION(-2,-5)");
    e.run("AN^RESETFLIPS()");
    CHECK(e.i("AN^GETPIXEL(0,0)") == 100);
    e.run("AN^FLIPH()");
    e.run("AN^FLIPV()");
    CHECK(e.i("AN^GETPIXEL(0,0)") == 111);
    auto r = e.run("AN^RESETFLIPS()");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETPIXEL(0,0)") == 100);
    CHECK(e.i("AN^GETPIXEL(3,2)") == 111);
    e.run("AN^RESETFLIPS()");
    CHECK(e.i("AN^GETPIXEL(0,0)") == 100);
}

TEST_CASE("ANIMO DRAWONTO: addObject on the other object, returns null") {
    // drawOnto 0x10005bb4 -> CGraphicsObject::addObject 0x100bc720 (not drawn here)
    Env e(true, {"OBJECT=BN", "BN:TYPE=ANIMO"});
    auto r = e.run("AN^DRAWONTO(\"BN\",2)");
    CHECK(r.type == script::VType::None);
    CHECK(e.run("AN^DRAWONTO(\"NOPE\")").type == script::VType::None);
}

TEST_CASE("ANIMO DRAWONTO an IMAGE: the player goes into its validation queue, every call again") {
    // drawOnto 0x10033180: getGraphicsObject(arg 0), addObject 0x10004c50 (the int unused)
    Env e(true, {"OBJECT=IM", "IM:TYPE=IMAGE"});
    auto* im = dynamic_cast<objects::Image*>(e.scene.getObject("IM"));
    REQUIRE(im);
    e.run("AN^DRAWONTO(\"IM\",2)");
    e.run("AN^DRAWONTO(\"IM\")");
    REQUIRE(im->queue.size() == 2);
    CHECK(im->queue[0] == static_cast<gfx::Drawable*>(e.an));
    CHECK(im->queue[1] == static_cast<gfx::Drawable*>(e.an));
}

TEST_CASE("ANIMO PLAYREVERSE: NAME_reverse is built once with the frames reversed, then played") {
    // playReverse 0x10003297 -> CAnimo::playReverse 0x100070ef, AddEvent 0x10004782
    Env e(true, {logOn("AN", "ONSTARTED", "s")});
    e.run("AN^SETFRAME(0,1)");
    e.clear();
    auto r = e.run("AN^PLAYREVERSE(\"WALK\")");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETNOE()") == 5);
    CHECK(e.run("AN^GETEVENTNAME()").s == "WALK_reverse");
    // frame -1: as far from the end as the current frame was from the start
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 2);
    CHECK(e.i("AN^GETFRAME()") == 0);
    CHECK(e.i("AN^GETPOSITIONX()") == 2 + 1);
    CHECK(e.run("AN^GETFRAMENAME(4,0)").s == "W2");
    CHECK(e.run("AN^ISPLAYING()").b);
    CHECK(e.logged() == "cs");
    // the shared file data keeps its four events
    CHECK(e.an->data()->file.events.size() == 4);
    // the second time the event exists already
    e.run("AN^SETFRAME(0,0)");
    e.run("AN^PLAYREVERSE(\"walk\")");
    CHECK(e.i("AN^GETNOE()") == 5);
    CHECK(e.i("AN^GETEVENTNUMBER()") == 4);
    // frame 3 is past the end: Play goes on, the frame is not set
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 0);
    // a name ending in _reverse is played from the current frame
    e.run("AN^SETFRAME(4,1)");
    e.run("AN^PLAYREVERSE(\"WALK_reverse\")");
    CHECK(e.i("AN^GETEVENTNUMBER()") == 4);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 1);
    // an integer names the event; a second argument repeats the first as the frame
    e.run("AN^PLAYREVERSE(1,5)");
    CHECK(e.i("AN^GETNOE()") == 6);
    CHECK(e.run("AN^GETEVENTNAME()").s == "LOOP_reverse");
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 1);
    CHECK(e.i("AN^GETFRAME()") == 0);
    e.run("AN^PLAYREVERSE(\"NOPE\")");
    CHECK(e.i("AN^GETNOE()") == 6);
    e.run("AN^PLAYREVERSE(TRUE)");
    CHECK(e.i("AN^GETNOE()") == 6);
}

TEST_CASE("ANIMO NPLAY: Play(GetEventName(n), -1 or the first argument again, 0)") {
    // nPlay 0x10003f9e
    Env e;
    auto r = e.run("AN^NPLAY(2)");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETEVENTNUMBER()") == 2);
    CHECK(e.run("AN^ISPLAYING()").b);
    e.run("AN^NPLAY(1,7)");
    CHECK(e.i("AN^GETEVENTNUMBER()") == 1);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 1);
    e.run("AN^NPLAY(-1)");
    CHECK(e.i("AN^GETEVENTNUMBER()") == 1);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 0);
    e.run("AN^NPLAY(9)");
    CHECK(e.i("AN^GETEVENTNUMBER()") == 1);
}

TEST_CASE("ANIMO REPLACECOLOR: (r, g, b) old and new as 565, every frame") {
    // replaceColor 0x10004061 -> CAnimo6::replace_color 0x10006e1f -> CGraphicsObject::replace_color 0x100bccd0
    Env e(false);
    e.an->attach(pixAnn());
    e.run("AN^SETPOSITION(-2,-5)");
    // 100 = 0x0064: r 0, g 3, b 4 -> (0, 12, 32)
    auto r = e.run("AN^REPLACECOLOR(0,12,32,8,0,0)");
    CHECK(r.type == script::VType::None);
    CHECK(e.i("AN^GETPIXEL(0,0)") == 2048);
    CHECK(e.i("AN^GETPIXEL(1,0)") == 101);
    e.run("AN^REPLACECOLOR(8,0,0,255,255,255)");
    CHECK(e.i("AN^GETPIXEL(0,0)") == -1);
    // 7 = (0, 0, 56) in image 1
    e.run("AN^REPLACECOLOR(0,0,56,0,4,0)");
    e.run("AN^SETFRAME(1,0)");
    e.run("AN^SETPOSITION(0,0)");
    CHECK(e.i("AN^GETPIXEL(0,0)") == 32);
    CHECK(e.i("AN^GETPIXEL(1,0)") == 8);
    CHECK(e.i("AN^GETPIXEL(1,1)") == 32);
}

TEST_CASE("ANIMO REPLACECOLOR in a 15 bit window: 555 with every channel masked (0x100335e0)") {
    // replaceColor 0x10033560: CRefreshScreen+0x48 == 15 picks the 555 packing
    Env e(false);
    e.an->attach(pixAnn());
    e.eng.canvas().bpp = 15;
    e.run("AN^SETFRAME(1,0)");
    // 7 = (0, 0, 56) in both packings; (8, 8, 8) is 1057 in 555 (2113 in 565)
    e.run("AN^REPLACECOLOR(0,0,56,8,8,8)");
    CHECK(e.i("AN^GETPIXEL(0,0)") == 1057);
    CHECK(e.i("AN^GETPIXEL(1,0)") == 8);
    // r is masked to 5 bits: 256 >> 3 = 32 is 0
    e.run("AN^REPLACECOLOR(8,8,8,256,0,0)");
    CHECK(e.i("AN^GETPIXEL(0,0)") == 0);
    e.eng.canvas().bpp = 16;
    e.run("AN^REPLACECOLOR(0,0,0,8,8,8)");
    CHECK(e.i("AN^GETPIXEL(0,0)") == 2113);
#ifndef _WIN32
    // a frame without pixels: no data or a zero count taken as 2^32, the dll crashes
    Env n;
    n.run("AN^REPLACECOLOR(0,0,0,8,8,8)");
    CHECK(abortsInStrictMode([&] { n.run("AN^REPLACECOLOR(0,0,0,8,8,8)"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^REPLACECOLOR(0,0,0,8,8,8)"); }));
#endif
}

TEST_CASE("ANIMO ISPAUSED is not an ANIMO method") {
    // prepareMthHashSet 0x10003e27 has no ISPAUSED (run() case 14 is unreachable)
    Env e;
    e.run("AN^PLAY(\"WALK\")");
    e.run("AN^PAUSE()");
    CHECK(e.run("AN^ISPAUSED()").type == script::VType::None);
}

TEST_CASE("ANIMO PLAYRAND: the 1 s timer runs from the scene unit's start (CUnit6::initialize)") {
    // CUnit6::initialize 0x100011cc makes the CRandomPlayable 0x100040b1 (CXTimer::add 1000);
    // CUnit6::done 0x10003a8a deletes it
    Env e;
    objects::startRandomPlayable(e.eng);
    e.clk.t += 400;
    e.run("AN^PLAYRAND(\"X\",60,1)");
    REQUIRE(e.an->randomEntries()[0]->countdown == 1);
    e.clk.t += 600;  // one second after the unit started, not after PLAYRAND
    e.eng.timers().poll();
    CHECK(e.run("AN^ISPLAYING()").b);
    e.run("AN^STOP(FALSE)");
    objects::stopRandomPlayable(e.eng);
    CHECK(e.eng.randomPlayable == nullptr);
    e.run("AN^PLAY()");
    e.run("AN^STOP(FALSE)");
    e.clk.t += 5000;
    e.eng.timers().poll();
    CHECK(!e.run("AN^ISPLAYING()").b);
#ifndef _WIN32
    // no unit: getDefUnit is null in the dll
    Env n;
    CHECK(abortsInStrictMode([&] { n.run("AN^PLAYRAND(\"X\",60,1)"); }));
    objects::startRandomPlayable(n.eng);
    CHECK(!abortsInStrictMode([&] { n.run("AN^PLAYRAND(\"X\",60,1)"); }));
#endif
}

#ifndef _WIN32
TEST_CASE("ANIMO dll crashes: safe values by default, strictCrash in strict mode") {
    Env e(true, {"OBJECT=ARR", "ARR:TYPE=ARRAY"});
    Env p(false);
    p.an->attach(pixAnn());
    // ISNEAR with a missing object: isNear(NULL) 0x10001dd9
    CHECK(!e.run("AN^ISNEAR(\"NOPE\",0)").b);
    CHECK(abortsInStrictMode([&] { e.run("AN^ISNEAR(\"NOPE\",0)"); }));
    // no alpha plane: getAlpha 0x10006398, isInside 0x10004601, GetPixel 0x100020cc
    CHECK(e.i("AN^GETALPHA(4,9)") == 0);
    CHECK(abortsInStrictMode([&] { e.run("AN^GETALPHA(4,9)"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^GETALPHA(0,0)"); }));  // outside: no read
    CHECK(!abortsInStrictMode([&] { p.run("AN^GETALPHA(3,5)"); }));
    CHECK(e.run("AN^ISINSIDE(2,5,TRUE)").b);
    CHECK(abortsInStrictMode([&] { e.run("AN^ISINSIDE(2,5,TRUE)"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^ISINSIDE(2,5,FALSE)"); }));
    CHECK(e.run("AN^ISAT(5,13,TRUE)").b);
    CHECK(abortsInStrictMode([&] { e.run("AN^ISAT(5,13,TRUE)"); }));
    CHECK(!abortsInStrictMode([&] { p.run("AN^ISAT(5,10,TRUE)"); }));
    // SETFRAMENAME past the frames: setFrameName 0x10005821
    e.run("AN^SETFRAMENAME(0,9,\"X\")");
    CHECK(abortsInStrictMode([&] { e.run("AN^SETFRAMENAME(0,9,\"X\")"); }));
    CHECK(abortsInStrictMode([&] { e.run("AN^SETFRAMENAME(9,0,\"X\")"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^SETFRAMENAME(0,1,\"X\")"); }));
    // SETFRAMENAME on a frame without a name: strcpy into a null pointer (0x10031220)
    CHECK(abortsInStrictMode([&] { e.run("AN^SETFRAMENAME(1,0,\"X\")"); }));
    // PLAYREVERSE without arguments: getParameter(0) in 0x10033210
    e.run("AN^PLAYREVERSE()");
    CHECK(!e.an->isPlaying());
    CHECK(abortsInStrictMode([&] { e.run("AN^PLAYREVERSE()"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^PLAYREVERSE(\"WALK\")"); }));
    // missing arguments: CMC_Runner::getParameter 0x1007e540
    CHECK(abortsInStrictMode([&] { e.run("AN^SETPOSITION(1)"); }));
    CHECK(abortsInStrictMode([&] { e.run("AN^GETFRAMENAME(0)"); }));
    CHECK(abortsInStrictMode([&] { e.run("AN^LOAD()"); }));
    CHECK(abortsInStrictMode([&] { e.run("AN^SETANCHOR()"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^SETANCHOR(\"CENTER\")"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^GETFRAMENAME()"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^SETONFF()"); }));
    // GETANCHOR with a missing object: getAnchor 0x10003765
    CHECK(abortsInStrictMode([&] { e.run("AN^GETANCHOR(\"NOPE\")"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^GETANCHOR(\"ARR\")"); }));
    // GETEVENTNAME below -1: GetEventName 0x1000114f
    CHECK(e.run("AN^GETEVENTNAME(-2)").s == "");
    CHECK(abortsInStrictMode([&] { e.run("AN^GETEVENTNAME(-2)"); }));
    // MERGEALPHA without alpha planes: CGraphicsObject::mergeAlpha 0x100bba60
    Env m(true, {"OBJECT=BN", "BN:TYPE=ANIMO"});
    m.animo("BN")->attach(testAnn());
    CHECK(abortsInStrictMode([&] { m.run("AN^MERGEALPHA(0,0,\"BN\")"); }));
    CHECK(!abortsInStrictMode([&] { m.run("AN^MERGEALPHA(0,0,\"NOPE\")"); }));
}
#endif

TEST_CASE("ANIMO in a SCROLL: the scroll's SetClippingRect lands in the animo, which draws through it") {
    // CMC_Scroll::add 0x10006596 -> SetClippingRect (vtable 0xfc, 0x10003fd0 +0x58..+0x64);
    // CAnimo6::redraw 0x100af330 hands it to the frame; remove 0x10007932 clears it
    Env e(false, {"OBJECT=SC", "SC:TYPE=SCROLL", "SC:VIEWPORT=0,0,1,2"});
    e.an->attach(pixAnn());
    e.run("AN^SETFRAME(1,0)");  // 2x2 at (0,0): 7 8 / 9 7, no alpha
    e.run("AN^SHOW()");
    auto* sc = static_cast<objects::ScrollObject*>(e.scene.getObject("SC"));
    REQUIRE(sc);
    e.run("SC^ADD(\"AN\")");
    CHECK(e.an->clip.x0 == 0);
    CHECK(e.an->clip.y0 == 0);
    CHECK(e.an->clip.x1 == 1);
    CHECK(e.an->clip.y1 == 2);
    CHECK(e.an->boundingBox().x1 == 1);
    gfx::Surface s;
    s.resize(4, 4);
    e.an->draw(s);
    CHECK(s.px[0] == 7);
    CHECK(s.px[1] == 0);
    CHECK(s.px[4] == 9);
    e.run("SC^REMOVE(\"AN\")");
    CHECK(e.an->clip.x1 == 0);
    s.fill(0);
    e.an->draw(s);
    CHECK(s.px[1] == 8);
    CHECK(s.px[5] == 7);
}

TEST_CASE("ANIMO as GRBUFFER DESTINY: stamped into this player's copy of the current frame") {
    // CMC_GrBuffer::create 0x1005f3e0 / draw 0x10002d51 / undo 0x10001e88 through the CAnimo6's
    // GetDataPtr 0x10002c0c (+0x44, the current frame's pixels) and Width/Height +0x38/+0x3c
    Env e(false, {"OBJECT=SRC", "SRC:TYPE=ANIMO", "OBJECT=G", "G:TYPE=GRBUFFER", "G:SOURCE=SRC", "G:DESTINY=AN"});
    e.an->attach(pixAnn());  // frame 0: 4x3, px 100..111
    e.animo("SRC")->attach(pixAnn());
    e.run("SRC^SETFRAME(1,0)");  // 2x2 at (0,0)
    CHECK(e.i("G^CREATE(0,0)") == 0);
    // ends at or past the frame's edge: refused
    CHECK(e.i("G^CREATE(2,0)") == -1);
    e.run("G^DRAW(0,FALSE)");
    e.run("AN^SETPOSITION(-2,-5)");  // drawn at (0,0)
    CHECK(e.i("AN^GETPIXEL(0,0)") == 7);
    CHECK(e.i("AN^GETPIXEL(1,0)") == 8);
    CHECK(e.i("AN^GETPIXEL(0,1)") == 9);
    CHECK(e.i("AN^GETPIXEL(2,0)") == 102);
    // the ANN cache is not touched; the drawing uses the copy
    CHECK(e.an->data()->file.images[0].packed.data[0] == 100);
    CHECK(e.an->currentBitmap()->px[0] == 7);
    e.run("G^UNDO(0,FALSE)");
    CHECK(e.i("AN^GETPIXEL(0,0)") == 100);
    CHECK(e.i("AN^GETPIXEL(1,1)") == 105);
    // another frame current: that frame is the target
    e.run("AN^SETFRAME(2,0)");  // 3x2
    CHECK(e.i("G^CREATE(0,0)") == -1);
}

TEST_CASE("ANIMO signals need the flag of their list name (onPlayableTick 0x100019a1, Started 0x1000210d)") {
    // the observer tests CMC_Object+0x34 [7] / [3] / [4] before raising anything: a handler left
    // in the table without its flag is never reached
    Env e(true, {logOn("AN", "ONSTARTED", "s")});
    e.run("AN^PLAY(\"loop\")");
    CHECK(e.logged() == "cs");
    e.clear();
    e.an->clearSignalFlags();
    e.run("AN^PLAY(\"WALK\")");
    e.run("AN^NEXTFRAME()");
    e.run("AN^STOP()");
    CHECK(e.logged() == "");
    // the dll's list order, which the flag indices follow (getBehavioursList 0x10007220)
    auto n = e.an->signalNames();
    REQUIRE(n.size() == 14);
    CHECK(n[3] == "ONSTARTED");
    CHECK(n[4] == "ONFINISHED");
    CHECK(n[7] == "ONFRAMECHANGED");
}

TEST_CASE("ANIMO frame sound \"A.WAV;B.WAV\": a CRandomizedSound, each play picks list[rand() % n] (0x100ec150, 0x100ec4b0)") {
    Env e;
    auto a = std::make_shared<audio::Pcm>();
    auto b = std::make_shared<audio::Pcm>();
    a->samples.assign(10, 1);
    b->samples.assign(10, 2);
    engine::Resources::Prepared p;
    p.sounds.push_back({engine::resolveSoundFX("A.WAV"), a});
    p.sounds.push_back({engine::resolveSoundFX("B.WAV"), b});
    e.eng.resources().adopt(p);
    auto d = testAnn();
    d->file.events[0].frames[1].sound = "A.WAV;B.WAV";
    e.an->attach(d);
    objects::seedCrtRand(7);
    std::vector<const audio::Pcm*> want;
    for (int i = 0; i < 6; i++) want.push_back(objects::crtRand() % 2 ? b.get() : a.get());
    objects::seedCrtRand(7);
    for (int i = 0; i < 6; i++) {
        e.run("AN^PLAY(\"WALK\")");
        e.run("AN^NEXTFRAME()");
        REQUIRE(e.an->frameSound());
        REQUIRE(e.an->frameSound()->randomized());
        REQUIRE(e.an->frameSound()->randomCurrent());
        CHECK(e.an->frameSound()->randomCurrent()->data() == want[(size_t)i]);
    }
}

TEST_CASE("ANIMO frame sound CRandomizedSound: an empty parent over its children, as the dll's vtable has it") {
    // ctor 0x100ec150: CSound4(CWindow) 0x10005a15 for itself (no buffer, not in the manager), a
    // CSound4(window, token, false, true) 0x10002ce3 per token (in the manager). overridden: Play
    // 0xc4 0x100ec4b0, Stop 0xc8 0x100ec550, setVolume / setPanning / setFrequency 0x100ec5a0 /
    // 0x100ec5f0 / 0x100ec640. isPlaying (0x64 -> IsPlaying 0xd0) stays CSound4's on the parent
    Env e;
    auto a = std::make_shared<audio::Pcm>();
    auto b = std::make_shared<audio::Pcm>();
    a->rate = b->rate = 22050;
    a->channels = b->channels = 1;
    a->loads = b->loads = true;
    a->samples.assign(22050, 1);
    b->samples.assign(22050, 2);
    engine::Resources::Prepared p;
    p.sounds.push_back({engine::resolveSoundFX("A.WAV"), a});
    p.sounds.push_back({engine::resolveSoundFX("B.WAV"), b});
    e.eng.resources().adopt(p);
    auto d = testAnn();
    d->file.events[0].frames[1].sound = "A.WAV;B.WAV";
    e.an->attach(d);
    e.run("AN^SETVOLUME(400)");
    e.run("AN^PLAY(\"WALK\")");
    e.run("AN^NEXTFRAME()");
    const engine::SoundPlayer* s = e.an->frameSound();
    REQUIRE(s);
    REQUIRE(s->randomChildren().size() == 2);
    const engine::SoundPlayer* c = s->randomCurrent();
    REQUIRE(c);
    // the child plays, the parent never does: no buffer of its own
    CHECK(c->isPlaying());
    CHECK(!s->isPlaying());
    CHECK(!s->hasBuffer());
    // SETVOLUME reached both children, made before it (the dll makes them at Load3)
    for (auto& k : s->randomChildren()) CHECK(k->volume() == (400 - 800) * 3200 / 800);
    CHECK(s->volume() == 0);
    // the children are in the CSoundManager, the parent is not
    const auto& l = e.eng.sounds().list();
    CHECK(std::find(l.begin(), l.end(), s) == l.end());
    CHECK(std::find(l.begin(), l.end(), c) != l.end());
    // STOP: StopNoNotify stops +0x254 with notify (vtable 0x48 -> Stop 0xc8): the picked child halts
    e.run("AN^STOP()");
    CHECK(!c->isPlaying());
}

TEST_CASE("ANIMO CLONE: flags, direction and anchor 0, loop counters and frame name buffers carried, events its own") {
    // CMC_Animo::clone 0x1002eb10, CAnimo::CAnimo(CAnimo&) N 0x100ae870 / W 0x100af060, CGraphicsObject 0x100055ab
    auto d = testAnn();
    wr16(d->file.events[1].raw, 0x2a, 3);  // LOOP: three rounds
    Env e(false);
    e.an->attach(d);
    e.run("AN^PLAY(\"LOOP\")");
    // 0, 1, 2, back to 1: the loop counter is 1
    for (int i = 0; i < 3; i++) e.run("AN^NEXTFRAME()");
    REQUIRE(e.i("AN^GETCFRAMEINEVENT()") == 1);
    e.an->flags |= 0x800000;
    e.run("AN^SETBACKWARD()");
    e.run("AN^SETANCHOR(5,6)");
    e.run("AN^CLONE(1)");
    auto* c = e.animo("AN_1");
    REQUIRE(c);
    CHECK(c->flags == 0);
    CHECK(!c->reverse);
    CHECK(c->anchorX == 0);
    CHECK(c->anchorY == 0);
    CHECK(c->ev == 1);
    CHECK(c->frame == 1);
    CHECK(!c->isPlaying());
    // the counter came along: two more rounds end it, the frame after the loop is next
    for (int i = 0; i < 4; i++) e.run("AN_1^NEXTFRAME()");
    CHECK(e.i("AN_1^GETCFRAMEINEVENT()") == 3);
    // the frame records point at the same name buffers
    e.run("AN_1^SETFRAMENAME(0,1,\"Q\")");
    CHECK(e.run("AN^GETFRAMENAME(0,1)").s == "Q");
    e.run("AN^SETFRAMENAME(0,2,\"R\")");
    CHECK(e.run("AN_1^GETFRAMENAME(0,2)").s == "R");
    // a reversed event is built in the clone's own event arrays (AddEvent)
    e.run("AN_1^PLAYREVERSE(\"WALK\")");
    CHECK(e.i("AN_1^GETNOE()") == 5);
    CHECK(e.i("AN^GETNOE()") == 4);
    // its frames get copies of the source frames' names (playReverse N 0x100adfd0: new[] + copy)
    CHECK(e.run("AN_1^GETFRAMENAME(\"WALK_reverse\",1)").s == "Q");
    e.run("AN_1^SETFRAMENAME(\"WALK_reverse\",1,\"Z\")");
    CHECK(e.run("AN_1^GETFRAMENAME(\"WALK_reverse\",1)").s == "Z");
    CHECK(e.run("AN^GETFRAMENAME(0,1)").s == "Q");
    CHECK(e.run("AN_1^GETFRAMENAME(0,1)").s == "Q");
}

TEST_CASE("ANIMO ctor: FLUSHAFTERPLAYED on the first player only, an empty PRELOAD preloads") {
    // CMC_Animo::CMC_Animo(container, element) N 0x1002f8f0 / W 0x1002fc40
    std::shared_ptr<engine::AnnData> t = testAnn(), u = pixAnn();
    Env e(false, {"AN:FILENAME=T.ANN", "AN:FLUSHAFTERPLAYED=TRUE", "AN:PRELOAD=", "AN:VISIBLE=TRUE"}, [&](Env& x) {
        x.provide("T.ANN", t);
        x.provide("U.ANN", u);
    });
    CHECK(e.an->loaded());
    CHECK(e.an->flushAfterPlayed);
    // hide releases the first player's data (CAnimo::Flush), show loads it again
    e.run("AN^HIDE()");
    CHECK(!e.an->loaded());
    e.run("AN^SHOW()");
    CHECK(e.i("AN^GETNOE()") == 4);
    // a LOAD's new player does not release after use
    e.run("AN^LOAD(\"U.ANN\")");
    CHECK(!e.an->flushAfterPlayed);
    e.run("AN^HIDE()");
    CHECK(e.an->loaded());
    CHECK(e.i("AN^GETNOE()") == 3);
    // the same file keeps the player and the flag as it is
    Env f(false, {"AN:FILENAME=T.ANN", "AN:FLUSHAFTERPLAYED=TRUE"}, [&](Env& x) { x.provide("T.ANN", t); });
    f.run("AN^LOAD(\"T.ANN\")");
    CHECK(f.an->flushAfterPlayed);
    // hidden, so only the preload loads it: PRELOAD= with no value is a preload, FALSE is not
    Env g(false, {"AN:FILENAME=T.ANN", "AN:PRELOAD="}, [&](Env& x) { x.provide("T.ANN", t); });
    CHECK(g.an->loaded());
    Env h(false, {"AN:FILENAME=T.ANN", "AN:PRELOAD=FALSE"}, [&](Env& x) { x.provide("T.ANN", t); });
    CHECK(!h.an->loaded());
}

TEST_CASE("ANIMO +0x254: one slot for the frame CSound, replaced by PlaySoundFX, let go of by StopNoNotify") {
    // PlaySoundFX N 0x100a8bd0 / W 0x100a93a0, StopNoNotify N 0x100a8ef0
    Env e;
    auto a = std::make_shared<audio::Pcm>();
    auto b = std::make_shared<audio::Pcm>();
    a->rate = b->rate = 22050;
    a->samples.assign(44100, 1);
    b->samples.assign(44100, 2);
    engine::Resources::Prepared p;
    p.sounds.push_back({engine::resolveSoundFX("A.WAV"), a});
    p.sounds.push_back({engine::resolveSoundFX("B.WAV"), b});
    e.eng.resources().adopt(p);
    auto d = testAnn();
    d->file.events[0].frames[1].sound = "A.WAV";
    d->file.events[0].frames[2].sound = "B.WAV";
    e.an->attach(d);
    e.run("AN^PLAY(\"WALK\")");
    CHECK(e.an->soundSlot() == nullptr);
    e.run("AN^NEXTFRAME()");
    const engine::SoundPlayer* sa = e.an->soundSlot();
    REQUIRE(sa);
    CHECK(sa->data() == a.get());
    CHECK(sa->isPlaying());
    // the next frame's sound: the old one stopped, the new one in the slot
    e.run("AN^NEXTFRAME()");
    const engine::SoundPlayer* sb = e.an->soundSlot();
    REQUIRE(sb);
    CHECK(sb != sa);
    CHECK(sb->data() == b.get());
    CHECK(!sa->isPlaying());
    CHECK(sb->isPlaying());
    // STOP: StopNoNotify stops it and empties the slot
    e.run("AN^STOP()");
    CHECK(e.an->soundSlot() == nullptr);
    CHECK(!sb->isPlaying());
    // the frame keeps its own CSound: the same one plays again
    e.run("AN^PLAY(\"WALK\")");
    e.run("AN^NEXTFRAME()");
    CHECK(e.an->soundSlot() == sa);
    // the file's 0x80000: the slot stays and keeps playing
    e.an->flags |= 0x80000;
    e.run("AN^STOP()");
    CHECK(e.an->soundSlot() == sa);
    CHECK(sa->isPlaying());
    // with 0x400000 the frame's name is streamed and +0x254 is not touched
    e.an->flags = 0x400000;
    e.run("AN^PLAY(\"WALK\")");
    e.run("AN^NEXTFRAME()");
    CHECK(e.an->soundSlot() == sa);
    REQUIRE(e.an->frameSound());
    CHECK(e.an->frameSound() != sa);
    CHECK(e.an->frameSound()->data() == a.get());
}

TEST_CASE("ANIMO in a scene lists its player under the file name (CMC_Animo::load 0x1002f070), a speaking node finds it") {
    // KONST_ECZKA: SEGADAJA's GADA1 has ANIMOFN=KRET.ANN, the scene's ANNKRET has FILENAME
    // KRET.ANN; CSpeakingAnimation::setAnimation 0x100012df gets that player from the unit's
    // resources and plays it (no second copy at priority 1000)
    Env e(false, {"OBJECT=KR", "KR:TYPE=ANIMO", "KR:FILENAME=KRET.ANN", "KR:PRIORITY=10", "KR:TOCANVAS=TRUE"});
    auto* kr = e.animo("KR");
    REQUIRE(kr);
    auto& ur = objects::unitResources(e.eng);
    CHECK(ur.contains(kr));
    CHECK(ur.uses(kr) == 1);
    // LOAD of another file: off the list under the old name (remove 0x10005d2b), on it under
    // the new one
    e.run("KR^LOAD(\"OTHER.ANN\")");
    CHECK(ur.uses(kr) == 1);
    CHECK(ur.get("KRET.ANN", 'A') == nullptr);
    CHECK(ur.get("kret.ann", 'A') == nullptr);
    CHECK(ur.get("OTHER.ANN", 'A').get() == kr);
}

TEST_CASE("ANIMO in a scene: LOAD back to a file others hold takes the listed player's priority (CUTSCENKI's iris)") {
    // CMC_Animo::load 0x1002f070: every ANNn of cutscenki.cnv starts on one _PUSTA.ANN player at
    // priority 0. a release is LOAD("_PUSTA.ANN"): get 0x10004f66 hands back that player and
    // put 0x10004151 finds it on the screen, so the old 110 is gone and what loads next is at 0.
    // 00B_INTRO: end.ann, loaded last with no priority, comes after the dog and covers it
    Env e(false, {"OBJECT=A0", "A0:TYPE=ANIMO", "A0:FILENAME=P.ANN", "A0:PRIORITY=0", "A0:TOCANVAS=TRUE", "A0:VISIBLE=TRUE",
                  "OBJECT=A1", "A1:TYPE=ANIMO", "A1:FILENAME=P.ANN", "A1:PRIORITY=0", "A1:TOCANVAS=TRUE", "A1:VISIBLE=TRUE"});
    auto iris = pixAnn();
    auto& raw = iris->file.images[1].packed.data;
    for (auto& b : raw) b = 0x55;
    e.provide("DOG.ANN", pixAnn());
    e.provide("IRIS.ANN", iris);

    e.run("A0^LOAD(\"OLD.ANN\")");
    e.run("A0^SETPRIORITY(110)");
    CHECK(e.i("A0^GETPRIORITY()") == 110);
    e.run("A0^LOAD(\"P.ANN\")");
    CHECK(e.i("A0^GETPRIORITY()") == 0);
    // the player is one: its priority moves for everyone holding it
    e.run("A1^SETPRIORITY(7)");
    CHECK(e.i("A0^GETPRIORITY()") == 7);
    e.run("A1^SETPRIORITY(0)");
    CHECK(e.i("A0^GETPRIORITY()") == 0);

    e.run("A0^LOAD(\"DOG.ANN\")");
    e.run("A1^LOAD(\"IRIS.ANN\")");
    CHECK(e.i("A0^GETPRIORITY()") == 0);
    CHECK(e.i("A1^GETPRIORITY()") == 0);
    e.run("A0^PLAY(\"B\")");
    e.run("A1^PLAY(\"B\")");
    gfx::Surface s;
    s.resize(4, 4);
    e.eng.canvas().render(s);
    CHECK(s.px[0] == 0x5555);

    // the last holder gone, the file's player is gone: a new one at the old priority
    Env l(false, {"OBJECT=A0", "A0:TYPE=ANIMO", "A0:FILENAME=P.ANN", "A0:PRIORITY=0", "A0:TOCANVAS=TRUE"});
    l.run("A0^LOAD(\"OLD.ANN\")");
    l.run("A0^SETPRIORITY(110)");
    l.run("A0^LOAD(\"P.ANN\")");
    CHECK(l.i("A0^GETPRIORITY()") == 110);
}

TEST_CASE("ANIMO in a scene: one reference counted CAnimo6 per file, shared by the ANIMOs that load it") {
    // CMC_Animo::load N 0x1002f070 / W 0x1002f3c0, CResourcesManager::get 0x100def50 / remove 0x10005d2b (W 0x10005df3)
    std::shared_ptr<engine::AnnData> p = testAnn(), q = pixAnn();
    Env e(false,
          {"OBJECT=A0", "A0:TYPE=ANIMO", "A0:FILENAME=P.ANN", "A0:PRIORITY=3", "A0:TOCANVAS=TRUE", "A0:VISIBLE=TRUE",
           logOn("A0", "ONSTARTED", "0"), "OBJECT=A1", "A1:TYPE=ANIMO", "A1:FILENAME=P.ANN", "A1:PRIORITY=9",
           "A1:TOCANVAS=TRUE", "A1:VISIBLE=TRUE", logOn("A1", "ONSTARTED", "1")},
          [&](Env& x) {
              x.provide("P.ANN", p);
              x.provide("Q.ANN", q);
              x.provide("R.ANN", q);
          });
    auto* a0 = e.animo("A0");
    auto* a1 = e.animo("A1");
    auto& ur = objects::unitResources(e.eng);
    // one player, on the screen once at the first one's priority (put finds it there)
    objects::Animo* shared = a0->player();
    CHECK(a1->player() == shared);
    CHECK(ur.uses(shared) == 2);
    CHECK(e.i("A1^GETPRIORITY()") == 3);
    int onScreen = 0;
    for (auto& it : e.eng.canvas().items()) onScreen += it.d == shared;
    CHECK(onScreen == 1);
    // what one does the other sees, and both CMC_Animos are its notifiers
    e.run("A1^SETPOSITION(40,50)");
    CHECK(e.i("A0^GETPOSITIONX(1)") == 40);
    e.clear();
    e.run("A1^PLAY(\"WALK\")");
    CHECK(e.run("A0^ISPLAYING()").b);
    CHECK(e.logged() == "01");
    // A0 moves on: the old player only loses a reference and stays where it is for A1
    e.run("A0^LOAD(\"Q.ANN\")");
    CHECK(a0->player() != shared);
    CHECK(a1->player() == shared);
    CHECK(ur.uses(shared) == 1);
    CHECK(e.eng.canvas().contains(shared));
    CHECK(e.i("A1^GETPOSITIONX(1)") == 40);
    CHECK(e.i("A0^GETPOSITIONX(1)") == 0);
    CHECK(e.i("A0^GETNOE()") == 3);
    CHECK(e.i("A1^GETNOE()") == 4);
    // the new one at the old one's priority; A0 is still a notifier of the old one (no
    // removeNotifier) and reads its own +0x58 when A1's player starts
    CHECK(e.i("A0^GETPRIORITY()") == 3);
    e.clear();
    e.run("A1^PLAY(\"WALK\")");
    CHECK(e.logged() == "01");
    // the last holder leaves: hidden, off the screen, deleted
    e.run("A1^LOAD(\"R.ANN\")");
    CHECK(!e.eng.canvas().contains(shared));
    CHECK(!ur.contains(shared));
    CHECK(!shared->visible);
    // R.ANN is a file of its own: A1 gets a new player, A0 keeps Q's
    CHECK(a1->player() != a0->player());
    CHECK(e.i("A1^GETPRIORITY()") == 3);
    // a third ANIMO loading Q.ANN gets A0's
    e.run("A1^LOAD(\"Q.ANN\")");
    CHECK(a1->player() == a0->player());
    CHECK(ur.uses(a0->player()) == 2);
    // that load's vtable 0x2c is CPlayable::setNotifier 0x10004cbe (removeAll, then add): A1 is
    // the listed player's only notifier now, A0 no longer hears it
    e.clear();
    e.run("A0^PLAY()");
    CHECK(e.logged() == "1");
    // PLAY with a name is addNotifier 0x100053f8: A0 comes back after A1
    e.clear();
    e.run("A0^PLAY(\"A\")");
    CHECK(e.logged() == "10");
}

TEST_CASE("ANIMO LOAD of the same file: the player stays, the +0x68 playables still get substAnimation") {
    // CMC_Animo::load 0x1002f070 (W 0x1002f3c0): the equalsIgnoreCase hit jumps to 0x1002f3d0
    std::shared_ptr<engine::AnnData> t = testAnn();
    Env e(false, {"AN:FILENAME=T.ANN"}, [&](Env& x) { x.provide("T.ANN", t); });
    int subst = 0;
    int key = 0;
    e.an->addSeq(&key, [&] { subst++; });
    e.run("AN^SETPOSITION(10,20)");
    e.run("AN^LOAD(\"t.ann\")");
    CHECK(subst == 1);
    CHECK(e.i("AN^GETPOSITIONX(1)") == 10);
    e.run("AN^LOAD(\"T.ANN\")");
    CHECK(subst == 2);
    e.an->removeSeq(&key);
}

TEST_CASE("ANIMO ONFRAMECHANGED of an unnamed frame: the event name as it is, a named frame's upper cased") {
    // CMC_Animo::onPlayableTick N 0x1002fce0 / W 0x10030030
    auto d = testAnn();
    d->file.events[0].name = "walk";
    d->file.events[1].name = "loop";
    Env e(false, {logOn("AN", "ONFRAMECHANGED^loop", "l"), logOn("AN", "ONFRAMECHANGED^LOOP", "L"),
                  logOn("AN", "ONFRAMECHANGED^walk", "w"), logOn("AN", "ONFRAMECHANGED^WALK", "W")});
    e.an->attach(d);
    e.clear();
    // LOOP's frames have no name: FRAME^n, then ^loop
    e.run("AN^SETFRAME(1,0)");
    CHECK(e.logged() == "l");
    // WALK's are named (W0..): ^W1 has no handler, then ^WALK
    e.clear();
    e.run("AN^SETFRAME(0,1)");
    CHECK(e.logged() == "W");
}

TEST_CASE("ANIMO GETMAXWIDTH / GETMAXHEIGHT: each frame's own size, a turned RiKN frame's new one") {
    // CMC_Animo_Runner::getMaxWidth 0x100326e0 -> CAnimo6::GetMaxWidth 0x100af830: frame vtable 0xc4 (+0x38)
    REQUIRE(engine::game().turnFrame);
    auto d = pixAnn();
    auto& f = d->file.events[0].frames[0];
    f.extraPtr = 1;
    f.extra.assign(16, 0);
    float angle = 90.0f, sx = 3.0f, sy = 3.0f;
    std::memcpy(f.extra.data() + 4, &angle, 4);
    std::memcpy(f.extra.data() + 8, &sx, 4);
    std::memcpy(f.extra.data() + 12, &sy, 4);
    Env e(false);
    e.an->attach(d);
    CHECK(e.i("AN^GETMAXWIDTH()") == 4);
    CHECK(e.i("AN^GETMAXHEIGHT()") == 3);
    // the redraw turns image 0 (event A): its own size grows, GETWIDTH keeps the animo's +0x38
    gfx::Surface s;
    s.resize(64, 64);
    e.an->draw(s);
    CHECK(e.an->frameW(0) > 4);
    CHECK(e.i("AN^GETMAXWIDTH()") == e.an->frameW(0));
    CHECK(e.i("AN^GETMAXHEIGHT()") == e.an->frameH(0));
    CHECK(e.i("AN^GETWIDTH()") == 4);
}

TEST_CASE("ANIMO SETFRAME with a DOUBLE or BOOL: read as a string object, \"\" or the dll's crash") {
    // setFrame 0x10030a90: CMC_String::getValue 0x1008fb60 on a CMC_Double reads +0x54 / +0x58 / +0x5c
    Env e(true, {"OBJECT=DZ", "DZ:TYPE=DOUBLE", "DZ:VALUE=0", "OBJECT=DN", "DN:TYPE=DOUBLE", "DN:VALUE=-1.5",
                 "OBJECT=DP", "DP:TYPE=DOUBLE", "DP:VALUE=1.5", "OBJECT=DF", "DF:TYPE=DOUBLE", "DF:VALUE=-1",
                 "DF:DEFAULT=0.1", "OBJECT=BT", "BT:TYPE=BOOL", "BT:VALUE=TRUE"});
    // value <= 0: length 0, the name is "" and no event has it: event 0
    e.run("AN^SETFRAME(2,0)");
    e.run("AN^SETFRAME(DZ,1)");
    CHECK(e.i("AN^GETEVENTNUMBER()") == 0);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 1);
    e.run("AN^SETFRAME(2,0)");
    e.run("AN^SETFRAME(DN,2)");
    CHECK(e.i("AN^GETEVENTNUMBER()") == 0);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 2);
    // as the frame: "" names no frame (an unnamed one answers "Default"), nothing happens
    e.run("AN^SETFRAME(1,DZ)");
    CHECK(e.i("AN^GETEVENTNUMBER()") == 0);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 2);
    // a positive value or a huge capacity, or a BOOL: skipped
    e.run("AN^SETFRAME(DP,0)");
    e.run("AN^SETFRAME(DF,0)");
    e.run("AN^SETFRAME(BT,0)");
    e.run("AN^SETFRAME(1,BT)");
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 2);
#ifndef _WIN32
    CHECK(abortsInStrictMode([&] { e.run("AN^SETFRAME(DP,0)"); }));
    CHECK(abortsInStrictMode([&] { e.run("AN^SETFRAME(DF,0)"); }));
    CHECK(abortsInStrictMode([&] { e.run("AN^SETFRAME(BT,0)"); }));
    CHECK(abortsInStrictMode([&] { e.run("AN^SETFRAME(0,BT)"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^SETFRAME(DZ,0)"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^SETFRAME(\"LOOP\",1)"); }));
#endif
}

#ifndef _WIN32
TEST_CASE("ANIMO indexes below -1: nothing by default, the dll's read before the arrays crashes in strict mode") {
    // Play(int) 0x100ae510, SetEventFrame(int, int) 0x100ad7d0, SetFrame(int) N 0x100ad0a0 / W 0x100ad870
    Env e;
    e.run("AN^SETFRAME(0,1)");
    e.run("AN^SETFRAME(-2,0)");
    e.run("AN^SETFRAME(0,-2)");
    e.run("AN^SETFRAME(-2)");
    e.an->play(-2, 0);
    CHECK(e.i("AN^GETEVENTNUMBER()") == 0);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 1);
    CHECK(!e.an->isPlaying());
    CHECK(abortsInStrictMode([&] { e.run("AN^SETFRAME(-2,0)"); }));
    CHECK(abortsInStrictMode([&] { e.run("AN^SETFRAME(0,-2)"); }));
    CHECK(abortsInStrictMode([&] { e.run("AN^SETFRAME(-1)"); }));
    CHECK(abortsInStrictMode([&] { e.an->play(-1, 0); }));
    // -1 is the current event / frame 0, past the end is checked
    CHECK(!abortsInStrictMode([&] { e.run("AN^SETFRAME(-1,-1)"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^SETFRAME(9,-2)"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^SETFRAME(9)"); }));
    CHECK(!abortsInStrictMode([&] { e.an->play(9, 0); }));
}
#endif

TEST_CASE("ANIMO ISPAUSED: run id 14 reads CPlayable+0x1c bit 1, no script name reaches it") {
    // CMC_Animo_Runner::isPaused N 0x10030e20 / W 0x10031170: getStatus (+0x174) & 2. Pause
    // 0x100a8fc0 writes 2, Resume 0x100a8ff0 1, Play 1, StopNoNotify 0x100a8ef0 0
    Env e;
    CHECK(!e.an->isPausedRunner().b);
    e.run("AN^PLAY(\"WALK\")");
    CHECK(e.an->pstatus == 1);
    CHECK(!e.an->isPausedRunner().b);
    e.run("AN^PAUSE()");
    CHECK(e.an->pstatus == 2);
    CHECK(e.an->isPausedRunner().b);
    CHECK(e.an->isPausedPlayable());
    // stop does nothing while paused (+0x238 is 2), the status stays
    e.run("AN^STOP(FALSE)");
    CHECK(e.an->isPausedRunner().b);
    e.run("AN^RESUME()");
    CHECK(e.an->pstatus == 1);
    CHECK(!e.an->isPausedRunner().b);
    e.run("AN^STOP(FALSE)");
    CHECK(e.an->pstatus == 0);
    // the name stays unknown to the runner
    CHECK(e.run("AN^ISPAUSED()").type == script::VType::None);
}

TEST_CASE("ANIMO MERGEALPHA: the saved area lives on the mask, the next merge with it restores into any object") {
    // CGraphicsObject::mergeAlpha 0x100bba60 keeps +0x104..+0x118 on the mask; restoreAlpha
    // 0x10001bbd writes them into the object of the call, whichever it is
    Env e(false, {"OBJECT=BN", "BN:TYPE=ANIMO", "OBJECT=CN", "CN:TYPE=ANIMO"});
    e.an->attach(pixAnn());  // AN image 0, 4x3 at (2,5)
    e.animo("CN")->attach(pixAnn());
    e.animo("BN")->attach(pixAnn());
    e.run("BN^SETFRAME(2,0)");  // the mask: 3x2, alpha 255 255 255 / 0 0 0
    e.run("AN^MERGEALPHA(0,0,\"BN\")");
    CHECK(e.i("AN^GETALPHA(2,5)") == -1);
    // CN gets AN's saved bytes back (0 255 20 / 40 50 60) first, then the mask again at (1,0)
    e.run("CN^MERGEALPHA(1,0,\"BN\")");
    CHECK(e.i("CN^GETALPHA(2,5)") == 0);
    CHECK(e.i("CN^GETALPHA(3,5)") == -1);
    CHECK(e.i("CN^GETALPHA(2,6)") == 40);
    CHECK(e.i("CN^GETALPHA(3,6)") == 0);
    // AN keeps the merged bytes: nothing restores them there any more
    CHECK(e.i("AN^GETALPHA(2,5)") == -1);
    // past the size: CN gets the bytes it lost back, the save is freed
    e.run("CN^MERGEALPHA(9,0,\"BN\")");
    CHECK(e.i("CN^GETALPHA(3,5)") == -1);
    CHECK(e.i("CN^GETALPHA(3,6)") == 50);
    e.run("CN^MERGEALPHA(9,0,\"BN\")");
    CHECK(e.i("CN^GETALPHA(3,6)") == 50);
}

#ifndef _WIN32
TEST_CASE("ANIMO MERGEALPHA: a frame without alpha or missing parameters crash the dll, strict mode only") {
    // memcpy into or out of a null +0xb0; getParameter past the vector
    Env e(false, {"OBJECT=BN", "BN:TYPE=ANIMO"});
    e.an->attach(pixAnn());
    e.animo("BN")->attach(pixAnn());
    e.run("AN^SETFRAME(1,0)");  // 2x2 without alpha
    e.run("AN^MERGEALPHA(0,0,\"BN\")");
    CHECK(abortsInStrictMode([&] { e.run("AN^MERGEALPHA(0,0,\"BN\")"); }));
    CHECK(abortsInStrictMode([&] { e.run("AN^MERGEALPHA(0,0)"); }));
    // the save the first call left is restored into the null plane too
    CHECK(abortsInStrictMode([&] { e.run("AN^MERGEALPHA(5,5,\"BN\")"); }));
    // no such object: nothing
    CHECK(!abortsInStrictMode([&] { e.run("AN^MERGEALPHA(0,0,\"NOPE\")"); }));
}
#endif

TEST_CASE("ANIMO FLIPH on a turned RiKN frame: the frame object's turned data flips, its flag toggles") {
    // CAnimo6::FlipH 0x100afb30 calls each frame object's FlipH (vtable 0x94): a frame the redraw
    // turned holds the turned copy in +0x44 / +0xb0, so that copy is what flips
    REQUIRE(engine::game().turnFrame);
    auto d = pixAnn();
    auto& f = d->file.events[0].frames[0];
    f.extraPtr = 1;
    f.extra.assign(16, 0);
    float angle = 90.0f, sx = 1.0f, sy = 1.0f;
    std::memcpy(f.extra.data() + 4, &angle, 4);
    std::memcpy(f.extra.data() + 8, &sx, 4);
    std::memcpy(f.extra.data() + 12, &sy, 4);
    Env e(false);
    e.an->attach(d);
    gfx::Surface s;
    s.resize(64, 64);
    e.an->draw(s);
    const formats::Bitmap* t = e.an->frameBitmap(0);
    REQUIRE(t != e.an->frameBitmap(1));
    std::vector<uint16_t> before = t->px;
    int w = t->w, h = t->h;
    e.run("AN^FLIPH()");
    const formats::Bitmap* u = e.an->frameBitmap(0);
    for (int r = 0; r < h; r++)
        for (int c = 0; c < w; c++) CHECK(u->px[(size_t)r * w + c] == before[(size_t)(h - 1 - r) * w + c]);
    // RESETFLIPS flips it back by the frame's own flag
    e.run("AN^RESETFLIPS()");
    CHECK(e.an->frameBitmap(0)->px == before);
}

#ifndef _WIN32
TEST_CASE("ANIMO PLAYREVERSE of an event with unnamed frames: the name copy reads a null pointer, strict mode only") {
    // CAnimo::playReverse N 0x100adfd0 / W 0x100ae7c0: strlen of the source frame's +0 name
    Env e;
    CHECK(abortsInStrictMode([&] { e.run("AN^PLAYREVERSE(\"LOOP\")"); }));
    CHECK(!abortsInStrictMode([&] { e.run("AN^PLAYREVERSE(\"WALK\")"); }));
    e.run("AN^PLAYREVERSE(\"LOOP\")");
    CHECK(e.run("AN^GETEVENTNAME()").s == "LOOP_reverse");
}
#endif

TEST_CASE("CAnimo::Continue: the current event's fps, playing, then Next; no script or dll caller reaches it") {
    // N 0x100a8e60 / W 0x100a9630 (vtable 0x138 / 0x13c): +0x220 < +0x21c with frames: +0x244 the
    // event's +0x2e (0 is 15), +0x238 0, +0x174 1, Next (vtable 0x160 / 0x164)
    auto d = testAnn();
    d->file.events[1].raw[0x2e] = 7;  // LOOP
    Env e(false);
    e.an->attach(d);
    e.run("AN^SETFRAME(\"WALK\",0)");
    e.an->fps = 3;
    REQUIRE(e.an->state != 0);
    e.an->continuePlay();
    CHECK(e.an->fps == 15);
    CHECK(e.an->state == 0);
    CHECK(e.an->pstatus == 1);
    CHECK(e.i("AN^GETCFRAMEINEVENT()") == 1);
    e.run("AN^SETFRAME(\"LOOP\",0)");
    e.an->continuePlay();
    CHECK(e.an->fps == 7);
    // no frames (EMPTY): nothing
    e.run("AN^STOP(FALSE)");
    e.an->ev = 3;
    e.an->fps = 2;
    e.an->continuePlay();
    CHECK(e.an->fps == 2);
    CHECK(e.an->state != 0);
}

TEST_CASE("ANIMO hit tests read the frame the last redraw drew (CAnimo::GetPixel +0x22c)") {
    // CAnimo6::redraw 0x100af330 leaves +0x22c on the frame object it drew; CAnimo::GetPixel
    // 0x100069c4 reads that one when set, with the point CAnimo6::ClientCoords made from the
    // current frame's position, and the frame's own Width as the stride
    Env e(false);
    e.an->attach(pixAnn());
    e.run("AN^SETFRAME(\"A\",0)");  // image 0, 4x3 at (2,5)
    // before any redraw: the current frame
    CHECK(e.an->alphaAt(2, 5) == 0);
    CHECK(e.an->alphaAt(3, 5) == 255);
    gfx::Surface s;
    s.resize(64, 64);
    e.an->draw(s);
    e.run("AN^SETFRAME(\"C\",0)");  // image 2, 3x2 at (1,1), alpha 255 255 255 / 0 0 0
    // (1,2) is (0,1) of image 2, but image 0 is read: index 4 * 1 + 0, alpha 40
    CHECK(e.an->alphaAt(1, 2) == 40);
    e.an->draw(s);
    CHECK(e.an->alphaAt(1, 2) == 0);
    CHECK(e.an->alphaAt(1, 1) == 255);
}

TEST_CASE("ANIMO ISAT with alpha on a frame without a plane: GetPixel answers 0 past the alpha size") {
    // CGraphicsObject::GetPixel 0x100020cc: an index above +0xa0 (0 without a plane) is 0, only
    // index 0 reads through the null plane
    Env e;  // testAnn: no alpha, frame 0 of WALK is image 0 at (2,5) moved by (1,3)
    e.run("AN^SETFRAME(\"WALK\",0)");
    CHECK(!e.run("AN^ISAT(6,13,TRUE)").b);
    CHECK(e.run("AN^ISAT(6,13,FALSE)").b);
#ifndef _WIN32
    CHECK(!abortsInStrictMode([&] { e.run("AN^ISAT(6,13,TRUE)"); }));
    CHECK(abortsInStrictMode([&] { e.run("AN^ISAT(5,13,TRUE)"); }));
#endif
}

TEST_CASE("CAnimo::Load: ~CFile's second fclose of the FILE Close closed changes nothing, unless PlaySoundFX opened one between") {
    // CAnimo::Load(CXString) N 0x100aede0 / W 0x100af5d0, CFile::Close N 0x100f51d0 / W 0x100f5250,
    // ~CFile 0x100018b6; msvcr80 fclose 0x78141fde on a _flag 0 stream: EOF, nothing else
    Env e(false, {"AN:FILENAME=T.ANN", "AN:PRELOAD=FALSE"});
    auto a = std::make_shared<audio::Pcm>();
    a->rate = 22050;
    a->samples.assign(44100, 1);
    engine::Resources::Prepared p;
    p.sounds.push_back({engine::resolveSoundFX("A.WAV"), a});
    e.eng.resources().adopt(p);
    auto d = testAnn();
    d->file.headerFlags = 0x400000;
    d->file.events[0].frames[0].sound = "A.WAV";
    // a load of either game: stopped (+0x238 1), so SetEventFrame plays nothing and opens nothing
    e.an->loadAnnFile(d);
    CHECK(e.an->loaded());
    CHECK(e.an->lastLoadSecondClose() == 0);
    CHECK(e.an->frameSound() == nullptr);
    // a failed open has no FILE: no Close, no second close
    e.an->loadAnnFile(nullptr);
    CHECK(e.an->lastLoadSecondClose() == 0);
#ifndef _WIN32
    CHECK(!abortsInStrictMode([&] { e.an->loadAnnFile(d); }));
    // playing (+0x238 0): PlaySoundFX's CSndStream opens its file in the slot Close freed, and
    // ~CFile closes it under the stream
    CHECK(abortsInStrictMode([&] {
        e.an->state = 0;
        e.an->loadAnnFile(d);
    }));
#endif
    // guarded: the stream plays on
    e.an->state = 0;
    e.an->loadAnnFile(d);
    CHECK(e.an->lastLoadSecondClose() == 1);
    REQUIRE(e.an->frameSound());
    CHECK(e.an->frameSound()->isPlaying());
}

TEST_CASE("CAnimo::Load(CXString) 0x100aede0: a failed open still runs the tail, frame 0 and the first event") {
    Env e(false, {"AN:FILENAME=T.ANN", "AN:PRELOAD=FALSE"});
    e.an->loadAnnFile(testAnn());
    e.an->setEventFrame(1, 2);
    CHECK(e.an->ev == 1);
    CHECK(e.an->frame == 2);
    // +0x1ec 0, +0x220 getFirstEvent of what it holds (WALK), SetEventFrame(it, 0)
    e.an->loadAnnFile(nullptr);
    CHECK(e.an->ev == 0);
    CHECK(e.an->frame == 0);
    CHECK(e.an->loaded());
    // nothing held: getFirstEvent gives 0, SetEventFrame finds no event
    Env f(false, {"AN:FILENAME=T.ANN", "AN:PRELOAD=FALSE"});
    f.an->ev = 3;
    f.an->frame = 5;
    f.an->loadAnnFile(nullptr);
    CHECK(f.an->ev == 0);
    CHECK(f.an->frame == 0);
    CHECK(!f.an->loaded());
}

namespace {
bool rectIs(const gfx::Rect& r, int x0, int y0, int x1, int y1) {
    return r.x0 == x0 && r.y0 == y0 && r.x1 == x1 && r.y1 == y1;
}
}

TEST_CASE("getGraphicsObject ANIMO!FRAME: CAnimo::getFrame, the frame object of the first frame of that name") {
    // getGraphicsObject N 0x10023520 -> CAnimo::getFrame N 0x100a8880: events in order, the frame
    // record's name ignoring case, +0x228[the event's image index]
    Env e(false, {"OBJECT=AN2", "AN2:TYPE=ANIMO"});
    e.an->attachPlayer(testAnn());
    gfx::Drawable* f = objects::graphicsObject(&e.scene, "AN!W1");
    REQUIRE(f);
    CHECK(f != e.an->player());
    // the same object again, by any case
    CHECK(objects::graphicsObject(&e.scene, "AN!w1") == f);
    // image 1: 20x9 at (-3,4). GetBoundingBox clamps left / top at 0, getRect does not
    CHECK(rectIs(f->boundingBox(), 0, 4, 17, 13));
    CHECK(rectIs(f->getRect(), -3, 4, 17, 13));
    CHECK(f->gfxWidth() == 20);
    CHECK(f->gfxHeight() == 9);
    // W2 is image 2
    gfx::Drawable* f2 = objects::graphicsObject(&e.scene, "AN!W2");
    REQUIRE(f2);
    CHECK(rectIs(f2->getRect(), 0, 0, 4, 3));
    // no such frame (LOOP's frames have no name pointer: ""), and no part: the animo itself
    CHECK(objects::graphicsObject(&e.scene, "AN!NOPE") == nullptr);
    CHECK(objects::graphicsObject(&e.scene, "AN!") == e.an->player());
    // CGraphicsObject::Visible on the frame object: its own +0x154 only
    CHECK(f->isVisible());
    bool animoVisible = e.an->player()->visible;
    f->setVisible(false);
    CHECK(!f->isVisible());
    CHECK(e.an->player()->visible == animoVisible);
    // getGraphicsObjectName knows no frame object
    CHECK(objects::graphicsObjectName(&e.scene, f, true) == "UNKNOWN");
    // a clipping rect cuts the bounding box (moved by GetPosition, the image's +0x164)
    CHECK(f->setClippingRect({1, 1, 5, 4}));
    CHECK(rectIs(f->boundingBox(), 0, 5, 2, 8));
    // an ANIMO without a load: getAnimo is null, getFrame reads through it (null here)
    CHECK(objects::graphicsObject(&e.scene, "AN2!W1") == nullptr);
    // a new load drops the frame objects (here; the dll's die with their CAnimo)
    e.an->attachPlayer(testAnn());
    CHECK(objects::graphicsObject(&e.scene, "AN!W1") != nullptr);
}

TEST_CASE("getGraphicsObject CANVASOBSERVER: the window's CRefreshScreen as a graphics object") {
    // getGraphicsObject N 0x10023520 type 0x67: container +0x5c (the window) +0x70
    Env e(true, {"OBJECT=CANVASOBSERVER", "CANVASOBSERVER:TYPE=CANVAS_OBSERVER"});
    gfx::Drawable* s = objects::graphicsObject(&e.scene, "CANVASOBSERVER");
    REQUIRE(s);
    CHECK(s == &e.eng.screenObject());
    int w = e.eng.canvas().width, h = e.eng.canvas().height;
    // CGraphicsObject(window, GetScreenSize, bpp): (0, 0) and the screen size
    CHECK(rectIs(s->boundingBox(), 0, 0, w, h));
    CHECK(rectIs(s->getRect(), 0, 0, w, h));
    CHECK(s->gfxWidth() == w);
    CHECK(s->isVisible());
    CHECK(!s->hasAlpha());
    // SetDestiny cuts the bounding box to the destiny's size
    s->setDestiny(100, 50);
    CHECK(rectIs(s->boundingBox(), 0, 0, 100, 50));
    // CRefreshScreen::Visible: Visible(v) on every object of the refresh list, its own flag stays
    e.eng.canvas().put(e.an, 0);
    e.an->setVisible(true);
    s->setVisible(false);
    CHECK(!e.an->visible);
    CHECK(s->isVisible());
    s->setVisible(true);
    CHECK(e.an->visible);
    // Redraw with +0x164 clear and redraw with +0x44 null draw nothing
    gfx::Surface dst;
    dst.resize(4, 4);
    dst.px.assign(16, 0x1234);
    s->draw(dst);
    s->redrawInto(dst);
    CHECK(dst.px == std::vector<uint16_t>(16, 0x1234));
    CHECK(objects::graphicsObjectName(&e.scene, s, true) == "UNKNOWN");
    e.eng.canvas().remove(e.an);
}

#ifndef _WIN32
TEST_CASE("CRefreshScreen::Visible with the screen in its own refresh list: endless in the dll, strictCrash") {
    Env e(true, {"OBJECT=CANVASOBSERVER", "CANVASOBSERVER:TYPE=CANVAS_OBSERVER"});
    gfx::Drawable* s = objects::graphicsObject(&e.scene, "CANVASOBSERVER");
    REQUIRE(s);
    e.eng.canvas().put(e.an, 0);
    e.eng.canvas().put(s, 1);
    // the guard: the others still get it
    e.an->setVisible(true);
    s->setVisible(false);
    CHECK(!e.an->visible);
    CHECK(abortsInStrictMode([&] { s->setVisible(true); }));
    e.eng.canvas().remove(s);
    e.eng.canvas().remove(e.an);
}
#endif

// riu's workshop blueprint on a touch screen: s21_0_Warsztat.cnv's ANIMOPROJEKT is SETASBUTTON(TRUE,TRUE)
// with ONFOCUSON={;} and no ONCLICK handler, PROJEKT.ANN opens on ONFOCUSON and folds on ONCLICK. a tap is a move and a
// press: the touch layer (app_main.cpp, platform/touchtoggle.h) holds the press back when it was folded before the move
TEST_CASE("touch toggle: riu's workshop blueprint opens on a tap and folds on the next") {
    struct Row {
        const engine::GameProfile* was;
        Row() { was = engine::swapGame(&engine::riuRow()); }
        ~Row() { engine::swapGame(was); }
    } row;
    REQUIRE(engine::game().touchToggleAnimo);
    CHECK(std::string(engine::game().touchToggleAnimo("S21_0_WARSZTAT")) == "ANIMOPROJEKT");
    CHECK(engine::game().touchToggleAnimo("S21_1_WARSZTAT") == nullptr);
    Env e(false, {"OBJECT=BT", "BT:TYPE=ANIMO", "BT:ONFOCUSON={;}", "BT:ONINIT={THIS^SETASBUTTON(TRUE,TRUE);}"});
    auto* bt = e.animo("BT");
    bt->attach(buttonAnn());
    e.run("BT^SETASBUTTON(TRUE,TRUE)");
    e.run("BT^SETPOSITION(100,100)");
    auto& in = e.eng.input();
    auto& cv = e.eng.canvas();
    platform::TouchToggle t;
    auto ev = [&] { return e.run("BT^GETEVENTNAME()").s; };
    // what app_main does with a tap at x, y: the move (snapped before it), then the press unless held back
    auto tap = [&](int x, int y) {
        t.move(bt->touchOpen);
        in.onMouseMove(cv, x, y);
        if (t.press(in.clickTakenBy(cv, x, y, bt))) bt->touchShow();
        else in.onLButtonDown(cv, x, y);
        if (!t.release()) in.onLButtonUp(cv, x, y);
    };
    // (taps inside ONCLICK's 4x4 picture too: the button's box is the frame shown, buttonBox)
    tap(101, 101);
    CHECK(ev() == "ONFOCUSON");
    CHECK(bt->touchOpen);
    tap(101, 101);
    CHECK(ev() == "ONCLICK");
    CHECK(!bt->touchOpen);
    // the same place again (no motion: the focus stays, onMouseMove gives nothing): shown by the toggle itself,
    // ONCLICK still running or not
    tap(101, 101);
    CHECK(ev() == "ONFOCUSON");
    tap(102, 102);
    CHECK(ev() == "ONCLICK");
    tap(101, 101);
    CHECK(ev() == "ONFOCUSON");
    // a tap off it folds it as a mouse leaving does, and the next on it opens it
    tap(50, 50);
    CHECK(ev() == "ONFOCUSOFF");
    CHECK(!bt->touchOpen);
    tap(101, 101);
    CHECK(ev() == "ONFOCUSON");
    // a drag onto it (the hover) opens it: the next tap folds it
    t.reset();
    in.onMouseMove(cv, 50, 50);
    in.onMouseMove(cv, 103, 103);
    CHECK(bt->touchOpen);
    tap(103, 103);
    CHECK(ev() == "ONCLICK");
    // a press with no move of the touch before it is never held
    platform::TouchToggle u;
    CHECK(!u.press(true));
    CHECK(!u.release());
    // a press off the animo is never held, even when it was folded
    u.move(false);
    CHECK(!u.press(false));
}
