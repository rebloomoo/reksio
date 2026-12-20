// risp's CText5 / CMultilineText5 element ctors (PIKLib61), text5_risp.h
#include "objects/text5_risp.h"

#include "objects/misc.h"
#include "script/cnv.h"

namespace bloomoo::objects {

namespace {
// the "font" property: empty setDefaultFont, else the unit's vt 0x50, set only when it found one
template <class T>
void elementFont(T& t, const script::CnvElement& e, const UnitFontRisp& unitFont) {
    const std::string name = e.get("FONT");
    if (name.empty()) {
        t.setDefaultFont();
        return;
    }
    if (Font5* f = unitFont ? unitFont(name) : nullptr) t.setFont(f);
}

template <class T>
void elementTail(T& t, const script::CnvElement& e) {
    if (!e.getBool("VISIBLE")) t.visible = 0;
    if (e.getBool("TOCANVAS")) t.onCanvas = true;
}
}  // namespace

std::unique_ptr<Text5> makeText5Risp(Container* window, const script::CnvElement& e, const UnitFontRisp& unitFont) {
    // CText5(CWindow*) without its setDefaultFont: the members only (the default font comes from "font" below)
    auto t = std::make_unique<Text5>(window, Text5::MembersOnly{});
    t->rect = propertyRect(&e, "RECT");
    // +0x140 takes the text before the font and setJustify (which measures it)
    const std::string text = e.get("TEXT");
    t->text = text;
    elementFont(*t, e, unitFont);
    t->setJustify(t->rect, 2, 2);
    if (!text.empty()) t->setText(text);
    elementTail(*t, e);
    return t;
}

std::unique_ptr<MultilineText5> makeMultilineText5Risp(Container* window, const script::CnvElement& e,
                                                       const UnitFontRisp& unitFont) {
    auto t = std::make_unique<MultilineText5>(window);
    // +0x154 is not set before the end: operator new's bytes, taken as 0 (unknowable bytes read as 0)
    t->spaceWidth = 0;
    t->rect = propertyRect(&e, "RECT");
    const std::string text = e.get("TEXT");
    t->text = text;
    elementFont(*t, e, unitFont);
    if (!text.empty()) t->setText(text);
    elementTail(*t, e);
    t->spaceWidth = 2;
    return t;
}

}  // namespace bloomoo::objects
