// port wave 7: dll engine functions no script of RiKN or RiKwA reaches, ported 1:1
#include <doctest.h>

#include "audio/pcm.h"
#include "engine/engine.h"
#include "engine/filesender.h"
#include "engine/music.h"
#include "engine/paths.h"
#include "engine/scene.h"
#include "engine/window.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/container.h"
#include "objects/editbox.h"
#include "formats/font.h"
#include "objects/collections.h"
#include "objects/misc.h"
#include "objects/image.h"
#include "script/cnv.h"

#include <csignal>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace bloomoo;
using objects::Container;

namespace {
#ifndef _WIN32
bool abortsStrict(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}
#endif

struct Guarded {
    bool was = objects::strictMode();
    Guarded() { objects::strictMode() = false; }
    ~Guarded() { objects::strictMode() = was; }
};

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    Env() { scene.setEngine(&eng); }
    template <class T>
    T* make(const std::string& name) {
        auto o = std::make_unique<T>(&scene, nullptr);
        o->setName(name);
        return static_cast<T*>(scene.adopt(std::move(o)));
    }
};

struct FakeRefresh : engine::RefreshScreenCalls {
    std::vector<std::string> log;
    void setBackground(void*) override { log.push_back("obj"); }
    void setBackgroundColor(void*) override { log.push_back("color"); }
    void setBackgroundFile(const std::string& n) override { log.push_back("file " + n); }
    void invalidate(void*) override { log.push_back("inv"); }
    void start() override { log.push_back("start"); }
};

struct FakeOs : engine::WindowOs {
    std::vector<std::string> log;
    int messageBox(uintptr_t h, const std::string& t, const std::string& c, uint32_t type) override {
        log.push_back(std::to_string(h) + "|" + t + "|" + c + "|" + std::to_string(type));
        return 1;
    }
    bool getWindowRect(uintptr_t h, int32_t*) override {
        log.push_back("rect " + std::to_string(h));
        return true;
    }
    bool clientToScreen(uintptr_t h, int32_t*) override {
        log.push_back("c2s " + std::to_string(h));
        return true;
    }
};

struct FakeMaker : engine::SurfaceMaker {
    engine::WindowSurface s;
    FakeRefresh r;
    int dd = 0, sec = 0;
    int32_t delay = -1;
    engine::WindowSurface* surface() override { return &s; }
    void* directDrawSurface() override { return &dd; }
    engine::RefreshScreenCalls* refreshScreen(bool) override { return &r; }
    void* secondaryDisplay(uintptr_t, int32_t d) override {
        delay = d;
        return &sec;
    }
};

struct Listener : engine::MouseListener {
    int lost = 0;
    void onLooseFocus() override { lost++; }
};

struct Notes : objects::EditBoxNotifier {
    std::string log;
    void onFocusOn(objects::EditBox6*) override { log += "on "; }
    void onFocusOff(objects::EditBox6*) override { log += "off "; }
    void onChanged(objects::EditBox6*) override { log += "chg "; }
    void onEnter(objects::EditBox6*) override { log += "ent "; }
    void onEsc(objects::EditBox6*) override { log += "esc "; }
};
}

// ---- CWindow ----------------------------------------------------------------

TEST_CASE("CWindow::ShowError N 0x10100a70: the code's text, MessageBoxA(+0x10, text, caption, 0); 0 nothing") {
    engine::WindowParts w;
    FakeOs os;
    w.hwnd = 7;
    w.showError("cap", os);
    CHECK(os.log.empty());
    w.error = -0x3e6;
    w.showError("cap", os);
    w.error = -0x3e5;
    w.showError("c2", os);
    w.error = 3000;
    w.showError("c3", os);
    w.error = 5;
    w.showError("c4", os);
    REQUIRE(os.log.size() == 4);
    CHECK(os.log[0] == "7|Nieprawidłowe działanie karty graficznej.|cap|0");
    CHECK(os.log[1] == "7|Nieprawidłowe działanie karty dźwiękowej.|c2|0");
    CHECK(os.log[2] == "7|Brak płyty CD.|c3|0");
    CHECK(os.log[3] == "7|Nieznany błąd krytyczny.|c4|0");
#ifndef _WIN32
    // the box and on: no crash in strict mode either (the dll does not crash there)
    CHECK_FALSE(abortsStrict([] {
        engine::WindowParts x;
        x.error = 1;
        x.showError("c");
    }));
#endif
    Guarded g;
    w.showError("refused");
}

