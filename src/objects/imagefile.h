#pragma once
// CImageFile (0x18 bytes): the CXObject part, +0x10 the window, +0x14 the object Load made. the
// port's loader (objects::setBackgroundFile, CImageFile::Load N 0x100c27a0) keeps no object of
// it; this is the class for its export-only members (port wave 9b, Save riwcsweep5). unreachable in
// RiKN/RiKwA: each body's only reference is its stub, whose only one is the export table
#include "engine/xvalues.h"

#include <memory>
#include <string>
#include <vector>

namespace bloomoo::gfx {
class Drawable;
}

namespace bloomoo::objects {

class Container;

struct ImageFile : engine::XObject {
    Container* window = nullptr;        // +0x10
    gfx::Drawable* object = nullptr;    // +0x14
    // CImageFile(CWindow*) N 0x100c2770: +0x10 the window, +0x14 0
    explicit ImageFile(Container* w = nullptr) : window(w) {}
    // GetGraphicsObject N 0x100c2620 / W 0x100c26a0: +0x14
    gfx::Drawable* GetGraphicsObject() const { return object; }
    // operator= N 0x100c2690 / W 0x100c2710: the bytes +4, +0xc and the dwords +8, +0x10, +0x14
    // (the object pointer shared, not copied)
    ImageFile& operator=(const ImageFile& o) {
        b4 = o.b4;
        error = o.error;
        bc = o.bc;
        window = o.window;
        object = o.object;
        return *this;
    }
    ImageFile(const ImageFile&) = default;
    // Save(CGraphicsObject*, CXString, compression) N 0x100c2a70 / W 0x100c2af0 (riwc 0x10035440):
    // imagefile.cpp
    int Save(gfx::Drawable* obj, const std::string& name, int compression);
    // the CImages Save made with new (each one leaked in the dll when the next replaces +0x14)
    std::vector<std::shared_ptr<gfx::Drawable>> made;
};

}
