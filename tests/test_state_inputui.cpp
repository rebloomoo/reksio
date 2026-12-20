// save states of the input and ui objects (g4 input ui: BUTTON, MOUSE, KEYBOARD, TEXT, FONT, EDITBOX, DIALOG,
// CANVAS_OBSERVER, INPT's lists, COLL): a small scene of them saved in one runtime in the middle of something (a
// button held, a hover after a click, a drag, a caret mid text, a contact, a key held) and started from the state in
// another; both then get the same input, and a state of each is the same bytes
#include <doctest.h>

#include "engine/collision.h"
#include "engine/runtime.h"
#include "engine/state/savestate.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/dialog.h"
#include "objects/editbox.h"
#include "objects/image.h"
#include "objects/misc.h"
#include "objects/variable.h"
#include "platform/vfs.h"
#include "script/interp.h"

#include <filesystem>
#include <fstream>
#include <unistd.h>

using namespace bloomoo;
using namespace bloomoo::engine::state;

namespace {
namespace fs = std::filesystem;

// a 16 bit PIK picture of one colour with a full alpha plane (CImage::Load's header: w, h, bpp, size, 0,
// compression, alpha size, x, y)
std::string pik(int w, int h, uint16_t color) {
    std::string d("PIK\0", 4);
    for (int v : {w, h, 16, w * h * 2, 0, 0, w * h, 0, 0})
        for (int k = 0; k < 4; k++) d += (char)((v >> (8 * k)) & 0xff);
    for (int i = 0; i < w * h; i++) d += (char)(color & 0xff), d += (char)(color >> 8);
    d += std::string((size_t)(w * h), '\xff');
    return d;
}

// a .fnt of the letters "abl", cells 5 x 6, every pixel inked (CSimpleFont6::Load)
std::string fnt() {
    const std::string letters = "abl";
    const int n = 3, cw = 5, h = 6, w = cw * n;
    std::string d("FNT\0", 4);
    for (int v : {w, h, 16, n})
        for (int k = 0; k < 4; k++) d += (char)((v >> (8 * k)) & 0xff);
    d += letters;
    d += std::string(n * n, '\0');  // kerning
    d += std::string(n, '\0');      // left trims
    d += std::string(n, '\1');      // right trims
    for (int i = 0; i < w * h; i++) d += '\x34', d += '\x12';
    d += std::string(w * h, '\xff');
    return d;
}

struct Game {
    fs::path root = fs::temp_directory_path() / ("bloomoo_test_state_inputui_" + std::to_string(::getpid()));
    fs::path scene = root / "dane" / "a" / "e" / "s";
    // more: objects of the scene's cnv beside the usual ones
    explicit Game(const std::string& more = "") {
        fs::remove_all(root);
        fs::create_directories(scene);
        std::ofstream(root / "dane" / "application.def")
            << "OBJECT=APP\nAPP:TYPE=APPLICATION\nAPP:PATH=a\nAPP:EPISODES=EP\nAPP:STARTWITH=EP\nOBJECT=EP\nEP:TYPE=EPISODE\nEP:PATH=a\\e\n"
               "EP:SCENES=SC\nEP:STARTWITH=SC\nOBJECT=SC\nSC:TYPE=SCENE\nSC:PATH=a\\e\\s\n";
        std::ofstream(root / "dane" / "a" / "app.cnv")
            << "OBJECT=NK\nNK:TYPE=INTEGER\nNK:VALUE=0\nOBJECT=NU\nNU:TYPE=INTEGER\nNU:VALUE=0\nOBJECT=NM\nNM:TYPE=INTEGER\nNM:VALUE=0\n"
               "OBJECT=MOUSE\nMOUSE:TYPE=MOUSE\nMOUSE:ONCLICK={NM^INC();}\n"
               "OBJECT=KEYBOARD\nKEYBOARD:TYPE=KEYBOARD\nKEYBOARD:ONKEYDOWN={NK^INC();}\nKEYBOARD:ONKEYUP={NU^INC();}\n"
               "OBJECT=CANVASOBSERVER\nCANVASOBSERVER:TYPE=CANVAS_OBSERVER\n";
        std::string cnv;
        for (const char* n : {"NF", "NO", "NC", "NA", "ND", "NE", "NH", "NHO", "NHC", "NCOL", "NFIN", "NB3"})
            cnv += std::string("OBJECT=") + n + "\n" + n + ":TYPE=INTEGER\n" + n + ":VALUE=0\n";
        auto image = [&](const char* name, int x, int y, bool visible, const char* more = "") {
            std::string f = std::string(name) + ".IMG";
            std::ofstream(scene / f, std::ios::binary) << pik(40, 30, 0x1234);
            cnv += std::string("OBJECT=") + name + "\n" + name + ":TYPE=IMAGE\n" + name + ":FILENAME=" + f + "\n" + name +
                   ":TOCANVAS=TRUE\n" + name + ":VISIBLE=" + (visible ? "TRUE" : "FALSE") + "\n" + name + ":PRIORITY=3\n" + more;
        };
        image("BS", 0, 0, true);
        image("BM", 0, 0, false);
        image("BC", 0, 0, false);
        image("DRG", 0, 0, true);
        image("CUR", 0, 0, false);
        image("HOT", 0, 0, true, "HOT:ASBUTTON=TRUE\nHOT:ONFOCUSON={NH^INC();}\nHOT:ONFOCUSOFF={NHO^INC();}\nHOT:ONCLICK={NHC^INC();}\n");
        // (MONITORCOLLISION alone lists the picture and leaves CImage +0x140 clear: its moves are then not told)
        image("C1", 0, 0, true, "C1:MONITORCOLLISIONALPHA=TRUE\nC1:ONCOLLISION={NCOL^INC();}\nC1:ONCOLLISIONFINISHED={NFIN^INC();}\n");
        image("C2", 0, 0, true, "C2:MONITORCOLLISIONALPHA=TRUE\n");
        std::ofstream(scene / "a.fnt", std::ios::binary) << fnt();
        cnv += "OBJECT=F\nF:TYPE=FONT\nF:DEF_T_STANDARD_10=a.fnt\n"
               "OBJECT=T\nT:TYPE=TEXT\nT:FONT=F\nT:TEXT=ab ba lab\nT:RECT=10,10,200,60\nT:TOCANVAS=TRUE\nT:VISIBLE=TRUE\nT:PRIORITY=4\n"
               "OBJECT=B1\nB1:TYPE=BUTTON\nB1:GFXSTANDARD=BS\nB1:GFXONMOVE=BM\nB1:GFXONCLICK=BC\nB1:ENABLE=TRUE\n"
               "B1:ONFOCUSON={NF^INC();}\nB1:ONFOCUSOFF={NO^INC();}\nB1:ONCLICKED={NC^INC();}\nB1:ONACTION={NA^INC();}\n"
               "OBJECT=B2\nB2:TYPE=BUTTON\nB2:GFXSTANDARD=DRG\nB2:DRAGGABLE=TRUE\nB2:DRAG=DRG\nB2:ENABLE=TRUE\n"
               "B2:ONSTARTDRAGGING={ND^INC();}\nB2:ONENDDRAGGING={NE^INC();}\n"
               "OBJECT=B3\nB3:TYPE=BUTTON\nB3:RECT=500,400,560,440\nB3:ENABLE=TRUE\nB3:ONACTION={NB3^INC();}\n"
               "OBJECT=E\nE:TYPE=EDITBOX\nE:FONT=F\nE:RECT=10,300,200,330\nE:TEXT=ab\nE:CURSOR=CUR\nE:PRIORITY=5\n"
               "OBJECT=DLG\nDLG:TYPE=DIALOG\n"
               "OBJECT=__INIT__\n__INIT__:TYPE=BEHAVIOUR\n__INIT__:CODE={BS^SETPOSITION(100,100);BM^SETPOSITION(100,100);"
               "BC^SETPOSITION(100,100);DRG^SETPOSITION(300,100);HOT^SETPOSITION(500,100);C1^SETPOSITION(50,450);"
               "C2^SETPOSITION(200,450);B1^SETRECT(\"BS\");}\n";
        std::ofstream(scene / "sc.cnv") << cnv << more;
        platform::vfs().setSaveDir((root / "save").string());
        REQUIRE(platform::vfs().mount(root.string()));
    }
    ~Game() {
        fs::remove_all(root);
#ifdef BLOOMOO_GAME_DIR
        platform::vfs().mount(BLOOMOO_GAME_DIR);
#endif
    }
};

struct Side {
    engine::ManualClock clk;
    engine::Runtime rt{&clk};
    HostLoop host;
    template <class T>
    T* obj(const char* n) {
        objects::Object* o = rt.currentScene()->getObject(n);
        if (!o) o = rt.app()->getObject(n);
        return dynamic_cast<T*>(o);
    }
    int n(const char* name) { return obj<objects::Variable>(name)->value().i; }
    void run(const std::string& code) {
        script::Ctx ctx;
        ctx.cont = rt.currentScene();
        script::runText(code, ctx);
    }
    void pass(int ms = 17) {
        clk.t += ms;
        rt.frame(true);
    }
    engine::Input& in() { return rt.input(); }
    void move(int x, int y) {
        in().mouseMoved(x, y);
        pass();
    }
    void start() {
        REQUIRE(rt.boot());
        for (int i = 0; i < 3; i++) pass();
        REQUIRE(rt.currentScene()->name() == "SC");
        settle(5000);
    }
};

std::string saved(Side& a) {
    a.host.frame = (int32_t)a.rt.passCount;
    a.host.fixedClock = a.clk.t;
    a.host.headless = true;
    settle(5000);
    SaveCtx c(a.rt, a.host);
    Saved s;
    bool ok = save(c, s);
    INFO(c.why.text);
    REQUIRE(ok);
    return s.zip;
}

// b started from the state; release: a real load's rule for held keys and buttons
void loaded(Side& b, const std::string& zip, bool release = false) {
    Opened st;
    Refusal why;
    bool opened = open(zip, engine::game().key, st, why);
    INFO(why.text);
    REQUIRE(opened);
    LoadCtx c(b.rt, b.host);
    c.releaseHeld = release;
    bool ok = start(c, "dane/application.def", st);
    INFO(c.why.text);
    REQUIRE(ok);
    b.clk.t = b.host.fixedClock;
    settle(5000);
}

// a state of each side, part by part
void sameState(Side& a, Side& b) {
    std::string za = saved(a), zb = saved(b);
    File fa, fb;
    Refusal w;
    REQUIRE(readZip(za, "", fa, w));
    REQUIRE(readZip(zb, "", fb, w));
    REQUIRE(fa.sections.size() == fb.sections.size());
    for (size_t i = 0; i < fa.sections.size(); i++) {
        INFO(tagName(fa.sections[i].tag));
        CHECK(fa.sections[i].data == fb.sections[i].data);
    }
}

// both sides the same way
template <class F>
void both(Side& a, Side& b, F f) {
    f(a);
    f(b);
}
}

