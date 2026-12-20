// the text group of risp's port (RiSP-piklib61/PIKLib61.dll): each
// field under a risp text row (rikn's defaults with applyRispText; the whole risp row is game_risp.cpp's), and the
// other games' paths unchanged
#include <doctest.h>

#include "engine/collision.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_text_riu.h"
#include "engine/game_text_risp.h"
#include "engine/paths.h"
#include "objects/container.h"
#include "objects/misc.h"
#include "objects/text5_risp.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/methodids.h"

using namespace bloomoo;
using objects::Container;
using script::Value;

namespace {
const engine::GameProfile& rispTextRow() {
    static const engine::GameProfile g = [] {
        engine::GameProfile p = engine::gameRikn;
        p.key = "risp";
        engine::applyRispText(p);
        p.runnerLacks = engine::runnerLacksRispText;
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
};

std::vector<std::string> textScript(bool monitor) {
    std::vector<std::string> l = {"OBJECT=FN", "FN:TYPE=FONT", "FN:DEF_ARIAL_STANDARD_14=NONE.FNT",
                                  "OBJECT=TX", "TX:TYPE=TEXT", "TX:FONT=FN", "TX:RECT=0,0,400,100",
                                  "TX:VISIBLE=TRUE"};
    if (monitor) l.push_back("TX:MONITORCOLLISION=TRUE");
    return l;
}

int typeOf(const char* runner) {
    for (int t = 0; t < 4096; t++)
        if (const char* r = script::runnerName(t); r && std::string(r) == runner) return t;
    return -1;
}
}

TEST_CASE("risp row: game_risp.cpp takes applyRispText") {
    const auto& g = engine::rispRow();
    CHECK(g.resolveJustify == objects::resolveJustifyRisp);
    CHECK(g.textCollision == objects::textCollisionRisp);
    CHECK(g.noResolveFileName);
    CHECK(g.textRunner == engine::textCallRiu);
    CHECK_FALSE(g.fontColorInBpp);
    // the other rows keep the defaults
    CHECK_FALSE(engine::gameRikn.resolveJustify);
    CHECK_FALSE(engine::gameRikn.textCollision);
    CHECK_FALSE(engine::gameRikn.noResolveFileName);
}

TEST_CASE("risp CMC_Text::resolveJustify 0x1003ef30: equalsIgnoreCase; riu / rikn compare exactly") {
    {
        GameScope gs(&rispTextRow());
        CHECK(objects::resolveJustify("left") == objects::JLeft);
        CHECK(objects::resolveJustify("Right") == objects::JRight);
        CHECK(objects::resolveJustify("TOP") == objects::JTop);
        CHECK(objects::resolveJustify("bottom") == objects::JBottom);
        CHECK(objects::resolveJustify("middle") == objects::JCenter);
    }
    GameScope gs(&engine::gameRikn);
    CHECK(objects::resolveJustify("LEFT") == objects::JLeft);
    CHECK(objects::resolveJustify("left") == objects::JCenter);
}

TEST_CASE("risp CSimpleFont6::setColor 0x10050660: the int itself (riwc's), not riu's GetInBPP") {
    GameScope gs(&rispTextRow());
    objects::SimpleFont f;
    int depth = 16;
    f.depth = &depth;
    f.bmp.px.assign(4, 0);
    f.setColor(0x10ff8040);
    CHECK(f.bmp.px[0] == (uint16_t)0x8040);
}

TEST_CASE("risp CText6::parseText 0x1005a150 / CTextFormatCode 0x1005b230: '|' a letter, a colour code toNumber") {
    GameScope gs(&rispTextRow());
    Env e(textScript(false));
    auto* t = e.text("TX");
    REQUIRE(t);
    t->setText("AB|CD");
    CHECK(t->lines.size() == 1);
    t->setText("<COLOR200,10,10>AB");
    int c = -1;
    for (auto& x : t->codes)
        if (x.mode == 6) c = x.color;
    CHECK(c == 200);
}

TEST_CASE("risp CMC_Text 0x1003e900: MONITORCOLLISION monitors the text; onCollision 0x1003f040 needs no handler flag") {
    GameScope gs(&rispTextRow());
    Env e(textScript(true));
    auto* t = e.text("TX");
    REQUIRE(t);
    auto* m = e.eng.collisions().find(t);
    REQUIRE(m);
    CHECK(m->active);
    // no handler at all: the signal is sent anyway (onSignal finds nothing), another object's collision is ignored
    t->onCollision(t, nullptr);
    t->onCollisionFinished(nullptr, t);
    e.run("TX^REMOVEMONITORCOLLISION();");
    CHECK_FALSE(m->active);
}

TEST_CASE("risp runner names: TEXT 0x1003f4a0, FONT 0x10031d80 (setFamily twice), EDITBOX 0x100306a0, DIALOG 0x1002f440") {
    const int text = typeOf("Text"), font = typeOf("Font"), edit = typeOf("EditBox"), dialog = typeOf("Dialog");
    REQUIRE(text >= 0);
    CHECK(engine::runnerLacksRispText(text, "SETCOLOR"));
    CHECK_FALSE(engine::runnerLacksRispText(text, "SETTEXT"));
    CHECK_FALSE(engine::runnerLacksRispText(text, "MONITORCOLLISION"));
    CHECK(engine::runnerLacksRispText(font, "SETSIZE"));
    CHECK(engine::runnerLacksRispText(font, "GETHEIGHT"));
    CHECK_FALSE(engine::runnerLacksRispText(font, "SETCOLOR"));
    CHECK_FALSE(engine::runnerLacksRispText(font, "SETFAMILY"));
    CHECK(engine::runnerLacksRispText(edit, "ADDTEXT"));
    CHECK(engine::runnerLacksRispText(dialog, "HIDE"));
    CHECK_FALSE(engine::runnerLacksRispText(dialog, "SHOW"));
}

TEST_CASE("risp no CPath::resolveFileName: '$', '&' and '?' names are plain; getLocalPath 0x1001a920 DATA_FOLDER alone") {
    {
        GameScope gs(&rispTextRow());
        CHECK(engine::resolveName("$A/B.IMG", "d") == platform::Vfs::normalize("d/$A/B.IMG"));
        CHECK(engine::resolveName("&A/B.IMG", "d") == platform::Vfs::normalize("d/&A/B.IMG"));
        CHECK(engine::resolveName("A?B.IMG", "d") == platform::Vfs::normalize("d/A?B.IMG"));
        CHECK(engine::localPath("x/COMMON/y.img", "d") == platform::Vfs::normalize("d/x/COMMON/y.img"));
    }
    GameScope gs(&engine::gameRikn);
    CHECK(engine::resolveName("A?B.IMG", "d") != platform::Vfs::normalize("d/A?B.IMG"));
}

TEST_CASE("risp CText5 / CMultilineText5(CWindow*, CMElement*, CUnit6*) 0x10057c10 / 0x10058340: the element ctors") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    scene.setEngine(&eng);
    auto f = script::parseCnvLines({"OBJECT=T", "T:TEXT=", "T:RECT=10,20,110,70", "T:FONT=UF", "T:VISIBLE=FALSE",
                                    "T:TOCANVAS=TRUE", "OBJECT=U", "U:RECT=0,0,50,50", "U:FONT=NONE",
                                    "U:VISIBLE=TRUE"});
    std::vector<std::string> asked;
    objects::UnitFontRisp unitFont = [&](const std::string& n) -> objects::Font5* {
        asked.push_back(n);
        return nullptr;
    };
    // a font name the unit does not have: no font set, no setDefaultFont; the rect justified (2, 2), not visible,
    // on the canvas
    auto t = objects::makeText5Risp(&scene, *f.find("T"), unitFont);
    CHECK(asked == std::vector<std::string>{"UF"});
    CHECK(t->font == nullptr);
    CHECK(t->rect.x0 == 10);
    CHECK(t->rect.y1 == 70);
    CHECK(t->justify1 == 2);
    CHECK(t->justify2 == 2);
    CHECK(t->visible == 0);
    CHECK(t->onCanvas);
    auto m = objects::makeMultilineText5Risp(&scene, *f.find("U"), unitFont);
    CHECK(asked.back() == "NONE");
    CHECK(m->rect.x1 == 50);
    CHECK(m->visible == 1);
    CHECK_FALSE(m->onCanvas);
    CHECK(m->spaceWidth == 2);
    CHECK(m->gap == 2);
}
