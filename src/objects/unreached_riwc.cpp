// riwc's halves of functions no riwc script reaches (RiWC-Patched/BlooMooDLL.dll, read with rea ghidra, decompile
// and instruction listing): CMC_Joystick_Runner::getPosition and the update step of CMC_StructureParser::load. the
// shared ones are in image.cpp, joystick.cpp and engine/scene.cpp; CMC_Image_Runner::getSlideComps, ric's too, is
// image_riwc_ric.cpp
#include "engine/game_riwc.h"
#include "engine/scene.h"
#include "engine/sceneupdate_riwc.h"
#include "objects/behaviour.h"
#include "objects/msvcr80_sincos.h"
#include "objects/x87_math.h"
#include "crt/msvcrt_xp.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::engine {

// getPosition 0x1007f330: joystickPositionRiwc, shared with ric (objects/joystick.cpp)

// CMC_StructureParser::load 0x100adf80, the last pass over the elements (reached in riwc: the parser's ctor
// 0x100ae5a0 calls it at 0x100ae685, from preinitializeApplication 0x1000dba0): after every element, whatever its
// type, the application in +0x14 gets vt 0x11c getUpdateIfc (0x100ae51a) and, when that is set, vt 0x118
// createUpdates (0x100ae529). no APPLICATION before the element: +0x14 is still null and the call goes through it.
// riwc's Application.def has GAME (TYPE=APPLICATION) first, and getUpdateIfc stays null (only createUpdates sets
// one), so the shipped data takes neither branch
void parserAfterElementRiwc(SceneBase* app) {
    if (!app) {
        if (objects::strictMode()) objects::strictCrash("CMC_StructureParser::load 0x100ae51a (vt 0x11c through a null application)");
        return;
    }
    if (app->updateIfc) createUpdatesRiwc(*app);
}

}
