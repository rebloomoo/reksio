// the button group's fields of ric's GameProfile (RiC-Patched/PIKLIB8.dll, read with rea ghidra).
// every field this group answers is set here, also where ric's
// answer is riwc's or ric-core sets it already, so the row does not depend on what it starts from
#include "engine/game.h"
#include "engine/game_btn2_ric.h"
#include "objects/button.h"

namespace bloomoo::engine {

void applyRicBtn2(GameProfile& g) {
    // CButton::Set 0x10014aa0 and Accent(CGraphicsObject*) 0x100151d0: CHotSpot::Set(gfx, +0x3c, +0x20), no alpha
    // flag; ric's CHotSpotButton has none either (+0x40 is its move sound byte), as riwc's
    g.buttonSetNoAlpha = true;
    // CMC_Button(container, element) 0x10051b80 = riwc 0x10057000: no SYN (ric-core sets it too)
    g.buttonNoCtorSyn = true;
    // CMC_Mouse 0x1007c060 and its handlers = riwc's (ric-core sets it too)
    g.mouseNoActiveRect = true;
    // CButton::Force 0x10014c00
    g.buttonForce = objects::buttonForceRic;
    // CButton::clone 0x10015d10
    g.buttonClone = objects::buttonCloneRicRiu;
    // CButton::Enable 0x10015510, DisableButVisible 0x100154c0
    g.buttonNoEndCursor = true;
    // CHotSpotButton::OnLButtonUp 0x10015060
    g.buttonUpShowsStd = true;
    // CMC_Mouse_Runner::run 0x1007d080 case 0xb
    g.mouseMoveTwiceX = true;
}

}