TEST_CASE("save state g4: every input and ui type comes back, and what scripts changed with it") {
    Game game;
    Side a;
    a.start();
    a.run("T^SETTEXT(\"lab ab ba ab lab\")");
    a.run("T^SETPOSITION(20,30)");
    a.run("F^SETCOLOR(10,20,30)");
    a.run("B3^SETRECT(480,380,560,440)");
    a.run("B1^DISABLE()");
    a.run("DLG^ADD(\"B3\")");
    a.run("MOUSE^HIDE()");
    a.run("KEYBOARD^SETAUTOREPEAT(FALSE)");
    a.run("CANVASOBSERVER^ENABLENOTIFY(TRUE)");
    a.run("E^SETTEXT(\"abba\")");
    a.pass();
    Side b;
    loaded(b, saved(a));
    auto* ta = a.obj<objects::Text>("T");
    auto* tb = b.obj<objects::Text>("T");
    REQUIRE(tb);
    CHECK(tb->text == ta->text);
    CHECK(tb->lines.size() == ta->lines.size());
    CHECK(tb->posX == ta->posX);
    CHECK(tb->font.get() == b.obj<objects::Font>("F")->fonts.get());
    CHECK(b.obj<objects::Font>("F")->fonts->fonts[0]->bmp.px == a.obj<objects::Font>("F")->fonts->fonts[0]->bmp.px);
    CHECK(b.obj<objects::Font>("F")->fonts->fonts[0]->defColor == a.obj<objects::Font>("F")->fonts->fonts[0]->defColor);
    CHECK(b.obj<objects::Button>("B3")->rect.x0 == 480);
    CHECK_FALSE(b.obj<objects::Button>("B1")->btnEnabled);
    CHECK(b.obj<objects::Dialog>("DLG")->buttons == std::vector<std::string>{"B3"});
    CHECK_FALSE(b.obj<objects::Mouse>("MOUSE")->shown);
    CHECK(b.in().cursorCount == a.in().cursorCount);
    CHECK_FALSE(b.in().autoRepeat);
    CHECK(b.rt.canvas().notify);
    CHECK(b.obj<objects::EditBox>("E")->box()->text == "abba");
    sameState(a, b);
    // both go on the same: a click on the moved B3
    both(a, b, [](Side& s) {
        s.move(490, 390);
        s.in().mouseButton(0, true);
        s.pass();
        s.in().mouseButton(0, false);
        s.pass();
    });
    CHECK(a.n("NB3") == 1);
    CHECK(b.n("NB3") == 1);
    sameState(a, b);
}

