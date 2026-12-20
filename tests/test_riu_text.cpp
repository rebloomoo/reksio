// the text group of riu's port (RiU-piklib71/PIKLIB71.dll): each
// ported function under a riu row (rikn's defaults with applyRiuText; the whole riu row is made at integration),
// and the other games' paths unchanged
#include <doctest.h>

#include "engine/collision.h"
#include "engine/dllmisc.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_text_riu.h"
#include "engine/paths.h"
#include "objects/container.h"
#include "objects/dialog.h"
#include "objects/misc.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/methodids.h"

using namespace bloomoo;
using objects::Container;
using script::Value;

namespace {
const engine::GameProfile& riuRow() {
    static const engine::GameProfile g = [] {
        engine::GameProfile p = engine::gameRikn;
        p.key = "riu";
        engine::applyRiuText(p);
        p.runnerLacks = engine::runnerLacksRiuText;
        return p;
    }();
    return g;
}

struct GameScope {
    const engine::GameProfile* was;
    explicit GameScope(const engine::GameProfile* g) : was(engine::swapGame(g)) {}
    ~GameScope() { engine::swapGame(was); }
};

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
    Value run(const std::string& s) { return script::runText(s, ctx); }
    objects::Text* text(const std::string& n) { return dynamic_cast<objects::Text*>(scene.getObject(n)); }
    objects::Font* font(const std::string& n) { return dynamic_cast<objects::Font*>(scene.getObject(n)); }
};

std::vector<std::string> textScript(bool monitor) {
    std::vector<std::string> l = {"OBJECT=FN", "FN:TYPE=FONT", "FN:DEF_ARIAL_STANDARD_14=NONE.FNT",
                                  "OBJECT=TX", "TX:TYPE=TEXT", "TX:FONT=FN", "TX:RECT=0,0,400,100",
                                  "TX:VISIBLE=TRUE"};
    if (monitor) l.push_back("TX:MONITORCOLLISION=TRUE");
    return l;
}

int lineCount(objects::Text* t) { return (int)t->lines.size(); }
}

TEST_CASE("riu CText6::parseText 0x1009aad0: a '|' is a letter, only '\\r' ends a line; rikn's '|' breaks") {
    {
        GameScope gs(&riuRow());
        Env e(textScript(false));
        auto* t = e.text("TX");
        REQUIRE(t);
        t->setText("AB|CD");
        CHECK(lineCount(t) == 1);
        t->setText("AB\rCD");
        CHECK(lineCount(t) == 3);
    }
    GameScope gs(&engine::gameRikn);
    Env e(textScript(false));
    auto* t = e.text("TX");
    REQUIRE(t);
    t->setText("AB|CD");
    CHECK(lineCount(t) == 3);
}

TEST_CASE("riu CMC_Text_Runner::run 0x10074270: LOAD loads nothing, ISNEAR gives NULL, GETNAME comes back") {
    GameScope gs(&riuRow());
    Env e(textScript(false));
    auto* t = e.text("TX");
    REQUIRE(t);
    t->setText("ABC");
    const int before = lineCount(t);
    const std::string textBefore = t->text;
    // vt 0x58 CGraphicsObject::Load(CXString) 0x100256b0 ignores the name
    CHECK(e.run("TX^LOAD(\"NONE.TXT\")").isNull());
    CHECK(lineCount(t) == before);
    CHECK(t->text == textBefore);
    // the isNear result is never stored (0x1007547f): NULL whatever the distance
    CHECK(e.run("TX^ISNEAR(0,0,400,100,1000)").isNull());
    // CMC_Runner::run's result is returned (0x1007575f)
    CHECK(e.run("TX^GETNAME()").toStr() == "TX");
}

TEST_CASE("rikn TEXT: ISNEAR gives a BOOL and GETNAME null (the riu flags are riu's)") {
    GameScope gs(&engine::gameRikn);
    Env e(textScript(false));
    CHECK(e.run("TX^ISNEAR(0,0,400,100,1000)").type == script::VType::Bool);
    CHECK(e.run("TX^GETNAME()").isNull());
}

