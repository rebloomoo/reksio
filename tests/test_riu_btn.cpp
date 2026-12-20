// riu's btn group: the PIKLIB71 paths of CMC_Button's ctor, the
// MOUSE and KEYBOARD runner cases and the runner tables, driven with the group's fields on a copy of rikn's row (riu
// does not run yet), each against the shared path
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_btn_riu.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/canvasobserver.h"
#include "objects/container.h"
#include "objects/net_ric_riu.h"
#include "objects/net_riu.h"
#include "objects/switchbutton_ric_riu_risp.h"

#include <algorithm>
#include "objects/image.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/methodids.h"

#include <csignal>
#include <cstdio>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

#include "button_clone.h"

using namespace bloomoo;
using objects::Container;
using script::Value;

namespace {
struct RiuRow {
    engine::GameProfile g = engine::gameRikn;
    const engine::GameProfile* was;
    RiuRow() {
        engine::applyRiuBtn(g);
        was = engine::swapGame(&g);
    }
    ~RiuRow() { engine::swapGame(was); }
};

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    Env() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        eng.input().unitInitialize();
        eng.input().unit().updated = true;
        eng.input().unit().active = true;
    }
    template <class T> T* adopt(std::unique_ptr<T> o) { return static_cast<T*>(scene.adopt(std::move(o))); }
    objects::Image* image(const std::string& name) {
        auto o = std::make_unique<objects::Image>(&scene, nullptr);
        o->setName(name);
        auto* im = adopt(std::move(o));
        auto b = std::make_shared<formats::Bitmap>();
        b->w = b->h = 1;
        b->px = {0};
        im->setBitmapRef(b, true);
        im->setVisible(true);
        return im;
    }
    objects::Button* button(script::CnvElement& e) { return adopt(std::make_unique<objects::Button>(&scene, &e)); }
    Value call(objects::Object* o, const std::string& m, script::Args a = {}) { return o->call(ctx, m, a); }
};

script::CnvElement element(const std::string& name, std::vector<std::pair<std::string, std::string>> props) {
    script::CnvElement e;
    e.name = name;
    for (auto& [k, v] : props) e.props.push_back({k, v});
    return e;
}

bool abortsInStrictMode(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}
}  // namespace

TEST_CASE("riu-btn: the group's fields, untouched in rikn's, rikwa's and riwc's rows") {
    engine::GameProfile g = engine::gameRikn;
    engine::applyRiuBtn(g);
    CHECK(g.buttonCtorRiu);
    CHECK(g.buttonNoCtorSyn);
    CHECK(g.buttonSetNoAlpha);
    CHECK(g.buttonForce == objects::buttonForceRic);
    CHECK(g.buttonNoEndCursor);
    CHECK(g.buttonUpShowsStd);
    CHECK(!g.mouseNoActiveRect);
    CHECK(g.mouseCtorNoPos);
    CHECK(g.btnRunner == objects::btnRunnerRiu);
    CHECK(g.imageCloneRiu);
    CHECK(g.inRectInclusive);
    CHECK(g.isNearNanTrue);
    CHECK(g.graphicsAtOwnContainer);
    CHECK(g.imageDone == objects::imageDoneRiu);
    CHECK(g.imagePreloadReloads);
    CHECK(g.imgHeaderNoCompression);
    CHECK(g.imageFileMissing == objects::imageFileMissingRiu);
    // CImage::Load 0x10028c50: no name test
    CHECK(g.imageNameIsImg("A.JPG"));
    CHECK(g.imageNameIsImg("B.IMG"));
    CHECK(g.netServerOwn != nullptr);
    CHECK(g.netClientOwn != nullptr);
    for (const engine::GameProfile* o : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc}) {
        CHECK(!o->buttonCtorRiu);
        CHECK(!o->mouseCtorNoPos);
        CHECK(o->btnRunner == nullptr);
        CHECK(!o->imageCloneRiu);
        CHECK(!o->inRectInclusive);
    }
}

