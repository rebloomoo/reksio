// risp's keyboard poll FUN_10024d60 in a save state (keyboard_state.h): +0x128 the press times, +0x528 the repeat
// bytes
#include "engine/keyboard_state.h"

namespace bloomoo::engine::state {

void registerKeyboardStateRisp(Registry& reg) { reg.game(keyboardTablesIo("keyboard_risp", "risp", keyboardTablesRisp)); }

}
