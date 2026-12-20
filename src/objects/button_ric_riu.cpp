// CButton::clone where ric's and riu's differ from rikn / rikwa / riwc's (RiC-Patched/PIKLIB8.dll 0x10015d10,
// RiU-piklib71/PIKLIB71.dll 0x10013860, read with rea ghidra: decompile and listing)
#include "objects/button.h"

namespace bloomoo::objects {

// ric 0x10015d10 (vt 0x18, from CMC_Button::clone 0x10053220): new CButton(0xb8) 0x10014610 (+0x14 the window, +0x18
// the id, no parent hotspot, flags 0): its own hotspot 0x10015650 with an empty rect and the id at its +0x14. then
// copied: +0x1c, +0x20, the rect (operator=), +0x3c, +0x40, the strings +0x44 / +0x54, +0x64, +0x68, +0x6c .. +0x71,
// +0x74, +0x78, the bytes +0x7c / +0x84 / +0x8c with the graphics +0x80 / +0x88 / +0x90, +0x94, +0x98, +0xa4, +0xa8,
// +0xac, +0xb0, +0xb1. not +0x9c / +0xa0 (the click point), +0xb2, nor the hotspot (+0xb4).
// riu 0x10013860: the same with CButton(0xac) 0x10012210 (window, its +0x68, +0x14 the id, no parent, 0) and the
// members 4 lower (to +0x68) and 0xc lower (from it).
// rikn 0x100a40b0 / riwc 0x10015bb0 make the CButton with the id 0 and have no bytes before the graphics
void Button::cloneIntoRicRiu(Button& to) const {
    to.id = id;
    cloneInto(to);
    to.stdPlays = stdPlays;
    to.movePlays = movePlays;
    to.clickPlays = clickPlays;
}

void buttonCloneRicRiu(const Button& from, Button& to) { from.cloneIntoRicRiu(to); }

}