TEST_CASE("riu CMC_Button 0x10041570: Enable before the graphics, PRIORITY as given, no SYN") {
    auto e = element("B", {{"TYPE", "BUTTON"},
                           {"ENABLE", "FALSE"},
                           {"GFXSTANDARD", "STD"},
                           {"GFXONMOVE", "MV"},
                           {"PRIORITY", "7"},
                           {"DRAGGABLE", "FALSE"},
                           {"VISIBLE", "TRUE"}});
    {
        // rikn's createButton: Enable(FALSE) at the end hides the standard
        Env env;
        auto* s = env.image("STD");
        env.image("MV");
        auto* b = env.button(e);
        CHECK(!s->isVisible());
    }
    RiuRow row;
    Env env;
    auto* s = env.image("STD");
    auto* m = env.image("MV");
    auto* b = env.button(e);
    // Enable ran while the CButton had no graphic: the standard stays as the IMAGE left it
    CHECK(s->isVisible());
    // SetOnMove hides the onMove look
    CHECK(!m->isVisible());
    CHECK(b->prio == 7);
    CHECK(!b->btnEnabled);
    // no SNDONMOVE with a GFXONMOVE: SetOnMove(gfx, 0) (0x10041fb7 XOR EAX, EAX)
    CHECK(b->sndOnMove.empty());
}

TEST_CASE("riu CMC_Button 0x10041570: RECT through getPropertyRectValue when no graphic has the name") {
    RiuRow row;
    Env env;
    auto e = element("B", {{"TYPE", "BUTTON"}, {"ENABLE", "TRUE"}, {"RECT", "1,2,30,40"}});
    auto* b = env.button(e);
    CHECK(b->btnRect.x0 == 1);
    CHECK(b->btnRect.y0 == 2);
    CHECK(b->btnRect.x1 == 30);
    CHECK(b->btnRect.y1 == 40);
    CHECK(b->btnEnabled);
}

TEST_CASE("riu CHotSpot OnFocusOn 0x100128d0 / OnFocusOff 0x10012a60: the onMove look, no sound, no strict stop") {
    RiuRow row;
    auto e = element("B", {{"TYPE", "BUTTON"}, {"ENABLE", "TRUE"}, {"GFXSTANDARD", "STD"}, {"GFXONMOVE", "MV"}});
    {
        Env env;
        env.image("STD");
        auto* m = env.image("MV");
        auto* b = env.button(e);
        b->onFocusOn(0, 0);
        CHECK(m->isVisible());
        b->onFocusOff(0, 0);
        CHECK(!m->isVisible());
    }
    CHECK(!abortsInStrictMode([&] {
        Env env;
        env.image("STD");
        env.image("MV");
        auto* b = env.button(e);
        b->onFocusOn(0, 0);
        b->onFocusOff(0, 0);
    }));
}

TEST_CASE("riu CMC_Mouse 0x10058dd0 / CMC_Mouse::set 0x10058f00: no cursor read, SET keeps its last cursor") {
    RiuRow row;
    Env env;
    env.eng.input().seedMouse(50, 60);
    auto e = element("M", {{"TYPE", "MOUSE"}});
    auto* mo = env.adopt(std::make_unique<objects::Mouse>(&env.scene, &e));
    CHECK(mo->x == 0);
    CHECK(mo->y == 0);
    CHECK(mo->cursorState == 1);
    env.call(mo, "SET", {Value::ofStr("WAIT")});
    CHECK(mo->cursorState == 2);
    env.call(mo, "SET", {Value::ofStr("wait")});
    CHECK(mo->cursorState == 2);
    env.call(mo, "SET", {Value::ofStr("ARROW")});
    CHECK(mo->cursorState == 1);
    // CWindow::ShowCursor / HideCursor 0x100a5450 / 0x100a5460: ::ShowCursor(1 / 0) on every call, a count
    CHECK(env.eng.input().cursorVisible);
    env.call(mo, "HIDE");
    env.call(mo, "HIDE");
    CHECK(!env.eng.input().cursorVisible);
    env.call(mo, "SHOW");
    CHECK(!env.eng.input().cursorVisible);
    env.call(mo, "SHOW");
    CHECK(env.eng.input().cursorVisible);
}

