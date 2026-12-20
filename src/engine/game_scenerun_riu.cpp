// the scene group's runner and filter fields of riu's GameProfile (RiU-piklib71/PIKLIB71.dll, read with rea ghidra:
// decompiles and instruction listings of a seeded session)
#include "engine/game.h"
#include "engine/game_scene_riu.h"

namespace bloomoo::engine {

void applyRiuSceneRunners(GameProfile& g) {
    // CMC_Filter 0x1004d4a0, CMC_Filter_Runner::run 0x1004fdc0, the CGraphDynamicFilterIfc slots 0x1004e1b0 ..
    // 0x1004e650, the tick 0x1004e4b0, the settings 0x1004e6b0 / 0x1004edc0 / 0x1004f120
    g.filterRiu = true;
    // CMC_StaticFilter 0x1006c340, CMC_StaticFilter_Runner::run 0x1006e140, the ifc's apply 0x1006d1d0, unlink
    // 0x1006d2c0, backup all 0x1006ce10, the frame observer 0x1006d570, the settings 0x1006c800 / 0x1006da20 /
    // 0x1006db50
    g.staticFilterRiu = true;
    // CMC_Vector::toString 0x1007ba60
    g.vectorToStringPlain = true;
}

}
