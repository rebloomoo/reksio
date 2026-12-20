#pragma once
// risp's own CText5 / CMultilineText5 makers (PIKLib61): the CMElement ctors a unit's resolveObjects uses. the classes
// are riu's (text5_riu_risp.h). unreachable in risp: CUnit6::resolveObjects 0x1005def0 is their only caller, and it
// runs only for a unit cnv in COMMON_FOLDER (CUnit6(CWindow*, CXString) 0x1005cc10), which RiSP-piklib61 does not ship.
// read with rea ghidra
#include "objects/text5_riu_risp.h"

#include <functional>
#include <memory>
#include <string>

namespace bloomoo::script {
struct CnvElement;
}

namespace bloomoo::objects {

// the unit's vt 0x50 (its font of that name; null when it has none)
using UnitFontRisp = std::function<Font5*(const std::string& name)>;

// CText5(CWindow*, CMElement*, CUnit6*) 0x10057c10: the members as CText5(CWindow*) sets them but no setDefaultFont;
// "font" (0x100a1bc8), "rect" (0x100a12b0) into the rect, "text" (0x100a1bc0) into the text; an empty font name
// setDefaultFont, else the unit's font, set only when found; setJustify(rect, 2, 2); setText when the text is not
// empty; "visible" false: Visible(false) (vt 0x3c); "toCanvas": onto the window's refresh screen (+0x98 <<); the
// element's name
std::unique_ptr<Text5> makeText5Risp(Container* window, const script::CnvElement& e, const UnitFontRisp& unitFont);

// CMultilineText5(CWindow*, CMElement*, CUnit6*) 0x10058340: the members as CMultilineText5(CWindow*) (gap +0x150 2)
// but +0x154 (the space between letters) left as operator new had it (taken as 0) until the end; "font", "rect",
// "text" as CText5's, the font before the vector is made; setText when the text is not empty (its width sums with
// that 0); "visible", "toCanvas", the name; then +0x154 = 2
std::unique_ptr<MultilineText5> makeMultilineText5Risp(Container* window, const script::CnvElement& e,
                                                       const UnitFontRisp& unitFont);

}  // namespace bloomoo::objects