TEST_CASE("riu CTextFormatCode(int, CXString) 0x1009c650: the E code's width is halved, truncated") {
    auto width = [](objects::Text* t) {
        for (auto& c : t->codes)
            if (c.mode == 5) return c.width;
        return -1;
    };
    {
        GameScope gs(&riuRow());
        Env e(textScript(false));
        auto* t = e.text("TX");
        t->setText("<E,41,nm,tx>");
        CHECK(width(t) == 20);
    }
    GameScope gs(&engine::gameRikn);
    Env e(textScript(false));
    auto* t = e.text("TX");
    t->setText("<E,41,nm,tx>");
    CHECK(width(t) == 41);
}

TEST_CASE("riu CTextFormatCode(int, CXString) 0x1009c650: a colour code is toNumber of the text") {
    auto colour = [](objects::Text* t) {
        for (auto& c : t->codes)
            if (c.mode == 6) return c.color;
        return -1;
    };
    {
        GameScope gs(&riuRow());
        Env e(textScript(false));
        auto* t = e.text("TX");
        t->setText("<COLOR200,10,10>AB");
        CHECK(colour(t) == 200);
    }
    GameScope gs(&engine::gameRikn);
    Env e(textScript(false));
    auto* t = e.text("TX");
    t->setText("<COLOR200,10,10>AB");
    CHECK(colour(t) != 200);
    CHECK(colour(t) != -1);
}

TEST_CASE("riu CMultilineText6::splitMultiText 0x10081400: a colour code is not written back into the lines") {
    {
        GameScope gs(&riuRow());
        Env e(textScript(false));
        auto* t = e.text("TX");
        t->setText("<COLOR5>AB");
        REQUIRE(lineCount(t) == 1);
        // and CText6::setText 0x10099680 wraps no colour of its own (textNoColor)
        CHECK(t->lines[0]->text == "AB");
    }
    GameScope gs(&engine::gameRikn);
    Env e(textScript(false));
    auto* t = e.text("TX");
    t->setText("<COLOR5>AB");
    REQUIRE(lineCount(t) == 1);
    CHECK(t->lines[0]->text.find("<COLOR") != std::string::npos);
}

TEST_CASE("riu CSimpleFont6::setColor 0x1008fce0: CColor(c).GetInBPP(depth); FONT^SETCOLOR 0x10050770 one int") {
    const int c = 0x10ff8040;
    const uint16_t want = (uint16_t)engine::colorGetInBPPRiwc(engine::DllColor((int32_t)c), 16);
    {
        GameScope gs(&riuRow());
        objects::SimpleFont f;
        int depth = 16;
        f.depth = &depth;
        f.bmp.px.assign(4, 0);
        f.setColor(c);
        CHECK(f.bmp.px[0] == want);
        Env e(textScript(false));
        auto* fo = e.font("FN");
        REQUIRE(fo);
        REQUIRE(!fo->fonts->fonts.empty());
        fo->fonts->fonts[0]->bmp.px.assign(2, 0);
        e.run("FN^SETCOLOR(" + std::to_string(c) + ");");
        CHECK(fo->fonts->fonts[0]->bmp.px[0] == want);
    }
    GameScope gs(&engine::gameRikn);
    objects::SimpleFont f;
    f.bmp.px.assign(4, 0);
    f.setColor(c);
    CHECK(f.bmp.px[0] == (uint16_t)c);
}

