#pragma once
// riwc's CXBitmap (0x13c bytes) and CTarga (0x150) as their own members leave them (RiWC-Patched/BlooMooDLL.dll,
// decompile and listing read with rea ghidra). no member of either loads pixels except CTarga::Load (targaLoadRiwc,
// reached through CImageFile::Load 0x10034ee0); the rest keep the empty CGraphicsObject(CWindow*) 0x1002ce80 part.
// the port's background for "bmp" (objects::setBackgroundFile) is that empty picture
#include <cstdint>
#include <string>

namespace bloomoo::formats {

// the fields these members touch: CGraphicsObject(CWindow*) 0x1002ce80 leaves +8 0, +0x24 the window, +0x38 / +0x3c
// / +0x44 / +0x48 0 (no pixels, depth 0)
struct EmptyGfxRiwc {
    int32_t error = 0;            // +8, CXObject's
    std::string name;             // +0x14 (CTarga's file name; CXBitmap keeps none)
    const void* window = nullptr; // +0x24
    int32_t bpp = 0;              // +0x48
};

// CXBitmap(CWindow*) 0x100145b0, CXBitmap(CWindow*, CXString) 0x10014630 (the name freed, nothing loaded),
// CXBitmap(CWindow*, CGraphicsObject*) 0x10014690 (the object not read), CTarga(CWindow*) 0x100e0820: each the
// CGraphicsObject(CWindow*) ctor and the class's two vtables
EmptyGfxRiwc emptyGfxRiwc(const void* window);
// CXBitmap(CXBitmap&) 0x100146b0: CGraphicsObject(the source's +0x24), nothing else copied
EmptyGfxRiwc xbitmapCopyRiwc(const EmptyGfxRiwc& src);
// CXBitmap::Load(CFile*) 0x10014700: CGraphicsObject::Load(CFile*) 0x1002f700, +8 returned
int32_t xbitmapLoadFileRiwc(const EmptyGfxRiwc& o);
// CXBitmap::Load(CXString) 0x10014710: CGraphicsObject::Load(CXString) 0x1002f710: with a window whose screen (+0x70)
// is made, Convert(the screen's +0x48) 0x1002de70, which on an object without pixels only sets +0x48; +8 returned.
// screenBpp < 0: no window or no screen
int32_t xbitmapLoadNameRiwc(EmptyGfxRiwc& o, int32_t screenBpp);
// CXBitmap::Save(CXString, compression) 0x100990a0 (folded with CMC_Runner::toDebug: the name freed) and
// Save(CFile*, compression) 0x100cc5b0 (a bare RET 8, folded with CTarga's and six others): nothing
inline void xbitmapSaveRiwc() {}
// CTarga::Save(CXString, compression) 0x100e0b90: a CFile, Open(name, mode 6, +0x24): "w+", the file emptied; +8 =
// (Open gave 0); opened: vt 0xc0 Save(CFile*, compression) 0x100cc5b0 writes nothing, Close (+8 = its +8, 0). so an
// empty file under the name and +8 0 either way. `path` is the vfs path CFile::Open resolves the name to
void targaSaveRiwc(EmptyGfxRiwc& o, const std::string& path);

}
