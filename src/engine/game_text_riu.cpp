// the text group's fields of riu's GameProfile: what RiU-piklib71/PIKLIB71.dll does in the TEXT, FONT, EDITBOX,
// DIALOG and CNVLOADER classes and in its file and path code, read with rea ghidra against riwc, ric, N and W.
// riucore calls applyRiuText on the riu row. every
// field the group answers is set here, also where riu's answer is riwc's or ric's
#include "engine/game_text_riu.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "script/methodids.h"

#include <cstring>

namespace bloomoo::engine {

void applyRiuText(GameProfile& g) {
    // CMultilineText6::setText 0x10080940 = riwc 0x100c51e0 (getLength / getHeight not inlined): no "&NBSP;"
    // (no such string in PIKLIB71)
    g.textNoNbsp = true;
    // CText6 is 0x150 (ctor 0x10099420): no hypertext members, no colour (+0x178 of riwc); setText 0x10099680 and
    // Redraw 0x100997d0 keep no word ranges, a colour code is set with no 0 test and the colour is not restored
    g.textNoHypertext = true;
    // CSimpleFont6's ctors 0x1008e440 / 0x1008e4f0 / 0x1008e620 leave CGraphicsObject's +0x48 (riwc's +0x50) at the
    // 1 its ctor 0x10023a10 puts there, and there is no colour field (the font is 0x148, ends at +0x144 the size)
    g.fontClipThroughRedraw = true;
    // CText6::Redraw 0x100997d0 = riwc 0x100e1020 with no SetOpacity before and after (a TEXT's opacity cannot be
    // changed in riu: the runner has no SETOPACITY, so it is always the 0xff riwc sets); single font: drawLetter
    // advance + 2 (listing 0x10099bde..0x10099be4)
    g.textRedraw = textRedrawRiwc;
    g.fontRedraw = fontRedrawRiwc;
    // CSimpleFont6::findLetter 0x1008f570 = riwc 0x100d65f0: no '@' / '$' remap; getKerning(int, CFrame*, int,
    // CFrame*) 0x1008f850 = riwc 0x100d68e0
    g.fontFindNoRemap = true;
    g.fontKerningOneFrame = true;
    // CEditBox6(window, font, rect) 0x10018c40: the label a one line CText6 (new 0x150, setJustify); onKeyDown
    // 0x10019510 = riwc 0x1001e370; ~CMC_EditBox 0x1004a070: removeNotifier only
    g.editBoxOneLine = true;
    g.editBoxDtorKeepsBox = true;
    // CMC_CNVLoader_Runner::load 0x10045d50 = riwc 0x100616e0: no setScene
    g.cnvLoaderOwnScene = true;
    // CFile::Open 0x1001bf50: no '~' cut and no getNetPath tries (cwd + "\" + name unless [1] is ':', then
    // getLocalFileName(getLocalPath), getLocalFileName, getLocalPath, the name)
    g.fileTilde = false;
    g.fileNetPath = false;

    // riu's own
    g.textPipeIsLetter = true;
    g.textNoColor = true;
    g.textColorCodeNumber = true;
    g.splitMultiNoColor = true;
    g.fontColorInBpp = true;
    g.textMonitorsCollisions = true;
    g.editBoxCharNoWidth = true;
    g.editBoxOffHidesCursor = true;
    g.localPathDataOnly = true;
    g.resolveDollarExe = true;
    g.dialogShowNothing = true;
    g.editBoxColorAsCode = true;
    g.editBoxVisibilityNothing = true;
    g.unitKeyDownNothing = true;
    g.textRunner = textCallRiu;
    // CMC_Text_Runner::run 0x10074270: LOAD loads nothing, ISNEAR gives NULL, the fallback's result comes back
    g.textLoadNoFile = true;
    g.textIsNearNull = true;
    g.textFallbackResult = true;
    // CTextFormatCode(int, CXString) 0x1009c650: the E code's width halved
    g.textEditCodeHalfWidth = true;
    g.fontRunner = fontCallRiu;
}

namespace {
struct Lack {
    const char* runner;
    const char* name;
};
// against the port's tables (script/methodids.cpp): CMC_Text_Runner::prepareMthHashSet 0x100757a0 and run(CXString)
// 0x10074270 (17 names, MONITORCOLLISION and REMOVEMONITORCOLLISION riu's own, textCallRiu), CMC_Font_Runner's
// 0x10050970 (4), CMC_EditBox_Runner's 0x1004b010 (7), CMC_Dialog_Runner's 0x10048060 (SHOW only). CNVLOADER has
// both of its names (0x10045e30)
const Lack kLacks[] = {
    {"Text", "SETCOLOR"},     {"Text", "DRAWONTO"},     {"Text", "SETRECT"},      {"Text", "SETTEXTDOUBLE"},
    {"Text", "SETOPACITY"},   {"Text", "SETFONT"},      {"Text", "GETWORDAT"},    {"Text", "GETWORDATXY"},
    {"Text", "GETWORDPOSX"},  {"Text", "GETWORDPOSY"},  {"Text", "SEARCH"},       {"Text", "SETWORDCOLOR"},
    {"Text", "INVALIDATE"},   {"Text", "GETWORDWIDTH"}, {"Text", "GETNUMWORDS"},  {"Font", "GETHEIGHT"},
    {"EditBox", "MOVE"},      {"EditBox", "SETPOSITION"}, {"EditBox", "SETPRIORITY"}, {"EditBox", "SETCURSORPOS"},
    {"EditBox", "SETRECT"},   {"EditBox", "SETCOLOR"},  {"EditBox", "SETREADONLY"}, {"EditBox", "ENABLENL"},
    {"Dialog", "HIDE"},       {"Dialog", "SETBACKGROUND"}, {"Dialog", "ADD"},
};
}

bool runnerLacksRiuText(int type, const std::string& m) {
    const char* runner = script::runnerName(type);
    if (!runner) return false;
    for (const Lack& l : kLacks)
        if (m == l.name && std::strcmp(runner, l.runner) == 0) return true;
    return false;
}

}
