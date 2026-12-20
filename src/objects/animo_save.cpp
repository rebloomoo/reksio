// the bridge from an ANIMO to the save model of formats/ann.h (AnnSaveAnimo, AnnSaveFrame): the CAnimo
// and its CFrames (+0x228) as CAnimo::Save3 N 0x100aa9b0 / W 0x100ab180 reads them, for the vt 0xbc save
// CImageFile::Save N 0x100c2a70 makes (objects/imagefile.cpp). unreachable in RiKN/RiKwA: nothing but the
// export table references CImageFile::Save, and no ANIMO method saves
#include "objects/animo.h"
#include "objects/behaviour.h"

#include <algorithm>
#include <cstring>

namespace bloomoo::objects {

namespace {

// a frame object's +0x44 as the port keeps it decoded: the 16 bit pixels in memory order, +0xc4 0
void decodedFrame(formats::AnnSaveFrame& f, const formats::Bitmap& b) {
    f.w = b.w;
    f.h = b.h;
    f.compression = 0;
    f.data.resize(b.px.size() * 2);
    for (size_t i = 0; i < b.px.size(); i++) {
        f.data[2 * i] = (uint8_t)(b.px[i] & 0xff);
        f.data[2 * i + 1] = (uint8_t)(b.px[i] >> 8);
    }
    f.sizeB8 = f.sizeBC = f.sizeC0 = (uint32_t)f.data.size();
    f.hasAlpha = b.hasAlpha();
    f.alpha = b.alpha;
}

}  // namespace

// the animo: +0x48 the depth Load3 read (16 before any load), +0x244 fps, +0x224 the flags, +0x4c the
// header's transparency byte, +0xf8 opacity, +0x248, +0x1f0 / +0x200 the texts, +0x1dc / +0x1e0 the event
// records as this player holds them, a ref's name the buffer SETFRAMENAME may have rewritten.
// a frame (CFrame, +0x228[i]): after Load3 (CFrame::LoadNew 0x10005916) +0x44 holds the file's bytes for
// the frame and +0xb0 its alpha bytes; CFrame::redraw N 0x100a7d00 decompresses in place only for
// compression 2 and 3, compression 4 draws through its own buffers (+0x124..), and Convert(16) changes
// nothing at depth 16. so an NVP frame of depth 16 and compression 0 or 4 holds the file's bytes whatever
// was drawn, and that is what the model takes. a compression 0 frame the port keeps only decoded (the
// web build's webp copy, a frame a filter or flip changed) holds those pixels, the same bytes. the rest
// (compression 2 / 3 or another depth, whose +0x44 depends on the draws; the PAK and old layouts; a
// changed compression 4 frame, which the dll packs again): a strict stop, otherwise the decoded pixels
// as compression 0
formats::AnnSaveAnimo Animo::saveModel() const {
    formats::AnnSaveAnimo a;
    const formats::AnnFile* file = data_ ? &data_->file : nullptr;
    a.bpp = file ? file->bpp : 16;
    a.fps = (uint32_t)fps;
    a.flags = flags;
    a.transparency = file ? file->transparency() : 0;
    a.opacity = opacity;
    a.word248 = randomFrames_;
    a.author = author_;
    a.description = description_;
    a.events = events();
    for (int e = 0; e < (int)a.events.size(); e++)
        for (int fr = 0; fr < (int)a.events[e].frames.size(); fr++) {
            auto& ref = a.events[e].frames[fr];
            if (ref.namePtr) ref.name = frameName(e, fr);
        }
    const int n = numImages();
    for (int i = 0; i < n; i++) {
        const formats::AnnImage& im = file->images[(size_t)i];
        formats::AnnSaveFrame f;
        f.w = im.w;
        f.h = im.h;
        f.x = imageX(i);
        f.y = imageY(i);
        f.bpp = im.packed.bpp;
        f.compression = im.compression;
        f.sizeB8 = f.sizeBC = f.sizeC0 = im.dataSize;
        f.count90 = im.extraCount;
        std::memcpy(f.m94, im.extra, sizeof f.m94);
        // the frame's CXObject name: risp's CFrame::LoadHeaderNew2 0x10003ee0 sets it from the header (NVI / NVP);
        // the NV+ header (LoadHeaderNew) and the PAK and old layouts leave it null
        if (file->layout == formats::AnnLayout::Nvp && file->header.size() > 2 && file->header[2] != '+') f.name = im.name;
        const bool changed = (own_ && i < (int)own_->images.size() && own_->images[(size_t)i]) ||
                             (own_ && own_->rotated.count(i)) || geoOf(own_, i);
        const bool asLoaded = file->layout == formats::AnnLayout::Nvp && im.packed.bpp == 16 &&
                              (im.compression == 0 || im.compression == 4);
        if (asLoaded && !changed && !im.packed.webp) {
            f.data = im.packed.data;
            f.hasAlpha = !im.packed.alpha.empty();
            f.alpha = im.packed.alpha;
        } else if (asLoaded && im.compression == 0) {
            const formats::Bitmap* b = frameBitmap(i);
            if (!b) b = imageBitmap(i);
            if (b) decodedFrame(f, *b);
        } else {
            if (strictMode()) strictCrash("CAnimo::Save3 0x100aa9b0 (a frame whose +0x44 the port does not keep)");
            const formats::Bitmap* b = imageBitmap(i);
            if (b) decodedFrame(f, *b);
        }
        a.frames.push_back(std::move(f));
    }
    return a;
}

}  // namespace bloomoo::objects
