#include "engine/xversion_rikn_rikwa.h"

#include <new>

namespace bloomoo::engine {

// the static initializer N 0x1018e0c0 / W 0x1018ec00 (the last entry of the .rdata initializer table
// 0x10191104..0x1019113c, run by _initterm at every dll load): CXVersion::current_version = new 0x10 bytes,
// then {2, 1, 0, 9} into +0, +4, +8, +0xc; a null new leaves the pointer null. it has no static dtor (no
// _atexit), the object is never freed. N and W the same (the W twin from the rikwa ledger's seeded session)
XVersion* initCurrentVersion() {
    // operator new giving null leaves the static null; the nothrow form stands for that test
    XVersion* v = new (std::nothrow) XVersion();
    if (!v) return nullptr;
    v->type = 2;
    v->major = 1;
    v->minor = 0;
    v->build = 9;
    return v;
}

// the port's own static initializer runs it at start-up, as the dll's load did
static XVersion* current_version = initCurrentVersion();
XVersion* currentVersion() { return current_version; }

// CXVersion::getCurrentVersion N 0x10103860 / W 0x10104100: MOV EAX, [current_version]; RET. unreachable in
// RiKN/RiKwA: the body's only reference is its stub N 0x100040c5, whose only one is the export table
XVersion* getCurrentVersion() { return currentVersion(); }

}
