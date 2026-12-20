// the collections in a save state (objects/collections_state.cpp, structure_state.cpp, database_state.cpp,
// vector_state.cpp, queue_state.cpp, expression_state.cpp): saved in the middle of their use in one runtime, started
// from the state in another, both then go on the same and save the same bytes
#include <doctest.h>

#include "state_game.h"

#include "objects/collections.h"
#include "objects/database.h"
#include "objects/queue.h"
#include "objects/vector.h"

using namespace bloomoo;
using namespace bloomoo::engine::state;

namespace {
using namespace statetest;

struct CollGame : Game {
    CollGame()
        : Game("OBJECT=N\nN:TYPE=INTEGER\nN:VALUE=1\nOBJECT=S\nS:TYPE=STRING\nS:VALUE=abc\nOBJECT=S2\nS2:TYPE=STRING\nS2:VALUE=\n"
               "OBJECT=R\nR:TYPE=STRING\nR:VALUE=\nOBJECT=I\nI:TYPE=INTEGER\nI:VALUE=0\n"
               "OBJECT=ARR\nARR:TYPE=ARRAY\nOBJECT=MA\nMA:TYPE=MULTIARRAY\nMA:DIMENSIONS=2\n"
               "OBJECT=ST\nST:TYPE=STRUCT\nST:FIELDS=NAME<STRING>,VAL<INTEGER>\n"
               "OBJECT=DB\nDB:TYPE=DATABASE\nDB:MODEL=ST\n"
               "OBJECT=GR\nGR:TYPE=GROUP\nOBJECT=VEC\nVEC:TYPE=VECTOR\nVEC:SIZE=3\nVEC:VALUE=1,2,3\n"
               "OBJECT=Q\nQ:TYPE=FIFO\nOBJECT=L\nL:TYPE=LIFO\n"
               "OBJECT=EX\nEX:TYPE=EXPRESSION\nEX:OPERAND1=N\nEX:OPERAND2=2\nEX:OPERATOR=MUL\n"
               "OBJECT=BT\nBT:TYPE=BEHAVIOUR\nBT:CODE={@STRING(\"TMP\",\"zz\");S2^SET(TMP);}\n",
               "bloomoo_test_state_g1a", "OBJECT=GG\nGG:TYPE=GROUP\n") {
        file("rows.dta", "ala|1\r\nbob|2\r\ncid|3\r\ndan|4\r\n");
        REQUIRE(platform::vfs().mount(root.string()));
    }
};

template <class T>
T* obj(Side& s, const char* name) {
    return dynamic_cast<T*>(s.rt.currentScene()->getObject(name));
}

// both sides run the same script and must show the same in every variable the scripts write
void both(Side& a, Side& b, const std::string& code) {
    a.run(code);
    b.run(code);
    for (const char* n : {"N", "S", "S2", "R", "I"}) {
        INFO(code << " -> " << n);
        CHECK(a.var(n)->value().toStr() == b.var(n)->value().toStr());
    }
}

// b started from a's state: the same state again, and after the same scripts still the same
void checkGoesOn(Side& a, const std::vector<std::string>& then) {
    std::string zip = a.saved();
    Side b;
    b.load(zip);
    checkSameState(zip, b.saved());
    for (auto& code : then) both(a, b, code);
    a.pass(17), b.pass(17);
    checkSameState(a.saved(), b.saved());
}
}

TEST_CASE("save state g1a: an array a script changed, a multiarray grown past its first sizes, a vector") {
    CollGame game;
    Side a;
    a.enter();
    a.run("ARR^ADD(1,\"two\",3.5,TRUE)");
    a.run("ARR^NEXT()");
    a.run("ARR^NEXT()");
    a.run("ARR^CHANGEAT(0,\"zero\")");
    a.run("MA^SET(1,2,\"x\")");
    a.run("MA^SET(40,3,7)");
    a.run("VEC^SET(0,9.5)");
    a.run("VEC^NORMALIZE()");
    REQUIRE(obj<objects::Array>(a, "ARR")->items.size() == 4);
    CHECK(obj<objects::Array>(a, "ARR")->marker == 1);
    CHECK(obj<objects::MultiArray>(a, "MA")->sizes[0] > 16);
    std::string zip = a.saved();
    Side b;
    b.load(zip);
    auto* arr = obj<objects::Array>(b, "ARR");
    REQUIRE(arr->items.size() == 4);
    CHECK(arr->items[0].s == "zero");
    CHECK(arr->items[2].type == script::VType::Dbl);
    CHECK(arr->marker == 1);
    CHECK(obj<objects::MultiArray>(b, "MA")->sizes == obj<objects::MultiArray>(a, "MA")->sizes);
    CHECK(obj<objects::MultiArray>(b, "MA")->totalCells == obj<objects::MultiArray>(a, "MA")->totalCells);
    auto &va = obj<objects::Vector>(a, "VEC")->v, &vb = obj<objects::Vector>(b, "VEC")->v;
    REQUIRE(va.size() == vb.size());
    CHECK(std::memcmp(va.data(), vb.data(), va.size() * 8) == 0);
    checkGoesOn(a, {"R^SET(ARR^NEXT())", "I^SET(MA^GET(40,3))", "R^SET(MA^GET(1,2))", "ARR^REMOVEAT(1)", "I^SET(ARR^GETSIZE())", "R^SET(VEC^GET(1))"});
}

