// port wave 6: the dead export-only engine functions of the eighth reads in script objects and net;
// no script of RiKN or RiKwA reaches any of them. each case from the listings
#include <doctest.h>

#include "engine/engine.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/canvasobj.h"
#include "objects/container.h"
#include "objects/dialog.h"
#include "engine/scene.h"
#include "engine/xversion.h"
#include "objects/image.h"
#include "objects/internet.h"
#include "objects/joystick.h"
#include "objects/net.h"
#include "objects/pattern.h"
#include "objects/scroll.h"
#include "objects/vgo.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/methodids.h"

using namespace bloomoo;
using objects::Container;

namespace {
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
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
};
}

TEST_CASE("CMC_Object and CMC_ObjectsContainer getters N 0x1000ff10..0x10010400") {
    Env e({"OBJECT=N", "N:TYPE=INTEGER", "OBJECT=G", "G:TYPE=GROUP"});
    objects::Object* n = e.scene.getObject("N");
    REQUIRE(n);
    CHECK_FALSE(n->isTemporary());
    n->setAsTemporary();
    CHECK(n->isTemporary());
    CHECK_FALSE(n->getIsClone());
    n->overideSignals(false);
    CHECK_FALSE(n->overrideSignals);
    CHECK(e.scene.getParent() == nullptr);
    CHECK(e.scene.getObjects().size() == 2);
    CHECK(e.scene.getElementsNo() == 2);
    CHECK(e.scene.getWindow() == &e.eng);
}

TEST_CASE("CMC_Behaviour_Entry accessors N 0x100114b0..0x10011510, 0x10042650..0x10043b50") {
    Env e({"OBJECT=N", "N:TYPE=INTEGER", "OBJECT=G", "G:TYPE=GROUP", "OBJECT=B", "B:TYPE=BEHAVIOUR",
           "B:CODE={N^SET(1);}"});
    auto* b = dynamic_cast<objects::Behaviour*>(e.scene.getObject("B"));
    REQUIRE(b);
    // a bound call: the INTEGER runner's id of SET, +0x6c the target
    script::Entry c = script::parseEntry("N^SET(1)", &e.scene, b);
    CHECK(c.getMethod() == script::resolveMethod(objects::TInteger, "SET"));
    CHECK(c.getMethod() > 0);
    CHECK(c.getObject() == e.scene.getObject("N"));
    CHECK_FALSE(c.isReference());
    CHECK(c.getLine() == "N^SET(1)");
    CHECK(c.getParameters().size() == 1);
    // CMC_Runner's ids come first: GROUP's own GETNAME is never found
    CHECK(script::resolveMethod(objects::TGroup, "GETNAME") == 99);
    // an unknown name, and an '@' line: the dummy runner's set only
    CHECK(script::parseEntry("N^NOSUCH()", &e.scene, b).getMethod() == -1);
    script::Entry at = script::parseEntry("@IF(1,\"_\",1,\"\",\"\")", &e.scene, b);
    CHECK(at.getMethod() == -1);
    CHECK(at.getObject() == b);
    // a '*' line: +0xa0, no +0x6c
    script::Entry d = script::parseEntry("*N^SET(2)", &e.scene, b);
    CHECK(d.isReference());
    CHECK(d.getObject() == nullptr);
    // an unbound literal
    CHECK(script::parseEntry("\"X\"", &e.scene, b).getObject() == nullptr);
    CHECK(c.releaseTemps);
    c.releaseTempBeh(false);
    CHECK_FALSE(c.releaseTemps);
    c.initDebugger();
    c.doneDebugger();
    CHECK(script::Entry::getDebuggerIfc() == nullptr);
}

TEST_CASE("CMC_Behaviour accessors N 0x10011840..0x10011900") {
    Env e({"OBJECT=N", "N:TYPE=INTEGER", "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={N^SET(1);}",
           "B:CONDITION=C1"});
    auto* b = dynamic_cast<objects::Behaviour*>(e.scene.getObject("B"));
    REQUIRE(b);
    CHECK(b->getBreakpoint() == -1);
    b->setBreakpoint(7);
    CHECK(b->getBreakpoint() == 7);
    b->resetBreakpoint();
    CHECK(b->getBreakpoint() == -1);
    CHECK(b->getCodition() == "C1");
    CHECK(b->isEnabled());
    b->enable(false);
    CHECK_FALSE(b->isEnabled());
    b->enable(true);
    b->condition = "";
    e.run("B^RUN()");
    REQUIRE(b->getLines());
    CHECK(b->getLines()->size() == 1);
    CHECK(e.scene.getObject("N")->value().i == 1);
}