TEST_CASE("riu CMC_Text 0x10071c80 / run 0x10074270: MONITORCOLLISION monitors the text, REMOVE takes it out") {
    {
        GameScope gs(&riuRow());
        Env e(textScript(true));
        auto* t = e.text("TX");
        REQUIRE(t);
        auto* m = e.eng.collisions().find(t);
        REQUIRE(m);
        CHECK(m->active);
        CHECK(e.eng.collisions().notifierCount() == 1);
        e.run("TX^REMOVEMONITORCOLLISION();");
        CHECK_FALSE(m->active);
        CHECK(e.eng.collisions().notifierCount() == 0);
        e.run("TX^MONITORCOLLISION(TRUE);");
        CHECK(m->active);
        CHECK(e.eng.collisions().notifierCount() == 1);
    }
    GameScope gs(&engine::gameRikn);
    Env e(textScript(true));
    CHECK(e.eng.collisions().find(e.text("TX")) == nullptr);
}

TEST_CASE("riu runner names: TEXT 0x100757a0, FONT 0x10050970, EDITBOX 0x1004b010, DIALOG 0x10048060") {
    auto type = [](const char* runner) {
        for (int t = 0; t < 4096; t++)
            if (const char* r = script::runnerName(t); r && std::string(r) == runner) return t;
        return -1;
    };
    const int text = type("Text"), font = type("Font"), edit = type("EditBox"), dialog = type("Dialog");
    REQUIRE(text >= 0);
    CHECK(engine::runnerLacksRiuText(text, "SETCOLOR"));
    CHECK(engine::runnerLacksRiuText(text, "GETNUMWORDS"));
    CHECK_FALSE(engine::runnerLacksRiuText(text, "SETTEXT"));
    CHECK_FALSE(engine::runnerLacksRiuText(text, "SETPRIORITY"));
    CHECK(engine::runnerLacksRiuText(font, "GETHEIGHT"));
    CHECK_FALSE(engine::runnerLacksRiuText(font, "SETSIZE"));
    CHECK(engine::runnerLacksRiuText(edit, "SETCOLOR"));
    CHECK_FALSE(engine::runnerLacksRiuText(edit, "ADDTEXT"));
    CHECK(engine::runnerLacksRiuText(dialog, "HIDE"));
    CHECK_FALSE(engine::runnerLacksRiuText(dialog, "SHOW"));
    // a lacking name has no effect under riu: TEXT^SETCOLOR leaves the text as it is
    GameScope gs(&riuRow());
    Env e(textScript(false));
    auto* t = e.text("TX");
    t->setText("AB");
    const int was = t->colorRaw;
    e.run("TX^SETCOLOR(255,0,0);");
    CHECK(t->colorRaw == was);
    REQUIRE(lineCount(t) == 1);
    CHECK(t->lines[0]->text == "AB");
}

TEST_CASE("riu CFile::getLocalPath 0x1001c5a0: DATA_FOLDER alone; CPath::resolveFileName 0x10085e40: '$' only") {
    {
        GameScope gs(&riuRow());
        CHECK(engine::localPath("x/COMMON/y.img", "d") == platform::Vfs::normalize("d/x/COMMON/y.img"));
        CHECK(engine::localPath("x/Dane/y.img", "d") == platform::Vfs::normalize("Dane/y.img"));
        CHECK(engine::resolveName("$A/B.IMG", "d") == platform::Vfs::normalize("A/B.IMG"));
        CHECK(engine::resolveName("&A/B.IMG", "d") == platform::Vfs::normalize("d/&A/B.IMG"));
    }
    GameScope gs(&engine::gameRikn);
    CHECK(engine::localPath("x/COMMON/y.img", "d") == platform::Vfs::normalize("COMMON/y.img"));
    CHECK(engine::resolveName("&A/B.IMG", "d") != platform::Vfs::normalize("d/&A/B.IMG"));
}

TEST_CASE("riu CMC_Dialog_Runner 0x10048020: SHOW does nothing, HIDE / ADD / SETBACKGROUND are not riu's names") {
    GameScope gs(&riuRow());
    Env e({"OBJECT=DLG", "DLG:TYPE=DIALOG"});
    auto* d = dynamic_cast<objects::Dialog*>(e.scene.getObject("DLG"));
    REQUIRE(d);
    CHECK(e.run("DLG^SHOW();").isNull());
    CHECK(e.run("DLG^HIDE();").isNull());
}

