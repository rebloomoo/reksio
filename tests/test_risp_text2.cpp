// the text group's second risp wave (RiSP-piklib61/PIKLib61.dll):
// ~CMC_EditBox 0x10030100, CFontCollection(CWindow*, CUnit6*, CMElement*) 0x1001cbd0, CFile::Read / Write / Seek /
// Close / getLine on the vfs, each under a risp text row and against the other games' paths
#include <doctest.h>

#include "engine/engine.h"
#include "engine/filemisc.h"
#include "engine/game.h"
#include "engine/game_text_risp.h"
#include "objects/container.h"
#include "objects/editbox.h"
#include "objects/behaviour.h"
#include "objects/misc.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <map>

using namespace bloomoo;
using objects::Container;

namespace {
const engine::GameProfile& rispText2Row() {
    static const engine::GameProfile g = [] {
        engine::GameProfile p = engine::gameRikn;
        p.key = "risp";
        engine::applyRispText(p);
        return p;
    }();
    return g;
}

struct GameScope {
    const engine::GameProfile* was;
    explicit GameScope(const engine::GameProfile* g) : was(engine::swapGame(g)) {}
    ~GameScope() { engine::swapGame(was); }
};

struct StrictOff {
    bool was = objects::strictMode();
    StrictOff() { objects::strictMode() = false; }
    ~StrictOff() { objects::strictMode() = was; }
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
};

engine::VfsFile file(const std::string& bytes, bool text = false) {
    engine::VfsFile f;
    f.data = bytes;
    f.text = text;
    return f;
}
}  // namespace

TEST_CASE("risp row: applyRispText sets editBoxDtor, fileRead, fileWrite; the other rows null") {
    CHECK(rispText2Row().editBoxDtor == objects::editBoxDtorRisp);
    CHECK(rispText2Row().fileRead == engine::fileReadRisp);
    CHECK(rispText2Row().fileWrite == engine::fileWriteRisp);
    CHECK(engine::gameRikn.editBoxDtor == nullptr);
    CHECK(engine::gameRikwa.fileRead == nullptr);
    CHECK(engine::gameRiwc.fileWrite == nullptr);
    CHECK(engine::riuRow().editBoxDtor == nullptr);
    CHECK(engine::riuRow().fileRead == nullptr);
}

TEST_CASE("risp ~CMC_EditBox 0x10030100: the box deleted, left in the unit's list and as its active one") {
    StrictOff so;
    auto run = [](const engine::GameProfile& g, size_t& listed, size_t& freed, bool& stillActive, size_t& after) {
        GameScope gs(&g);
        Env e({"OBJECT=A", "A:TYPE=EDITBOX", "A:RECT=0,0,10,10"});
        auto* a = dynamic_cast<objects::EditBox*>(e.scene.getObject("A"));
        REQUIRE(a);
        auto unit = objects::EditBoxUnit::of(e.eng);
        script::CnvElement el;
        el.name = "C";
        el.props.push_back({"RECT", "0,20,10,30"});
        auto* c = new objects::EditBox(&e.scene, &el);
        objects::EditBox6* cb = c->box();
        REQUIRE(cb);
        unit->activate(cb);
        delete c;
        listed = unit->boxes.size();
        freed = unit->freed.size();
        stillActive = unit->current == cb;
        // the unit touches the freed box (activateEditBox deactivates its active one): it leaves the list
        unit->activate(a->box());
        after = unit->boxes.size();
        CHECK(unit->current == a->box());
    };
    size_t listed = 0, freed = 0, after = 0;
    bool active = false;
    run(rispText2Row(), listed, freed, active, after);
    CHECK(listed == 2);
    CHECK(freed == 1);
    CHECK(active);
    CHECK(after == 1);
    run(engine::gameRikn, listed, freed, active, after);
    CHECK(listed == 1);
    CHECK(freed == 0);
    CHECK_FALSE(active);
    CHECK(after == 1);
}

