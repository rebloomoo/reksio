// risp's ~CMC_EditBox and its unit font collection (RiSP-piklib61/PIKLib61.dll, read with rea ghidra: decompiles,
// listing of 0x1001cbd0, xrefs). both unreachable in risp: no EDITBOX in RiSP's scripts (the dtor's callers are the
// deleting dtor 0x100304e0 at 0x100304f4 / 0x1003051a and the EH table 0x100800a8), and CFontCollection(CWindow*,
// CUnit6*, CMElement*) is made only by CUnit6::resolveObjects 0x1005def0 (0x1005e5ed; 0x1007fab8 is its unwind),
// which runs for a unit cnv in COMMON_FOLDER only (CUnit6(CWindow*, CXString) 0x1005cc10): RiSP ships none
#include "engine/game_text_risp.h"
#include "objects/editbox.h"
#include "objects/misc.h"
#include "script/cnv.h"

#include <algorithm>

namespace bloomoo::objects {

// ~CMC_EditBox 0x10030100: the vtables back to CMC_Object's and, at +0x48, CEditBoxNotifier's (its five slots the
// bare return 0x1002b890), then the CEditBox6 at +0x50 deleted through its vt 0 (~CEditBox6 0x10017e70) and +0x50
// cleared, then ~CMC_Object. no removeNotifier and no removeEditBox: ~CEditBox6 tells the notifiers still in +0x78
// onFocusOff through the base slot (nothing: removing the notifier first is the same), and the unit keeps the freed
// box in its list (+0x90) and as the active one (+0x94) when it was. rikn's dtor removes both and deletes, riu's and
// riwc's only remove the notifier and leave the box alive
void editBoxDtorRisp(EditBox& eb) {
    EditBox6* b = eb.box_.release();
    if (!b) return;
    b->removeNotifier(&eb);
    b->owner = nullptr;
    // the unit the box holds; it outlives the delete here (a last box takes it along afterwards)
    if (std::shared_ptr<EditBoxUnit> unit = b->takeUnit()) unit->addFreed(b);
    else delete b;
}

// CFontCollection(CWindow*, CUnit6*, CMElement*) 0x1001cbd0: CSimpleFont6(window) 0x1004f1a0 (not the collection's
// own CFontCollection(CWindow*) 0x1001cb40), the vtable, +0x198 a new CXVector(0x65, 0.75), +0x1a0 (the base) 0. for
// each child of the element's +0x3c list (getChildren 0x10021e70; vt 0x58 the count, asked again each turn, vt 0x50
// the child): its name (CMElement::getName 0x10041620) to the unit's vt 0x50 (getObject 0x1005d8d0: the unit's
// object of that name, upper cased, or null) and addFont 0x1001cd30 of what came back: added when the vector does not
// contain it yet (vt 0x48 contains: a null too, once), the base when there is none. the fonts are the unit's
// objects, not the collection's (risp's ~CXVector 0x100640f0 clears its slots, it deletes no element): the list here
// points at them and frees none
std::unique_ptr<FontCollection> makeFontCollectionUnitRisp(const script::CnvElement& e, const UnitObjectRisp& unitObject) {
    auto c = std::make_unique<FontCollection>();
    c->fonts.v = std::shared_ptr<FontList::Vec>(new FontList::Vec, [](FontList::Vec* v) {
        for (auto& f : *v) (void)f.release();
        delete v;
    });
    c->base = nullptr;
    for (const script::CnvElement* child : e.children) {
        SimpleFont* f = unitObject ? unitObject(child ? child->name : std::string()) : nullptr;
        const bool has = std::any_of(c->fonts.begin(), c->fonts.end(),
                                     [&](const std::unique_ptr<SimpleFont>& p) { return p.get() == f; });
        if (!has) c->fonts.push_back(std::unique_ptr<SimpleFont>(f));
        if (!c->base) c->base = f;
    }
    return c;
}

}  // namespace bloomoo::objects