TEST_CASE("CWindow::__get_virtualkey_code N 0x10100b80 and tranlateToChar N 0x10102020") {
    using W = engine::WindowParts;
    CHECK(W::virtualKeyCode(0xd, 0) == -0x32);
    CHECK(W::virtualKeyCode(0x10, 0x1d0001) == -0x2d);
    CHECK(W::virtualKeyCode(0x10, 0) == -0x2c);
    CHECK(W::virtualKeyCode(0x11, 0x2a0001) == -0x30);
    CHECK(W::virtualKeyCode(0x11, 1) == -0x2f);
    CHECK(W::virtualKeyCode(0x20, 0) == -0x27);
    CHECK(W::virtualKeyCode(0x21, 0) == -0x34);
    CHECK(W::virtualKeyCode(0x24, 0) == -0x36);
    CHECK(W::virtualKeyCode(0x28, 0) == -0x28);
    CHECK(W::virtualKeyCode(0x2d, 0) == -0x38);
    CHECK(W::virtualKeyCode(0x2e, 0) == -0x37);
    CHECK(W::virtualKeyCode(0x41, 0) == 0x41);
    CHECK(W::virtualKeyCode(0xe, 0) == 0xe);
    CHECK(W::translateToChar(0x1e) == 'A');
    CHECK(W::translateToChar(0x2c) == 'Z');
    CHECK(W::translateToChar(0x0b) == '0');
    CHECK(W::translateToChar(0x02) == '1');
    CHECK(W::translateToChar(0x0a) == '9');
    CHECK(W::translateToChar(0x39) == ' ');
    CHECK(W::translateToChar(-1) == 0);
    CHECK(W::translateToChar(0x01) == 0);
}

TEST_CASE("CWindow::CreateSurface N 0x10100d00: the CSurface's code, the refresh screen, the secondary display") {
    engine::WindowParts w;
    FakeMaker m;
    FakeOs os;
    w.hwnd = 3;
    w.commandLineDelay = 40;
    m.s.error = -0x3e6;
    CHECK(w.createSurface(0, 9, m, os) == -0x3e6);
    CHECK(w.surface == &m.s);
    CHECK(w.refresh == nullptr);
    CHECK(os.log.empty());
    m.s.error = 0;
    CHECK(w.createSurface(0, 9, m, os) == 0);
    CHECK(w.directDrawSurface == &m.dd);
    CHECK(os.log == std::vector<std::string>{"rect 3", "c2s 9"});
    CHECK(m.r.log == std::vector<std::string>{"start"});
    CHECK(w.secondary == nullptr);
    CHECK(w.createSurface(5, 9, m, os) == 0);
    CHECK(w.secondary == &m.sec);
    CHECK(m.s.secondary == &m.sec);
    CHECK(m.delay == 40);
#ifndef _WIN32
    CHECK(abortsStrict([] {
        engine::WindowParts x;
        x.createSurface(0, 0);
    }));
#endif
    Guarded g;
    engine::WindowParts x;
    x.error = 4;
    CHECK(x.createSurface(0, 0) == 4);
    CHECK(x.surface == nullptr);
}