TEST_CASE("the graphics objects' export-only setters and getters (ANIMO, IMAGE, VGO, PATTERN, CANVAS, DIALOG)") {
    Env e({"OBJECT=A", "A:TYPE=ANIMO", "OBJECT=I", "I:TYPE=IMAGE", "OBJECT=V", "V:TYPE=VIRTUALGRAPHICSOBJECT",
           "OBJECT=P", "P:TYPE=PATTERN", "OBJECT=C", "C:TYPE=CANVAS", "OBJECT=D", "D:TYPE=DIALOG"});
    auto* a = dynamic_cast<objects::Animo*>(e.scene.getObject("A"));
    auto* i = dynamic_cast<objects::Image*>(e.scene.getObject("I"));
    auto* v = dynamic_cast<objects::VirtualGfx*>(e.scene.getObject("V"));
    auto* p = dynamic_cast<objects::PatternObject*>(e.scene.getObject("P"));
    auto* c = dynamic_cast<objects::CanvasObject*>(e.scene.getObject("C"));
    auto* d = dynamic_cast<objects::Dialog*>(e.scene.getObject("D"));
    REQUIRE(a);
    REQUIRE(i);
    REQUIRE(v);
    REQUIRE(p);
    REQUIRE(c);
    REQUIRE(d);
    a->setOnFirstFrame(true);
    CHECK(a->onFirstFrame);
    i->SetStartingPosition(3, -4);
    int px = 0, py = 0;
    i->GetStartingPosition(px, py);
    CHECK(px == 3);
    CHECK(py == -4);
    // IMAGE and VGO: the first argument is not read, the flag set to 1
    i->setAsButton(false, false);
    CHECK(i->asButton);
    CHECK_FALSE(i->activeCursor);
    v->setAsButton(false, false);
    CHECK(v->asButton);
    CHECK_FALSE(v->cursor);
    CHECK(v->getVirtualGraphicsObject() == static_cast<gfx::Drawable*>(v));
    // PATTERN takes both bytes
    p->setAsButton(false, true);
    CHECK_FALSE(p->asButton);
    CHECK(p->cursor);
    CHECK(p->getPattern() == static_cast<gfx::Drawable*>(p));
    CHECK(c->getCanvas() == static_cast<gfx::Drawable*>(c));
    CHECK(d->getDialog() == d);
}

TEST_CASE("CXVersion(CXString) N 0x10103310 and CMC_Application::getPlatformVersion N 0x10010d40") {
    engine::XVersion bw("BW.1.0.7");
    CHECK(bw.type == 3);
    CHECK(bw.getMajor() == 1);
    CHECK(bw.getBuild() == 7);
    CHECK(engine::XVersion("B.2").type == 2);
    CHECK(engine::XVersion("BM").type == 4);
    CHECK(engine::XVersion("Q.4.5").type == 1);
    // a digit first: no type, the numbers from the first token
    engine::XVersion d("3.4.5.6");
    CHECK(d.type == 0);
    CHECK(d.getMajor() == 3);
    CHECK(d.getMinor() == 4);
    CHECK(d.getBuild() == 5);
    CHECK(engine::XVersion("").type == 0);
    auto f = std::make_shared<script::CnvFile>(script::parseCnvLines({"OBJECT=APP", "APP:TYPE=APPLICATION",
                                                                      "APP:BLOOMOO_VERSION=BW.1.0.0"}));
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    engine::Application app(eng, f->find("APP"), "APP");
    REQUIRE(app.getPlatformVersion());
    CHECK(app.getPlatformVersion()->type == 3);
    CHECK(app.getPlatformVersion()->getMajor() == 1);
    // the binary ctor leaves +0x144 0
    engine::Application bin(eng);
    CHECK(bin.getPlatformVersion() == nullptr);
}

