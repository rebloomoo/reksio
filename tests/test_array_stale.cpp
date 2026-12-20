// the list block behind ARRAY and GROUP (objects/collections_block.cpp): the slots past the count keep what
// CXArray / CXVector removeAt (the old last pointer), removeAll and the grows left there, and the functions that read
// a slot without testing the index reach it, per game
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;
using script::Value;

namespace {
struct Game {
    const engine::GameProfile* was;
    explicit Game(const engine::GameProfile& g) : was(engine::swapGame(&g)) {}
    ~Game() { engine::swapGame(was); }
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
    Value call(const std::string& n, const std::string& m, script::Args a) {
        return scene.getObject(n)->call(ctx, m, a);
    }
    objects::Array& arr() { return *dynamic_cast<objects::Array*>(scene.getObject("A")); }
    // [1, 2, 3], then REMOVEAT(0): [2, 3], the old last pointer (3) left in slot 2
    void removed() {
        call("A", "ADD", {Value::ofInt(1), Value::ofInt(2), Value::ofInt(3)});
        call("A", "REMOVEAT", {Value::ofInt(0)});
    }
    int at(int i) { return arr().items[(size_t)i].i; }
};

const std::vector<std::string> kArray = {"OBJECT=A", "A:TYPE=ARRAY"};
}

TEST_CASE("ARRAY rikn / rikwa: unchecked slot reads past the size reach the old last element") {
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa}) {
        Game game(*g);
        Env e(kArray);
        e.removed();
        // mulat N 0x1003b430 (W 0x1003b880): slot [2] is element 1
        e.call("A", "MULAT", {Value::ofInt(2), Value::ofInt(10)});
        CHECK(e.arr().items.size() == 2);
        CHECK(e.at(1) == 30);
        // addat N 0x1003b510
        e.call("A", "ADDAT", {Value::ofInt(2), Value::ofInt(1)});
        CHECK(e.at(1) == 31);
        // suma N 0x1003b030 from 0 to 2: element 1 doubled twice (its own slot and slot [2])
        e.call("A", "SUMA", {Value::ofStr("A"), Value::ofInt(0), Value::ofInt(2)});
        CHECK(e.at(0) == 4);
        CHECK(e.at(1) == 124);
        // clampAt 0x1003d480: get(2) unchecked
        e.call("A", "CLAMPAT", {Value::ofInt(2), Value::ofInt(0), Value::ofInt(50)});
        CHECK(e.at(1) == 50);
        // prev N 0x1003a2a0: SETMARKERPOS(1), PREV(-1) leaves the marker at 2, the runner's clone of slot [2]
        e.call("A", "SETMARKERPOS", {Value::ofInt(1)});
        CHECK(e.call("A", "PREV", {Value::ofInt(-1)}).i == 50);
        // GET N 0x1003be00 tests both ends: "NULL"
        CHECK(e.call("A", "GET", {Value::ofInt(2)}).s == "NULL");
    }
}

TEST_CASE("ARRAY rikn: SWAP into the slot past the size (0x1003aba0, setAt 0x1002cd20 tests the capacity)") {
    Game game(engine::gameRikn);
    Env e(kArray);
    e.removed();
    // v = slot 0 (2), old = setAt(2, v) (3, the old last pointer), setAt(0, old): [3, 3] the one element twice
    e.call("A", "SWAP", {Value::ofInt(0), Value::ofInt(2)});
    REQUIRE(e.arr().items.size() == 2);
    CHECK(e.at(0) == 3);
    CHECK(e.at(1) == 3);
    // one object: a change through slot 0 shows in slot 1
    e.call("A", "MULAT", {Value::ofInt(0), Value::ofInt(2)});
    CHECK(e.at(0) == 6);
    CHECK(e.at(1) == 6);
    // element 2 sits in slot [2]: SWAP back brings it in again
    e.call("A", "SWAP", {Value::ofInt(0), Value::ofInt(2)});
    CHECK(e.at(0) == 2);
    CHECK(e.at(1) == 6);
}

