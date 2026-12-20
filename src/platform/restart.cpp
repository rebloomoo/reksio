#include "platform/restart.h"

#include "objects/image.h"
#include "objects/sequence.h"
#include "script/interp.h"

namespace bloomoo::platform {

// what outlives a game run in the process, checked one by one:
// - reset here: what a second run would see otherwise
// - app_main.cpp's loop keeps its frame to frame state (the pass pacer, the vblank pacer, the game time owed, the
//   touches held back, the perf and trace counters) in locals of the run since the restart, not in statics
// - not reset, as a fresh process has them the same: the constants and the getenv switches; the caches keyed by file
//   (the vfs, mounted again); sdl, the window, the renderer and the audio device (the game goes on in them); the
//   lazily made dll statics of World, Sekai, ODE, OPCODE, Matrix and the emulated dll heap (each run makes and frees
//   its own; tests/shell/restart_same_test.sh runs riwc's NUREK, SAMOCHODZIK, TUNEL, ARCADE and riu's matrix scene
//   S44_511_PODKOP the same); the handler serials (only compared for identity); object uids (identity)
void resetForRestart() {
    // the temp behaviours' names (temp_N, xtemp_N): a counter of the process (interp.cpp gTempId). the one a second
    // run showed: rikn's trace named temp_14 where a fresh start names temp_1
    script::resetTempIds();
    // rand()'s draw count for the traces (sequence.cpp gCrtDraws), and the global default unit's lists by engine
    // address (a new engine can be at the old one's address)
    objects::resetSequenceStatics();
    // mergeAlpha's regions by object address (image.cpp): an object at a freed one's address would take its region
    objects::resetMergeStates();
}

}