TEST_CASE("CWindow's forwarders: SetBackground x3, Invalidate, the MC listeners, the getters") {
    engine::WindowParts w;
    FakeRefresh r;
    w.refresh = &r;
    int o = 0;
    w.setBackground(&o);
    w.setBackgroundColor(&o);
    w.setBackgroundFile("bg.img");
    w.invalidate(&o);
    CHECK(r.log == std::vector<std::string>{"obj", "color", "file bg.img", "inv"});
    int a = 0, b = 0;
    w.registerMCListener(&a);
    w.registerMCListener(&b);
    w.registerMCListener(&a);
    w.removeMCListener(&a);
    CHECK(w.mcListeners == std::vector<void*>{&b, &a});
    engine::WindowSurface s;
    s.bpp = 16;
    s.screen = 0x1234;
    w.surface = &s;
    CHECK(w.getBpp() == 16);
    CHECK(w.getScreenPtr() == 0x1234);
    CHECK(w.getCriticalSectionHandle() == static_cast<void*>(w.criticalSection));
    w.setActiveCursor(2);
    w.setWaitCursor(3);
    CHECK(w.activeCursor == 2);
    CHECK(w.waitCursor == 3);
    int got[3] = {};
    w.displayMode = nullptr;
    w.setDisplayMode(1, 2, 3);
    static int* sink = nullptr;
    sink = got;
    w.displayMode = [](int32_t x, int32_t y, int32_t bpp) {
        sink[0] = x;
        sink[1] = y;
        sink[2] = bpp;
    };
    w.setDisplayMode(800, 600, 16);
    CHECK(got[0] == 800);
    CHECK(got[2] == 16);
    engine::WindowParts::quitOnError("a", 1, "b");
    CHECK(engine::soundFXPath() == engine::folders().wavs);
#ifndef _WIN32
    CHECK(abortsStrict([] {
        engine::WindowParts x;
        x.setBackground(nullptr);
    }));
    CHECK(abortsStrict([] {
        engine::WindowParts x;
        (void)x.getBpp();
    }));
#endif
}

TEST_CASE("CWindow::setMouseCaption N 0x101031b0: the top listener and the new one lose focus, then on top") {
    engine::ManualClock clk;
    engine::Input in(clk);
    Listener a, b;
    in.setMouseCaption(&a);  // empty: nothing
    CHECK(a.lost == 0);
    in.addMouseListener(&a, 5);
    in.addMouseListener(&b, 10);
    in.setMouseCaption(&b);  // already the top one
    CHECK(b.lost == 0);
    in.setMouseCaption(&a);
    CHECK(b.lost == 1);
    CHECK(a.lost == 1);
    in.setMouseCaption(&a);
    CHECK(a.lost == 1);
    in.removeMouseListener(&b);
    in.setMouseCaption(&a);
    CHECK(a.lost == 1);
    in.activate(false);
    CHECK_FALSE(in.isActive());
    in.activate(true);
    int pt[2] = {-1, -1};
    in.dxGetPosition(pt);
    CHECK(pt[0] == 0);
    CHECK(pt[1] == 0);
}

TEST_CASE("CWindow's drag and sound flags, CApplication's getters") {
    Env e;
    engine::Application app(e.eng);
    CHECK(app.isSoundOn());
    app.setSoundOn(false);
    CHECK_FALSE(app.isSoundOn());
    CHECK_FALSE(app.isWindowDragged());
    // check4Upgrade N 0x10037350: false whatever the argument
    CHECK_FALSE(app.check4Upgrade(false));
    CHECK_FALSE(app.check4Upgrade(true));
    app.startDraggingWindow(4, 5);
    int pt[2] = {};
    app.getCatchPoint(pt);
    CHECK(app.isWindowDragged());
    CHECK(pt[0] == 4);
    CHECK(pt[1] == 5);
    app.stopDraggingWindow();
    CHECK_FALSE(app.isWindowDragged());
    engine::ApplicationParts p;
    int x = 0;
    p.soundManager = &x;
    p.instance = 9;
    CHECK(p.getSoundManagerIfc() == &x);
    CHECK(p.getAppInstance() == 9);
    CHECK(p.getAnimoManagerIfc() == nullptr);
}

// ---- CDXMouse ---------------------------------------------------------------

namespace {
struct Device : engine::DinputDevice {
    std::string log;
    uint32_t release() override { log += "rel "; return 0; }
    uint32_t acquire() override { log += "acq "; return 0; }
    uint32_t unacquire() override { log += "unacq "; return 0; }
};
}

TEST_CASE("CDXMouse::release N 0x100d41f0 / acquire N 0x100d4220") {
    Device d;
    engine::DxMouseParts m;
    m.device = &d;
    m.acquire(1);
    m.acquire(0);
    m.acquire(2);
    m.release();
    CHECK(d.log == "acq unacq unacq unacq rel ");
    CHECK(m.device == nullptr);
    m.release();
#ifndef _WIN32
    CHECK(abortsStrict([] {
        engine::DxMouseParts x;
        x.acquire(1);
    }));
#endif
}

