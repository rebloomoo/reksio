// risp's TEXT code where it is no other game's (RiSP-piklib61/PIKLib61.dll, read with rea ghidra, decompile and
// instruction listing). the shared code is in misc.cpp, riu's
// (which risp mostly is) in misc_riu.cpp
#include "engine/game.h"
#include "engine/game_text_risp.h"
#include "objects/misc.h"
#include "script/xstring.h"

namespace bloomoo::objects {

// CMC_Text::resolveJustify 0x1003ef30: 2 (center) first, then equalsIgnoreCase 0x10054f80 against "left" 0x100a1e0c,
// "right", "top" 0x100a22fc, "bottom", "center" in that order
int resolveJustifyRisp(const std::string& s) {
    if (script::equalsIgnoreCase(s, "LEFT")) return JLeft;
    if (script::equalsIgnoreCase(s, "RIGHT")) return JRight;
    if (script::equalsIgnoreCase(s, "TOP")) return JTop;
    if (script::equalsIgnoreCase(s, "BOTTOM")) return JBottom;
    return JCenter;
}

// CMC_Text::onCollision 0x1003f040 / onCollisionFinished 0x1003f070 (the CCollisionObserver part, this - 0x48 the
// object): the first graphics object compared with the text (+8 of the observer, +0x50 of the object), no handler
// flag test, then onSignal (vt 0x38) of the literal with its "^" and nothing after it. the signal's lookup is
// CMC_Object::onSignal's (the scene group's)
void textCollisionRisp(Text& t, gfx::Drawable* a, const char* signal) {
    if (a != &t) return;
    t.onSignal(signal);
}

}
