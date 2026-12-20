// RiU's Matrix.dll (RiU-piklib71) port: the grid (src/matrix/field.cpp), the runner, the module and the MATRIX glue
// (objects/matrix_riu.cpp). the grids are hand traced from the listings
#include <doctest.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/scene.h"
#include "matrix/matrix.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace bloomoo::objects {
void registerMatrixDll(engine::Engine& eng);
void loadModulesMatrixDll(engine::SceneBase& s);
const matrix::CMC_Matrix* matrixOf(const Object* o);
}  // namespace bloomoo::objects
namespace bloomoo::engine {
void applyRiuPlug(GameProfile& g);
}

namespace {

struct Fired {
    std::string signal;
    std::vector<std::string> args;
};

struct FakeHost final : matrix::Host {
    std::vector<Fired> fired;
    std::vector<std::string> faults;
    std::map<std::string, std::string> props;
    std::map<std::string, std::string> ini;
    void fault(const char* where) override { faults.push_back(where); }
    std::string getPropertyValue(matrix::Element*, const std::string& n) override { return props[n]; }
    matrix::Point getPropertyPointValue(matrix::Element*, const std::string& n) override {
        int x = 0, y = 0;
        std::sscanf(props[n].c_str(), "%d,%d", &x, &y);
        return {x, y};
    }
    int getPropertyIntValue(matrix::Element*, const std::string& n) override { return std::atoi(props[n].c_str()); }
    matrix::Window* getWindow(matrix::Scene*) override { return reinterpret_cast<matrix::Window*>(this); }
    int inits = 0;
    void initializeBehaviours(matrix::CMC_Matrix*, matrix::Scene*, matrix::Element*) override { inits++; }
    void runBehaviour(matrix::CMC_Matrix*, const std::string& s, const std::vector<std::string>& a) override {
        fired.push_back({s, a});
    }
    std::string configGetString(matrix::Window*, const std::string& sec, const std::string& key) override {
        return ini[sec + "/" + key];
    }
    std::vector<std::string> tokenize(const std::string& s, const std::string& d) override {
        std::vector<std::string> out;
        std::string cur;
        for (char c : s) {
            if (d.find(c) != std::string::npos) {
                if (!cur.empty()) out.push_back(cur);
                cur.clear();
            } else cur += c;
        }
        if (!cur.empty()) out.push_back(cur);
        return out;
    }
    int toNumber(const std::string& s) override { return std::atoi(s.c_str()); }
    int baseRuns = 0;
    matrix::Result runnerBaseRun(int, matrix::CMC_Matrix*, matrix::Scene*, matrix::Params&) override {
        baseRuns++;
        return std::nullopt;
    }
    int getParameterInteger(matrix::Params& p, int i) override;
    std::string getParameterString(matrix::Params& p, int i) override;
};

struct IntParams final : matrix::Params {
    std::vector<int> v;
    std::vector<std::string> s;
    int count() const override { return (int)(v.empty() ? s.size() : v.size()); }
};
int FakeHost::getParameterInteger(matrix::Params& p, int i) {
    auto& ip = static_cast<IntParams&>(p);
    if (i >= (int)ip.v.size()) {
        faults.push_back("param past the end");
        return 0;
    }
    return ip.v[(size_t)i];
}
std::string FakeHost::getParameterString(matrix::Params& p, int i) { return static_cast<IntParams&>(p).s[(size_t)i]; }

// a field from rows of codes, top row first ('.' 0, digits, 'M' 99, 'E' 5, 'W' 6, 'X' 8)
matrix::Field makeField(FakeHost& h, const std::vector<std::string>& rows, matrix::Point base = {0, 100}, int cw = 40,
                        int ch = 40) {
    matrix::Field f(h, nullptr, nullptr, {(int)rows[0].size(), (int)rows.size()}, base, cw, ch);
    for (int y = 0; y < (int)rows.size(); y++)
        for (int x = 0; x < (int)rows[y].size(); x++) {
            char c = rows[(size_t)y][(size_t)x];
            int v = c == '.' ? 0 : c == 'M' ? 99 : c == 'E' ? 5 : c == 'W' ? 6 : c == 'X' ? 8 : c - '0';
            f.set(matrix::Point{x, y}, (uint8_t)v);
        }
    return f;
}

int markAt(const matrix::Field& f, int x, int y) { return f.marks()[(size_t)(f.width() * y + x)]; }
int codeAt(const matrix::Field& f, int x, int y) { return f.codes()[(size_t)(f.width() * y + x)]; }

}  // namespace

