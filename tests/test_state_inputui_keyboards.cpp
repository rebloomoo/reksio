// save states: the keyboard models of "riwc", "ric" / "riu" and "risp" as GAME blocks of their games (g4 input ui;
// engine/keyboard_state_<game>.cpp). a block saved from one input and loaded into another, whose own save is then
// the same bytes. built only where all four games are (the file names their keys)
#include <doctest.h>

#include "engine/game_riwc.h"
#include "engine/keyboard_state.h"
#include "engine/runtime.h"

using namespace bloomoo;
using namespace bloomoo::engine::state;

namespace {
struct Side {
    engine::ManualClock clk;
    engine::Runtime rt{&clk};
    HostLoop host;
    engine::Input& in() { return rt.input(); }
};

const GameIo* gameBlock(const char* name, const char* game) {
    for (auto& g : Registry::get().games())
        if (g.name == name && g.game == game) return &g;
    return nullptr;
}

void blockRoundTrip(const GameIo* io, Side& a, Side& b) {
    REQUIRE(io);
    SaveCtx sa(a.rt, a.host);
    Writer wa;
    io->save(sa, wa);
    LoadCtx lb(b.rt, b.host);
    Reader r(wa.b);
    io->load(lb, r);
    CHECK(r.done());
    SaveCtx sb(b.rt, b.host);
    Writer wb;
    io->save(sb, wb);
    CHECK(wa.b == wb.b);
}
}

TEST_CASE("save state g4: ric's and riu's CKeyboard tables") {
    for (const char* game : {"ric", "riu"}) {
        Side a, b;
        uint32_t* pressedAt;
        uint8_t* repeating;
        engine::keyboardTablesRic(a.in(), pressedAt, repeating);
        pressedAt[0x1e] = 4321, repeating[0x1e] = 1, pressedAt[0xff] = 7;
        blockRoundTrip(gameBlock("keyboard_ric_riu", game), a, b);
        engine::keyboardTablesRic(b.in(), pressedAt, repeating);
        CHECK(pressedAt[0x1e] == 4321);
        CHECK(repeating[0x1e] == 1);
        CHECK(pressedAt[0xff] == 7);
    }
}

TEST_CASE("save state g4: risp's keyboard tables") {
    Side a, b;
    uint32_t* pressedAt;
    uint8_t* repeating;
    engine::keyboardTablesRisp(a.in(), pressedAt, repeating);
    pressedAt[0x39] = 99, repeating[0x39] = 1;
    blockRoundTrip(gameBlock("keyboard_risp", "risp"), a, b);
    engine::keyboardTablesRisp(b.in(), pressedAt, repeating);
    CHECK(pressedAt[0x39] == 99);
    CHECK(repeating[0x39] == 1);
}

TEST_CASE("save state g4: riwc's CKeyboard") {
    Side a, b;
    auto model = std::make_shared<engine::KeyboardRiwc>();
    model->state[0x1e] = 0x80, model->pressedAt[0x1e] = 555, model->repeating[0x102] = 3;
    model->autoRepeat = false, model->language = 2;
    model->downs = {0x1e}, model->chars = {0x1e, 0x20};
    a.in().keyboardModel = model;
    blockRoundTrip(gameBlock("keyboard_riwc", "riwc"), a, b);
    auto* kb = static_cast<engine::KeyboardRiwc*>(b.in().keyboardModel.get());
    REQUIRE(kb);
    CHECK(kb->state[0x1e] == 0x80);
    CHECK(kb->pressedAt[0x1e] == 555);
    CHECK(kb->repeating[0x102] == 3);
    CHECK_FALSE(kb->autoRepeat);
    CHECK(kb->language == 2);
    CHECK(kb->downs == std::vector<int>{0x1e});
    CHECK(kb->chars == std::vector<int>{0x1e, 0x20});
}