// ---- wave 2: CText5, CMultilineText5, CFont5's copies, CXDialog, CFolder / CPath, CEditBox6 / CUnit6 ----------

#include "engine/folder_riu_risp.h"
#include "engine/resources.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/dialog_riu_risp.h"
#include "objects/editbox.h"
#include "objects/font5.h"
#include "objects/text5_riu_risp.h"

#include <csignal>
#include <cstdio>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

namespace {
bool abortsStrict(const std::function<void()>& fn) {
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

// two 4 x 5 letters "A" and "B" of event 0; A's alpha at (1,1), B's at (1,2), every pixel of A 0x1234, of B 0x5678
std::shared_ptr<engine::AnnData> twoLetters() {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    auto img = [&](uint16_t v, int ax, int ay) {
        formats::AnnImage im;
        im.w = 4;
        im.h = 5;
        im.packed.w = 4;
        im.packed.h = 5;
        im.packed.alpha.assign(20, 0);
        for (int k = 0; k < 20; k++) {
            im.packed.data.push_back((uint8_t)(v & 0xff));
            im.packed.data.push_back((uint8_t)(v >> 8));
        }
        im.packed.alpha[(size_t)ay * 4 + ax] = 0xff;
        d->file.images.push_back(im);
    };
    img(0x1234, 1, 1);
    img(0x5678, 1, 2);
    formats::AnnEvent e;
    e.name = "E";
    e.raw.assign(0x43, 0);
    e.raw[0x36] = 0xff;
    for (int i = 0; i < 2; i++) {
        e.imageIndex.push_back(i);
        formats::AnnFrameRef f;
        f.namePtr = 1;
        f.name = i ? "B" : "A";
        e.frames.push_back(f);
    }
    d->file.events.push_back(e);
    return d;
}

struct FontEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    std::shared_ptr<engine::AnnData> keep;
    std::unique_ptr<objects::Font5> font;
    FontEnv() : keep(twoLetters()) {
        scene.setEngine(&eng);
        engine::Resources::Prepared p;
        p.anns.push_back({engine::resolveFile("L.ANN", scene.fileDir()), keep});
        eng.resources().adopt(p);
        font = std::make_unique<objects::Font5>(&scene, std::string("L.ANN"));
    }
};
}  // namespace

TEST_CASE("riu CText5 0x10097cc0..0x100993a0: default font, justify, length, Redraw advance, bounding box") {
    FontEnv env;
    env.eng.setDefaultFont(env.font.get());
    objects::Text5 t(&env.scene);
    CHECK(t.font == env.font.get());
    CHECK(t.justify1 == 2);
    CHECK(t.justify2 == 2);
    CHECK(t.spaceWidth == 2);
    // "AB A": letters 4 + 2 each, the space 'A''s width alone
    t.setText("AB A");
    CHECK(t.getLengthInPixels() == 6 + 6 + 4 + 6);
    // the empty rect, both 2: (0 - 22) / 2 and (0 - 5) / 2, cut towards 0
    CHECK(t.posX == -11);
    CHECK(t.posY == -2);
    // first 4 the bottom, second 1 the right edge
    t.setJustify(gfx::Rect{10, 20, 110, 70}, 4, 1);
    CHECK(t.posX == 100 - 22);
    CHECK(t.posY == 50 - 5);
    CHECK(t.justify1 == 4);
    CHECK(t.justify2 == 1);
    CHECK(t.getBoundingBox().x0 == 10 + 78);
    CHECK(t.getBoundingBox().y1 == 70 + 45);
    CHECK(t.getText() == "AB A");
    // Redraw: a letter moves on by its width - 1 + the spacing, the space by 'A''s width - 3
    t.rect = {};
    t.setPositionAt({0, 0});
    gfx::Surface s;
    s.resize(32, 8);
    t.destiny = &s;
    t.redraw();
    CHECK(s.px[(size_t)1 * 32 + 1] == 0x1234);       // A at 0
    CHECK(s.px[(size_t)2 * 32 + 5 + 1] == 0x5678);   // B at 4 - 1 + 2
    CHECK(s.px[(size_t)1 * 32 + 11 + 1] == 0x1234);  // A at 10 + 4 - 3
    // a hidden text draws nothing
    s.fill(0);
    t.visible = 0;
    t.redraw();
    CHECK(s.px[(size_t)1 * 32 + 1] == 0);
    // move: (0, 0) nothing; Invalidate only with a refresh screen
    int refresh = 0;
    t.refresh = &refresh;
    t.move(0, 0);
    CHECK(t.invalidated.empty());
    t.move(gfx::xrect::Point{3, 4});
    CHECK(t.posX == 3);
    CHECK(t.posY == 4);
    CHECK(t.invalidated.size() == 2);
    CHECK(t.invalid == 1);
    // the copy: memberwise, the font shared
    objects::Text5 c(t);
    CHECK(c.font == t.font);
    CHECK(c.getText() == "AB A");
    t.setSpaceWidth(5);
    CHECK(t.spaceWidth == 5);
    CHECK(c.spaceWidth == 2);
}