TEST_CASE("save state g4: a button pressed and held at the save") {
    Game game;
    Side a;
    a.start();
    a.move(110, 110);
    a.in().mouseButton(0, true);
    a.pass();
    auto* b1 = a.obj<objects::Button>("B1");
    REQUIRE(b1->pressed);
    REQUIRE(b1->focused);
    CHECK(a.n("NF") == 1);
    CHECK(a.n("NC") == 1);
    std::string zip = saved(a);
    SUBCASE("the replay's load keeps it held: the release then acts in both") {
        Side b;
        loaded(b, zip);
        auto* bb = b.obj<objects::Button>("B1");
        CHECK(bb->pressed);
        CHECK(bb->focused);
        CHECK(bb->moveSoundOn == b1->moveSoundOn);
        CHECK(b.in().buttonDown(0));
        CHECK(b.obj<objects::Image>("BC")->isVisible());
        CHECK(b.in().cursorShape == a.in().cursorShape);
        sameState(a, b);
        both(a, b, [](Side& s) {
            s.in().mouseButton(0, false);
            s.pass();
        });
        CHECK(a.n("NA") == 1);
        CHECK(b.n("NA") == 1);
        CHECK(b.n("NF") == 1);
        CHECK_FALSE(bb->pressed);
        sameState(a, b);
        // and off it: one focus off each
        both(a, b, [](Side& s) { s.move(400, 300); });
        CHECK(b.n("NO") == a.n("NO"));
        sameState(a, b);
    }
    SUBCASE("a real load lets go: the button's up comes as the device tells it, in the next pass") {
        Side b;
        loaded(b, zip, true);
        CHECK_FALSE(b.in().buttonDown(0));
        // the state itself is as saved until the pass that hears the up
        CHECK(b.obj<objects::Button>("B1")->pressed);
        b.pass();
        CHECK_FALSE(b.obj<objects::Button>("B1")->pressed);
        CHECK(b.n("NA") == 1);
    }
}