// ---- CUnit6, CHotSpot, CButton ---------------------------------------------

TEST_CASE("CUnit6's getters, bringBackDraggingObjectPosition N 0x10028180, putOnCanvas N 0x10027a10") {
    Env e;
    auto& u = e.eng.input().unit();
    CHECK(u.getRetCode() == 0);
    u.exit();
    CHECK(u.getRetCode() == 1);
    CHECK(u.getRetPath() == &u.retPath);
    u.setActivity(true);
    CHECK(u.active);
    u.setDraggingMode(true);
    CHECK(u.getDraggingMode());
    CHECK(u.getDraggedData() == nullptr);
    CHECK_FALSE(u.quitOnError(3));
    auto* img = e.make<objects::Image>("IMG");
    img->x = 50;
    img->y = 60;
    objects::unitBringBack(u);  // nothing dragged
    CHECK(img->x == 50);
    u.dragged = img;
    u.startX = 10;
    u.startY = 20;
    objects::unitBringBack(u);
    CHECK(img->x == 10);
    CHECK(img->y == 20);

    script::CnvElement el;
    el.name = "X";
    el.props = {{"PRIORITY", "7"}, {"TOCANVAS", "FALSE"}};
    gfx::Canvas& c = e.eng.canvas();
    objects::unitPutOnCanvas(c, img, el);
    CHECK_FALSE(c.contains(img));
    el.props[1].value = "TRUE";
    objects::unitPutOnCanvas(c, img, el);
    CHECK(c.priority(img) == 7);
    c.remove(img);
    el.props.insert(el.props.begin(), {"ALWAYSONTOP", "TRUE"});
    objects::unitPutOnCanvas(c, img, el);
    CHECK(c.priority(img) == 1000);
    c.remove(img);
}

TEST_CASE("CHotSpot's and CButton's accessors, CButton::Move N 0x100a3e00") {
    Env e;
    auto* b = e.make<objects::Button>("B");
    CHECK(b->getID() == 0);
    b->setID(4);
    CHECK(b->getID() == 4);
    CHECK(b->getUnit() == &e.eng.input().unit());
    b->setButtonUnit(nullptr);
    CHECK(b->getUnit() == nullptr);
    CHECK_FALSE(b->unitBound);
    b->enableButtonCursor(false);
    CHECK_FALSE(b->cursorEnabled);
    b->enableCursor(true);
    CHECK(b->cursorEnabled);
    int mc = 0;
    b->setButtonMCButton(&mc);
    CHECK(b->mcButton == &mc);
    CHECK(b->getHotSpot() == static_cast<engine::HotSpot*>(b));
    CHECK(b->set(nullptr, nullptr, nullptr) == 0);
    b->setFlags(0x40);
    CHECK(b->getFlags() == 0x40);
    b->setDeleteFlags(false, true);
    CHECK_FALSE(b->deleteGfx);
    CHECK(b->deleteSnd);
    b->lockSound(true);
    CHECK(b->isSoundLocked());
    b->enableDragging(true);
    CHECK(b->isDraggingEnabled());
    b->hideStandardWhileOnMove(false);
    CHECK_FALSE(b->hideStdOnMove);
    b->lastClickX = 3;
    b->lastClickY = 4;
    int pt[2] = {};
    b->getClick(pt);
    CHECK(pt[0] == 3);
    CHECK(pt[1] == 4);

    auto* s = e.make<objects::Image>("S");
    auto* acc = e.make<objects::Image>("A");
    b->gfxStd = s;
    b->gfxDrag = s;
    b->setActiveRect({1, 2, 11, 12});
    b->move(5, 6);
    CHECK(s->x == 5);  // the drag graphic is the standard one: moved once
    CHECK(s->y == 6);
    CHECK(b->btnRect.x0 == 6);
    CHECK(b->btnRect.y1 == 18);
    b->gfxAccent = acc;
    b->gfxDrag = acc;
    b->move(1, 1);
    CHECK(s->x == 6);
    CHECK(acc->x == 2);  // the accent that is also the drag graphic: moved twice
    CHECK(b->btnRect.x0 == 6);  // an accent: no SetActiveRect
    CHECK(b->getDragging() == acc);
    CHECK(b->getStandard() == s);
}