TEST_CASE("matrix field ctor: the cells column by column, codes zeroed, gate (0,0,0,0)") {
    FakeHost h;
    matrix::Field f(h, nullptr, nullptr, {20, 11}, {0, 100}, 40, 40);
    CHECK(f.cellsNo() == 220);
    CHECK(f.fieldPosX(0) == 0);
    CHECK(f.fieldPosY(0) == 100);
    CHECK(f.fieldPosX(f.offset(3, 2)) == 120);
    CHECK(f.fieldPosY(f.offset(3, 2)) == 180);
    CHECK(f.fieldPosX(3, 2) == 120);
    CHECK(f.fieldPosY(19, 10) == 500);
    CHECK(f.cellsNo(0) == 220);
    // the gate rect starts empty but inclusive: cell (0, 0) is in it
    CHECK(f.isInGate(0));
    CHECK_FALSE(f.canHeroGoTo(0));
    CHECK(f.canHeroGoTo(1));
    CHECK(h.faults.empty());
}

TEST_CASE("matrix TICK and NEXT: fall, roll right with the left mark blocking, ONNEXT then ONLATEST") {
    FakeHost h;
    auto f = makeField(h, {".2...", ".2.2.", "...2.", "WWWWW"});
    f.tick();
    CHECK(f.scanX() == 0);
    CHECK(f.scanY() == 2);
    // (1,1) falls; its stack (1,0) is passed over; (3,1) on the stone (3,2) rolls right (left is blocked by the
    // mark two columns left)
    CHECK(markAt(f, 1, 1) == 1);
    CHECK(markAt(f, 1, 0) == 0);
    CHECK(markAt(f, 3, 1) == 3);
    CHECK(f.cells()[(size_t)f.offset(3, 1)].state == 3);
    CHECK(f.cells()[(size_t)f.offset(3, 2)].state == 0);

    CHECK(f.next() == 1);
    REQUIRE(h.fired.size() == 1);
    CHECK(h.fired[0].signal == "ONNEXT");
    CHECK(h.fired[0].args == std::vector<std::string>{"1", "1", "1"});
    CHECK(codeAt(f, 1, 2) == 2);
    CHECK(codeAt(f, 1, 1) == 0);
    CHECK(f.cells()[(size_t)f.offset(1, 2)].state == 1);
    CHECK(f.scanX() == 2);
    CHECK(f.scanY() == 1);

    CHECK(f.next() == 0);
    REQUIRE(h.fired.size() == 2);
    CHECK(h.fired[1].signal == "ONLATEST");
    CHECK(h.fired[1].args == std::vector<std::string>{"3", "1", "3"});
    CHECK(codeAt(f, 4, 2) == 2);
    CHECK(f.cells()[(size_t)f.offset(4, 2)].state == 3);
    CHECK(f.scanX() == 5);
    CHECK(f.scanY() == -1);

    CHECK(f.next() == 0);
    CHECK(h.fired.size() == 2);
}

TEST_CASE("matrix NEXT: 2 when the mole is two rows under a falling stone, the enemy mark only with state 1") {
    FakeHost h;
    auto f = makeField(h, {"2.", "..", "M.", "WW"});
    f.tick();
    CHECK(markAt(f, 0, 0) == 1);
    CHECK(f.next() == 2);
    CHECK(h.fired.back().signal == "ONLATEST");

    FakeHost h2;
    auto g = makeField(h2, {"..", "2.", "E.", "WW"});
    g.tick();
    CHECK(markAt(g, 0, 1) == 4);
    // state 0: the mark is passed over, nothing fires
    CHECK(g.next() == 0);
    CHECK(h2.fired.empty());
    g.tick();
    g.cells()[(size_t)g.offset(0, 1)].state = 1;
    CHECK(g.next() == 0);
    REQUIRE(h2.fired.size() == 1);
    CHECK(h2.fired[0].args == std::vector<std::string>{"0", "1", "4"});
    CHECK(g.cells()[(size_t)g.offset(0, 1)].state == 0);
}