TEST_CASE("ARRAY rikn: INSERTAT shifts the whole block (CXArray::insertAt 0x1002c9c0)") {
    Game game(engine::gameRikn);
    Env e(kArray);
    e.removed();
    // [2, 3 | 3 0]: insertAt(0, 9) moves slot [2] to [3]: [9, 2, 3 | 3 0]
    e.call("A", "INSERTAT", {Value::ofInt(0), Value::ofInt(9)});
    CHECK(e.arr().items.size() == 3);
    CHECK(e.arr().slotAt(4).kind == objects::Array::SlotKind::Null);
    e.call("A", "MULAT", {Value::ofInt(3), Value::ofInt(2)});
    CHECK(e.at(2) == 6);
}

TEST_CASE("ARRAY riwc: CXArray::insertAt 0x100eb020 via CMC_Array::insertAt 0x10047e50") {
    Game game(engine::gameRiwc);
    {
        Env e(kArray);
        e.removed();
        // the shift starts at slot [capacity]: the slot past the size moves up as well
        e.call("A", "INSERTAT", {Value::ofInt(0), Value::ofInt(9)});
        REQUIRE(e.arr().items.size() == 3);
        CHECK(e.at(0) == 9);
        CHECK(e.at(2) == 3);
        // mulat 0x100493c0 of slot [3]: the old last pointer moved there
        e.call("A", "MULAT", {Value::ofInt(3), Value::ofInt(2)});
        CHECK(e.at(2) == 6);
    }
    {
        // past the size: slot 3 stored, the count grows by one, slot [1] (never written: 0) counted
        Env e(kArray);
        e.call("A", "ADD", {Value::ofInt(1)});
        e.call("A", "INSERTAT", {Value::ofInt(3), Value::ofInt(5)});
        CHECK(e.call("A", "GETSIZE", {}).i == 2);
        // removeAt 0x10047e80 of slot [3]: get(3) is the stored element, CXArray::removeAt does nothing past the
        // count, the element is deleted
        e.call("A", "REMOVEAT", {Value::ofInt(3)});
        CHECK(e.call("A", "GETSIZE", {}).i == 2);
    }
}

TEST_CASE("ARRAY riwc / ric: CHANGEAT and REMOVEAT past the size") {
    for (const engine::GameProfile* g : {&engine::gameRiwc, &engine::gameRic}) {
        Game game(*g);
        Env e(kArray);
        e.removed();
        // riwc changeAt 0x10047eb0 tests i < size: nothing; ric 0x10041f10 reads slot [2] (the live element 1) and
        // deletes it, the clone not stored (CXVector::setAt 0x100e3230 tests the count): the size stays 2
        e.call("A", "CHANGEAT", {Value::ofInt(2), Value::ofInt(7)});
        CHECK(e.arr().items.size() == 2);
        CHECK(e.at(1) == 3);
        const auto r = e.arr().slotAt(1);
        CHECK((r.kind == objects::Array::SlotKind::Freed) == (g == &engine::gameRic));
    }
    {
        // riwc removeAt 0x1004b040 / 0x10047e80: slot [2] read and deleted, element 1's slot dangles
        Game game(engine::gameRiwc);
        Env e(kArray);
        e.removed();
        e.call("A", "REMOVEAT", {Value::ofInt(2)});
        CHECK(e.arr().items.size() == 2);
        CHECK(e.arr().slotAt(1).kind == objects::Array::SlotKind::Freed);
    }
}

TEST_CASE("ARRAY ric: CXVector::insertAt 0x100e3080 past the size counts the slot [size]") {
    Game game(engine::gameRic);
    Env e(kArray);
    e.removed();
    // [2, 3 | 3 ...]: insertAt(5, 9): no shift, slot 5 the clone, count 3: slot [2] (element 1 again) counted
    e.call("A", "INSERTAT", {Value::ofInt(5), Value::ofInt(9)});
    REQUIRE(e.call("A", "GETSIZE", {}).i == 3);
    CHECK(e.at(2) == 3);
    e.call("A", "MULAT", {Value::ofInt(2), Value::ofInt(2)});
    CHECK(e.at(1) == 6);
    CHECK(e.at(2) == 6);
    // ric's GET 0x100455e0 tests i < size: slot 5 is not reached
    CHECK(e.call("A", "GET", {Value::ofInt(5)}).s == "NULL");
}

