#pragma once
// graphics a CREATEOBJECT button's ~CButton (N 0x100a3130 / W 0x100a38f0, the same listing)
// deleted while their owners still hold them (vt 0 (1): the object's destructor, then free).
// the delete itself does not fault: the memory goes back to the heap and the next read through
// it (a vtable call, a field) is the crash, a jump through a vtable pointer the heap has since
// overwritten. the port keeps the object alive and marks it (gfx::Drawable::deletedByDll);
// strict stops at the first read the dll makes through it, default goes on as before
#include "gfx/canvas.h"
#include "objects/behaviour.h"

#include <string>

namespace bloomoo::objects {

inline bool freedGfx(const gfx::Drawable* d) { return d && d->deletedByDll; }

// the dll reads through d at dllFunction (null: this path does not)
inline void touchFreedGfx(const gfx::Drawable* d, const char* dllFunction) {
    if (dllFunction && freedGfx(d) && strictMode()) strictCrash(dllFunction);
}

// a runner case that reads through its owner's graphic: where it does, after how many
// parameters (getParameter 0x1000605f reads each; one past the vector is the crash, so with
// fewer arguments that one comes first). a case whose count differs with the argument count
// gives altArgs for altArgc arguments
struct FreedCase {
    const char* method;
    const char* where;
    int args = 0;
    int altArgc = -1;
    int altArgs = 0;
};

// the runner's case for m on an owner whose graphic d a ~CButton deleted
template <size_t N>
inline void touchFreedCase(const gfx::Drawable* d, const FreedCase (&cases)[N], const std::string& m, size_t argc) {
    if (!freedGfx(d) || !strictMode()) return;
    for (const FreedCase& c : cases) {
        if (m != c.method) continue;
        int need = (int)argc == c.altArgc ? c.altArgs : c.args;
        if ((int)argc < need) strictCrash("CMC_Runner::getParameter 0x1007e540");
        strictCrash(c.where);
    }
}

}