TEST_CASE("matrix TICK: column 0's left is the previous row's last cell (the flat grid)") {
    FakeHost h;
    // (0,1) on a stone: left of it is (2,0) (empty), below-left (2,1) empty: it rolls left to offset w*2 - 1
    auto f = makeField(h, {"...", "2..", "2..", "WWW"});
    f.tick();
    CHECK(markAt(f, 0, 1) == 2);
    CHECK(f.next() == 0);
    CHECK(codeAt(f, 2, 1) == 2);
    CHECK(codeAt(f, 0, 1) == 0);
    // a stone with a stone on it stays
    FakeHost h2;
    auto g = makeField(h2, {".2.", ".2.", ".2.", "WWW"});
    g.tick();
    CHECK(markAt(g, 1, 1) == 0);
    // the top stone (row 0, nothing on it) rolls left: (0,0) and (0,1) are empty
    CHECK(markAt(g, 1, 0) == 2);
}

TEST_CASE("matrix MOVE: an explosion target keeps its code, the source is cleared either way") {
    FakeHost h;
    auto f = makeField(h, {"2X", ".."});
    f.move(0, 1, 1);
    CHECK(codeAt(f, 1, 0) == 8);
    CHECK(codeAt(f, 0, 0) == 0);
    f.set(0, 2);
    f.move(matrix::Point{0, 0}, matrix::Point{0, 1}, 3);
    CHECK(codeAt(f, 0, 1) == 2);
    CHECK(f.cells()[(size_t)f.offset(0, 1)].state == 3);
    // a non-stone moved takes no state
    f.set(0, 1);
    f.move(0, 3, 2);
    CHECK(codeAt(f, 1, 1) == 1);
    CHECK(f.cells()[3].state == 0);
}

TEST_CASE("matrix gate, hero, enemy rules and the direction tables") {
    FakeHost h;
    auto f = makeField(h, {"....", ".2..", "..M.", "...."});
    f.setGate(1, 1, 2, 2);
    CHECK_FALSE(f.isGateEmpty());
    f.set(f.offset(1, 1), 0);
    CHECK(f.isGateEmpty());
    CHECK(f.isInGate(2, 2));
    CHECK_FALSE(f.isInGate(3, 2));
    CHECK(f.isInGate(f.offset(1, 2)));
    CHECK_FALSE(f.canHeroGoTo(f.offset(1, 1)));
    CHECK(f.canHeroGoTo(0, 0));
    f.set(0, 6);
    CHECK_FALSE(f.canHeroGoTo(0));
    CHECK(f.turnA(0) == 3);
    CHECK(f.turnA(1) == 0);
    CHECK(f.turnA(2) == 1);
    CHECK(f.turnA(3) == 2);
    CHECK(f.turnB(0) == 1);
    CHECK(f.turnB(1) == 2);
    CHECK(f.turnB(2) == 3);
    CHECK(f.turnB(3) == 0);
    CHECK(f.reverse(0) == 2);
    CHECK(f.reverse(1) == 3);
    CHECK(f.reverse(2) == 0);
    CHECK(f.reverse(3) == 1);
    CHECK(f.reverse(7) == 0);
    CHECK(f.calcEnemyMoveDest(5, 0) == 4);
    CHECK(f.calcEnemyMoveDest(5, 1) == 1);
    CHECK(f.calcEnemyMoveDest(5, 2) == 6);
    CHECK(f.calcEnemyMoveDest(5, 3) == 9);
    CHECK(f.calcEnemyMoveDest(5, 9) == 5);
    // an enemy at (3,0) going left (0): turnA(0) = 3 (down to (3,1)) is free and outside the gate
    CHECK(f.calcEnemyMoveDir(3, 0) == 3);
    // walled in: 4
    FakeHost h2;
    auto g = makeField(h2, {"WWW", "WEW", "WWW"});
    g.setGate(9, 9, 9, 9);
    CHECK(g.calcEnemyMoveDir(4, 0) == 4);
    g.set(g.offset(1, 0), 99);
    CHECK(g.calcEnemyMoveDir(4, 0) == 1);
}