TEST_CASE("CMC_Joystick(CWindow*) N 0x1006aa10 and CMC_Scroll::moveViewport N 0x100883b0") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    // the guard: no controller (+0x54 / +0x58 never written)
    objects::Joystick j(&eng);
    CHECK(j.name() == "JOYSTICK");
    CHECK(j.type() == objects::TJoystick);
    CHECK(j.container() == nullptr);
    CHECK_FALSE(j.hasDevice);
    CHECK(j.x == -1);
    CHECK(j.signalFlag("ONINIT") == false);
    Env e({"OBJECT=SC", "SC:TYPE=SCROLL", "SC:VIEWPORT=0,0,20,20"});
    auto* sc = dynamic_cast<objects::ScrollObject*>(e.scene.getObject("SC"));
    REQUIRE(sc);
    sc->moveViewport(3, -2);
    CHECK(sc->viewport.x0 == 3);
    CHECK(sc->viewport.y0 == -2);
    CHECK(sc->viewport.x1 == 23);
    CHECK(sc->viewport.y1 == 18);
}

TEST_CASE("the CNetMessage family's accessors N 0x10071080..0x100725e0 (no socket)") {
    using namespace objects::net;
    std::string raw = stringMessage(Text, "hello");
    Message m(7, raw);
    CHECK(m.getHandle() == 7);
    CHECK(m.getType() == Text);
    CHECK(m.getBufferLen() == (int32_t)raw.size());
    CHECK(m.getBuffer() == raw);
    CHECK(textAt8(m) == "hello");
    m.setSender("P1");
    CHECK(m.sender == "P1");
    Message e(3);
    CHECK(e.getBufferLen() == 0);
    CHECK(e.getHandle() == 3);
    // the (socket) ctor leaves +4: the guard reads 0
    CHECK(e.getType() == 0);
    Message p(1, pingMessage(1234));
    CHECK(pingTime(p) == 1234);
    Message c(1, cmdMessage("GO", {"a", "b"}));
    CHECK(cmdParams(c) == std::vector<std::string>{"a", "b"});
    std::string vraw = variableMessage("V", script::Value::ofInt(42));
    Message v(1, vraw);
    size_t off = variableOffset(vraw);
    CHECK(textAt8(v) == "V");
    CHECK(variableType(v, off) == 1);
    script::Value out;
    REQUIRE(variable(v, off, out));
    CHECK(out.i == 42);
}

namespace {
struct Counting : objects::DownloadListener {
    int finished = 0, errors = 0;
    std::string last;
    void onDownloadFinish() override { finished++; }
    void onError(const std::string& m) override {
        errors++;
        last = m;
    }
};
}

TEST_CASE("CInternet / CMC_Internet accessors N 0x10017f90..0x1001f850 and the listeners (no connection)") {
    Container scene{nullptr, "S", objects::TScene};
    objects::Internet in(&scene, nullptr);
    CHECK(in.getInternetIfc() == &in);
    CHECK(in.getSessionHandle() == 0);
    in.setSessionHandle(5);
    CHECK(in.getSessionHandle() == 5);
    in.onDownload(10);
    in.onDownload(5);
    CHECK(in.getDataBytes() == 15);
    in.setTotalSize(99);
    CHECK(in.getTotalSize() == 99);
    CHECK(in.doDownload());
    in.stopDownload();
    CHECK_FALSE(in.doDownload());
    CHECK_FALSE(in.isSuccess());
    Counting a, b;
    in.registerListener(&a);
    in.registerListener(&b);
    in.removeListener(&a);
    // GET without a session ends in onError at once, no socket opened
    in.session = false;
    CHECK_FALSE(in.isConnected());
    in.get("http://example.invalid/x", "");
    CHECK(a.errors == 0);
    CHECK(b.errors == 1);
    CHECK_FALSE(in.isSuccess());
}

TEST_CASE("CMC_NetServer / CMC_NetClient accessors N 0x10020d60..0x100749a0 (nothing started)") {
    Container scene{nullptr, "S", objects::TScene};
    objects::NetServer s(&scene);
    CHECK(s.getServerIfc() == &s);
    CHECK_FALSE(s.isStarted());
    CHECK(s.getPlayersNo() == 0);
    CHECK(s.getClients().empty());
    // +0x24's slot without a bounds test: the guard null
    CHECK(s.getPlayer(0) == nullptr);
    objects::NetClient c(&scene);
    CHECK(c.getClientIfc() == &c);
    CHECK_FALSE(c.isConnected());
    CHECK(s.isQueneActive());
    CHECK(c.isQueneActive());
    CHECK(s.getHandle() == -1);
    CHECK(c.getHandle() == -1);
}
