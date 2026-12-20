// ric's and riu's CKeyboard in a save state (keyboard_state.h): +0x120 the press times, +0x520 the repeat bytes
// (riu's poll 0x1002a200 is the same code). a key held at the save repeats on the pass it would have: the times are
// the game clock's, which CLOK puts back. risp's block is the same form (keyboard_state_risp.cpp)
#include "engine/keyboard_state.h"

namespace bloomoo::engine::state {

void registerKeyboardStateRicRiu(Registry& reg) {
#ifdef BLOOMOO_HAS_ric
    reg.game(keyboardTablesIo("keyboard_ric_riu", "ric", keyboardTablesRic));
#endif
#ifdef BLOOMOO_HAS_riu
    reg.game(keyboardTablesIo("keyboard_ric_riu", "riu", keyboardTablesRic));
#endif
}

}