TEST_CASE("matrix GETCELLSNO compares signed chars, GET is the byte") {
    FakeHost h;
    auto f = makeField(h, {"22.", "..."});
    CHECK(f.cellsNo((int8_t)(258 & 0xff)) == 2);
    f.set(5, (uint8_t)200);
    CHECK(f.cellsNo((int8_t)200) == 1);
    CHECK(f.get(5) == 200);
    CHECK(f.get(2, 1) == 200);
}

TEST_CASE("matrix reads past the block read 0 (the owner's rule), writes past it are faults") {
    FakeHost h;
    auto f = makeField(h, {"2", "."});
    // NEXT of a fall in row h-2 reads row h: past the block, 0
    f.tick();
    CHECK(f.next() == 0);
    CHECK(h.faults.empty());
    f.set(99, 1);
    CHECK(h.faults.size() == 1);
}

TEST_CASE("matrix LOAD: the config's rowN lines, tokens on \", \", no count test") {
    FakeHost h;
    h.ini["LEV/row1"] = "1, 2,3";
    h.ini["LEV/row2"] = "9 9";
    matrix::Field f(h, reinterpret_cast<matrix::Window*>(&h), nullptr, {3, 2}, {0, 0}, 1, 1);
    f.load("LEV");
    CHECK(f.codes() == std::vector<uint8_t>{1, 2, 3, 9, 9, 0});
    h.ini["LEV/row2"] = "1 2 3 4";
    f.load("LEV");
    CHECK(h.faults.size() == 1);
}

TEST_CASE("matrix runner: the 19 names, dispatch by count, results") {
    matrix::resetMatrixDll();
    FakeHost h;
    h.props = {{"TYPE", "MATRIX"}, {"SIZE", "4,3"}, {"BASEPOS", "10,20"}, {"CELLWIDTH", "5"}, {"CELLHEIGHT", "6"}};
    matrix::create(h, nullptr);
    auto* mod = matrix::getModuleInterface();
    REQUIRE(mod);
    CHECK(mod->getImplementedTypes() == std::vector<std::string>{"MATRIX"});
    CHECK(mod->isSupported("MATRIX"));
    CHECK_FALSE(mod->isSupported("matrix"));
    matrix::CMC_Matrix* o = mod->resolve(nullptr, nullptr);
    REQUIRE(o);
    CHECK(h.inits == 1);
    CHECK(o->getField()->fieldPosX(1, 1) == 15);
    CHECK(o->getField()->fieldPosY(1, 1) == 26);
    int before = matrix::Runner::prepares();
    matrix::Runner* r = o->getRunner();
    CHECK(o->getRunner() == r);
    CHECK(matrix::Runner::prepares() == before + 1);
    CHECK(r->methodId("GET") == 13);
    CHECK(r->methodId("SETROW") == 14);
    CHECK(r->methodId("GETCELLPOSX") == -1);
    CHECK(r->methodId("CALCENEMYMOVEDEST") == 19);
    auto run = [&](const char* n, std::vector<int> v) {
        IntParams p;
        p.v = std::move(v);
        return r->run(r->methodId(n), o, nullptr, p);
    };
    CHECK_FALSE(run("SETROW", {1, 2, 0, 2, 7}).has_value());
    CHECK(run("GET", {4})->i == 2);
    CHECK(run("GET", {3, 1})->i == 7);
    CHECK(run("GETOFFSET", {3, 1})->i == 7);
    CHECK(run("GETCELLSNO", {2})->i == 2);
    IntParams none;
    CHECK(r->run(12, o, nullptr, none)->i == 12);
    CHECK(run("GETFIELDPOSX", {5})->i == 15);
    CHECK(run("GETFIELDPOSY", {1, 1})->i == 26);
    CHECK_FALSE(run("SET", {0, 5}).has_value());
    CHECK(run("GET", {0})->i == 5);
    CHECK_FALSE(run("SET", {1, 0, 9}).has_value());
    CHECK(run("GET", {1})->i == 9);
    CHECK_FALSE(run("SETGATE", {0, 0, 1, 0}).has_value());
    CHECK(run("ISINGATE", {1})->b);
    CHECK_FALSE(run("ISINGATE", {2, 0})->b);
    CHECK(run("ISGATEEMPTY", {})->b);
    CHECK_FALSE(run("CANHEROGOTO", {1})->b);
    CHECK(run("CANHEROGOTO", {3, 0})->b);
    CHECK(run("GETWIDTH", {})->i == 4);
    CHECK(run("GETHEIGHT", {})->i == 3);
    CHECK(run("CALCENEMYMOVEDEST", {5, 3})->i == 9);
    CHECK(run("CALCENEMYMOVEDIR", {10, 0})->kind == matrix::Variable::Integer);
    CHECK_FALSE(run("MOVE", {4, 8}).has_value());
    CHECK(run("GET", {8})->i == 2);
    CHECK_FALSE(run("MOVE", {0, 2, 0, 1}).has_value());
    CHECK(run("GET", {4})->i == 2);
    CHECK_FALSE(run("TICK", {}).has_value());
    CHECK(run("NEXT", {})->kind == matrix::Variable::Integer);
    // an id outside 1..19 goes to CMC_Runner::run
    IntParams p;
    CHECK_FALSE(r->run(0x1003, o, nullptr, p).has_value());
    CHECK(h.baseRuns == 1);
    CHECK(h.faults.empty());
    // MOVE with 3 parameters reads a fourth
    run("MOVE", {1, 2, 3});
    CHECK(h.faults.size() == 1);
    // ~CMC_Matrix deletes the runner singleton (0x10004c30)
    matrix::CMC_Matrix::deletingDtor(o, 1);
    CHECK(matrix::runnerSingleton() == nullptr);
    // a TYPE that is not MATRIX makes nothing
    h.props["TYPE"] = "OTHER";
    CHECK(mod->resolve(nullptr, nullptr) == nullptr);
    matrix::resetMatrixDll();
}