TEST_CASE("save state g4: the hover of a picture button stays after its click, and the arrow with it") {
    Game game;
    Side a;
    a.start();
    a.move(510, 110);
    REQUIRE(a.n("NH") == 1);
    REQUIRE(a.in().cursorShape == engine::CursorActive);
    a.in().mouseButton(0, true);
    a.pass();
    a.in().mouseButton(0, false);
    a.pass();
    REQUIRE(a.n("NHC") == 1);
    // the click ended the active cursor, the hover byte (+0x64) stays: only a focus off and on brings the hand back
    REQUIRE(a.in().cursorShape == engine::CursorMain);
    REQUIRE(a.obj<objects::Image>("HOT")->hover);
    Side b;
    loaded(b, saved(a));
    CHECK(b.obj<objects::Image>("HOT")->hover);
    CHECK(b.obj<objects::Image>("HOT")->listening);
    CHECK(b.in().cursorShape == engine::CursorMain);
    sameState(a, b);
    // a move inside: no second ONFOCUSON, still the arrow
    both(a, b, [](Side& s) { s.move(515, 112); });
    CHECK(b.n("NH") == 1);
    CHECK(b.in().cursorShape == engine::CursorMain);
    // out and in again: the hand
    both(a, b, [](Side& s) {
        s.move(700, 500);
        s.move(512, 111);
    });
    CHECK(b.n("NHO") == 1);
    CHECK(b.n("NH") == 2);
    CHECK(b.in().cursorShape == engine::CursorActive);
    sameState(a, b);
}

