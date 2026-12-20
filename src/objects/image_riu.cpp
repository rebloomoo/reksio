// riu's own IMAGE code (RiU-piklib71/PIKLIB71.dll, read with rea ghidra through the u7 job server): CMC_Image::done.
// the rest of the IMAGE family is the shared image.cpp
#include "objects/image.h"

#include <cstdio>

#include "engine/engine.h"
#include "engine/window_riu.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/freedgfx.h"
#include "objects/sequence.h"

namespace bloomoo::objects {

// CMC_Image::done 0x10054280 (listing): CMC_Object::done 0x1005e5c0 first; then with a CImage (+0x44):
// CMC_Scene::getUnit, its vt 0x7c (CUnit6::getResourcesManager 0x1009f860) whose result is not used, Visible(0)
// (vt 0x40), CRefreshScreen::operator>> 0x1008c490; then the CImage is deleted (vt 0 with 1) whoever else holds
// it, and +0x44 = 0. no CResourcesManager::remove and no removeCollisionsMonitoring. a CImage the scene's
// resources gave another IMAGE too (the ctor 0x10052830 shares one per file name) is freed under that one: the
// port keeps it and marks it (freedgfx.h), so strict stops at the first read the dll makes through it
// CImage::Load(CXString, bool) 0x10028c50 (listing): no name test, every file is opened as a PIK through CFile::Open
// 0x1001bf50 and read by Load(CFile*) (vt 0x5c, 0x10028a60); no JPEG branch
bool imageNameIsImgRiu(const std::string&) { return true; }

// 0x10028c50: a file CFile::Open does not find and no big file at the window's +0x6c (0x10028de1) sets +8 = 0x7d0
// (0x10028e78); any +8 then goes to CWindow::QuitOnError 0x100a52f0 (0x10028f89) with a copy of the name alone
// (0x10028f27..0x10028f85: a CXString of the parameter's +0x54 / +0x58, the same the success path hands to
// setFileName at 0x10028ec8); "CImage -> " (0x100f2378) only goes into a local on the success path. the load goes
// on. QuitOnError is riu-core's (window_riu.cpp): stderr, then the box, then the call goes on, as the dll's
void imageFileMissingRiu(const std::string& name) {
    engine::quitOnErrorRiu(2000, name);
}

void imageDoneRiu(Image& im) {
    im.Object::done();
    if (!im.hasImg_) return;
    Image* p = im.img_;
    touchFreedGfx(p, "CMC_Image::done 0x10054280 (Visible of a CImage already deleted)");
    p->visible = false;
    auto* en = im.eng();
    if (en) en->canvas().remove(p);
    UnitResources* ur = en ? &unitResources(*en) : nullptr;
    const bool shared = (p != &im) || !p->holders_.empty() || (ur && ur->contains(p));
    if (shared) {
        p->deletedByDll = true;
    } else {
        p->dieAsImage();
    }
    im.leaveImage();
}

// ~CMC_Image 0x10053190: with +0x4d the mouse listener goes (the shared dtor does that), then removeCollisionsMonitoring
// 0x10053c20 (the scene's vt 0xa4 with +0x44 and the observer), Visible(0) of +0x44 (vt 0x40, no null test) and the
// screen's operator>>; a clone (CMC_Object +0x1c, set by CMC_Object::clone 0x1005faa0) deletes +0x44. CMC_Scene::unload
// 0x10064d90 deletes the scene's objects through vt 0 (0x10064e3c) with no done before it; done 0x10054280 leaves
// +0x44 0, and this Visible through it would fault. the port runs a scene's done first (its own order), so here a
// done IMAGE has nothing left to do
void imageDtorRiu(Image& im) {
    if (!im.hasImg_) return;
    Image* p = im.img_;
    im.removeCollisionsMonitoring();
    touchFreedGfx(p, "~CMC_Image 0x10053190 (Visible of a CImage already deleted)");
    p->visible = false;
    if (auto* en = im.eng()) en->canvas().remove(p);
}

// CImage::Save3(CFile*, _compression) 0x10029300 (listing): +0x8c = w * h when there is alpha (+0x9c), else 0; a
// 0x25 byte header written as one block: "NVI\0", w and h as shorts (+0x28 / +0x2c), the depth byte (+0x38), the
// data size (__get_data_size 0x100028f0 of the size and depth, also kept at +0xa8) at +9, the alpha size at +0xd,
// x and y as shorts (+0x74 / +0x78) at +0x11 / +0x13, the compression argument at +0x15 and twelve zero bytes; then
// the data and, with a size above 0, the alpha. Load3 0x100290f0 reads the same block. unreachable in riu: only
// the CImage vtable's slot 0xa4 (0x100b4cdc) and the export table name it
std::string imageSave3DataRiu(const Image& im, int compression) {
    static const formats::Bitmap none;
    const formats::Bitmap& b = im.bmp_ ? *im.bmp_ : none;
    const uint32_t w = (uint32_t)b.w, h = (uint32_t)b.h;
    const uint32_t alphaSize = b.hasAlpha() ? w * h : 0;
    const uint32_t dataSize = w * h * 2;  // the 16 bit pixels the port keeps
    std::string out;
    auto put = [&](uint32_t v, int n) {
        for (int i = 0; i < n; i++) out.push_back((char)((v >> (8 * i)) & 0xff));
    };
    out.append("NVI", 3);
    out.push_back('\0');
    put(w, 2);
    put(h, 2);
    put(16, 1);
    put(dataSize, 4);
    put(alphaSize, 4);
    put((uint32_t)im.x, 2);
    put((uint32_t)im.y, 2);
    put((uint32_t)compression, 4);
    out.append(12, '\0');
    for (size_t i = 0; i < (size_t)w * h; i++) {
        uint16_t px = i < b.px.size() ? b.px[i] : 0;
        out.push_back((char)(px & 0xff));
        out.push_back((char)(px >> 8));
    }
    for (size_t i = 0; i < alphaSize; i++) out.push_back((char)(i < b.alpha.size() ? b.alpha[i] : 0));
    return out;
}

}
