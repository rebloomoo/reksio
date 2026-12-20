// a save state's object model (engine/state/objectset.h): what scripts made and removed after the start is made
// and removed again by the load, in the saved order and under the saved names, and the handler tables, the
// behaviours' parses and the public trash come back. each case saves in the middle of the activity, loads into a new
// runtime, lets both go on and saves both again: every part has to be the same bytes
#include <doctest.h>

#include "engine/runtime.h"
#include "engine/state/savestate.h"
#include "objects/behaviour.h"
#include "objects/classobj.h"
#include "objects/variable.h"
#include "platform/savezip.h"
#include "platform/vfs.h"
#include "script/interp.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <unistd.h>

using namespace bloomoo;
using namespace bloomoo::engine::state;

namespace {
namespace fs = std::filesystem;

struct Game {
    fs::path root = fs::temp_directory_path() / ("bloomoo_test_state_g1b_" + std::to_string(::getpid()));
    explicit Game(const std::string& extra = "") {
        fs::remove_all(root);
        fs::create_directories(root / "dane" / "a" / "e" / "s");
        fs::create_directories(root / "common" / "classes");
        std::ofstream(root / "dane" / "application.def")
            << "OBJECT=APP\nAPP:TYPE=APPLICATION\nAPP:PATH=a\nAPP:EPISODES=EP\nAPP:STARTWITH=EP\nOBJECT=EP\nEP:TYPE=EPISODE\nEP:PATH=a\\e\n"
               "EP:SCENES=SC,OTHER\nEP:STARTWITH=OTHER\nOBJECT=SC\nSC:TYPE=SCENE\nSC:PATH=a\\e\\s\nOBJECT=OTHER\nOTHER:TYPE=SCENE\nOTHER:PATH=a\\e\\o\n";
        std::ofstream(root / "dane" / "a" / "app.cnv") << "OBJECT=G\nG:TYPE=INTEGER\nG:VALUE=3\n";
        // a class with a variable of its own, a constructor and a method whose line has a {...} argument
        std::ofstream(root / "common" / "classes" / "tc.class")
            << "OBJECT=V\nV:TYPE=INTEGER\nV:VALUE=1\nOBJECT=CONSTRUCTOR\nCONSTRUCTOR:TYPE=BEHAVIOUR\nCONSTRUCTOR:CODE={V^SET(7);}\n"
               "OBJECT=BUMP\nBUMP:TYPE=BEHAVIOUR\nBUMP:CODE={@IF(\"1'1\",{V^ADD($1);},\"\");}\n";
        std::ofstream(root / "dane" / "a" / "e" / "s" / "sc.cnv")
            << "OBJECT=N\nN:TYPE=INTEGER\nN:VALUE=1\nOBJECT=S\nS:TYPE=STRING\nS:VALUE=abc\nOBJECT=OUT\nOUT:TYPE=INTEGER\nOUT:VALUE=0\n"
               "OBJECT=GONE\nGONE:TYPE=INTEGER\nGONE:VALUE=4\n"
               "OBJECT=BX\nBX:TYPE=BEHAVIOUR\nBX:CODE={OUT^ADD(1);}\n"
               "OBJECT=BFIN\nBFIN:TYPE=BEHAVIOUR\nBFIN:CODE={OUT^ADD(100);}\n"
               "OBJECT=BP\nBP:TYPE=BEHAVIOUR\nBP:CODE={@IF(\"1'1\",{OUT^ADD($1);@IF(\"1'1\",{OUT^ADD($1);},\"\");},\"\");}\n"
               "OBJECT=BR\nBR:TYPE=BEHAVIOUR\nBR:CODE={@RETURN(5);}\n"
               "OBJECT=T\nT:TYPE=TIMER\nT:ELAPSE=100\nT:ONTICK={N^ADD(10);}\n"
               "OBJECT=CL\nCL:TYPE=CLASS\nCL:DEF=tc.class\nCL:BASE=\n"
            << extra << "OBJECT=__INIT__\n__INIT__:TYPE=BEHAVIOUR\n__INIT__:CODE={N^SET(50);}\n";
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
    // the temp_N counter is the process's: each side of a test counts on its own, as two processes do
    int temps = 0;
    struct Mine {
        Side& s;
        explicit Mine(Side& s) : s(s) { script::setTempIds(s.temps); }
        ~Mine() { s.temps = script::tempIds(); }
    };
    objects::Object* obj(const std::string& n) { return rt.currentScene()->getObject(n); }
    int num(const std::string& n) {
        auto* o = obj(n);
        return o ? o->value().toInt() : -999;
    }
    void run(const std::string& code) {
        Mine mine(*this);
        script::Ctx ctx;
        ctx.cont = rt.currentScene();
        script::runText(code, ctx);
    }
    void pass(int ms = 17) {
        Mine mine(*this);
        clk.t += ms;
        rt.frame(true);
    }
    void begin() {
        {
            Mine mine(*this);
            REQUIRE(rt.boot());
            rt.currentEpisode()->gotoScene("SC");
        }
        pass();
        REQUIRE(rt.currentScene()->name() == "SC");
    }
    std::string save() {
        Mine mine(*this);
        host.frame = (int)rt.passCount;
        host.fixedClock = clk.t;
        host.headless = true;
        settle(5000);
        SaveCtx c(rt, host);
        Saved s;
        bool ok = engine::state::save(c, s);
        INFO(c.why.text);
        REQUIRE(ok);
        return s.zip;
    }
    std::vector<std::string> names() {
        std::vector<std::string> v;
        for (auto* o : rt.currentScene()->objects()) v.push_back(o->name());
        return v;
    }
};

void load(Side& b, const std::string& zip) {
    Opened st;
    Refusal why;
    REQUIRE(open(zip, engine::game().key, st, why));
    LoadCtx c(b.rt, b.host);
    bool ok = start(c, "dane/application.def", st);
    INFO(c.why.text);
    for (auto& m : c.missing) MESSAGE(m);
    REQUIRE(ok);
    b.temps = script::tempIds();
    b.clk.t = b.host.fixedClock;
}

// a state of the loaded game is the state of the one that never stopped
void same(Side& a, Side& b) {
    File fa, fb;
    Refusal w;
    REQUIRE(readZip(a.save(), "", fa, w));
    REQUIRE(readZip(b.save(), "", fb, w));
    REQUIRE(fa.sections.size() == fb.sections.size());
    for (size_t i = 0; i < fa.sections.size(); i++) {
        const auto &da = fa.sections[i].data, &db = fb.sections[i].data;
        if (da == db) continue;
        // where they part, with the bytes around as text
        size_t at = 0;
        while (at < da.size() && at < db.size() && da[at] == db[at]) at++;
        auto text = [&](const std::vector<uint8_t>& d) {
            std::string t;
            for (size_t k = at > 60 ? at - 60 : 0; k < d.size() && k < at + 40; k++) t += d[k] >= 32 && d[k] < 127 ? (char)d[k] : '.';
            return t;
        };
        FAIL_CHECK(tagName(fa.sections[i].tag) << " differs at " << at << " of " << da.size() << " / " << db.size() << "\n  a: " << text(da) << "\n  b: " << text(db));
    }
}
}

TEST_CASE("save state: clones, a removed object and @RETURN's variable are there again, in the saved order") {
    Game game;
    Side a;
    a.begin();
    a.run("N^CLONE(2)");
    a.run("N_2^SET(9)");
    a.run("SC^REMOVE(\"GONE\")");
    a.run("S^SET(BR^RUN())");
    a.pass();
    REQUIRE(a.obj("__RETURN__"));
    Side b;
    load(b, a.save());
    CHECK(b.names() == a.names());
    CHECK(b.obj("GONE") == nullptr);
    REQUIRE(b.obj("N_2"));
    CHECK(b.obj("N_2")->isClone);
    CHECK(b.num("N_2") == 9);
    CHECK(b.num("N_1") == 50);
    CHECK(b.obj("N")->cloneCount == 2);
    CHECK(b.num("__RETURN__") == 5);
    same(a, b);
    // the next clone takes the next number in both
    a.run("N^CLONE(1)"), b.run("N^CLONE(1)");
    CHECK(b.obj("N_3"));
    for (int i = 0; i < 20; i++) a.pass(), b.pass();
    CHECK(b.num("N") == a.num("N"));
    same(a, b);
}

// the loaded game's clock answers the saved time whatever the state says of the run that saved it (HostLoop::loopClock).
// a save wrote the kind of the state its run had loaded: a run on the fixed clock that had loaded a shown game's state
// wrote "shown" with the gameClock it never moved (1000), and the load took that clock: the game's time stood seconds
// before the saved one and the vblank of its last flip that far ahead, so no pass ran again in a window
TEST_CASE("save state: the loop's clock comes from the saved time, not from the saved run's kind") {
    Game game;
    Side a;
    a.begin();
    // fast forward and the passes after a frame's first: the engine's own part of the clock
    a.rt.skipAhead(16257);
    for (int i = 0; i < 30; i++) a.pass();
    const uint32_t loop = a.clk.t, now = a.rt.clock().now();
    REQUIRE(now == loop + 16257);
    for (int kind = 0; kind < 3; kind++) {
        CAPTURE(kind);
        // as this run saves it; as a fixed clock run saved it after it had loaded a shown game's state; as a shown
        // game saved it after it had loaded a fixed clock run's (its fixedClock counts its frames only)
        a.host.gameClock = kind == 2 ? loop : 1000;
        std::string zip;
        {
            Side::Mine mine(a);
            a.host.frame = (int)a.rt.passCount;
            a.host.fixedClock = kind == 2 ? 5000 : loop;
            a.host.headless = kind != 1;
            settle(5000);
            SaveCtx c(a.rt, a.host);
            Saved s;
            const bool ok = engine::state::save(c, s);
            INFO(c.why.text);
            REQUIRE(ok);
            zip = s.zip;
        }
        Side b;
        Opened st;
        Refusal why;
        REQUIRE(open(zip, engine::game().key, st, why));
        LoadCtx c(b.rt, b.host);
        REQUIRE(start(c, "dane/application.def", st));
        CHECK(b.host.now == now);
        // the clock the flag names
        const uint32_t named = b.host.headless ? b.host.fixedClock : b.host.gameClock;
        if (kind == 0) CHECK(named == loop);
        if (kind == 1) CHECK(named == 1000);
        if (kind == 2) CHECK(named == 5000);
        // the loop's (app_main.cpp)
        b.clk.t = 777;
        b.clk.t = b.host.loopClock(b.rt.clock().now() - b.clk.t);
        CHECK(b.clk.t == loop);
        CHECK(b.rt.clock().now() == now);
    }
}

// (magicload 2026-11-19: a round's clones are made with one reindex at its end, state/objectset.cpp cloneAhead)
TEST_CASE("save state: many clones, clones of a clone and a clone made over a removed one come back the same") {
    Game game;
    Side a;
    a.begin();
    a.run("N^CLONE(300)");
    a.run("S^CLONE(40)");
    // a clone's own clones: made a round after their source
    a.run("N_7^CLONE(3)");
    a.run("N_7_2^CLONE(2)");
    // a hole in the numbers and a clone set after it
    a.run("SC^REMOVE(\"N_150\")");
    a.run("N_299^SET(77)");
    a.run("N_7_2_1^SET(5)");
    a.pass();
    Side b;
    load(b, a.save());
    CHECK(b.names() == a.names());
    CHECK(b.obj("N_150") == nullptr);
    REQUIRE(b.obj("N_300"));
    CHECK(b.obj("N_300")->isClone);
    CHECK(b.num("N_299") == 77);
    REQUIRE(b.obj("N_7_2_1"));
    CHECK(b.num("N_7_2_1") == 5);
    CHECK(b.obj("N")->cloneCount == 300);
    CHECK(b.obj("N_7")->cloneCount == 3);
    same(a, b);
    a.run("N^CLONE(1)"), b.run("N^CLONE(1)");
    a.run("N_7^CLONE(1)"), b.run("N_7^CLONE(1)");
    CHECK(b.obj("N_301"));
    CHECK(b.obj("N_7_4"));
    for (int i = 0; i < 20; i++) a.pass(), b.pass();
    same(a, b);
}

TEST_CASE("save state: a class instance a script made, with its own variable and its method's temp_N") {
    Game game;
    Side a;
    a.begin();
    a.run("CL^NEW(\"INST\")");
    a.run("INST^BUMP(3)");
    auto v = [](Side& s) {
        auto* inst = dynamic_cast<objects::ClassObj*>(s.obj("INST"));
        REQUIRE(inst);
        return inst->getObject("V")->value().toInt();
    };
    CHECK(v(a) == 10);
    Side b;
    load(b, a.save());
    CHECK(b.names() == a.names());
    CHECK(v(b) == 10);
    same(a, b);
    a.run("INST^BUMP(5)"), b.run("INST^BUMP(5)");
    CHECK(v(a) == 15);
    CHECK(v(b) == 15);
    // a second instance and the first one's end
    a.run("CL^NEW(\"TWO\")"), b.run("CL^NEW(\"TWO\")");
    a.run("CL^DELETE(\"INST\")"), b.run("CL^DELETE(\"INST\")");
    a.pass(), b.pass();
    same(a, b);
    Side d;
    load(d, a.save());
    CHECK(d.obj("INST") == nullptr);
    CHECK(d.obj("TWO"));
    same(a, d);
}

TEST_CASE("save state: a handler ADDBEHAVIOUR attached in ONINIT fires after the load") {
    Game game("OBJECT=T2\nT2:TYPE=TIMER\nT2:ELAPSE=60\nT2:ONINIT={T2^ADDBEHAVIOUR(\"ONTICK\",\"BX\");}\n");
    Side a;
    a.begin();
    for (int i = 0; i < 5; i++) a.pass();
    CHECK(a.num("OUT") == 1);
    Side b;
    load(b, a.save());
    CHECK(b.num("OUT") == 1);
    same(a, b);
    for (int i = 0; i < 12; i++) a.pass(), b.pass();
    CHECK(a.num("OUT") == 4);
    CHECK(b.num("OUT") == 4);
    // taken off again and put on another signal
    a.run("T2^REMOVEBEHAVIOUR(\"ONTICK\")"), b.run("T2^REMOVEBEHAVIOUR(\"ONTICK\")");
    a.run("T^ADDBEHAVIOUR(\"ONTICK\",\"BFIN\")"), b.run("T^ADDBEHAVIOUR(\"ONTICK\",\"BFIN\")");
    for (int i = 0; i < 12; i++) a.pass(), b.pass();
    CHECK(b.num("OUT") == a.num("OUT"));
    same(a, b);
    Side d;
    load(d, a.save());
    for (int i = 0; i < 12; i++) a.pass(), d.pass();
    CHECK(d.num("OUT") == a.num("OUT"));
    same(a, d);
}

TEST_CASE("save state: a RUNONTIMER under way ends on the same pass, its copy waits in the public trash and is swept") {
    Game game;
    Side a;
    a.begin();
    a.run("S^SET(@RUNONTIMER(100,3,\"BX\",\"BFIN\"))");
    a.run("@RUNONTIMER(40,0,\"BX\",\"\")");
    std::string name = a.obj("S")->value().s;
    for (int i = 0; i < 8; i++) a.pass();  // 136 ms: one round of three done
    REQUIRE(a.obj(name));
    CHECK(a.rt.publicTrash.size() == 2);
    Side b;
    load(b, a.save());
    REQUIRE(b.obj(name));
    CHECK(b.rt.publicTrash.size() == 2);
    same(a, b);
    int at = -1;
    for (int i = 0; i < 20; i++) {
        a.pass(), b.pass();
        CHECK(b.num("OUT") == a.num("OUT"));
        if (at < 0 && a.num("OUT") >= 100) at = i;
    }
    CHECK(at >= 0);
    // retired: out of the scene, kept by the trash until its sweep
    CHECK(a.obj(name) == nullptr);
    CHECK(b.obj(name) == nullptr);
    same(a, b);
    Side d;
    load(d, a.save());
    CHECK(d.rt.publicTrash.size() == a.rt.publicTrash.size());
    same(a, d);
    for (int i = 0; i < 700; i++) a.pass(), b.pass(), d.pass();  // past the 10 s sweep
    CHECK(a.rt.publicTrash.size() == 1);
    CHECK(b.rt.publicTrash.size() == 1);
    CHECK(d.rt.publicTrash.size() == 1);
    same(a, b);
    same(a, d);
}

TEST_CASE("save state: a line's {...} behaviours parsed again with parameters keep their temp_N names") {
    // Z's ONINIT runs BP before the behaviours after it are parsed: their temp_N numbers come after the run's
    Game game("OBJECT=Z\nZ:TYPE=BEHAVIOUR\nZ:ONINIT={BP^RUN(4);}\nZ:CODE={@IF(\"1'1\",{OUT^ADD(1000);},\"\");}\n"
              "OBJECT=BQ\nBQ:TYPE=BEHAVIOUR\nBQ:CODE={@IF(\"1'1\",{OUT^ADD($1);},\"\");}\n");
    Side a;
    a.begin();
    a.run("BP^RUN(5)");
    a.run("BQ^RUN(2)");
    int out = a.num("OUT");
    Side b;
    load(b, a.save());
    CHECK(b.names() == a.names());
    CHECK(b.num("OUT") == out);
    same(a, b);
    for (const char* code : {"BP^RUN(3)", "BQ^RUN(7)", "Z^RUN()", "BP^RUN(1)"}) a.run(code), b.run(code);
    CHECK(b.num("OUT") == a.num("OUT"));
    CHECK(b.names() == a.names());
    CHECK(script::tempIds() >= 0);
    same(a, b);
}

TEST_CASE("save state: a class file that changed since loads with no word, the changed behaviours as the file makes them") {
    Game game;
    Side a;
    a.begin();
    a.run("CL^NEW(\"INST\")");
    a.run("INST^BUMP(3)");
    std::string zip = a.save();
    // (CONSTRUCTOR sets 8 now, BUMP adds twice)
    std::ofstream(game.root / "common" / "classes" / "tc.class")
        << "OBJECT=V\nV:TYPE=INTEGER\nV:VALUE=1\nOBJECT=CONSTRUCTOR\nCONSTRUCTOR:TYPE=BEHAVIOUR\nCONSTRUCTOR:CODE={V^SET(8);}\n"
           "OBJECT=BUMP\nBUMP:TYPE=BEHAVIOUR\nBUMP:CODE={@IF(\"1'1\",{V^ADD($1);V^ADD($1);},\"\");}\n";
    REQUIRE(platform::vfs().mount(game.root.string()));
    Opened st;
    Refusal why;
    REQUIRE(open(zip, engine::game().key, st, why));
    Side b;
    LoadCtx c(b.rt, b.host);
    {
        Side::Mine mine(b);
        bool ok = start(c, "dane/application.def", st);
        INFO(c.why.text);
        REQUIRE(ok);
    }
    CHECK(!c.why);
    CHECK(c.dataChanged);
    auto v = [](Side& s, const char* n) {
        auto* inst = dynamic_cast<objects::ClassObj*>(s.obj(n));
        REQUIRE(inst);
        return inst->getObject("V")->value().toInt();
    };
    // the state's value; the changed code from here on
    CHECK(v(b, "INST") == 10);
    b.run("INST^BUMP(5)");
    CHECK(v(b, "INST") == 20);
    b.run("CL^NEW(\"TWO\")");
    CHECK(v(b, "TWO") == 8);
}

#include "engine/random.h"
#include "engine/startup.h"
#include "objects/sequence.h"

namespace {
// the object model on a scene of the real game, whose other types may have no serializer yet: every part is saved
// for what has one, a second runtime is started at the scene with the scripts suspended as a load does, the parts
// are put over it whatever the others refuse, and it has to save the same object set, the same TREE text and the
// same records of the object model's and the collections' types
struct Parts {
    File file;
    std::vector<uint8_t> tree;
    std::vector<std::string> missing;
};

Parts partsOf(engine::Runtime& rt, HostLoop& host) {
    Parts p;
    SaveCtx c(rt, host);
    c.index.build(rt);
    for (auto& s : Registry::get().sections()) {
        std::string tag = tagName(s.tag);
        if (s.beforeStart) continue;
        Writer w;
        if (s.save) s.save(c, w);
        if (tag == "TREE") p.tree = w.b;
        Section sec;
        sec.tag = s.tag;
        sec.version = s.version;
        sec.data = std::move(w.b);
        p.file.sections.push_back(std::move(sec));
    }
    // (a part the others filled writes itself last, as save does)
    for (auto& s : Registry::get().sections())
        if (s.saveLast && !s.beforeStart)
            for (auto& sec : p.file.sections)
                if (sec.tag == s.tag) {
                    Writer w;
                    s.saveLast(c, w);
                    sec.data = std::move(w.b);
                }
    p.missing = c.missing;
    return p;
}

// a's three parts put over a second runtime started at its scene; def: the application's definition
void partsRoundTrip(Side& a, const std::string& def, const std::string& label) {
    settle(5000);
    a.rt.graveyard.clear();
    int counter = script::tempIds();
    Parts pa = partsOf(a.rt, a.host);
    std::string ep = a.rt.currentEpisode()->name(), sc = a.rt.currentScene()->name();

    Side b;
    LoadCtx c(b.rt, b.host);
    objects::suspendScripts(true);
    bool booted = b.rt.bootAt(def, ep, sc, {a.rt.app()->tempsAtInit, a.rt.currentEpisode()->tempsAtInit, a.rt.currentScene()->tempsAtInit});
    if (booted) {
        c.index.build(b.rt);
        c.file = &pa.file;
        for (auto& s : Registry::get().sections()) {
            const Section* sec = pa.file.find(s.tag);
            if (!sec) continue;
            // (what a part of another type's refuses is not this test's: each part starts with no refusal)
            c.why = Refusal();
            Reader r(sec->data);
            s.load(c, r);
            // (a pointer to an object no container holds, a structure's field, is saved as "?" until its type names it)
            std::string tag = tagName(s.tag);
            bool known = c.why.kind == Refusal::None || c.why.kind == Refusal::NotSerialized || c.why.text == "this state names ?, which the game no longer has" ||
                         (tag != "OSET" && tag != "VARS" && tag != "OBJS" && tag != "LINK");
            if (!known) MESSAGE(tagName(s.tag) << ": " << c.why.text);
            CHECK(known);
        }
    }
    objects::suspendScripts(false);
    REQUIRE(booted);
    script::setTempIds(counter);
    Parts pb = partsOf(b.rt, b.host);
    MESSAGE(label << " (" << sc << "): " << c.index.list.size() << " objects, " << c.made.size() << " made by the load, " << pa.missing.size()
                  << " things with no serializer yet");
    for (auto& m : c.missing)
        if (m.find("made at run time") != std::string::npos || m.find("removed at run time") != std::string::npos || m.find("the lines of") != std::string::npos)
            MESSAGE("  " << m);
    auto text = [](const std::vector<uint8_t>& d, size_t at) {
        std::string t;
        for (size_t k = at > 80 ? at - 80 : 0; k < d.size() && k < at + 60; k++) t += d[k] >= 32 && d[k] < 127 ? (char)d[k] : '.';
        return t;
    };
    auto same = [&](const std::string& what, const std::vector<uint8_t>& da, const std::vector<uint8_t>& db) {
        if (da == db) return;
        size_t at = 0;
        while (at < da.size() && at < db.size() && da[at] == db[at]) at++;
        FAIL_CHECK(what << " differs at " << at << " of " << da.size() << " / " << db.size() << "\n  a: " << text(da, at) << "\n  b: " << text(db, at));
    };
    same("TREE", pa.tree, pb.tree);
    REQUIRE(pa.file.sections.size() == pb.file.sections.size());
    int unnamed = 0;
    const std::set<std::string> mine{"BEHAVIOUR", "CLASS", "CONDITION", "COMPLEXCONDITION", "VARIABLE", "ARRAY", "MULTIARRAY", "GROUP", "STRUCTURE",
                                     "DATABASE", "VECTOR", "QUEUE", "EXPRESSION", "SCENE", "EPISODE", "APPLICATION", "TIMER", "CNVLOADER"};
    for (size_t i = 0; i < pa.file.sections.size(); i++) {
        const Section &sa = pa.file.sections[i], &sb = pb.file.sections[i];
        if (tagName(sa.tag) == "OSET") same("OSET", sa.data, sb.data);
        if (tagName(sa.tag) != "VARS" && tagName(sa.tag) != "OBJS") continue;
        // record by record: one that names "?" (see above) cannot come back, every other one has to
        Reader ra(sa.data), rb(sb.data);
        uint32_t n = ra.u32();
        REQUIRE(n == rb.u32());
        for (uint32_t k = 0; k < n && !ra.bad && !rb.bad; k++) {
            std::string path = ra.str(), type = ra.str();
            CHECK(path == rb.str());
            CHECK(type == rb.str());
            CHECK(ra.u32() == rb.u32());
            for (const char* part : {" (the object's block)", " (the type's block)"}) {
                std::vector<uint8_t> da = ra.bytes(), db = rb.bytes();
                const uint8_t mark[] = {1, 0, 0, 0, '?'};
                if (std::search(da.begin(), da.end(), std::begin(mark), std::end(mark)) != da.end()) unnamed++;
                // (CMC_Object's block of every type; the type's own of the types that need no other part)
                else if (part[5] == 'o' || mine.count(type)) same(type + " " + path + part, da, db);
            }
        }
    }
    if (unnamed) MESSAGE("  " << unnamed << " blocks name an object no container holds and are not compared");
}

}

#ifdef BLOOMOO_GAME_DIR
namespace {
// clicks: mouse moves and clicks from a fixed seed on the way, so the scene's scripts have run for more than its start
void realScene(const std::string& scene, int frames, const char* game = "rikn", const char* folder = "", bool clicks = false) {
    // another game's folder is beside the first one's
    struct Game {
        std::string before = engine::game().key;
        fs::path saves = fs::temp_directory_path() / ("bloomoo_test_state_g1b_real_" + std::to_string(::getpid()));
        ~Game() {
            engine::setGame(before);
            platform::vfs().mount(BLOOMOO_GAME_DIR);
            std::error_code ec;
            fs::remove_all(saves, ec);
        }
    } back;
    std::string root = *folder ? (fs::path(BLOOMOO_GAME_DIR).parent_path() / folder).string() : std::string(BLOOMOO_GAME_DIR);
    if (!fs::exists(root)) {
        MESSAGE(root << " is not here: skipped");
        return;
    }
    REQUIRE(engine::setGame(game));
    REQUIRE(platform::vfs().mount(root));
    const fs::path& dir = back.saves;
    fs::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    engine::seedRandom(12345);
    objects::seedCrtRand(1);
    script::resetTempIds();
    Side a;
    a.rt.startScene = scene;
    REQUIRE(a.rt.boot(engine::exeStartup()));
    uint32_t seed = 7;
    auto rnd = [&](int n) {
        seed = seed * 1103515245u + 12345u;
        return (int)((seed >> 16) % (uint32_t)n);
    };
    for (int f = 0; f < frames; f++) {
        if (clicks && f % 6 == 0) a.rt.input().mouseMoved(rnd(800), rnd(600));
        if (clicks && f % 6 == 2) a.rt.input().mouseButton(0, true);
        if (clicks && f % 6 == 3) a.rt.input().mouseButton(0, false);
        a.clk.t += 17;
        if (!a.rt.frame(true)) break;
    }
    // (a button held at the end is the input's part, not this test's)
    partsRoundTrip(a, engine::exeStartup(), scene);
}
}

TEST_CASE("save state real game: the object set, the handler tables and the behaviours' parses of MENUSLOTY come back") { realScene("MENUSLOTY", 300); }
TEST_CASE("save state real game: the object set, the handler tables and the behaviours' parses of MAPA come back") { realScene("MAPA", 300); }
TEST_CASE("save state real game: the object set, the handler tables and the behaviours' parses of the first scenes come back") { realScene("", 400); }
TEST_CASE("save state real game: the object model of TARGOWISKO after 500 frames of clicks comes back") { realScene("TARGOWISKO", 500, "rikn", "", true); }
TEST_CASE("save state real game: the object model of DZUNGLA after 500 frames of clicks comes back") { realScene("DZUNGLA", 500, "rikn", "", true); }
TEST_CASE("save state real game: the object model of EIFELTOWER after 500 frames of clicks comes back") { realScene("EIFELTOWER", 500, "rikn", "", true); }
TEST_CASE("save state real game: the object model of the menus after 900 frames of clicks comes back") { realScene("", 900, "rikn", "", true); }
TEST_CASE("save state real game: the object model of rikwa's first scenes comes back") { realScene("", 400, "rikwa", "RiKwA-Patched"); }
TEST_CASE("save state real game: the object model of rikwa after 1200 frames of clicks comes back") { realScene("", 1200, "rikwa", "RiKwA-Patched", true); }
TEST_CASE("save state real game: the object model of riwc's first scenes comes back") { realScene("", 400, "riwc", "RiWC-Patched"); }
TEST_CASE("save state real game: the object model of riwc after 1200 frames of clicks comes back") { realScene("", 1200, "riwc", "RiWC-Patched", true); }
TEST_CASE("save state real game: the object model of ric's first scenes comes back") { realScene("", 400, "ric", "RiC-Patched"); }
TEST_CASE("save state real game: the object model of ric after 1200 frames of clicks comes back") { realScene("", 1200, "ric", "RiC-Patched", true); }
TEST_CASE("save state real game: the object model of riu's first scenes comes back") { realScene("", 400, "riu", "RiU-piklib71"); }
TEST_CASE("save state real game: the object model of riu after 1200 frames of clicks comes back") { realScene("", 1200, "riu", "RiU-piklib71", true); }
TEST_CASE("save state real game: the object model of risp's first scenes comes back") { realScene("", 400, "risp", "RiSP-piklib61"); }
TEST_CASE("save state real game: the object model of risp after 1200 frames of clicks comes back") { realScene("", 1200, "risp", "RiSP-piklib61", true); }
#endif

TEST_CASE("save state: a CNVLOADER file's IMAGE is the file's, not a bare one of its type's maker (w6 sweep riu risp)") {
    Game game;
    // a picture of 4 x 4 (CImage::Load's header)
    std::string pik("PIK\0", 4);
    int32_t head[9] = {4, 4, 16, 0, 0, 0, 0, 0, 0};
    pik.append((const char*)head, sizeof head);
    pik.append(32, '\x55');
    std::ofstream(game.root / "dane" / "a" / "e" / "s" / "box.img", std::ios::binary) << pik;
    std::ofstream(game.root / "dane" / "a" / "e" / "s" / "pic.cnv")
        << "OBJECT=MI\nMI:TYPE=IMAGE\nMI:FILENAME=BOX.IMG\nMI:TOCANVAS=TRUE\nMI:VISIBLE=TRUE\nMI:PRIORITY=7\n";
    REQUIRE(platform::vfs().mount(game.root.string()));
    Side a, b;
    a.begin();
    a.run("CNVLOADER^LOAD(\"PIC.CNV\")");
    for (int i = 0; i < 3; i++) a.pass();
    // the file's objects stand before its group
    std::vector<std::string> names = a.names();
    REQUIRE(std::find(names.begin(), names.end(), "MI") < std::find(names.begin(), names.end(), "PIC.CNV"));
    std::string zip = a.save();
    {
        Side::Mine mine(b);
        Opened st;
        Refusal why;
        REQUIRE(open(zip, engine::game().key, st, why));
        LoadCtx c(b.rt, b.host);
        bool ok = start(c, "dane/application.def", st);
        INFO(c.why.text);
        REQUIRE(ok);
        objects::Object* mi = b.obj("MI");
        REQUIRE(mi);
        auto* d = dynamic_cast<gfx::Drawable*>(mi);
        bool listed = false;
        for (auto& it : b.rt.canvas().items()) listed = listed || (d && it.d == d && it.priority == 7);
        CHECK(listed);
    }
}

TEST_CASE("save state: a file CNVLOADER loaded is loaded again, its group and objects under their names (the parts alone: GROUP has no serializer here)") {
    Game game;
    std::ofstream(game.root / "dane" / "a" / "e" / "s" / "more.cnv")
        << "OBJECT=M1\nM1:TYPE=INTEGER\nM1:VALUE=3\nOBJECT=MT\nMT:TYPE=TIMER\nMT:ELAPSE=50\nMT:ONTICK={M1^ADD(2);@IF(\"1'1\",{OUT^ADD(1);},\"\");}\n";
    REQUIRE(platform::vfs().mount(game.root.string()));
    Side a;
    a.begin();
    a.run("BP^RUN(2)");
    a.run("CNVLOADER^LOAD(\"MORE.CNV\")");
    a.run("M1^CLONE(1)");
    for (int i = 0; i < 6; i++) a.pass();
    REQUIRE(a.obj("MORE.CNV"));
    CHECK(a.num("M1") == 5);
    Side::Mine mine(a);
    partsRoundTrip(a, "dane/application.def", "CNVLOADER");
}