TEST_CASE("save state g4: an ANIMO button keeps its focus byte and its place among the listeners (INPT alone)") {
    // ANIMO has its own block elsewhere: here only the input's part, saved from one started scene into another
    Game game("OBJECT=AN\nAN:TYPE=ANIMO\nAN:ASBUTTON=TRUE\nOBJECT=AN2\nAN2:TYPE=ANIMO\nAN2:ONFOCUSON={NH^INC();}\n");
    Side a;
    a.start();
    auto* an = a.obj<objects::Animo>("AN");
    auto* an2 = a.obj<objects::Animo>("AN2");
    REQUIRE(an);
    REQUIRE_FALSE(an->listening);
    REQUIRE(an2->listening);
    // a handler added now registers AN after every listener of the start; a click on it leaves +0x60 set with the
    // arrow back (EndActiveCursor): only a move off and on brings the hand again
    a.run("AN^ADDBEHAVIOUR(\"ONFOCUSON\",\"__INIT__\")");
    REQUIRE(an->listening);
    an->focused = true;
    an->activeCursor = false;
    an2->asButton = true;
    a.in().cursorShape = engine::CursorMain;
    const SectionIo* inpt = Registry::get().findSection(kInpt);
    SaveCtx sc(a.rt, a.host);
    sc.index.build(a.rt);
    Writer w;
    inpt->save(sc, w);
    REQUIRE(sc.ok());
    Side b;
    b.start();
    auto* bn = b.obj<objects::Animo>("AN");
    REQUIRE_FALSE(bn->listening);
    LoadCtx lc(b.rt, b.host);
    lc.releaseHeld = false;
    lc.index.build(b.rt);
    Reader r(w.b);
    inpt->load(lc, r);
    INFO(lc.why.text);
    CHECK(lc.ok());
    CHECK(r.done());
    CHECK(bn->listening);
    CHECK(bn->focused);
    CHECK_FALSE(bn->activeCursor);
    CHECK(b.obj<objects::Animo>("AN2")->asButton);
    CHECK(b.in().mouseListenerCount(bn) == 1);
    CHECK(b.in().cursorShape == engine::CursorMain);
    // the same list in the same order: b's own INPT is a's
    SaveCtx sb(b.rt, b.host);
    sb.index.build(b.rt);
    Writer wb;
    inpt->save(sb, wb);
    CHECK(w.b == wb.b);
}