TEST_CASE("riu CText5(window, text) 0x10097df0: setText before setDefaultFont reads the null font") {
    FontEnv env;
    env.eng.setDefaultFont(env.font.get());
    CHECK(abortsStrict([&] { objects::Text5 t(&env.scene, std::string("A")); }));
    CHECK(abortsStrict([&] { objects::Text5 t(&env.scene, std::string(""), gfx::xrect::Point{1, 2}); }));
    // the guard: the font is set after
    objects::Text5 t(&env.scene, std::string("A"), gfx::xrect::Point{1, 2});
    CHECK(t.font == env.font.get());
    CHECK(t.posX == 1);
    // the rect ctor: both justify fields the second value until setJustify
    objects::Text5 r(&env.scene, std::string(""), gfx::Rect{0, 0, 40, 20}, 4, 0);
    CHECK(r.justify1 == 4);
    CHECK(r.justify2 == 0);
    CHECK(r.rect.x1 == 40);
    // no default font: the font stays null
    env.eng.setDefaultFont(nullptr);
    objects::Text5 n(&env.scene);
    CHECK(n.font == nullptr);
}

TEST_CASE("riu CMultilineText5 0x100986d0..0x10099380: the word wrap's first space and empty line, justify, height") {
    FontEnv env;
    objects::MultilineText5 m(&env.scene);
    // no setDefaultFont in the ctor
    env.eng.setDefaultFont(env.font.get());
    objects::MultilineText5 m2(&env.scene);
    CHECK(m2.font == nullptr);
    m.setFont(env.font.get());
    // width 12: " AB" (4 + 6 + 6) passes it at once, so the first line is the empty one before
    m.setText("AB AB AB", gfx::Rect{0, 0, 12, 40});
    REQUIRE(m.lines);
    REQUIRE(m.lines->v.size() == 4);
    CHECK(m.lines->v[0]->getText().empty());
    CHECK(m.lines->v[1]->getText() == "AB");
    CHECK(m.lines->v[3]->getText() == "AB");
    CHECK(m.getText() == "AB AB AB");
    CHECK(m.rect.x1 == 12);
    // wide enough: one line, with the leading space
    m.setText("AB AB", gfx::Rect{0, 0, 100, 40});
    REQUIRE(m.lines->v.size() == 1);
    CHECK(m.lines->v[0]->getText() == " AB AB");
    // setText(CXString): the wrap in +0x130, then setJustify(+0x130, +0x11c, +0x120)
    m.rect = {0, 0, 12, 40};
    m.justify2 = 0;
    m.setText("AB AB AB");
    REQUIRE(m.lines->v.size() == 4);
    // first 2: top = (40 - 3 * 2 - 0 - 4 * 5) / 2 = 7, a line every ah + gap
    CHECK(m.lines->v[0]->posY == 7);
    CHECK(m.lines->v[2]->posY == 7 + 2 * 7);
    CHECK(m.lines->v[1]->posX == 0);
    CHECK(m.getHeightInPixels() == 3 * 2 + 4 * 5);
    // second 1: l - len + w; first not 2: y 0
    m.setJustify(gfx::Rect{10, 0, 50, 40}, 0, 1);
    CHECK(m.lines->v[1]->posX == 10 - 12 + 40);
    CHECK(m.lines->v[1]->posY == 0);
    // setPosition(CXPoint): every line ah below the one before, no gap
    m.setPositionAt({5, 6});
    CHECK(m.lines->v[3]->posX == 5);
    CHECK(m.lines->v[3]->posY == 6 + 3 * 5);
    // setSpaceWidth reaches the lines
    m.setSpaceWidth(7);
    CHECK(m.lines->v[2]->spaceWidth == 7);
    // move: the rect only; Move: the rect and the justify again
    m.move(1, 1);
    CHECK(m.rect.x0 == 11);
    CHECK(m.getBoundingBox().y1 == 41);
    m.Move(-1, -1);
    CHECK(m.rect.x0 == 10);
    CHECK(m.lines->v[1]->posX == 10 - 22 + 40);
}

