// a CREATEOBJECT button's ~CButton (N 0x100a3130 / W 0x100a38f0) deletes the graphics it was
// given while their owners still hold them. the delete goes through in the dll; strict stops at
// the first later read through the freed object (objects/freedgfx.h), not at the REMOVE
#include "platform/locale.h"
#include <doctest.h>

#include "engine/engine.h"
#include "engine/scene.h"
#include "formats/ann.h"
#include "engine/resources.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/container.h"
#include "objects/image.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

using namespace bloomoo;

namespace {

[[maybe_unused]] const bool languagePrimed = (platform::systemLanguageId(), true);

// runs fn in a child with strict mode on; what strictCrash printed, "" when it did not abort
std::string strictStop(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    int fd[2];
    REQUIRE(pipe(fd) == 0);
    pid_t pid = fork();
    if (pid == 0) {
        close(fd[0]);
        std::signal(SIGABRT, SIG_DFL);
        dup2(fd[1], 2);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    close(fd[1]);
    std::string out;
    char buf[512];
    ssize_t n;
    while ((n = read(fd[0], buf, sizeof buf)) > 0) out.append(buf, (size_t)n);
    close(fd[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    if (!(WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT)) return "";
    size_t at = out.find("strict mode: the original crashes in ");
    return at == std::string::npos ? "?" : out.substr(at);
}

bool stopsIn(const std::string& msg, const char* fn) { return msg.find(fn) != std::string::npos; }

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    std::unique_ptr<engine::Application> app;
    engine::SceneBase* b = nullptr;
    script::Ctx ctx;
    Env() {
        auto def = script::parseCnvLines({"OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=EP", "APP:STARTWITH=EP",
                                          "OBJECT=EP", "EP:TYPE=EPISODE", "EP:SCENES=B", "EP:STARTWITH=B",
                                          "OBJECT=B", "B:TYPE=SCENE"});
        app = engine::loadApplication(eng, def);
        b = app->subs[0]->subs[0];
        app->initialize(nullptr);
        objects({"OBJECT=IM", "IM:TYPE=IMAGE", "OBJECT=IM2", "IM2:TYPE=IMAGE"});
    }
    void objects(const std::vector<std::string>& lines) {
        eng.initObjects(eng.createObjects(b, std::make_shared<script::CnvFile>(script::parseCnvLines(lines))));
    }
    script::Value run(const std::string& s) {
        ctx.cont = b;
        return script::runText(s, ctx);
    }
    objects::Image* image(const char* n) { return dynamic_cast<objects::Image*>(b->getLocal(n)); }
    // CREATEOBJECT BUTTON name; its SETSTD to IM; REMOVE
    void buttonOver(const char* bn, const char* setters) {
        run(std::string("B^CREATEOBJECT(\"BUTTON\",\"") + bn + "\")");
        std::string s = setters;
        for (size_t at = 0; at <= s.size();) {
            size_t semi = s.find(';', at);
            if (semi == std::string::npos) semi = s.size();
            if (semi > at) run(s.substr(at, semi - at));
            at = semi + 1;
        }
    }
    void remove(const char* bn) {
        run(std::string("B^REMOVE(\"") + bn + "\")");
        eng.graveyard.clear();
    }
};

}

TEST_CASE("btnfree: the REMOVE goes through, IM^SHOW is the stop (CMC_Image_Runner::show 0x10063be0)") {
    Env e;
    e.buttonOver("BN", "BN^SETSTD(\"IM\")");
    auto* im = e.image("IM");
    REQUIRE(im);
    CHECK(!im->cimage()->deletedByDll);
    CHECK(strictStop([&] { e.remove("BN"); }) == "");
    CHECK(stopsIn(strictStop([&] {
                      e.remove("BN");
                      e.run("IM^SHOW()");
                  }),
                  "CMC_Image_Runner::show 0x10063be0"));
    // default: as before, the IMAGE keeps its object and goes on
    e.remove("BN");
    CHECK(im->cimage()->deletedByDll);
    CHECK(!e.eng.canvas().contains(static_cast<gfx::Drawable*>(im->cimage())));
    e.run("IM^SHOW()");
    e.run("IM^MOVE(1,1)");
    CHECK(im->visible);
}

TEST_CASE("btnfree: each IMAGE runner case that reads getImage stops with its own function") {
    const std::pair<const char*, const char*> stops[] = {
        {"IM^HIDE()", "CMC_Image_Runner::hide 0x10063c00"},
        {"IM^MOVE(1,1)", "CMC_Image_Runner::move 0x10063d90"},
        {"IM^SETPOSITION(1,1)", "CMC_Image_Runner::setPosition 0x10063c20"},
        {"IM^GETWIDTH()", "CMC_Image_Runner::getWidth 0x100641c0"},
        {"IM^GETPOSITIONX()", "CMC_Image_Runner::getPositionX 0x10064120"},
        {"IM^ISVISIBLE()", "CMC_Image_Runner::isVisible 0x10064cf0"},
        {"IM^GETOPACITY()", "CMC_Image_Runner::getOpacity 0x10064f30"},
        {"IM^INVALIDATE()", "CMC_Image_Runner::invalidate 0x10064bf0"},
        {"IM^CLEARCLIPPING()", "CMC_Image_Runner::clearClipping 0x10063ee0"},
        {"IM^RESETPOSITION()", "CMC_Image_Runner::resetPosition 0x10063d30"},
        {"IM^MONITORCOLLISION(FALSE)", "CMC_Image_Runner::monitorCollision 0x10064590"},
        {"IM^LOAD(\"\")", "CMC_Image::load 0x100631c0"},
        {"IM2^LINK(\"IM\")", "CMC_Image_Runner::link 0x10064d30 (vt 0x4c of the other CImage"},
        {"IM^DRAWONTO(\"IM2\")", "CGraphicsObject::addObject 0x100bc720 (the CImage"},
    };
    for (auto& [code, fn] : stops) {
        CAPTURE(code);
        Env e;
        e.buttonOver("BN", "BN^SETSTD(\"IM\")");
        CHECK(stopsIn(strictStop([&] {
                          e.remove("BN");
                          e.run(code);
                      }),
                      fn));
    }
    // the cases that never read through it
    for (const char* code : {"IM^SETPRIORITY(5)", "IM^GETPRIORITY()", "IM^SETASBUTTON(TRUE,TRUE)",
                             "IM^SETRESETPOSITION(1,2)", "IM^GETCOLORRAT(1,1)", "IM^SETSCALEFACTOR(1)",
                             "IM^DRAWONTO(\"NOPE\")", "IM2^LINK(\"NOPE\")"}) {
        CAPTURE(code);
        Env e;
        e.buttonOver("BN", "BN^SETSTD(\"IM\")");
        CHECK(strictStop([&] {
                  e.remove("BN");
                  e.run(code);
              }) == "");
    }
}

TEST_CASE("btnfree: the owner's done deletes it again (CResourcesManager::remove 0x100df0d0)") {
    Env e;
    e.buttonOver("BN", "BN^SETSTD(\"IM\")");
    CHECK(stopsIn(strictStop([&] {
                      e.remove("BN");
                      e.image("IM")->done();
                  }),
                  "CResourcesManager::remove 0x100df0d0"));
}

TEST_CASE("btnfree: ~CButton's +0x80 / +0x84 deletes, and a graphic another button already deleted") {
    {
        // the same graphic at +0x7c and +0x80: the second delete is on freed memory
        Env e;
        e.buttonOver("BN", "BN^SETSTD(\"IM\");BN^SETONMOVE(\"IM\")");
        CHECK(stopsIn(strictStop([&] { e.remove("BN"); }), "~CButton 0x100a3130 (delete of +0x80, already deleted)"));
    }
    {
        Env e;
        e.buttonOver("BN", "BN^SETSTD(\"IM\");BN^SETONCLICK(\"IM\")");
        CHECK(stopsIn(strictStop([&] { e.remove("BN"); }), "~CButton 0x100a3130 (delete of +0x84, already deleted)"));
    }
    {
        // +0x80 / +0x84 of their own: deleted and marked, no stop
        Env e;
        e.buttonOver("BN", "BN^SETONMOVE(\"IM\");BN^SETONCLICK(\"IM2\")");
        CHECK(strictStop([&] { e.remove("BN"); }) == "");
        CHECK(stopsIn(strictStop([&] {
                          e.remove("BN");
                          e.run("IM2^SHOW()");
                      }),
                      "CMC_Image_Runner::show 0x10063be0"));
        e.remove("BN");
        CHECK(e.image("IM")->cimage()->deletedByDll);
        CHECK(e.image("IM2")->cimage()->deletedByDll);
    }
    {
        // two buttons on one graphic: the second one's own use, then its destructor's hide
        Env e;
        e.buttonOver("B1", "B1^SETSTD(\"IM\")");
        e.buttonOver("B2", "B2^SETSTD(\"IM\")");
        CHECK(stopsIn(strictStop([&] {
                          e.remove("B1");
                          e.run("B2^ENABLE()");
                      }),
                      "CButton::Enable 0x100a3d50"));
        CHECK(stopsIn(strictStop([&] {
                          e.remove("B1");
                          e.remove("B2");
                      }),
                      "~CButton 0x100a3130 (Visible of +0x7c, already deleted)"));
    }
    {
        // put back on the canvas by another button's SETSTD
        Env e;
        e.buttonOver("B1", "B1^SETSTD(\"IM\")");
        e.run("B^CREATEOBJECT(\"BUTTON\",\"B2\")");
        CHECK(stopsIn(strictStop([&] {
                          e.remove("B1");
                          e.run("B2^SETSTD(\"IM\")");
                      }),
                      "CRefreshScreen::put 0x100cbe70"));
    }
}

TEST_CASE("btnfree: a case that reads its parameters first stops in getParameter with too few") {
    const std::pair<const char*, const char*> stops[] = {
        {"IM^MOVE()", "CMC_Runner::getParameter 0x1007e540"},
        {"IM^MOVE(1)", "CMC_Runner::getParameter 0x1007e540"},
        {"IM^MOVE(1,1)", "CMC_Image_Runner::move 0x10063d90"},
        {"IM^SETOPACITY()", "CMC_Runner::getParameter 0x1007e540"},
        {"IM^SHOW()", "CMC_Image_Runner::show 0x10063be0"},
        // setAnchor: one argument reads the CImage first, else two integers first
        {"IM^SETANCHOR(\"CENTER\")", "CMC_Image_Runner::setAnchor 0x10064f60"},
        {"IM^SETANCHOR()", "CMC_Runner::getParameter 0x1007e540"},
        {"IM^SETCLIPPING(\"IM2\")", "CMC_Image_Runner::setClipping 0x10063f10"},
        {"IM^SETCLIPPING(1,2)", "CMC_Runner::getParameter 0x1007e540"},
    };
    for (auto& [code, fn] : stops) {
        CAPTURE(code);
        Env e;
        e.buttonOver("BN", "BN^SETSTD(\"IM\")");
        CHECK(stopsIn(strictStop([&] {
                          e.remove("BN");
                          e.run(code);
                      }),
                      fn));
    }
}

TEST_CASE("btnfree: the other owner types stop in their own runner case") {
    struct Row {
        std::vector<std::string> objects;
        const char* name;
        const char* code;
        const char* fn;
    };
    const Row rows[] = {
        {{"OBJECT=AN", "AN:TYPE=ANIMO"}, "AN", "AN^SHOW()", "CMC_Animo_Runner::show 0x10030550"},
        {{"OBJECT=AN", "AN:TYPE=ANIMO"}, "AN", "AN^MOVE(1)", "CMC_Runner::getParameter 0x1007e540"},
        {{"OBJECT=AN", "AN:TYPE=ANIMO"}, "AN", "AN^GETNOF()", "CMC_Animo_Runner::getNOF 0x10032580"},
        {{"OBJECT=TX", "TX:TYPE=TEXT"}, "TX", "TX^SETTEXT(\"a\")", "CMC_Text_Runner::setText 0x10095f50"},
        {{"OBJECT=TX", "TX:TYPE=TEXT"}, "TX", "TX^SETTEXT()", "CMC_Runner::getParameter 0x1007e540"},
        {{"OBJECT=CV", "CV:TYPE=CANVAS"}, "CV", "CV^GETWIDTH()", "CMC_Canvas_Runner::getWidth 0x1004a980"},
        {{"OBJECT=PT", "PT:TYPE=PATTERN"}, "PT", "PT^SETGRID(2,2)", "CMC_Pattern_Runner::setGrid 0x1007a190"},
    };
    for (auto& r : rows) {
        CAPTURE(r.code);
        Env e;
        e.objects(r.objects);
        e.buttonOver("BN", (std::string("BN^SETSTD(\"") + r.name + "\")").c_str());
        CHECK(strictStop([&] { e.remove("BN"); }) == "");
        CHECK(stopsIn(strictStop([&] {
                          e.remove("BN");
                          e.run(r.code);
                      }),
                      r.fn));
    }
    {
        Env e;
        e.run("B^CREATEOBJECT(\"VGO\",\"VX\")");
        e.buttonOver("BN", "BN^SETSTD(\"VX\")");
        CHECK(stopsIn(strictStop([&] {
                          e.remove("BN");
                          e.run("VX^GETWIDTH()");
                      }),
                      "CMC_VirtualGraphicsObject_Runner::getWidth 0x100a1850"));
        CHECK(strictStop([&] {
                  e.remove("BN");
                  e.run("VX^SETPRIORITY(3)");
              }) == "");
    }
    {
        // a CANVASOBSERVER's graphic is the screen. SETSTD puts it into its own queue, so
        // ~CButton's Visible of it recurses (CRefreshScreen::Visible 0x100cbf60): the stop is at
        // the REMOVE. taken out of the queue first (CO^REMOVE), the delete goes through and the
        // next use of the screen stops
        Env e;
        e.objects({"OBJECT=CO", "CO:TYPE=CANVAS_OBSERVER"});
        e.buttonOver("BN", "BN^SETSTD(\"CO\")");
        e.run("B^CREATEOBJECT(\"BUTTON\",\"B2\")");
        CHECK(stopsIn(strictStop([&] { e.remove("BN"); }), "CRefreshScreen::Visible 0x100cbf60"));
        e.run("CO^REMOVE(\"CO\")");
        CHECK(strictStop([&] { e.remove("BN"); }) == "");
        CHECK(stopsIn(strictStop([&] {
                          e.remove("BN");
                          e.run("CO^REDRAW()");
                      }),
                      "CMC_CanvasObserver_Runner::redraw 0x1004cc70"));
        CHECK(stopsIn(strictStop([&] {
                          e.remove("BN");
                          e.run("B2^SETSTD(\"IM\")");
                      }),
                      "CRefreshScreen::put 0x100cbe70 (the screen"));
    }
}

TEST_CASE("btnfree: a deleted CAnimo leaves the CAnimationManager under strict, the owner's delete stops") {
    Env e;
    e.objects({"OBJECT=AN", "AN:TYPE=ANIMO", "OBJECT=TX", "TX:TYPE=TEXT"});
    auto* an = dynamic_cast<objects::Animo*>(e.b->getLocal("AN"));
    REQUIRE(an);
    REQUIRE(an->player());
    CHECK(e.eng.anims().contains(an->player()));
    e.buttonOver("BN", "BN^SETSTD(\"AN\")");
    // ~CAnimo 0x10006636 takes it out of the list: strict follows, the guard keeps it playing
    CHECK(strictStop([&] {
              e.remove("BN");
              if (e.eng.anims().contains(an->player())) std::abort();
          }) == "");
    e.buttonOver("B2", "B2^SETSTD(\"TX\")");
    // ~CMC_Text reads the CMultilineText6 again
    CHECK(stopsIn(strictStop([&] {
                      e.remove("B2");
                      e.remove("TX");
                  }),
                  "~CMC_Text 0x10095370"));
    e.remove("BN");
    CHECK(e.eng.anims().contains(an->player()));
}

namespace {
// two 4x3 images; event E shows image 0 (frame F0) then image 1 (frame F1)
std::shared_ptr<engine::AnnData> twoFrames() {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    for (int i = 0; i < 2; i++) {
        formats::AnnImage im;
        im.w = 4;
        im.h = 3;
        d->file.images.push_back(im);
    }
    formats::AnnEvent ev;
    ev.name = "E";
    ev.raw.assign(0x43, 0);
    ev.raw[0x20] = 2;
    ev.raw[0x36] = 0xff;
    for (int i = 0; i < 2; i++) {
        ev.imageIndex.push_back(i);
        formats::AnnFrameRef r;
        r.name = i ? "F1" : "F0";
        r.namePtr = 1;
        ev.frames.push_back(r);
    }
    d->file.events.push_back(ev);
    return d;
}
}

TEST_CASE("btnfree: a frame part (ANIMO!FRAME) is deleted too, its CAnimo stops where it reads that CFrame") {
    const std::pair<const char*, const char*> stops[] = {
        {"AN^SETFRAME(\"E\",1)", "CAnimo::Set 0x100ad360"},
        {"AN^FLIPH()", "CAnimo6::FlipH 0x100afb30"},
        {"AN^RESETFLIPS()", "CAnimo6::resetFlips 0x100afbb0"},
    };
    for (auto& [code, fn] : stops) {
        CAPTURE(code);
        Env e;
        e.objects({"OBJECT=AN", "AN:TYPE=ANIMO"});
        auto* an = dynamic_cast<objects::Animo*>(e.b->getLocal("AN"));
        REQUIRE(an);
        an->attach(twoFrames());
        gfx::Drawable* f1 = e.b->getGraphicsObject("AN!F1");
        REQUIRE(f1);
        e.buttonOver("BN", "BN^SETSTD(\"AN!F1\")");
        CHECK(strictStop([&] { e.remove("BN"); }) == "");
        CHECK(stopsIn(strictStop([&] {
                          e.remove("BN");
                          e.run(code);
                      }),
                      fn));
        // frame F0 (image 0) is not the deleted one
        CHECK(strictStop([&] {
                  e.remove("BN");
                  e.run("AN^SETFRAME(\"E\",0)");
              }) == "");
        e.remove("BN");
        CHECK(f1->deletedByDll);
    }
}
