// CImage(CWindow*, CMElement*) (port wave 9b)
#include "objects/image.h"
#include "engine/game.h"
#include "platform/vfs.h"

#include "script/cnv.h"

namespace bloomoo::objects {

// CImage(CWindow*, CMElement*) N 0x100c23d0 / W 0x100c2450 (masked the same): CGraphicsObject and
// CPlayable(window), name "", RELEASEAFTERUSE, FILENAME into +0x15c (the CPlayable's name). a name
// of length 0 ends there (no VISIBLE, +0x16d left 0). else PRELOAD's value empty or its bool 1:
// Load(name, 1) (0x10005a38); VISIBLE 1: the CPlayable's vt 0xa0 (CImage::show N 0x100c2170:
// isLoaded, +0x16c, 0 and a name: Load(name, 1) again; Visible(1)), else vt 0xa4 (CImage::hide N
// 0x100c21e0: releaseAfterUse, still the ctor's 0, would flush; Visible(0)); last +0x16d =
// RELEASEAFTERUSE. +0x16c is set by an IMG load without error only (CImage::Load N 0x100c1bb0),
// which is the load that also sets +0x14
std::unique_ptr<Image> Image::fromElement(Container* window, const script::CnvElement& e) {
    auto img = std::make_unique<Image>(window, nullptr);
    bool rau = e.getBool("RELEASEAFTERUSE");
    std::string file = e.get("FILENAME");
    bool preload = !file.empty() && (e.get("PRELOAD").empty() || e.getBool("PRELOAD"));
    img->initImage(file, preload, true);
    if (file.empty()) return img;
    if (e.getBool("VISIBLE")) {
        img->showPlayable(file);
    } else {
        img->setVisible(false);
    }
    img->releaseAfterUse = rau;
    return img;
}

// CImage(CWindow*, CGraphicsObject*) N 0x100c1590: CGraphicsObject(window, object) N 0x100bd5a0
// (the size, the data and alpha pointers shared, +0xc4, +0x154, the clip, +0x7c / +0x80 the
// object's GetPosition, the sizes, +0x90..+0xb0, +0xb4, +0x4c, +0xf8; the anchor and flips the
// base's 0), CPlayable(window), +0x14 "" (the copied name replaced). the port takes an IMAGE's
// CImage as the object, the one kind its only caller (CImageFile::Save's img branch) would hand
// it in a port of that function
std::unique_ptr<Image> Image::fromObject(Container* window, const Image& src) {
    auto img = std::make_unique<Image>(window, nullptr);
    img->selfLive_ = true;
    img->bmp_ = src.bmp_;
    img->data_ = src.data_;
    img->owned_ = false;
    img->comp_ = src.comp_;
    img->alphaSize_ = src.alphaSize_;
    img->visible = src.visible;
    img->clip = src.clip;
    img->x = src.x;
    img->y = src.y;
    img->opacity = src.opacity;
    img->alphaAsMask = src.alphaAsMask;
    img->gfxFileName_.clear();
    img->playName_.clear();
    return img;
}

// CGraphicsObject::Save(CXString, compression) N 0x100bc040 / W 0x100bc4c0: CFile, CFile::Open(name, +0x24)
// with mode 0x16; opened: vt 0xc0 Save(CFile*, compression) (body N 0x100bc120, graphicsSaveData) and
// Close. the vfs write is the open and the write in one: a path it cannot write leaves no file
void Image::saveFile(const std::string& path, int compression) const {
    // riu 0x10002b90 / 0x10038740: nothing is written (GameProfile::gfxSaveNone)
    if (engine::game().gfxSaveNone) return;
    static const formats::Bitmap none;
    // riu's CImage::Save(CXString, _compression) 0x10029410 (CFile::Open(name, 0x16), then vt 0x64 Save(CFile*)
    // 0x10029000 and Close): the same 0x28 byte header (the depth +0x38, its __get_pixel_size data size, +0x8c the
    // alpha size, the position +0x74 / +0x78) and the whole data, the clipping rect not read
    const gfx::Rect c = engine::game().imageSaveNoCrop ? gfx::Rect{} : clip;
    platform::vfs().write(path, graphicsSaveData(bmp_ ? *bmp_ : none, x, y, c, compression));
}

// CImage::show N 0x100c2170 (the CPlayable side, vt 0xa0; port-rikn-2 a function of its own): not loaded (vt 0xc,
// +0x16c) and a name (its +8 above 0): Load(name, 1) through the CGraphicsObject side's vt 0x11c; then Visible(1)
// (vt 0x7c). the object is as new on fromElement's call: Load's own Invalidate and Flush find nothing to undo
void Image::showPlayable(const std::string& name) {
    const bool loaded = !gfxFileName_.empty();
    if (!loaded && !name.empty()) initImage(name, true, true);
    setVisible(true);
}

}