TEST_CASE("riu CKeyboard name lookup 0x1002a5a0: four names in any case, else the first character") {
    CHECK(objects::keyCodeRiuForTest("LEFT") == 0xcb);
    CHECK(objects::keyCodeRiuForTest("left") == 0xcb);
    CHECK(objects::keyCodeRiuForTest("Up") == 0xc8);
    CHECK(objects::keyCodeRiuForTest("DOWN") == 0xd0);
    CHECK(objects::keyCodeRiuForTest("RIGHT") == 0xcd);
    CHECK(objects::keyCodeRiuForTest(" ") == 0x39);
    CHECK(objects::keyCodeRiuForTest("0") == 0x0b);
    CHECK(objects::keyCodeRiuForTest("1") == 0x02);
    CHECK(objects::keyCodeRiuForTest("A") == 0x1e);
    CHECK(objects::keyCodeRiuForTest("Z") == 0x2c);
    // the first character only: ENTER is E
    CHECK(objects::keyCodeRiuForTest("ENTER") == 0x12);
    CHECK(objects::keyCodeRiuForTest("a") == -1);
    CHECK(objects::keyCodeRiuForTest("") == -1);
}

TEST_CASE("riu CMC_Keyboard_Runner::isKeyDown 0x10058740: no enabled test") {
    RiuRow row;
    Env env;
    auto e = element("K", {{"TYPE", "KEYBOARD"}});
    auto* k = env.adopt(std::make_unique<objects::Keyboard>(&env.scene, &e));
    env.call(k, "DISABLE");
    env.eng.input().key(0x39, true);
    CHECK(env.call(k, "ISKEYDOWN", {Value::ofStr(" ")}).toBool());
    CHECK(!env.call(k, "ISKEYDOWN", {Value::ofStr("LEFT")}).toBool());
}

TEST_CASE("riu runner tables: what PIKLIB71's prepareMthHashSet lacks") {
    auto type = [](const char* runner) {
        for (int t = 0; t < 0x1000; t++)
            if (const char* n = script::runnerName(t); n && std::string(n) == runner) return t;
        return -1;
    };
    CHECK(engine::runnerLacksRiuBtn(type("Mouse"), "CLICK"));
    CHECK(engine::runnerLacksRiuBtn(type("Mouse"), "SETACTIVERECT"));
    CHECK(!engine::runnerLacksRiuBtn(type("Mouse"), "SET"));
    CHECK(engine::runnerLacksRiuBtn(type("Keyboard"), "ISENABLED"));
    CHECK(!engine::runnerLacksRiuBtn(type("Keyboard"), "ISKEYDOWN"));
    CHECK(engine::runnerLacksRiuBtn(type("Image"), "GETOPACITY"));
    CHECK(!engine::runnerLacksRiuBtn(type("Image"), "SETOPACITY"));
    CHECK(engine::runnerLacksRiuBtn(type("Button"), "SYN"));
    CHECK(!engine::runnerLacksRiuBtn(type("Button"), "SETSTD"));
    CHECK(engine::runnerLacksRiuBtn(type("CanvasObserver"), "SAVE"));
    CHECK(!engine::runnerLacksRiuBtn(type("CanvasObserver"), "GETGRAPHICSAT"));
}

TEST_CASE("riu CMC_Image::done 0x10054280: hidden, off the screen, deleted") {
    RiuRow row;
    Env env;
    auto* src = env.image("IMG");
    // CMC_Image::clone 0x10053c60: off the screen (-1) the copy goes on it at 0
    auto* im = static_cast<objects::Image*>(env.scene.adopt(src->cloneObject()));
    CHECK(env.eng.canvas().contains(im));
    CHECK(env.eng.canvas().priority(im) == 0);
    im->done();
    CHECK(!im->visible);
    CHECK(!env.eng.canvas().contains(im));
    CHECK(!im->deletedByDll);
}

TEST_CASE("riu-btn wave 3: the fields, set for riu only") {
    engine::GameProfile g = engine::gameRikn;
    engine::applyRiuBtn(g);
    CHECK(g.imageSaveNoCrop);
    CHECK(g.imageLoadInPlace);
    CHECK(g.imageMonitorNoFlag);
    CHECK(g.imageDtorTeardown);
    CHECK(g.imageNullResourcesAdd);
    CHECK(g.graphicsAtMinMaxFrom4);
    for (const engine::GameProfile* o : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc}) {
        CHECK(!o->imageSaveNoCrop);
        CHECK(!o->imageLoadInPlace);
        CHECK(!o->imageMonitorNoFlag);
        CHECK(!o->imageDtorTeardown);
        CHECK(!o->imageNullResourcesAdd);
        CHECK(!o->graphicsAtMinMaxFrom4);
    }
}