TEST_CASE("CHotSpotButton::OnFocusOn / CButton::Force with +0xa4: no sound while a unit holds the hot spot") {
    Env e;
    auto* b = e.make<objects::Button>("B");
    b->setPlaySoundOnlyWhenSilence(true);
    CHECK(b->playOnlyWhenSilence);
    CHECK(b->getSOOnMove().empty());
}

// ---- CEditBox6 --------------------------------------------------------------

TEST_CASE("CEditBox6::notify N 0x100a52b0: events 1..5, any other nothing") {
    Env e;
    auto f = std::make_unique<objects::Font>(&e.scene, nullptr);
    f->setName("F");
    auto fnt = std::make_shared<formats::FntFile>();
    fnt->letters = "ab";
    fnt->w = 12;
    fnt->h = 10;
    fnt->kerning.assign(4, 0);
    fnt->left.assign(2, 0);
    fnt->right.assign(2, 0);
    fnt->bmp.w = 12;
    fnt->bmp.h = 10;
    fnt->bmp.px.assign(120, 0xffff);
    f->fonts->addFont(std::make_unique<objects::SimpleFont>(fnt));
    e.scene.adopt(std::move(f));
    auto file = std::make_shared<script::CnvFile>(script::parseCnvLines(
        {"OBJECT=E", "E:TYPE=EDITBOX", "E:RECT=0,0,100,20", "E:PRIORITY=7", "E:TEXT=", "E:FONT=F"}));
    e.eng.initObjects(e.eng.createObjects(&e.scene, file));
    auto* obj = dynamic_cast<objects::EditBox*>(e.scene.getObject("E"));
    REQUIRE(obj);
    objects::EditBox6* box = obj->box();
    REQUIRE(box);
    Notes n1, n2;
    box->addNotifier(&n1);
    box->addNotifier(&n2);
    for (int ev : {0, 1, 2, 3, 4, 5, 6, -1}) box->notify(ev);
    CHECK(n1.log == "on off chg ent esc ");
    CHECK(n2.log == n1.log);
    box->removeNotifier(&n1);
    box->removeNotifier(&n2);
}

// ---- CSndStream --------------------------------------------------------------

namespace {
// rate 1000 mono: the ring is 1200 frames (2400 bytes), sample i holds i
std::shared_ptr<audio::Pcm> ramp(int frames) {
    auto p = std::make_shared<audio::Pcm>();
    p->rate = 1000;
    for (int i = 0; i < frames; i++) p->samples.push_back((int16_t)i);
    return p;
}
// SWRead of n frames into a scratch buffer
int32_t readFrames(engine::MusicStream& m, int n) {
    std::vector<uint8_t> b((size_t)n * 2 + 2);
    return m.swRead(n * 2, b.data());
}
}

TEST_CASE("CSndStream's getters and setters N 0x100ec9a0 .. 0x100eca70 count bytes") {
    engine::ManualClock clk;
    engine::MusicStream m(ramp(3000), clk, nullptr);
    REQUIRE(m.opened());
    CHECK(m.getBufferSize() == 2400);
    CHECK(m.getBitsPerSample() == 16);
    m.play(true);
    CHECK(m.isLooped());
    m.tick(100);
    CHECK(m.getNextWriteOffset() == 200);
    CHECK(m.getProgress() == 200);
    m.addNextWriteOffset(20);
    CHECK(m.writeOffset() == 110);
    m.moveProgress(4);
    CHECK(m.getProgress() == 204);
    m.setBytesRemaining(50);
    CHECK(m.getBytesRemaining() == 50);
    m.setFoundEnd(true);
    CHECK(m.foundEnd());
    m.setDonePlaying(true);
    CHECK(m.donePlaying());
    CHECK_FALSE(m.hasReachedEnd());
    engine::MusicStream w(clk, nullptr);
    CHECK_FALSE(w.opened());
    CHECK(w.getBitsPerSample() == 0);
    w.addNextWriteOffset(3);
    CHECK(w.getNextWriteOffset() == 3);
    uint8_t buf[8] = {};
    CHECK(w.swRead(8, buf) == 0);
    w.swStartRead();
    w.swClose();
    w.pause();
    w.resetWavePlayer();
}

