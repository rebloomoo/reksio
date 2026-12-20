// the block ric's / riu's and risp's keyboard models share (keyboard_state.h): two tables of 0x100 entries
#include "engine/keyboard_state.h"

#include "engine/runtime.h"

namespace bloomoo::engine::state {

GameIo keyboardTablesIo(const char* name, const char* game, KeyboardTables tables) {
    GameIo g;
    g.name = name;
    g.game = game;
    g.version = 1;
    g.save = [tables](SaveCtx& c, Writer& w) {
        uint32_t* pressedAt;
        uint8_t* repeating;
        tables(c.rt.input(), pressedAt, repeating);
        for (int k = 0; k < 0x100; k++) w.u32(pressedAt[k]);
        w.raw(repeating, 0x100);
    };
    g.load = [tables](LoadCtx& c, Reader& r) {
        uint32_t* pressedAt;
        uint8_t* repeating;
        tables(c.rt.input(), pressedAt, repeating);
        for (int k = 0; k < 0x100; k++) pressedAt[k] = r.u32();
        r.raw(repeating, 0x100);
    };
    return g;
}

}
