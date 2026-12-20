// riu's STATICFILTER code with no twin listing in the other dlls (RiU-piklib71/PIKLIB71.dll, read with rea ghidra
// through the u7 job server: the listing, no procedure is defined there)
#include "gfx/gobject.h"
#include "objects/misc.h"

namespace bloomoo::objects {

// the base CGraphStaticFilter's kernel 0x1006d180 (vt 0x20 of 0x100b6cf8; rikn 0x1008c5e0 calls the object's unpack
// instead, engine/dllgap.h callWhenState4): a packed graphics object (+0xb4 == 4): GetDataPtr (vt 0x20) and the
// alpha (+0x9c) are taken, DeCompressRLE2 0x10025ee0 (which keeps no packed pointers:
// GameProfile::gobjDecompressNoHold), and with the flag (the second argument == 1) both old blocks deleted.
// unreachable in riu: the base ctor 0x1006d0f0 is called only from the factory 0x1006c340, each time with a kind's
// vtable stored next, and the only reference to 0x1006d180 is the base vtable's slot (0x100b6d18)
void staticFilterBaseKernelRiu(gfx::GraphicsObject& g, bool free) {
    const char* fn = "CGraphStaticFilter kernel 0x1006d180";
    if (g.compression != 4) return;
    gfx::HeapPtr data = g.data;
    gfx::HeapPtr alpha = g.alpha;
    g.deCompressRLE2();
    if (!free) return;
    gfx::heapDelete(data, fn);
    gfx::heapDelete(alpha, fn);
}

}