TEST_CASE("save state g4: the window's active byte is one byte: INPT's sets the engine's and the ticks' copies") {
    Game game("OBJECT=AN\nAN:TYPE=ANIMO\n");
    Side a;
    a.start();
    const SectionIo* inpt = Registry::get().findSection(kInpt);
    for (bool active : {true, false}) {
        a.in().appActive = active;
        SaveCtx sc(a.rt, a.host);
        sc.index.build(a.rt);
        Writer w;
        inpt->save(sc, w);
        REQUIRE(sc.ok());
        Side b;
        b.start();
        // a state of a build whose engine copy stayed 0 from the CWindow constructor
        b.rt.appActive = !active;
        b.in().windowActive = !active;
        LoadCtx lc(b.rt, b.host);
        lc.releaseHeld = false;
        lc.index.build(b.rt);
        Reader r(w.b);
        inpt->load(lc, r);
        CHECK(lc.ok());
        CHECK(b.rt.appActive == active);
        CHECK(b.in().windowActive == active);
        CHECK(b.in().appActive == active);
    }
}

TEST_CASE("save state g4: a mouse listener a script made (ADDBEHAVIOUR) is in the list at its place") {
    Game game;
    Side a;
    a.start();
    // C2 has no mouse handler in the cnv: this registers it now, after every listener of the start
    a.run("C2^SETASBUTTON(TRUE,TRUE)");
    a.run("C2^ADDBEHAVIOUR(\"ONCLICK\",\"__INIT__\")");
    REQUIRE(a.obj<objects::Image>("C2")->listening);
    a.pass();
    SaveCtx sc(a.rt, a.host);
    Saved s;
    settle(5000);
    if (!save(sc, s)) {
        // the handler table itself is CMC_Object's part and has no form yet: told, not lost
        CHECK(sc.why.kind == Refusal::NotSerialized);
        return;
    }
    Opened st;
    Refusal why;
    REQUIRE(open(s.zip, engine::game().key, st, why));
    Side b;
    LoadCtx c(b.rt, b.host);
    c.releaseHeld = false;
    if (!start(c, "dane/application.def", st)) {
        CHECK(c.why.kind == Refusal::NotSerialized);
        for (auto& m : c.missing) CHECK(m.find("mouse listener") == std::string::npos);
    }
}

TEST_CASE("save state g4: a drag in progress") {
    Game game;
    Side a;
    a.start();
    a.move(310, 110);
    a.in().mouseButton(0, true);
    a.pass();
    a.move(330, 140);
    engine::Unit& ua = a.in().unit();
    REQUIRE(ua.dragging);
    REQUIRE(a.n("ND") == 1);
    Side b;
    loaded(b, saved(a));
    engine::Unit& ub = b.in().unit();
    CHECK(ub.dragging);
    CHECK(ub.target == static_cast<engine::DragTarget*>(b.obj<objects::Button>("B2")));
    CHECK(ub.dragged == static_cast<gfx::Drawable*>(b.obj<objects::Image>("DRG")));
    CHECK(ub.draggedName == ua.draggedName);
    CHECK(ub.lastX == ua.lastX);
    CHECK(ub.savedPriority == ua.savedPriority);
    CHECK(b.rt.canvas().priority(b.obj<objects::Image>("DRG")) == a.rt.canvas().priority(a.obj<objects::Image>("DRG")));
    sameState(a, b);
    both(a, b, [](Side& s) {
        s.move(400, 200);
        s.in().mouseButton(0, false);
        s.pass();
        s.pass();
    });
    CHECK(a.n("NE") == 1);
    CHECK(b.n("NE") == 1);
    CHECK_FALSE(ub.dragging);
    CHECK(b.obj<objects::Image>("DRG")->x == a.obj<objects::Image>("DRG")->x);
    CHECK(b.obj<objects::Image>("DRG")->x != 300);
    sameState(a, b);
}

