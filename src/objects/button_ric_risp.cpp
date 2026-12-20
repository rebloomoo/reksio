// ric's CButton functions that differ from the shared ones (RiC-Patched/PIKLIB8.dll, read with rea ghidra).
// the ric CButton is 0xb8: +0x74 the parent CHotSpot the
// ctors take, +0x7c / +0x84 / +0x8c a byte before each graphic (button.h, stdPlays ...), the rest one slot later
#include "objects/button.h"
#include "objects/freedgfx.h"

namespace bloomoo::objects {

// CButton::Force 0x10014c00: when the state changes, a visible onMove graphic (+0x88, its +0x138) is hidden first if
// there is a click graphic (+0x90), stopped before when +0x84 is set. pressed: the click graphic plays (+0x8c) or is
// shown, and the click sound (+0xa8) plays unless +0xb0 with a unit or +0x6e. released: the click graphic is stopped
// (+0x8c) and hidden, and the standard (+0x80) shown; the onMove graphic is not shown again (rikn / rikwa / riwc show
// it, the standard only without one)
bool Button::forceRic(bool p) {
    if (pressed == p) return p;
    static const char* const where = "CButton::Force 0x10014c00 (a graphic ~CButton 0x10014870 deleted)";
    if (gfxOnMove) touchFreedGfx(gfxOnMove, where);
    if (gfxOnMove && gfxOnMove->isVisible() && gfxOnClick) {
        if (movePlays) playableStop(gfxOnMove, "CButton::Force 0x10014c00 (+0x88's CPlayable)");
        gfxOnMove->setVisible(false);
    }
    pressed = p;
    if (p) {
        if (gfxOnClick) {
            touchFreedGfx(gfxOnClick, where);
            if (clickPlays) playablePlay(gfxOnClick, "CButton::Force 0x10014c00 (+0x90's CPlayable)");
            else gfxOnClick->setVisible(true);
        }
        if (!sndOnClick.empty() && (!playOnlyWhenSilence || !unitBound) && !soundLocked) playSound(sndOnClick);
        return p;
    }
    if (gfxOnClick) {
        touchFreedGfx(gfxOnClick, where);
        if (clickPlays) playableStop(gfxOnClick, "CButton::Force 0x10014c00 (+0x90's CPlayable)");
        gfxOnClick->setVisible(false);
    }
    if (gfxStd) {
        touchFreedGfx(gfxStd, where);
        gfxStd->setVisible(true);
    }
    return p;
}

// GameProfile::buttonForce of the ric row (game_btn2_ric.cpp)
bool buttonForceRic(Button& b, bool p) { return b.forceRic(p); }

}
