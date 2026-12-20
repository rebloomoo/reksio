// riwc's ?OnWindowCommand (RiWC-Patched/BlooMooDLL.dll, read with rea ghidra, listing). Wehikul.exe
// imports ?OnWindowCommand; the CColor pairs are in dllmisc.cpp and dllcolor.cpp
#include "engine/dllmisc.h"
#include "engine/game_riwc.h"
#include "objects/behaviour.h"

namespace bloomoo::engine {

// ?OnWindowCommand 0x1001aea0 (window, instance, id): the instance into 0x1016d868 and the window into 0x1016d86c
// first, whatever the id (rikn's leaves both arguments unread and uses what ?set stored). 0x9c41:
// PostQuitMessage(0) (refused: strictCrash, the guard does nothing); 0x9c44: CWindow::Invalidate 0x100ea6a0 of the
// window argument (+0x70's vt 0x100(0) when +0x70 is set; a null window is read through), then a tail jump to the
// stored window's vt 0x28, CWindow::Redraw(void) 0x100ea1d0, no argument (rikn's Redraw(0)); any other id nothing
void onWindowCommandRiwc(DllWindow* window, void* instance, int id) {
    dllSet(window, instance);
    if (id == 0x9c41) {
        if (objects::strictMode()) objects::strictCrash("PostQuitMessage (refused: ?OnWindowCommand 0x1001aed5)");
        return;
    }
    if (id != 0x9c44) return;
    if (!window) {
        if (objects::strictMode()) objects::strictCrash("?OnWindowCommand 0x1001aec3 (CWindow::Invalidate of a null window)");
        return;
    }
    window->invalidate();
    window->redraw(false);
}

}