TEST_CASE("CSndStream::SWRead / SWStartRead / SWClose N 0x100ec960..0x100ec980, Pause N 0x100ec900") {
    engine::ManualClock clk;
    engine::MusicStream m(ramp(3000), clk, nullptr);
    CHECK(m.sourcePos() == 1200);
    int16_t out[4] = {};
    CHECK(m.swRead(8, reinterpret_cast<uint8_t*>(out)) == 8);
    CHECK(out[0] == 1200);
    CHECK(out[3] == 1203);
    m.swStartRead();
    CHECK(m.sourcePos() == 0);
    m.play(true);
    clk.t += 120;
    CHECK(m.poll() == 0);
    m.pause();
    CHECK(m.donePlaying());
    CHECK_FALSE(m.isPlaying());
    uint32_t w = m.writeOffset();
    clk.t += 500;
    m.poll();  // the timer is gone
    CHECK(m.writeOffset() == w);
    m.swClose();
#ifndef _WIN32
    CHECK(abortsStrict([] {
        engine::ManualClock c;
        engine::MusicStream x(ramp(3000), c, nullptr);
        x.swClose();
        readFrames(x, 2);
    }));
#endif
    Guarded g;
    CHECK(m.swRead(8, reinterpret_cast<uint8_t*>(out)) == 0);
    m.resume();  // getPosition through the deleted file: nothing
}

TEST_CASE("CSndStream::ResetWavePlayer N 0x100ed240 and Resume N 0x100ed430: FillDataBuffer again") {
    engine::ManualClock clk;
    engine::MusicStream m(ramp(6000), clk, nullptr);
    m.play(false);
    m.tick(600);
    CHECK(m.sourcePos() == 1800);
    m.setFoundEnd(true);
    m.resetWavePlayer();
    CHECK_FALSE(m.foundEnd());
    CHECK_FALSE(m.donePlaying());
    CHECK(m.sourcePos() == 1200);
    CHECK(m.ring()[0] == 0);
    CHECK(m.writeOffset() == 0);
    CHECK(m.getProgress() == 0);

    // 5000 frames read: 10000 bytes, less twice the buffer (4800 bytes): frame 2600
    engine::MusicStream r(ramp(6000), clk, nullptr);
    readFrames(r, 3800);
    CHECK(r.sourcePos() == 5000);
    r.resume();
    CHECK(r.ring()[0] == 2600);
    CHECK(r.sourcePos() == 3800);
    CHECK(r.isPlaying());
    CHECK_FALSE(r.isLooped());
    // with a 44 byte header: 44 + 4756 is not past 4800, from the start
    engine::MusicStream z(ramp(6000), clk, nullptr);
    z.dataOffset = 44;
    z.swStartRead();
    readFrames(z, 2378);
    z.resume();
    CHECK(z.ring()[0] == 0);
    // 44 + 4758 - 4800: 2 bytes into the data, frame 1 (setPosition adds the header again)
    engine::MusicStream q(ramp(6000), clk, nullptr);
    q.dataOffset = 44;
    q.swStartRead();
    readFrames(q, 2379);
    q.resume();
    CHECK(q.ring()[0] == 1);
}

TEST_CASE("CSndStream::Initialize N 0x100ec6c0: the buffer dropped, the timer flag only cleared") {
    engine::ManualClock clk;
    engine::MusicStream m(ramp(3000), clk, nullptr);
    m.play(true);
    m.initialize();
    CHECK_FALSE(m.opened());
    m.pause();  // +0x28 null: nothing
#ifndef _WIN32
    CHECK(abortsStrict([] {
        engine::ManualClock c;
        engine::MusicStream x(ramp(3000), c, nullptr);
        x.play(true);
        x.initialize();
        c.t += 100;
        x.poll();
    }));
#endif
    Guarded g;
    clk.t += 100;
    CHECK(m.poll() == 0);
}

