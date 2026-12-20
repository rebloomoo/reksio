// CImageFile::Save(CGraphicsObject*, CXString, compression): N 0x100c2a70 / W 0x100c2af0 (the same with
// the addresses masked), riwc 0x10035440 (two separate ifs for "img" and "ann" where N has an else; no
// name is both, so the same result). unreachable in RiKN/RiKwA and in riwc: each body's only reference is
// the export table (N, W through their stubs; riwc 0x1012e134), and no exe imports it
#include "objects/imagefile.h"

#include "engine/paths.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/image.h"
#include "platform/vfs.h"
#include "script/xstring.h"

namespace bloomoo::objects {

namespace {

// CPath::GetExtension, lowered by CXString::Lower: what follows the last dot, when no slash comes after
// it (objects::setBackgroundFile reads the name the same way for CImageFile::Load)
std::string lowerExtension(const std::string& n) {
    size_t dot = n.rfind('.');
    if (dot == std::string::npos || n.find_first_of("\\/", dot) != std::string::npos) return "";
    return script::lower(n.substr(dot + 1));
}

// the object's vt 0xbc, Save(CXString, compression): an IMAGE's is CGraphicsObject::Save N 0x100bc040
// (Image::saveFile), an ANIMO's CAnimo::Save N 0x100acd30 (CFile::Open, then Save3 when it opened:
// formats::animoSaveFile over Animo::saveModel). the port keeps no CGraphicsObject for the other kinds
void objectSave(gfx::Drawable* o, const std::string& path, int compression) {
    if (auto* img = dynamic_cast<Image*>(o)) {
        img->saveFile(path, compression);
        return;
    }
    if (auto* an = dynamic_cast<Animo*>(o)) {
        formats::AnnSaveAnimo a = an->saveModel();
        formats::animoSaveFile(path, a, compression);
        return;
    }
    // a null object: the vt read through null
    if (strictMode())
        strictCrash(o ? "CImageFile::Save 0x100c2a70 (vt 0xbc of an object the port does not model as a CGraphicsObject)"
                      : "CImageFile::Save 0x100c2a70 (vt 0xbc of a null object)");
}

}  // namespace

// the name copied, CPath(name, +0x10), the extension lowered:
// - "img": a new CImage(+0x10, obj) (0x1dc bytes, riwc 0x1c0; CImage(CWindow*, CGraphicsObject*) N
//   0x100c1590, Image::fromObject), its vt 0xbc Save(name, compression), +0x14 = it (the one there
//   before is not deleted), 1
// - "ann": obj's own vt 0xbc Save(name, compression), +0x14 = obj, 5
// - anything else: 0, +0x14 as it was (no jpg or psd branch)
int ImageFile::Save(gfx::Drawable* obj, const std::string& name, int compression) {
    const std::string ext = lowerExtension(name);
    // CFile::Open(name, window) resolves the name as the window's files do
    const std::string path = engine::resolveFile(name, window ? window->fileDir() : "");
    if (ext == "img") {
        auto* src = dynamic_cast<Image*>(obj);
        if (!src) {
            // CGraphicsObject(window, object) N 0x100bd5a0 reads the object's fields: through null for
            // none; the port's fromObject takes an IMAGE's CImage only
            if (strictMode())
                strictCrash(obj ? "CImageFile::Save 0x100c2a70 (CImage(CWindow*, CGraphicsObject*) of a non-IMAGE object, not modelled)"
                                : "CImageFile::Save 0x100c2a70 (CImage(CWindow*, CGraphicsObject*) of a null object)");
            return 0;
        }
        std::shared_ptr<Image> img(Image::fromObject(window, *src));
        img->saveFile(path, compression);
        made.push_back(img);
        object = img.get();
        return 1;
    }
    if (ext == "ann") {
        objectSave(obj, path, compression);
        object = obj;
        return 5;
    }
    return 0;
}

}  // namespace bloomoo::objects