TEST_CASE("riu CSwitchButton copy ctor 0x10013c80 / operator= 0x10013d80: one hotspot for both, deleted twice") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    {
        objects::SwitchButtonRicRiuRisp a(&eng.input(), &eng.canvas(), {1, 2, 30, 40}, 7, 0);
        objects::SwitchButtonRicRiuRisp c(a);
        // the rect by value, the hotspot pointer shared
        CHECK(c.hs == a.hs);
        CHECK(c.rect().x1 == 30);
        c.setActiveRect({0, 0, 5, 5});
        CHECK(a.rect().x1 == 30);
        CHECK(a.hs->rect.x1 == 5);
        c.setID(9);
        CHECK(a.getID() == 9);
        CHECK(a.id == 7);
    }
    // the second dtor deletes the hotspot again: a call through freed memory
    CHECK(abortsInStrictMode([&] {
        objects::SwitchButtonRicRiuRisp a(&eng.input(), &eng.canvas(), 1, 0);
        objects::SwitchButtonRicRiuRisp c(a);
    }));
    // operator=: the old hotspot stays listed (not deleted), the source's is shared
    objects::SwitchButtonRicRiuRisp a(&eng.input(), &eng.canvas(), 1, 0);
    objects::SwitchButtonRicRiuRisp b(&eng.input(), &eng.canvas(), 2, 0);
    auto old = b.hs;
    b = a;
    CHECK(b.hs == a.hs);
    CHECK(b.getID() == 1);
    CHECK(old.use_count() >= 2);
    // one of the two dtors stays: the default path goes on
    objects::strictMode() = false;
}

TEST_CASE("riu CImage::Save3 0x10029300: the 0x25 byte NVI header, the pixels, the alpha") {
    RiuRow row;
    Env env;
    auto* im = env.image("IMG");
    auto b = std::make_shared<formats::Bitmap>();
    b->w = 2;
    b->h = 1;
    b->px = {0x1234, 0xabcd};
    b->alpha = {7, 8};
    im->setBitmapRef(b, true);
    im->x = 3;
    im->y = -1;
    std::string d = objects::imageSave3DataRiu(*im, 2);
    REQUIRE(d.size() == 0x25 + 4 + 2);
    CHECK(d.substr(0, 4) == std::string("NVI\0", 4));
    auto u8 = [&](size_t i) { return (unsigned)(uint8_t)d[i]; };
    CHECK(u8(4) == 2);
    CHECK(u8(6) == 1);
    CHECK(u8(8) == 16);
    CHECK(u8(9) == 4);    // the data size
    CHECK(u8(0xd) == 2);  // the alpha size
    CHECK(u8(0x11) == 3);
    CHECK(u8(0x13) == 0xff);
    CHECK(u8(0x14) == 0xff);
    CHECK(u8(0x15) == 2);  // the compression argument
    for (size_t i = 0x19; i < 0x25; i++) CHECK(u8(i) == 0);
    CHECK(u8(0x25) == 0x34);
    CHECK(u8(0x26) == 0x12);
    CHECK(u8(0x29) == 7);
    CHECK(u8(0x2a) == 8);
}

TEST_CASE("riu CMC_Image_Runner::load 0x100547a0: the IMAGE's own CImage, its look kept") {
    RiuRow row;
    Env env;
    auto* im = env.image("IMG");
    env.call(im, "SETOPACITY", {Value::ofInt(9)});
    im->setVisible(false);
    env.call(im, "LOAD", {Value::ofStr("NONE.IMG")});
    CHECK(!im->visible);
    CHECK(im->opacity == 9);
}

TEST_CASE("riu monitorCollision 0x10054ce0 / removeMonitorCollision 0x10054d40: no +0x140 flag") {
    RiuRow row;
    Env env;
    auto* im = env.image("IMG");
    env.call(im, "MONITORCOLLISION", {Value::ofBool(true)});
    CHECK(!im->monitorCollisions);
    // a second one is not stopped by the flag (CMC_Scene::monitorCollisions 0x10067130 has no test)
    env.call(im, "MONITORCOLLISION", {Value::ofBool(false)});
    env.call(im, "REMOVEMONITORCOLLISION");
    CHECK(!im->monitorCollisions);
}