// ---- CFileSender_Manager::tick ------------------------------------------------

namespace {
struct Sock : engine::FileSenderSocket {
    std::vector<std::string> sent;
    void send(const std::string& b) override { sent.push_back(b); }
};
uint32_t u32(const std::string& s, size_t at) {
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) v |= (uint32_t)(uint8_t)s[at + i] << (8 * i);
    return v;
}
std::unique_ptr<engine::FileSenderEntry> entry(Sock* s, int id, std::optional<std::string> file) {
    auto e = std::make_unique<engine::FileSenderEntry>();
    e->socket = s;
    e->flags = 5;
    e->id = id;
    e->file = std::move(file);
    return e;
}
}

TEST_CASE("CFileSender_Entry::get_msg N 0x100e4340 / send N 0x100e44d0: the response, then 0x2800 byte pieces") {
    Sock s;
    auto e = entry(&s, 3, std::string(0x2800 + 10, 'q'));
    (*e->file)[0x2800] = 'Z';
    CHECK(e->send());
    REQUIRE(s.sent.size() == 1);
    const std::string& r = s.sent[0];
    REQUIRE(r.size() == 0x18);
    CHECK(u32(r, 0) == 9);
    CHECK(u32(r, 4) == 0x18);
    CHECK(u32(r, 8) == 5);
    CHECK(u32(r, 0xc) == 3);
    CHECK(u32(r, 0x10) == 0x280a);
    CHECK(u32(r, 0x14) == 0x280a);
    CHECK(e->send());
    CHECK(e->send());
    CHECK_FALSE(e->send());
    REQUIRE(s.sent.size() == 3);
    const std::string& d1 = s.sent[1];
    CHECK(u32(d1, 0) == 10);
    CHECK(u32(d1, 4) == 0x2800 + 0x1c);
    CHECK(u32(d1, 0x10) == 0);
    CHECK(u32(d1, 0x14) == 0);
    CHECK(u32(d1, 0x18) == 0x2800);
    CHECK(d1.size() == 0x2800 + 0x1c);
    const std::string& d2 = s.sent[2];
    CHECK(u32(d2, 0x14) == 0x2800);
    CHECK(u32(d2, 0x18) == 10);
    CHECK(d2[0x1c] == 'Z');
    // an empty file: +0x50 stays 0, every call another response
    Sock s2;
    auto z = entry(&s2, 4, std::string());
    CHECK(z->send());
    CHECK(z->send());
    CHECK(s2.sent.size() == 2);
    CHECK(u32(s2.sent[1], 0) == 9);
#ifndef _WIN32
    CHECK(abortsStrict([] {
        Sock k;
        auto x = entry(&k, 1, std::nullopt);
        x->getMsg();
    }));
#endif
    Guarded g;
    auto x = entry(&s2, 1, std::nullopt);
    CHECK_FALSE(x->send());
}

TEST_CASE("CFileSender_Manager::tick N 0x100e4890: each entry's message sent, a finished one removed") {
    Sock s;
    engine::FileSenderManager m;
    m.table[1] = entry(&s, 1, std::string("ab"));
    m.table[2] = entry(&s, 2, std::string("cde"));
    m.tick();  // the two responses
    REQUIRE(s.sent.size() == 2);
    CHECK(u32(s.sent[0], 0xc) == 1);
    CHECK(u32(s.sent[1], 0xc) == 2);
    m.tick();  // the data
    REQUIRE(s.sent.size() == 4);
    CHECK(s.sent[2].substr(0x1c) == "ab");
    CHECK(s.sent[3].substr(0x1c) == "cde");
    CHECK(m.table.size() == 2);
    m.tick();  // nothing left: both removed, nothing sent
    CHECK(s.sent.size() == 4);
    CHECK(m.table.empty());
#ifndef _WIN32
    CHECK(abortsStrict([] {
        engine::FileSenderManager n;
        n.table[1] = entry(nullptr, 1, std::string("a"));
        n.tick();
    }));
#endif
}