TEST_CASE("riu CMultilineText5 copy 0x1001a740 / CFont5 copy 0x1001fb30: the shared vector / animo deleted twice") {
    FontEnv env;
    CHECK(abortsStrict([&] {
        auto* m = new objects::MultilineText5(&env.scene);
        auto* c = new objects::MultilineText5(*m);
        delete m;
        delete c;
    }));
    CHECK(abortsStrict([&] {
        auto* f = new objects::Font5(&env.scene, std::string("L.ANN"));
        auto* g = new objects::Font5(*f);
        delete f;
        delete g;
    }));
    // one copy alone is fine, and shares the animo
    objects::Font5 g(*env.font);
    CHECK(g.animo() == env.font->animo());
    CHECK(g.letters() == "AB");
    objects::Font5 h(&env.scene);
    h = g;
    CHECK(h.getLetterWidth('B') == 4);
}

namespace {
struct FakeDialogWindow : objects::XDialogWindow {
    std::vector<std::string> calls;
    objects::XDialog* dlg = nullptr;
    int modal = 0, endAfter = 3;
    void invalidate() override { calls.push_back("invalidate"); }
    void registerKeyListener(engine::KeyListener*) override { calls.push_back("key+"); }
    void registerMouseListener(engine::MouseListener*, int p) override { calls.push_back("mouse+" + std::to_string(p)); }
    void removeKeyListener(engine::KeyListener*) override { calls.push_back("key-"); }
    void removeMouseListener(engine::MouseListener*) override { calls.push_back("mouse-"); }
    void domodal() override {
        if (++modal == endAfter && dlg) dlg->ended = 1;
    }
    void refreshRemove(void*) override { calls.push_back("refresh>>"); }
};
}  // namespace

TEST_CASE("riu CXDialog 0x10017470..0x100176b0: the owner's activity, the listeners, the modal loop") {
    FakeDialogWindow w;
    engine::Unit owner;
    owner.active = true;
    objects::XDialog d(&w, &owner, true);
    w.dlg = &d;
    CHECK(d.name == "Dialog");
    CHECK(d.initialize());
    CHECK_FALSE(owner.active);
    CHECK(d.active);
    CHECK(d.flag50 == 1);
    CHECK(w.calls == std::vector<std::string>{"invalidate", "key+", "mouse+100000"});
    CHECK(d.domodal());
    CHECK(w.modal == 3);
    w.calls.clear();
    d.graphics = std::make_shared<objects::XDialog::Graphics>();
    CHECK(d.done());
    CHECK(owner.active);
    CHECK_FALSE(d.active);
    CHECK(d.flag50 == 0);
    CHECK(d.graphics == nullptr);
    CHECK(w.calls == std::vector<std::string>{"refresh>>", "invalidate", "key-", "mouse-"});
    // a copy shares +0x9c: the second done deletes it again; a loop nothing ends
    CHECK(abortsStrict([&] {
        objects::XDialog a(&w, &owner, false);
        a.graphics = std::make_shared<objects::XDialog::Graphics>();
        objects::XDialog b(a);
        a.done();
        b.done();
    }));
    CHECK(abortsStrict([&] {
        FakeDialogWindow v;
        v.endAfter = -1;
        objects::XDialog a(&v, &owner, false);
        a.domodal();
    }));
}

