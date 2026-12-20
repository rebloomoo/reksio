// the btn3 group's fields of ric's GameProfile: what RiC-Patched/PIKLIB8.dll does in the TEXT, FONT, EDITBOX,
// DIALOG and CNVLOADER classes and in its file and path code, read with rea ghidra against riwc, N and W.
// riccore calls applyRicBtn3 on the ric row. every field the
// group answers is set here, also where ric's answer is riwc's, so the row does not depend on what it starts from
#include "engine/game_btn3_ric.h"
#include "engine/game.h"
#include "engine/game_riwc.h"

namespace bloomoo::engine {

void applyRicBtn3(GameProfile& g) {
    // CMultilineText6::setText 0x100bc430 = riwc 0x100c51e0 (getLength 0x100bc290 inlined): no "&NBSP;" (no such
    // string in PIKLIB8)
    g.textNoNbsp = true;
    // CMC_Text::CMC_Text 0x100a8800 and CText6::setText 0x100d8810 = riwc's (vtable slots moved); CText6::parseText
    // 0x100d9bc0 and addCode 0x100d90b0 = riwc's with flushCodes inlined: no hypertext members
    g.textNoHypertext = true;
    // CSimpleFont6's ctors 0x100ccd60 / 0x100cce60 / 0x100ccfd0 and setColor 0x100ce910 = riwc's: +0x50 left at 1,
    // no colour kept
    g.fontClipThroughRedraw = true;
    // CText6::Redraw 0x100d8940 = riwc 0x100e1020 (slots 4 lower); the font's letter redraw through
    // CGraphicsObject::redraw 0x1002aa60 with +0x50 set, as riwc's (misc_riwc_ric.cpp)
    g.textRedraw = textRedrawRiwc;
    g.fontRedraw = fontRedrawRiwc;
    // CSimpleFont6::findLetter 0x100ce0b0 = riwc 0x100d65f0 (inlined in drawLetter 0x100ce0f0, getLetterWidth
    // 0x100ce320, getRealLetterWidth 0x100ce590, SetClippingRect 0x100ce830, getKerning(int, int) 0x100ce520): no
    // '@' / '$' remap
    g.fontFindNoRemap = true;
    // CSimpleFont6::getKerning(int, CFrame*, int, CFrame*) 0x100ce400 = riwc 0x100d68e0
    g.fontKerningOneFrame = true;
    // CEditBox6 0x1001d720 (a one line CText6), onKeyDown 0x1001ddd0, onChar 0x1001e360, setPosition 0x1001e870,
    // CUnit6::nextEditBox 0x100df7f0 / prevEditBox 0x100df840 = riwc's
    g.editBoxOneLine = true;
    // ~CMC_EditBox 0x10066900 = riwc 0x1006bb80: removeNotifier only
    g.editBoxDtorKeepsBox = true;
    // CMC_CNVLoader_Runner::load 0x1005c360 = riwc 0x100616e0: no setScene
    g.cnvLoaderOwnScene = true;

    // ric's own: CMC_Text_Runner::setRect 0x100aabf0, and riwc's setPosition (= 0x100aa350) with it
    g.textRunner = textCallRic;
}

}