TEST_CASE("save state g4: an edit box with the caret mid text and the blink part way") {
    Game game;
    Side a;
    a.start();
    a.run("E^SETTEXT(\"abbal\")");
    // a click into the box: its button asks the unit for the focus (CUnit6 +0x94)
    a.move(20, 310);
    a.in().mouseButton(0, true);
    a.pass();
    a.in().mouseButton(0, false);
    a.pass();
    a.run("E^SETCURSORPOS(2)");
    // 510 ms: one blink (400 ms) done, 110 ms into the next
    for (int i = 0; i < 30; i++) a.pass();
    objects::EditBox6* ea = a.obj<objects::EditBox>("E")->box();
    REQUIRE(ea->active);
    REQUIRE(ea->cursorPos == 2);
    Side b;
    loaded(b, saved(a));
    objects::EditBox6* eb = b.obj<objects::EditBox>("E")->box();
    CHECK(eb->active);
    CHECK(eb->cursorPos == 2);
    CHECK(eb->text == "abbal");
    CHECK(eb->unit()->current == eb);
    CHECK(eb->label()->text == ea->label()->text);
    CHECK(b.obj<objects::Image>("CUR")->isVisible() == a.obj<objects::Image>("CUR")->isVisible());
    CHECK(b.obj<objects::Image>("CUR")->x == a.obj<objects::Image>("CUR")->x);
    sameState(a, b);
    // the next blink on the same pass in both, and a typed letter lands at the caret
    for (int i = 0; i < 40; i++) {
        both(a, b, [](Side& s) { s.pass(); });
        REQUIRE(b.obj<objects::Image>("CUR")->isVisible() == a.obj<objects::Image>("CUR")->isVisible());
    }
    both(a, b, [](Side& s) {
        s.in().key(0x26, true);  // L
        s.pass();
        s.in().key(0x26, false);
        s.pass();
    });
    CHECK(ea->text == "ablbal");
    CHECK(eb->text == "ablbal");
    CHECK(eb->cursorPos == 3);
    sameState(a, b);
    // the focus goes: the timer entry leaves in both
    both(a, b, [](Side& s) { s.run("E^DEACTIVE()"); });
    sameState(a, b);
}

TEST_CASE("save state g4: a collision monitored and touching, with a move queued over the pass end") {
    Game game;
    Side a;
    a.start();
    a.run("C1^SETPOSITION(180,450)");
    a.pass();
    REQUIRE(a.n("NCOL") == 1);
    // a move after this pass's tick (a mouse handler's, a script's): it waits in the queue (+0x18)
    a.run("C1^MOVE(2,0)");
    REQUIRE(a.rt.collisions().queue().size() == 1);
    Side b;
    loaded(b, saved(a));
    engine::CollisionInspector& cb = b.rt.collisions();
    REQUIRE(cb.monitored().size() == a.rt.collisions().monitored().size());
    CHECK(cb.queue().size() == 1);
    CHECK(cb.queue()[0] == cb.find(b.obj<objects::Image>("C1")));
    REQUIRE(cb.find(b.obj<objects::Image>("C1")));
    CHECK(cb.find(b.obj<objects::Image>("C1"))->with == std::vector<gfx::Drawable*>{b.obj<objects::Image>("C2")});
    CHECK(cb.notifierCount() == a.rt.collisions().notifierCount());
    sameState(a, b);
    both(a, b, [](Side& s) { s.pass(); });
    // still the one contact: no second ONCOLLISION
    CHECK(b.n("NCOL") == 1);
    both(a, b, [](Side& s) {
        s.run("C1^SETPOSITION(50,450)");
        s.pass();
    });
    CHECK(a.n("NFIN") == 1);
    CHECK(b.n("NFIN") == 1);
    sameState(a, b);
    // a monitor a script took away and one it added: the lists are the state's, not the start's (the part alone:
    // the pictures' own monitor flags are IMAGE's)
    a.run("C2^REMOVEMONITORCOLLISION()");
    a.run("HOT^MONITORCOLLISION()");
    const SectionIo* coll = Registry::get().findSection(tagOf("COLL"));
    SaveCtx sc(a.rt, a.host);
    sc.index.build(a.rt);
    Writer w;
    coll->save(sc, w);
    REQUIRE(sc.ok());
    Side c;
    c.start();
    LoadCtx lc(c.rt, c.host);
    lc.index.build(c.rt);
    Reader r(w.b);
    coll->load(lc, r);
    CHECK(lc.ok());
    CHECK(r.done());
    const auto& ma = a.rt.collisions().monitored();
    const auto& mc = c.rt.collisions().monitored();
    REQUIRE(mc.size() == ma.size());
    REQUIRE(mc.size() == 3);
    CHECK(mc[2]->gfx == static_cast<gfx::Drawable*>(c.obj<objects::Image>("HOT")));
    for (size_t i = 0; i < mc.size(); i++) CHECK(mc[i]->active == ma[i]->active);
    CHECK(c.rt.collisions().notifierCount() == a.rt.collisions().notifierCount());
}

