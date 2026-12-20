// riwc's CButton::Accent(enum _accent) 0x10015420 (?Accent@CButton@@QAEXW4_accent@@@Z). unreachable in riwc: REA
// xrefs name no caller (no code reference, no vtable slot), it is an export Wehikul.exe and World.dll do not import
#include "objects/button.h"

namespace bloomoo::objects {

// 0 the standard (+0x7c), 1 the onMove graphic (+0x80), 2 the onClick one (+0x84): CHotSpot::Set(gfx, +0x3c, +0x20)
// 0x10033640 on the hotspot (+0xa8), which keeps the graphic at +0x1c and empties its rect (CXRect::Empty of +0x18);
// the event and id go unused and riwc's hotspot has no alpha flag. any other value does nothing. the accent (+0x88)
// and the dragged graphic (+0x8c) stay, unlike Accent(CGraphicsObject*) 0x10015490
void Button::accentState(int which) {
    gfx::Drawable* g;
    if (which == 0) g = gfxStd;
    else if (which == 1) g = gfxOnMove;
    else if (which == 2) g = gfxOnClick;
    else return;
    gfx = g;
    rect = {};
}

}
