// risp-text's fields of risp's row: what PIKLib61.dll (RiSP-piklib61) does in the files risp-text owns (TEXT, FONT,
// EDITBOX, DIALOG, CNVLOADER, the fonts, CFile / CPath / CFolder), read with rea ghidra against the twins, PIKLIB71
// (riu) first. the risp row starts from the defaults (rikn's), so
// every field the group answers is set here, also where risp's answer is riwc's or riu's
#include "engine/game.h"
#include "engine/game_text_riu.h"
#include "engine/game_text_risp.h"
#include "engine/game_riwc.h"
#include "objects/collections.h"
#include "objects/dialog.h"
#include "objects/misc.h"
#include "script/methodids.h"

#include <cstring>

namespace bloomoo::engine {

void applyRispText(GameProfile& g) {
    // CMultilineText6::setText 0x10043a80 = riu 0x10080940 (no "&NBSP;")
    g.textNoNbsp = true;
    // CText6 (0x18c, ctor 0x10058f00 = riu 0x10099420 but layout): no hypertext members, no colour; setText
    // 0x10059160 = riu 0x10099680, setFont 0x100590d0 = riu 0x10099600: no colour wrap
    g.textNoHypertext = true;
    g.textNoColor = true;
    // CSimpleFont6's ctors 0x1004f1a0 / 0x1004f250 / 0x1004f330 = riu's 0x1008e440 / 0x1008e4f0 / 0x1008e620 with
    // the CXString members as objects: no colour field, CGraphicsObject's +0x48 left as its ctor puts it
    g.fontClipThroughRedraw = true;
    // CText6::Redraw 0x10059260 = riu 0x100997d0 (no SetOpacity; a colour code calls CSimpleFont6::setColor
    // 0x10050660 directly where riu goes through vt 0xac, the same body); the single font's advance is drawLetter
    // + 2 (getLength 0x100596a0 listing 0x10059774: lea edx, [ecx + eax + 2])
    g.textRedraw = textRedrawRiwc;
    g.fontRedraw = fontRedrawRiwc;
    // findLetter 0x1004ffc0, getKerning(int, CFrame*, int, CFrame*) 0x100502a0: same-layout as riwc / ric / riu
    g.fontFindNoRemap = true;
    g.fontKerningOneFrame = true;
    // CSimpleFont6::setColor 0x10050660 = riwc 0x100d6d90 / ric 0x100ce910: the strip filled with the int itself,
    // no CColor / GetInBPP (riu's 0x1008fce0 converts it)
    g.fontColorInBpp = false;
    // CText6::parseText 0x1005a150 = riu 0x1009aad0: only '\r' ends a line, '|' is a letter
    g.textPipeIsLetter = true;
    // CTextFormatCode(int, CXString) 0x1005b230: mode 6 is toNumber of the text (+0x1c), mode 5 the tokenizer
    // (",": width, name, text); no "r,g,b"
    g.textColorCodeNumber = true;
    // CMultilineText6::splitMultiText 0x100442d0: the switch has cases 1, 2, 4 and 5, a colour code is not written
    g.splitMultiNoColor = true;
    // CMC_Text 0x1003e900: MONITORCOLLISION or MONITORCOLLISIONALPHA: the scene's vt 0x6c with the text before the
    // canvas (riu 0x10071c80's vt 0xa0); the dtor 0x1003ed70 removes the monitoring first
    g.textMonitorsCollisions = true;
    g.textCollision = objects::textCollisionRisp;
    // resolveJustify 0x1003ef30: equalsIgnoreCase where riu 0x10072a00 has CXString::equals
    g.resolveJustify = objects::resolveJustifyRisp;
    // CEditBox6(window, unit, font, rect) 0x100177e0 = riu 0x10018c40 (a one line CText6 label); onChar 0x10018420 =
    // riu 0x10019a50 (no width test); activate 0x10017fc0 = riu 0x100194a0 (off hides the cursor); setColor
    // 0x100186d0 = riu 0x10019e50 ("<COLOR%d>" 0x100a14a8 + text + "<COLOR0>"); setVisibility and CUnit6::onKeyDown
    // are the bare return 0x10062de0
    g.editBoxOneLine = true;
    g.editBoxCharNoWidth = true;
    g.editBoxOffHidesCursor = true;
    g.editBoxColorAsCode = true;
    g.editBoxVisibilityNothing = true;
    g.unitKeyDownNothing = true;
    // CMC_CNVLoader_Runner::run 0x1002e390: load / release go to the loader's vt 0x3c / 0x40 with its own scene
    // (+0x40), no setScene
    g.cnvLoaderOwnScene = true;
    g.cnvLoaderLoad = objects::cnvLoaderLoadRisp;
    g.cnvLoaderRelease = objects::cnvLoaderReleaseRisp;
    // CFile::Open 0x1001a3c0: GetCurrentDirectoryA + "\" + name unless [1] is ':', then fopen of
    // getLocalFileName(getLocalPath), getLocalPath, the name; no '~' cut, no getNetPath
    g.fileTilde = false;
    g.fileNetPath = false;
    // CFile::getLocalPath 0x1001a920: CFolder::DATA_FOLDER alone, getEXEPath + the name from there
    g.localPathDataOnly = true;
    // no CPath::resolveFileName in PIKLib61
    g.noResolveFileName = true;
    // CMC_Dialog_Runner::run 0x1002f440: "show" compared, its body empty
    g.dialogShowNothing = true;
    // CMC_Text_Runner::run 0x1003f4a0: riu's 17 names in riu's order, each case riu's (SETPOSITION's x twice, vt 0x30
    // SetPosition 0x10020b70 tells the inspector; MONITORCOLLISION the scene's vt 0x6c; REMOVEMONITORCOLLISION the
    // object's vt 0x3c removeCollisionsMonitoring 0x1003f0a0)
    g.textRunner = textCallRiu;
    // CMC_Font_Runner::run 0x10031d80: setColor = riu 0x10050770 (one int to each font of the list +0x4c)
    g.fontRunner = fontCallRiu;
    // risp-text2: ~CMC_EditBox 0x10030100 (no removeNotifier / removeEditBox), CFile::Read 0x1001a730 / Write
    // 0x1001a770 (no count test)
    g.editBoxDtor = objects::editBoxDtorRisp;
    g.fileRead = fileReadRisp;
    g.fileWrite = fileWriteRisp;
    // the runner slot (risp-int): TEXT, FONT and DIALOG's SHOW
    g.runnerRisp[4] = runnerRispText;
}

bool runnerRispText(objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                    script::Value& out) {
    if (auto* t = dynamic_cast<objects::Text*>(&o)) return textCallRiu(*t, ctx, m, a, out);
    if (dynamic_cast<objects::Font*>(&o)) return fontCallRiu(o, ctx, m, a, out);
    if (dynamic_cast<objects::Dialog*>(&o) && m == "SHOW") {
        out = {};
        return true;
    }
    return false;
}

namespace {
struct Lack {
    const char* runner;
    const char* name;
};
// against the port's tables (script/methodids.cpp): CMC_Text_Runner::run 0x1003f4a0 (17 names), CMC_Font_Runner::run
// 0x10031d80 ("setColor", "setFamily", "setStyle", then "setFamily" again 0x100a1c60 where the size case is: SETSIZE
// is never reached), CMC_EditBox_Runner::run 0x100306a0 (no compare), CMC_Dialog_Runner::run 0x1002f440 ("show")
const Lack kLacks[] = {
    {"Text", "SETCOLOR"},      {"Text", "DRAWONTO"},      {"Text", "SETRECT"},       {"Text", "SETTEXTDOUBLE"},
    {"Text", "SETOPACITY"},    {"Text", "SETFONT"},       {"Text", "GETWORDAT"},     {"Text", "GETWORDATXY"},
    {"Text", "GETWORDPOSX"},   {"Text", "GETWORDPOSY"},   {"Text", "SEARCH"},        {"Text", "SETWORDCOLOR"},
    {"Text", "INVALIDATE"},    {"Text", "GETWORDWIDTH"},  {"Text", "GETNUMWORDS"},   {"Font", "SETSIZE"},
    {"Font", "GETHEIGHT"},     {"Dialog", "HIDE"},        {"Dialog", "SETBACKGROUND"}, {"Dialog", "ADD"},
};
}

bool runnerLacksRispText(int type, const std::string& m) {
    const char* runner = script::runnerName(type);
    if (!runner) return false;
    // CMC_EditBox_Runner::run 0x100306a0 compares no name: everything goes to CMC_Runner::run
    if (std::strcmp(runner, "EditBox") == 0) return true;
    for (const Lack& l : kLacks)
        if (m == l.name && std::strcmp(runner, l.runner) == 0) return true;
    return false;
}

}