TEST_CASE("riu getGraphicsAt 0x10044e30: four arguments read one past the vector") {
    RiuRow row;
    Env env;
    auto* co = env.adopt(std::make_unique<objects::CanvasObserver>(&env.scene, "CO"));
    script::Args five = {Value::ofInt(0), Value::ofInt(0), Value::ofBool(false), Value::ofInt(-1), Value::ofInt(-1)};
    CHECK(co->call(env.ctx, "GETGRAPHICSAT", five).toStr() == "NULL");
    CHECK(env.call(co, "GETGRAPHICSAT", {Value::ofInt(0), Value::ofInt(0), Value::ofBool(false), Value::ofInt(0)})
              .toStr() == "NULL");
    CHECK(abortsInStrictMode([&] {
        env.call(co, "GETGRAPHICSAT", {Value::ofInt(0), Value::ofInt(0), Value::ofBool(false), Value::ofInt(0)});
    }));
}

namespace {
// a DirectPlay that answers with numbers and writes the calls down
struct RiuDPlay : objects::netric::DPlayOs {
    using Com = objects::netric::Com;
    std::vector<std::string> log;
    Com next = 100;
    int32_t coInitializeEx() override { return 0; }
    Com coCreateInstance(objects::netric::Clsid) override { return next++; }
    void release(Com o) override { log.push_back("Release " + std::to_string(o)); }
    int32_t serverInitialize(Com, objects::netric::ServerHandler*) override { return 0; }
    int32_t serverHost(Com, Com, const std::string&) override { return 0; }
    int32_t serverGetClientInfo(Com, uint32_t, bool, uint32_t&, std::string&, bool&) override { return 0; }
    int32_t serverSendTo(Com, uint32_t, const std::string&) override { return 0; }
    int32_t serverClose(Com) override { return log.push_back("Server::Close"), 0; }
    int32_t clientInitialize(Com, objects::netric::ClientHandler*) override { return 0; }
    int32_t clientEnumHosts(Com, Com, Com) override { return 0; }
    int32_t clientConnect(Com, Com, Com) override { return log.push_back("Client::Connect"), 0; }
    int32_t clientSend(Com, const std::string&) override { return 0; }
    int32_t clientSetClientInfo(Com, const std::string& n) override { return log.push_back("SetClientInfo " + n), 0; }
    int32_t clientClose(Com) override { return log.push_back("Client::Close"), 0; }
    int32_t auxInitialize(Com) override { return 0; }
    int32_t auxClose(Com) override { return log.push_back("Aux::Close"), 0; }
    int32_t addressSetSpTcpip(Com) override { return 0; }
    int32_t addressAddPort(Com, uint32_t) override { return 0; }
    Com addressDuplicate(Com a) override { return a + 1000; }
    std::string addressGetUrl(Com) override { return log.push_back("GetURLA"), "hostname=1.2.3.4;"; }
};
struct RiuDPlayScope {
    RiuDPlay os;
    objects::netric::DPlayOs* was;
    RiuDPlayScope() : was(objects::netric::dplayOs()) { objects::netric::dplayOs() = &os; }
    ~RiuDPlayScope() { objects::netric::dplayOs() = was; }
};
struct HostListener : objects::netric::ClientListener {
    int connected = 0;
    std::string host = "unset";
    void onConnected(const std::string& h) override { connected++, host = h; }
};
}  // namespace