TEST_CASE("ARRAY riu: GET 0x10039080 reads the slot unchecked (CMC_Array::get 0x10037200)") {
    Game game(engine::gameRiu);
    Env e(kArray);
    e.removed();
    // CXVector::removeAt 0x100a6410 left 3 in slot [2]
    CHECK(e.call("A", "GET", {Value::ofInt(2)}).i == 3);
    // insertAt 0x10037420 -> CXVector::insertAt 0x100a6350 past the size: slot 5 holds 9, slot [2] counted
    e.call("A", "INSERTAT", {Value::ofInt(5), Value::ofInt(9)});
    CHECK(e.call("A", "GETSIZE", {}).i == 3);
    CHECK(e.call("A", "GET", {Value::ofInt(2)}).i == 3);
    CHECK(e.call("A", "GET", {Value::ofInt(5)}).i == 9);
    // removeAll 0x100374c0 / CXVector::removeAll 0x100a6440 clears the counted slots: GET(0) null, no fault
    e.call("A", "REMOVEALL", {});
    CHECK(e.call("A", "GET", {Value::ofInt(0)}).isNull());
    // slot 5 kept the 9 (past the old count)
    CHECK(e.call("A", "GET", {Value::ofInt(5)}).i == 9);
}

TEST_CASE("ARRAY risp: CXVector::insertAt 0x10064240 past the count, get 0x10029830 null past it") {
    Game game(engine::gameRisp);
    Env e(kArray);
    e.removed();
    e.call("A", "INSERTAT", {Value::ofInt(5), Value::ofInt(9)});
    REQUIRE(e.call("A", "GETSIZE", {}).i == 3);
    CHECK(e.call("A", "GET", {Value::ofInt(2)}).i == 3);
    CHECK(e.call("A", "GET", {Value::ofInt(5)}).isNull());
    // -1 is count - 1 (getRealPosition 0x10063b90)
    e.call("A", "INSERTAT", {Value::ofInt(-1), Value::ofInt(4)});
    REQUIRE(e.call("A", "GETSIZE", {}).i == 4);
    CHECK(e.call("A", "GET", {Value::ofInt(2)}).i == 4);
}

TEST_CASE("GROUP PREV reads the slot CXVector::remove left (rikn 0x10060ae0, riu 0x10051160)") {
    const std::vector<std::string> lines = {"OBJECT=G", "G:TYPE=GROUP", "OBJECT=I1", "I1:TYPE=INTEGER",
                                            "OBJECT=I2", "I2:TYPE=INTEGER", "OBJECT=I3", "I3:TYPE=INTEGER"};
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRiu}) {
        Game game(*g);
        {
            Env e(lines);
            e.call("G", "ADD", {Value::ofStr("I1"), Value::ofStr("I2"), Value::ofStr("I3")});
            for (int k = 0; k < 3; k++) e.call("G", "NEXT", {});
            CHECK(e.call("G", "GETMARKERPOS", {}).i == 2);
            // [I3 | I3 I3]: the marker 2, PREV steps to 1, past the size: the old last member
            e.call("G", "REMOVE", {Value::ofStr("I1")});
            e.call("G", "REMOVE", {Value::ofStr("I2")});
            CHECK(e.call("G", "PREV", {}).s == "I3");
        }
        {
            Env e(lines);
            e.call("G", "ADD", {Value::ofStr("I1"), Value::ofStr("I2"), Value::ofStr("I3")});
            for (int k = 0; k < 3; k++) e.call("G", "NEXT", {});
            // rikn CXVector::removeAll 0x1002d370 keeps the pointers, riu 0x100a6440 clears them
            e.call("G", "REMOVEALL", {});
            e.call("G", "ADD", {Value::ofStr("I1")});
            CHECK(e.call("G", "PREV", {}).s == (g == &engine::gameRikn ? "I2" : ""));
        }
    }
}