TEST_CASE("save state g1a: a database cursor in the middle of a walk, its structure mapped onto the row") {
    CollGame game;
    Side a;
    a.enter();
    a.run("DB^LOAD(\"rows.dta\")");
    auto* db = obj<objects::Database>(a, "DB");
    REQUIRE(db->rows.size() == 4);
    a.run("DB^NEXT()");
    a.run("DB_CURSOR^SETFIELD(\"VAL\",20)");
    a.run("ST^SET(\"DB_CURSOR\")");
    // a value read from the cursor's field is the row's text, with no link to the row's variable
    a.run("S^SET(DB_CURSOR|NAME)");
    CHECK(a.var("S")->value().s == "bob");
    CHECK(a.var("S")->value().var == nullptr);
    SUBCASE("mid walk") {}
    SUBCASE("FIND maps another row and leaves the cursor's number") {
        a.run("I^SET(DB^FIND(\"NAME\",\"dan\",0))");
        CHECK(a.var("I")->value().i == 3);
        CHECK(db->cursor == 1);
    }
    SUBCASE("the mapped row removed: the cursor structure keeps its variables") {
        a.run("DB^REMOVEAT(1)");
        CHECK(db->rows.size() == 3);
    }
    SUBCASE("REMOVEALL: no row, the structure still mapped") {
        a.run("DB^REMOVEALL()");
    }
    std::string zip = a.saved();
    Side b;
    b.load(zip);
    auto* db2 = obj<objects::Database>(b, "DB");
    auto* cur = obj<objects::Structure>(b, "DB_CURSOR");
    REQUIRE(db2->rows.size() == db->rows.size());
    REQUIRE(db2->cursorStruct == cur);
    CHECK(db2->model == obj<objects::Structure>(b, "ST"));
    CHECK(db2->cursor == db->cursor);
    CHECK(cur->mapped);
    CHECK(cur->dangling == db->cursorStruct->dangling);
    // shared, not copied: the cursor's variables are the row's where a's are
    REQUIRE(cur->fields.size() == 2);
    for (size_t row = 0; row < db->rows.size(); row++) {
        CHECK((cur->fields[0].var == db2->rows[row]->fields[0].var) == (db->cursorStruct->fields[0].var == db->rows[row]->fields[0].var));
        if (db->rows[row]->fields[0].var.get() == a.var("S")->value().var) CHECK(b.var("S")->value().var == db2->rows[row]->fields[0].var.get());
    }
    if (a.var("S")->value().var == db->cursorStruct->fields[0].var.get()) CHECK(b.var("S")->value().var == cur->fields[0].var.get());
    CHECK(obj<objects::Structure>(b, "ST")->toString() == "bob|20");
    checkSameState(zip, b.saved());
    if (!db->rows.empty()) {
        for (const char* code : {"DB_CURSOR^SETFIELD(\"NAME\",\"new\")", "DB^SELECT(0)", "R^SET(DB_CURSOR|NAME)", "DB^NEXT()", "R^SET(DB_CURSOR|NAME)", "I^SET(DB_CURSOR|VAL)",
                                 "DB^NEXT()", "DB^NEXT()", "R^SET(DB_CURSOR|NAME)", "I^SET(DB^GETCURSORPOS())", "DB^SAVE(\"out.dta\")"})
            both(a, b, code);
    }
    a.pass(17), b.pass(17);
    checkSameState(a.saved(), b.saved());
}