TEST_CASE("riu CNetworkClient 0x10084450 / 0x10084740 / 0x10084700: the name, no GetURLA, released twice") {
    namespace nr = objects::netric;
    RiuDPlayScope d;
    int window = 0;
    {
        nr::NetworkClient c(&window);
        c.riu = true;
        // no "SUPERUSER": the config's [PLAYER] NAME as it is
        c.config = [](const std::string& s, const std::string& k) { return s + "/" + k; };
        CHECK(c.getPlayerName() == "PLAYER/NAME");
        c.config = nullptr;
        CHECK(c.getPlayerName().empty());
        c.connect();
        HostListener l;
        c.addNotifier(&l);
        nr::ClientMsg m;
        m.sender = 5;
        m.device = 6;
        c.onHostResponse(m);
        CHECK(l.connected == 1);
        CHECK(l.host.empty());
        CHECK(c.connected);
        CHECK(std::find(d.os.log.begin(), d.os.log.end(), "GetURLA") == d.os.log.end());
        c.disconnect();
        CHECK(!c.connected);
        CHECK(c.client != 0);
        CHECK(c.clientReleased);
        // the dtor's disconnect would release them again: the guard skips it
        size_t n = d.os.log.size();
        c.disconnect();
        CHECK(d.os.log.size() == n);
    }
    // a null window: +0x30 of null
    CHECK(abortsInStrictMode([&] {
        nr::NetworkClient c(nullptr);
        c.riu = true;
        c.getPlayerName();
    }));
    CHECK(abortsInStrictMode([&] {
        RiuDPlayScope d2;
        nr::NetworkClient c(&window);
        c.riu = true;
        c.connect();
        c.disconnect();
        c.disconnect();
    }));
    // ric: SUPERUSER without a window, nulled after the release
    nr::NetworkClient r(nullptr);
    CHECK(r.getPlayerName() == "SUPERUSER");
}

TEST_CASE("riu CNetworkServer::stop 0x10084e20: the server kept, a second stop through it") {
    namespace nr = objects::netric;
    RiuDPlayScope d;
    int window = 0;
    {
        nr::NetworkServer s(&window);
        s.riu = true;
        s.start();
        s.stop();
        CHECK(s.server != 0);
        CHECK(s.serverReleased);
        CHECK(!s.isStarted());
        s.start();
        CHECK(!s.serverReleased);
    }
    CHECK(abortsInStrictMode([&] {
        RiuDPlayScope d2;
        nr::NetworkServer s(&window);
        s.riu = true;
        s.start();
        s.stop();
    }));
}

TEST_CASE("riu CMC_NetPeer 0x1005d8e0 / runner 0x1005dd00: six signals, four methods that do nothing") {
    Env env;
    auto* p = env.adopt(std::make_unique<objects::netriu::NetPeerRiu>(&env.scene, "NP"));
    CHECK(p->type() == objects::TNetPeer);
    CHECK(p->signalNames().size() == 6);
    CHECK(p->signalNames()[5] == "ONRECEIVED");
    for (const char* m : {"CONNECT", "CLOSE", "SEND", "GETRECEIVED"}) CHECK(env.call(p, m).isNull());
    engine::GameProfile g = engine::gameRikn;
    engine::applyRiuBtn(g);
    CHECK(g.netServerOwn == objects::netric::makeServerRiu);
    CHECK(g.netClientOwn == objects::netric::makeClientRiu);
}

TEST_CASE("riu CButton hotspot slot 0x3c 0x10012cd0: Force(true) only when enabled, 0") {
    RiuRow row;
    Env env;
    env.image("STD");
    auto e = element("B", {{"TYPE", "BUTTON"}, {"ENABLE", "FALSE"}, {"GFXSTANDARD", "STD"}});
    auto* b = env.button(e);
    CHECK(objects::buttonHotspotSlot3cRiu(*b) == 0);
    CHECK(!b->pressed);
    b->btnEnabled = true;
    CHECK(objects::buttonHotspotSlot3cRiu(*b) == 0);
    CHECK(b->pressed);
}

TEST_CASE("ricrows: CButton::clone riu 0x10013860 = ric 0x10015d10: the source's id, the three bytes") {
    RiuRow row;
    Env env;
    auto* s = env.image("STD");
    auto* m = env.image("MV");
    auto* c = env.image("CL");
    auto e = element("B", {{"TYPE", "BUTTON"}, {"ENABLE", "TRUE"}, {"GFXSTANDARD", "STD"}});
    auto* b = env.button(e);
    clonetest::cloneSource(*b, s, m, c);
    auto* k = clonetest::cloneOf(*b, env.scene, env.eng);
    clonetest::checkCloned(*b, *k, s, m, c);
    CHECK(k->id == 7);
    CHECK(k->stdPlays);
    CHECK(k->movePlays);
    CHECK(k->clickPlays);
}
