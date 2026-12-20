// risp-int2a's fields of risp's row: the animo rows risp-animo2 left open, read with rea ghidra (job server p6) against
// riu's twins (u7)
#include "engine/game.h"

namespace bloomoo::engine {

void applyRispInt2a(GameProfile& g) {
    // CAnimo::Load(CFile*) 0x100052b0: no "PI3" test (riu's 0x100054d0 has a sixth one, 0x100f2068)
    g.annNoPi3 = true;
    // CFrame::SaveHeaderNew 0x10004110 writes the frame's name at 0x20; CAnimo::AddFrame 0x10006550 names the frame
    g.annSaveHeaderName = true;
    // CPSD::Load(CFile*) 0x10049890: an RLE channel's packed size is the sum of its rows, as in the other five
    // (gfx/psd.cpp)
    // CSurface::ShowFPS 0x10056000: strcpy "FPS: " (0x100a2764) and strcat the itoa text, nothing after it
    g.fpsTextNoPad = true;
}

}
