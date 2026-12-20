#pragma once
// CUnitTrash (vtable 0x10197a78): graphics objects a unit takes off the screen, the first list
// deleted by flush. N and W the same code. unreachable in RiKN/RiKwA: its ctor N 0x10029110 /
// W 0x10029460 and both removers have no reference at all; flush and the dtor are reached only
// from the deleting dtor N 0x100294b0 in the dead vtable (no code stores it)
#include "gfx/canvas.h"

#include <vector>

namespace bloomoo::engine {

struct UnitTrash {
    // CUnitTrash(unit) N 0x10029110 / W 0x10029460: the CXObject members 0, +0x10 the unit's
    // refresh screen, +0x14 a new CXArray(0x65, 0.75), +0x18 a new CXVector(0x65, 0.75)
    explicit UnitTrash(gfx::Canvas* screen) : screen(screen) {}
    // ~CUnitTrash N 0x10029410 / W 0x10029760: flush, then both lists deleted (not their objects)
    ~UnitTrash() { flush(); }
    UnitTrash(const UnitTrash&) = delete;
    UnitTrash& operator=(const UnitTrash&) = delete;

    // N 0x10029290 / W 0x100295e0: +0x14's remove (CXArray vt 0x40, the first slot holding it),
    // then the screen's operator>> (CRefreshScreen 0x100012d0)
    void removeFromArray(gfx::Drawable* g);
    // N 0x100292c0 / W 0x10029610: the same on +0x18 (CXVector::remove, vt 0x40)
    void removeFromVector(gfx::Drawable* g);
    // CUnitTrash::flush N 0x100293b0 / W 0x10029700: every object of +0x14 taken off the screen
    // and deleted (vt 0 (1), a null slot skipped for the delete only), then +0x14's removeAll (vt
    // 0x54). +0x18's objects stay
    void flush();

    gfx::Canvas* screen;                 // +0x10
    std::vector<gfx::Drawable*> array;   // +0x14, owns its objects
    std::vector<gfx::Drawable*> vector;  // +0x18
};

}