TEST_CASE("matrix module: the dll entry once, create keeps the first CMatrix, the copy shares the type list") {
    matrix::resetMatrixDll();
    CHECK(matrix::loadMatrixDll());
    CHECK_FALSE(matrix::loadMatrixDll());
    CHECK(matrix::matrixDllLoaded());
    FakeHost h;
    matrix::create(h, reinterpret_cast<matrix::Scene*>(&h));
    auto* first = matrix::getModuleInterface();
    matrix::create(h, nullptr);
    CHECK(matrix::getModuleInterface() == first);
    CHECK(first->scene() == reinterpret_cast<matrix::Scene*>(&h));
    matrix::CMatrix copy(*first);
    CHECK(&copy.getImplementedTypes() == &first->getImplementedTypes());
    matrix::release();
    CHECK(matrix::getModuleInterface() == nullptr);
    matrix::resetMatrixDll();
}

TEST_CASE("matrix coverage table: 245 rows, every own function's address in src/matrix") {
    size_t n = 0;
    const matrix::CoverageRow* rows = matrix::coverageRows(n);
    REQUIRE(n == 245);
    std::map<std::string, int> kinds;
    int reached = 0;
    std::set<uint32_t> seen;
    for (size_t i = 0; i < n; i++) {
        kinds[rows[i].kind]++;
        if (rows[i].status == matrix::CoverageRow::Reached) reached++;
        seen.insert(rows[i].addr);
        if (rows[i].status == matrix::CoverageRow::Unreachable)
            CHECK(std::strstr(rows[i].proof, "unreachable in RiU") != nullptr);
        CHECK(rows[i].port[0] != '?');
    }
    CHECK(kinds["matrix"] == 77);
    CHECK(kinds["hdr"] == 134);
    CHECK(kinds["vdtor"] == 23);
    CHECK(kinds["crt"] == 11);
    CHECK(seen.size() == 245);
    // the census's 74 reached, with 0x10005ed0 reached and 0x10001160 / 0x10001170 unreachable
    CHECK(reached == 73);
    std::string src;
    for (const char* f : {"field.cpp", "field.h", "matrix.cpp", "matrix.h", "object.cpp", "runner.cpp"}) {
        std::ifstream in(std::string(BLOOMOO_SOURCE_DIR) + "/src/matrix/" + f);
        std::stringstream ss;
        ss << in.rdbuf();
        src += ss.str();
    }
    for (size_t i = 0; i < n; i++) {
        bool own = std::strcmp(rows[i].kind, "matrix") == 0 || std::strncmp(rows[i].name, "CMatrix::", 9) == 0;
        if (!own) continue;
        char a[16];
        std::snprintf(a, sizeof a, "0x%08x", rows[i].addr);
        CHECK_MESSAGE(src.find(a) != std::string::npos, a);
    }
}