namespace {
struct RiuFolderOs : engine::FolderOs {
    std::string cwd = "C:\\GAME";
    std::vector<std::string> chdirs, masks;
    std::vector<engine::FindData> entries;
    size_t next = 0;
    int chdirResult = 0;
    int chdir(const std::string& d) override {
        chdirs.push_back(d);
        return chdirResult;
    }
    std::optional<std::string> getCurrentDirectoryA(uint32_t n) override {
        if (cwd.size() + 1 > n) return std::nullopt;
        return cwd;
    }
    intptr_t findFirst(const std::string& m, engine::FindData& d) override {
        masks.push_back(m);
        next = 0;
        if (entries.empty()) return -1;
        d = entries[next++];
        return 7;
    }
    int findNext(intptr_t h, engine::FindData& d) override {
        if (h != 7 || next >= entries.size()) return -1;
        d = entries[next++];
        return 0;
    }
};
}  // namespace

TEST_CASE("riu CFolder 0x1001db20..0x1001eec0 through the window: back folder, no '\\' added, the runtime fallback") {
    RiuFolderOs os;
    engine::FolderRiuWindow w;
    w.os = &os;
    engine::FolderRiu f(&w, "DANE");
    // +0x40 the folder before, chdir into the path, +0x10 the folder after (no '\' added)
    CHECK(f.back_ == "C:\\GAME");
    CHECK(os.chdirs == std::vector<std::string>{"DANE"});
    CHECK(f.getPath() == "C:\\GAME");
    engine::FolderRiu r(&w, "\\ROOT");
    CHECK(r.getPath() == "\\ROOT");
    // back: +0x40 is set by the ctor
    f.back();
    CHECK(os.chdirs.back() == "C:\\GAME");
    f.GoStart();
    CHECK(f.current == "C:\\GAME");
    // FindFolder: the letter itself, then ".*"
    os.entries = {{engine::kFindArch, "a.txt", 5}, {engine::kFindDir, "CD", 0}};
    CHECK(f.FindFolder('C') == "CD");
    CHECK(os.masks.back() == "C.*");
    // GetFileName: attrib 0, the first entry; GetNextFileName with the handle 7, then 0 (-1 twice)
    CHECK(f.GetFileName("*.*") == "a.txt");
    CHECK(f.handle == 7);
    CHECK(f.GetNextFileName() == "CD");
    CHECK(f.handle == 0);
    CHECK(f.GetNextFileName().empty());
    CHECK(f.handle == -1);
    // the window's FindFirst fails: the runtime's _findfirst is asked again
    os.entries.clear();
    os.masks.clear();
    CHECK(f.GetFolderName("X").empty());
    CHECK(os.masks.size() == 2);
    // list: every name, FindNext also after a failed FindFirst
    os.entries = {{engine::kFindArch, "1", 0}, {engine::kFindArch, "2", 0}, {engine::kFindArch, "3", 0}};
    CHECK(f.list("*").size() == 3);
    // GoTo: '\' + the folder found, the type of its name
    os.entries = {{engine::kFindDir, "SUB.X", 0}};
    f.current = "C:";
    script::XStr t = f.GoTo(2);
    CHECK(os.masks.back() == "C.*");
    CHECK(f.current == "C:\\SUB.X");
    CHECK(f.last == "SUB.X");
    CHECK(t.text == "X");
    CHECK(os.chdirs.back() == "SUB.X");
    // GoUp: ".." and the cut
    t = f.GoUp();
    CHECK(os.chdirs.back() == "..");
    CHECK(f.current == "C:");
    // GetSize reads a stack attrib: strict stop
    CHECK(abortsStrict([&] { f.GetSize("*"); }));
    // a null window is read through
    CHECK(abortsStrict([&] { engine::FolderRiu n(nullptr, "A"); }));
}