TEST_CASE("risp CFontCollection(CWindow*, CUnit6*, CMElement*) 0x1001cbd0: the unit's fonts by name, not owned") {
    StrictOff so;
    std::map<std::string, std::unique_ptr<objects::SimpleFont>> unitFonts;
    for (const char* n : {"F1", "F2"}) {
        auto f = std::make_unique<objects::SimpleFont>();
        f->family = n;
        f->style = "STANDARD";
        f->size = 10;
        unitFonts[n] = std::move(f);
    }
    script::CnvElement e, c1, c2, c3, c4;
    c1.name = "F2";
    c2.name = "NOPE";
    c3.name = "F1";
    c4.name = "F2";
    e.children = {&c1, &c2, &c3, &c4};
    // getObject 0x1005d8d0 upper cases the name: the map holds upper case names
    objects::UnitObjectRisp unit = [&](const std::string& n) -> objects::SimpleFont* {
        auto it = unitFonts.find(n);
        return it == unitFonts.end() ? nullptr : it->second.get();
    };
    {
        auto coll = objects::makeFontCollectionUnitRisp(e, unit);
        // F2, the null (NOPE), F1; the second F2 is contained already
        REQUIRE(coll->fonts.size() == 3);
        CHECK(coll->fonts[0].get() == unitFonts["F2"].get());
        CHECK(coll->fonts[1].get() == nullptr);
        CHECK(coll->fonts[2].get() == unitFonts["F1"].get());
        CHECK(coll->base == unitFonts["F2"].get());
        // the null is a call through null in the dll: skipped here
        CHECK(coll->get("f1", "standard", 10) == unitFonts["F1"].get());
        coll->setOpacity(7);
        CHECK(unitFonts["F1"]->opacity == 7);
    }
    // the collection went, the unit's fonts stay
    CHECK(unitFonts["F1"]->family == "F1");
    CHECK(unitFonts["F2"]->opacity == 7);
}

TEST_CASE("risp CFile::Read 0x1001a730 / Write 0x1001a770: no count test; riu / rikn read and write nothing below 1") {
    StrictOff so;
    char buf[16] = {};
    {
        GameScope gs(&rispText2Row());
        auto f = file("abcdef");
        CHECK(engine::fileRead(f, buf, 2, sizeof buf) == 2);
        CHECK(std::string(buf, 2) == "ab");
        CHECK(engine::fileRead(f, buf, 0, sizeof buf) == 0);
        // a negative count: the rest of the file
        CHECK(engine::fileRead(f, buf, -1, sizeof buf) == 4);
        CHECK(std::string(buf, 4) == "cdef");
        CHECK(engine::fileEof(f));
        // past a buffer of 2: the two that fit kept, the rest dropped (a strict stop)
        engine::fileSeek(f, 0, 0);
        char small[2] = {};
        CHECK(engine::fileRead(f, small, -5, sizeof small) == 6);
        CHECK(engine::fileTell(f) == 6);
        auto w = file("");
        CHECK(engine::fileWrite(w, "xy", 2) == 1);
        CHECK(engine::fileWrite(w, "xy", 0) == 0);
        CHECK(engine::fileWrite(w, "xy", -1) == 0);
        CHECK(*w.data == "xy");
    }
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::riuRow()}) {
        GameScope gs(g);
        auto f = file("abcdef");
        CHECK(engine::fileRead(f, buf, -1, sizeof buf) == 0);
        CHECK(engine::fileTell(f) == 0);
        CHECK_FALSE(engine::fileEof(f));
        CHECK(engine::fileRead(f, buf, 3, sizeof buf) == 3);
        auto w = file("");
        CHECK(engine::fileWrite(w, "xy", -1) == 0);
        CHECK(engine::fileWrite(w, "xy", 2) == 1);
        CHECK(*w.data == "xy");
    }
}

TEST_CASE("CFile::Seek / Close / getLine (risp 0x1001a700 / 0x1001a7b0 / 0x1001a800 = riu's)") {
    StrictOff so;
    GameScope gs(&rispText2Row());
    auto f = file("one\r\ntwo\x1athree", true);
    CHECK(engine::fileGetLineString(f) == "one\n");
    CHECK(engine::fileGetLineString(f) == "two");
    CHECK(engine::fileEof(f));
    // nothing left: fgets fails, risp's uncleared buffer read as 0
    CHECK(engine::fileGetLineString(f) == "");
    CHECK(engine::fileSeek(f, 0, 3) == -1);
    CHECK(engine::fileSeek(f, -1, 0) == -1);
    CHECK(engine::fileSeek(f, 1, 0) == 0);
    CHECK_FALSE(engine::fileEof(f));
    char line[8] = {'x', 0};
    CHECK(engine::fileGetLine(f, line, 3));
    CHECK(std::string(line) == "ne");
    f.err = 2000;
    CHECK(engine::fileClose(f) == 2000);
    CHECK_FALSE(f.data.has_value());
    // GetLine tests the FILE*, the others do not (a strict stop)
    CHECK_FALSE(engine::fileGetLine(f, line, 8));
    CHECK(engine::fileGetLineString(f) == "");
}