TEST_CASE("matrix glue: MAT in a scene with DLLS=MATRIX.DLL, ONNEXT / ONLATEST with $1 $2 $3, type 0x2712") {
    matrix::resetMatrixDll();
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::registerMatrixDll(eng);
    engine::SceneBase s(eng, "S", objects::TScene, nullptr);
    s.dlls = "MATRIX.DLL";
    s.modulesLoaded = true;
    objects::loadModulesMatrixDll(s);
    REQUIRE(matrix::getModuleInterface());
    auto f = std::make_shared<script::CnvFile>(script::parseCnvLines({
        "OBJECT=X", "X:TYPE=INTEGER", "OBJECT=Y", "Y:TYPE=INTEGER", "OBJECT=C", "C:TYPE=INTEGER",
        "OBJECT=N", "N:TYPE=INTEGER",
        "OBJECT=BMONNEXT", "BMONNEXT:TYPE=BEHAVIOUR", "BMONNEXT:CODE={X^SET( $1 );Y^SET( $2 );C^SET( $3 );N^INC();}",
        "OBJECT=BMONLATEST", "BMONLATEST:TYPE=BEHAVIOUR", "BMONLATEST:CODE={X^SET( $1 );Y^SET( $2 );C^SET( $3 );N^ADD(10);}",
        "OBJECT=MAT", "MAT:TYPE=MATRIX", "MAT:SIZE=5,4", "MAT:BASEPOS=0,100", "MAT:CELLWIDTH=40", "MAT:CELLHEIGHT=40",
        "MAT:ONNEXT=BMONNEXT", "MAT:ONLATEST=BMONLATEST",
    }));
    eng.initObjects(eng.createObjects(&s, f));
    objects::Object* mat = s.getObject("MAT");
    REQUIRE(mat);
    CHECK(mat->type() == 0x2712);
    REQUIRE(objects::matrixOf(mat));
    script::Ctx ctx;
    ctx.cont = &s;
    auto run = [&](const std::string& t) { return script::runText(t, ctx); };
    run("MAT^SETROW(0,0,2,0,0,0)");
    run("MAT^SETROW(1,0,2,0,2,0)");
    run("MAT^SETROW(2,0,0,0,2,0)");
    run("MAT^SETROW(3,6,6,6,6,6)");
    CHECK(run("MAT^GET(6)").i == 2);
    CHECK(run("MAT^GETCELLSNO(2)").i == 4);
    CHECK(run("MAT^GETFIELDPOSX(7)").i == 80);
    CHECK(run("MAT^GETFIELDPOSY(7)").i == 140);
    run("MAT^TICK()");
    CHECK(run("MAT^NEXT()").i == 1);
    CHECK(s.getObject("X")->value().toInt() == 1);
    CHECK(s.getObject("Y")->value().toInt() == 1);
    CHECK(s.getObject("C")->value().toInt() == 1);
    CHECK(s.getObject("N")->value().toInt() == 1);
    CHECK(run("MAT^NEXT()").i == 0);
    CHECK(s.getObject("X")->value().toInt() == 3);
    CHECK(s.getObject("C")->value().toInt() == 3);
    CHECK(s.getObject("N")->value().toInt() == 11);
    CHECK(run("MAT^GETOFFSET(4,2)").i == 14);
    CHECK(run("MAT^GET(14)").i == 2);
    run("MAT^SETGATE(0,0,1,0)");
    CHECK(run("MAT^ISINGATE(1)").b);
    CHECK_FALSE(run("MAT^CANHEROGOTO(0)").b);
    matrix::resetMatrixDll();
}

TEST_CASE("riu plug: applyRiuPlug sets the Matrix hooks, the other rows keep theirs") {
    engine::GameProfile g = engine::gameRikn;
    engine::applyRiuPlug(g);
    CHECK(g.registerPlugins == objects::registerMatrixDll);
    CHECK(g.loadModules == objects::loadModulesMatrixDll);
    CHECK(engine::gameRikn.registerPlugins == nullptr);
    CHECK(engine::gameRikn.loadModules == nullptr);
}