TEST_CASE("riu CPath::DirExists 0x10085b30 / chDir 0x10085d50: chdir and back, or the window's big file arm") {
    RiuFolderOs os;
    engine::FolderRiuWindow w;
    w.os = &os;
    CHECK(engine::pathDirExistsRiu(w, "SUB"));
    CHECK(os.chdirs == std::vector<std::string>{"SUB", "C:\\GAME"});
    os.chdirResult = -1;
    CHECK_FALSE(engine::pathDirExistsRiu(w, "NONE"));
    CHECK_FALSE(engine::pathChDirRiu(w, "NONE"));
    os.chdirResult = 0;
    CHECK(engine::pathChDirRiu(w, "SUB"));
}

TEST_CASE("riu CEditBox6::setColor 0x10019e50 / setVisibility, CUnit6::onKeyDown 0x100a4950: a colour code, two empty bodies") {
    auto run = [](const engine::GameProfile& g, int& indexAfterTab, bool& visibleAfter, bool& codeColour) {
        GameScope gs(&g);
        Env e({"OBJECT=A", "A:TYPE=EDITBOX", "A:RECT=0,0,10,10", "OBJECT=B", "B:TYPE=EDITBOX", "B:RECT=0,20,10,30"});
        auto* a = dynamic_cast<objects::EditBox*>(e.scene.getObject("A"));
        REQUIRE(a);
        objects::EditBoxUnit* u = a->box()->unit();
        u->activate(a->box());
        u->onKeyDown(0x0f);
        indexAfterTab = u->currentIndex();
        a->box()->setVisibility(false);
        visibleAfter = a->box()->label()->visible;
        a->box()->setColor(5);
        // the box has no font: the label keeps the text unparsed
        codeColour = a->box()->label()->text == "<COLOR5><COLOR0>";
    };
    int idx = -2;
    bool vis = false, code = false;
    run(riuRow(), idx, vis, code);
    CHECK(idx == 0);
    CHECK(vis);
    CHECK(code);
    run(engine::gameRikn, idx, vis, code);
    CHECK(idx == 1);
    CHECK_FALSE(vis);
    CHECK_FALSE(code);
}

// ledger wave (riu-text-lw)
TEST_CASE("riu CFolder::IsDirectory 0x1001ed90: the window's FindFirst, bit 4 of the attrib, no runtime fallback") {
    RiuFolderOs os;
    engine::FolderRiuWindow w;
    w.os = &os;
    engine::FolderRiu f(&w, "DANE");
    os.entries = {{engine::kFindDir, "SUB", 0}};
    os.masks.clear();
    CHECK(f.IsDirectory("SUB"));
    CHECK(os.masks == std::vector<std::string>{"SUB"});
    // the handle is not kept
    CHECK(f.handle == 0);
    os.entries = {{engine::kFindArch, "a.txt", 5}};
    CHECK_FALSE(f.IsDirectory("a.txt"));
    // nothing found: false, and no _findfirst after the window's failed one (one mask asked)
    os.entries.clear();
    os.masks.clear();
    CHECK_FALSE(f.IsDirectory("X"));
    CHECK(os.masks.size() == 1);
    // the stack's attrib is read as 0 in both modes: no strict stop
    os.entries = {{engine::kFindDir, "SUB", 0}};
    CHECK_FALSE(abortsStrict([&] { f.IsDirectory("SUB"); }));
}
