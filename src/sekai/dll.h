#pragma once
// Sekai.dll as one module (dll.cpp): its load and the ode linked into it
#include "sekai/num.h"
#include "sekai/ode.h"

namespace bloomoo::riwc::sekai {
BLOOMOO_NUM_BEGIN

// the ode port (src/ode) behind the wrapper's seam
Ode& linkedOde();

// what loading Sekai.dll does, once: msvcrt's imports bound to windows xp's (src/crt), the initterm table in its
// order (the wrapper's statics 0x10007f70 and 0x100099f0, then OPCODE's through ode's bindOpcodeSeam), and ode()
// set to linkedOde(). World.dll imports Sekai.dll, so the windows loader runs this before World's own load
void dllLoad();

// save states: a collide is under way (the near callback is set only inside 0x1001a5b0)
bool nearCallbackSet();

BLOOMOO_NUM_END
}
