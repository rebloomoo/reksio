#pragma once
// the per game keyboard models in a save state (keyboard_state_<game>.cpp): each is a GAME block of its game.
// ric's / riu's and risp's CKeyboard are two tables of 0x100 entries, the press time of each key on the game clock
// (0: not held) and its repeat byte; the model is made on its first use and all zero until a key goes down
#include "engine/state/registry.h"

namespace bloomoo::engine {
class Input;
// keyboard_ric_riu.cpp, keyboard_risp.cpp: the model's tables (made when there is none yet)
void keyboardTablesRic(Input& in, uint32_t*& pressedAt, uint8_t*& repeating);
void keyboardTablesRisp(Input& in, uint32_t*& pressedAt, uint8_t*& repeating);
}

namespace bloomoo::engine::state {

// version 1 of both: 0x100 press times (u32), 0x100 repeat bytes
using KeyboardTables = void (*)(Input&, uint32_t*&, uint8_t*&);
GameIo keyboardTablesIo(const char* name, const char* game, KeyboardTables tables);

}