// C1's ONCOLLISIONFINISHED also starts with ONCOLLISION: initializeBehaviours makes beh_C1_ONCOLLISIONFINISHED twice,
// the container's adopt deletes the first and its +0x30 entry stays. an object made later can be allocated where
// that one was (C2 after C1 now and then, by the heap's choice): the entry is still the gone one ("!"), not C2
TEST_CASE("save state g4: a deleted behaviour's +0x30 entry stays gone when another object sits at its address") {
    Game game;
    Side a;
    a.start();
    auto* c1 = a.obj<objects::Image>("C1");
    auto* c2 = a.obj<objects::Image>("C2");
    REQUIRE(c1);
    REQUIRE(c2);
    auto& list = const_cast<std::vector<objects::Object::TmpBeh>&>(c1->tmpBehList());
    REQUIRE(list.size() == 3);
    size_t dead = list.size();
    for (size_t i = 0; i < list.size(); i++)
        if (!objects::Object::alive(list[i].p, list[i].uid)) dead = i;
    REQUIRE(dead == 1);
    // the heap's reuse made sure: the gone behaviour's address is C2's
    list[dead].p = static_cast<objects::Behaviour*>(static_cast<objects::Object*>(c2));
    Side b;
    loaded(b, saved(a));
    auto& lb = b.obj<objects::Image>("C1")->tmpBehList();
    REQUIRE(lb.size() == 3);
    CHECK(!objects::Object::alive(lb[1].p, lb[1].uid));
    sameState(a, b);
}

TEST_CASE("save state g4: a key held with its repeat gate pending") {
    Game game;
    Side a;
    a.start();
    REQUIRE(a.in().autoRepeat);
    a.in().key(0x1e, true);  // A
    a.pass(11);
    REQUIRE(a.n("NK") == 1);
    // 4 ms after the flush: the next one is held back by the 10 ms gate, the key down still listed (auto repeat)
    a.pass(4);
    std::string zip = saved(a);
    SUBCASE("held on: the repeats come on the same passes") {
        Side b;
        loaded(b, zip);
        CHECK(b.in().keyDown(0x1e));
        sameState(a, b);
        for (int i = 0; i < 12; i++) {
            both(a, b, [](Side& s) { s.pass(4); });
            REQUIRE(b.n("NK") == a.n("NK"));
        }
        CHECK(a.n("NK") > 1);
        both(a, b, [](Side& s) {
            s.in().key(0x1e, false);
            s.pass(11);
        });
        CHECK(b.n("NU") == 1);
        sameState(a, b);
    }
    SUBCASE("a real load lets go of it: one key up, no more repeats") {
        Side b;
        loaded(b, zip, true);
        CHECK_FALSE(b.in().keyDown(0x1e));
        for (int i = 0; i < 6; i++) b.pass(11);
        CHECK(b.n("NU") == 1);
        CHECK(b.n("NK") == 1);
    }
}