TEST_CASE("save state g1a: a group's cursor mid iteration; queues with pending items; an expression") {
    CollGame game;
    Side a;
    a.enter();
    a.run("GR^ADD(\"N\",\"S\",\"ARR\",\"G\")");
    a.run("GR^NEXT()");
    a.run("GR^NEXT()");
    a.run("Q^PUSH(1,\"a\",2.5)");
    a.run("L^PUSH(1,\"a\",2.5)");
    a.run("R^SET(Q^POP())");
    auto* gr = obj<objects::Group>(a, "GR");
    REQUIRE(gr->members.size() == 4);
    CHECK(obj<objects::Queue>(a, "Q")->items.size() == 2);
    std::string zip = a.saved();
    Side b;
    b.load(zip);
    auto* gr2 = obj<objects::Group>(b, "GR");
    REQUIRE(gr2->members.size() == 4);
    CHECK(gr2->marker == gr->marker);
    CHECK(gr2->members[1].obj == b.var("S"));
    CHECK(gr2->members[1].where == b.rt.currentScene());
    // the application's variable, found from the scene: the member's container is the scene the ADD ran in
    CHECK(gr2->live(gr2->members[3]) == b.rt.app()->getObject("G"));
    CHECK(obj<objects::Queue>(b, "L")->lifoPop);
    checkSameState(zip, b.saved());
    for (const char* code : {"R^SET(GR^GETNAMEATMARKER())", "GR^NEXT()", "R^SET(GR^GETNAMEATMARKER())", "GR^REMOVE(\"S\")", "I^SET(GR^GETSIZE())", "R^SET(Q^POP())", "R^SET(L^POP())",
                             "R^SET(Q^POP())", "R^SET(Q^POP())", "Q^PUSH(\"late\")", "I^SET(EX^GET())", "N^SET(21)", "I^SET(EX^GET())"})
        both(a, b, code);
    a.pass(17), b.pass(17);
    checkSameState(a.saved(), b.saved());
}

TEST_CASE("save state g1a: the application's group keeps the members of a scene that was left as names") {
    CollGame game;
    Side a;
    a.enter();
    a.run("GG^ADD(\"N\",\"S\",\"G\")");
    a.run("GG^NEXT()");
    a.run("GG^NEXT()");
    a.rt.currentEpisode()->gotoScene("OTHER");
    a.pass(17);
    a.pass(17);
    REQUIRE(a.rt.currentScene()->name() == "OTHER");
    auto* gg = dynamic_cast<objects::Group*>(a.rt.app()->getObject("GG"));
    REQUIRE(gg->members.size() == 3);
    CHECK(gg->live(gg->members[1]) == nullptr);
    std::string zip = a.saved();
    Side b;
    b.load(zip);
    auto* gg2 = dynamic_cast<objects::Group*>(b.rt.app()->getObject("GG"));
    REQUIRE(gg2->members.size() == 3);
    CHECK(gg2->marker == 1);
    CHECK(gg2->members[1].name == "S");
    CHECK(gg2->members[1].where == b.rt.currentEpisode()->getObject("SC"));
    CHECK(gg2->live(gg2->members[1]) == nullptr);
    CHECK(gg2->live(gg2->members[2]) == b.rt.app()->getObject("G"));
    checkSameState(zip, b.saved());
}

TEST_CASE("save state g1a: a set from a deleted @ temporary keeps no variable; an array's element that is a structure's field keeps it") {
    CollGame game;
    Side a;
    a.enter();
    a.run("BT^RUN()");
    CHECK(a.var("S2")->value().s == "zz");
    // the temporary is gone and the value has no link to it
    CHECK(a.var("S2")->value().var == nullptr);
    a.run("ST^SET(\"own\",7)");
    // ADDTOARRAY puts the object itself in: the element is the field
    a.run("ST|NAME^ADDTOARRAY(\"ARR\")");
    auto* arr = obj<objects::Array>(a, "ARR");
    REQUIRE(arr->items.size() == 1);
    REQUIRE(arr->items[0].var == obj<objects::Structure>(a, "ST")->fields[0].var.get());
    std::string zip = a.saved();
    Side b;
    b.load(zip);
    CHECK(b.var("S2")->value().s == "zz");
    CHECK(b.var("S2")->value().var == nullptr);
    auto* st = obj<objects::Structure>(b, "ST");
    auto* arr2 = obj<objects::Array>(b, "ARR");
    REQUIRE(arr2->items.size() == 1);
    CHECK(arr2->items[0].var == st->fields[0].var.get());
    CHECK(st->toString() == "own|7");
    checkSameState(zip, b.saved());
}
