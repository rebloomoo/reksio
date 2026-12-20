// risp's CImage saves (image_save_risp.h)
#include "objects/image_save_risp.h"

#include "formats/compression.h"
#include "formats/image.h"
#include "objects/image.h"
#include "platform/vfs.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace bloomoo::objects {

namespace {
void put(std::string& out, uint32_t v, int n) {
    for (int i = 0; i < n; i++) out.push_back((char)((v >> (8 * i)) & 0xff));
}

// +0x54 as bytes: the 16 bit pixels the port keeps
std::vector<uint8_t> dataBytes(const formats::Bitmap& b) {
    std::vector<uint8_t> v;
    const size_t n = (size_t)b.w * b.h;
    v.reserve(n * 2);
    for (size_t i = 0; i < n; i++) {
        const uint16_t p = i < b.px.size() ? b.px[i] : 0;
        v.push_back((uint8_t)(p & 0xff));
        v.push_back((uint8_t)(p >> 8));
    }
    return v;
}

// Compress's new[] put at +0x54 / +0xbc, the old buffer freed: the image reads the coded bytes as its pixels (alpha)
// from then on. what lies past the coded size is the heap's: read as 0
std::shared_ptr<formats::Bitmap> withCoded(const formats::Bitmap& b, const std::vector<uint8_t>* px,
                                           const std::vector<uint8_t>* alpha) {
    auto nb = std::make_shared<formats::Bitmap>(b);
    const size_t n = (size_t)b.w * b.h;
    if (px) {
        nb->px.assign(n, 0);
        for (size_t i = 0; i < n && 2 * i < px->size(); i++) {
            const uint16_t hi = 2 * i + 1 < px->size() ? (uint16_t)((*px)[2 * i + 1] << 8) : 0;
            nb->px[i] = (uint16_t)((*px)[2 * i] | hi);
        }
    }
    if (alpha) {
        nb->alpha.assign(n, 0);
        for (size_t i = 0; i < n && i < alpha->size(); i++) nb->alpha[i] = (*alpha)[i];
    }
    return nb;
}
}

std::string imageSaveDataRisp(Image& im, int compression) {
    static const formats::Bitmap none;
    const formats::Bitmap& b = im.bitmap() ? *im.bitmap() : none;
    const uint32_t w = (uint32_t)b.w, h = (uint32_t)b.h;
    const uint32_t alphaSize = b.hasAlpha() ? w * h : 0;
    std::vector<uint8_t> data = dataBytes(b);
    std::vector<uint8_t> alpha = b.alpha;
    alpha.resize(alphaSize, 0);
    std::string out;
    out.append("PIK", 3);
    out.push_back('\0');
    put(out, w, 4);
    put(out, h, 4);
    put(out, 16, 4);
    put(out, (uint32_t)data.size(), 4);
    put(out, 0, 4);
    put(out, (uint32_t)compression, 4);
    put(out, alphaSize, 4);
    put(out, (uint32_t)im.x, 4);
    put(out, (uint32_t)im.y, 4);
    if (compression == 1) {
        data = formats::rleCompressRisp(data, (int)data.size());
        im.setBitmapRef(withCoded(b, &data, nullptr), im.bitmapOwned());
    }
    out.append(data.begin(), data.end());
    out.append(alpha.begin(), alpha.end());
    return out;
}

std::string imageSave3DataRisp(Image& im, int compression) {
    static const formats::Bitmap none;
    const formats::Bitmap& b = im.bitmap() ? *im.bitmap() : none;
    const uint32_t w = (uint32_t)b.w, h = (uint32_t)b.h;
    const bool hasAlpha = b.hasAlpha();
    std::vector<uint8_t> data = dataBytes(b);
    std::vector<uint8_t> alpha = b.alpha;
    alpha.resize(hasAlpha ? (size_t)w * h : 0, 0);
    if (compression == 1) {
        data = formats::rleCompressRisp(data, (int)data.size());
        if (hasAlpha) alpha = formats::rleCompressRisp(alpha, (int)alpha.size());
        im.setBitmapRef(withCoded(b, &data, hasAlpha ? &alpha : nullptr), im.bitmapOwned());
    }
    std::string out;
    out.append("NVI", 3);
    out.push_back('\0');
    put(out, w, 2);
    put(out, h, 2);
    put(out, 16, 1);
    put(out, (uint32_t)data.size(), 4);
    put(out, (uint32_t)alpha.size(), 4);
    put(out, (uint32_t)im.x, 2);
    put(out, (uint32_t)im.y, 2);
    put(out, (uint32_t)compression, 4);
    out.append(12, '\0');
    out.append(data.begin(), data.end());
    out.append(alpha.begin(), alpha.end());
    return out;
}

void imageSaveFileRisp(Image& im, const std::string& path, int compression) {
    // the vfs write is the open and the write in one: a path it cannot write leaves no file
    platform::vfs().write(path, imageSaveDataRisp(im, compression));
}

}
