#include "formats/image.h"

#include "engine/game.h"
#include "formats/compression.h"
#include "formats/jpeg.h"
#include "formats/reader.h"
#include "formats/webpframes.h"
#include "objects/behaviour.h"

#include <cstring>
#include "engine/game_riwc.h"
#include "formats/font.h"

namespace bloomoo::formats {

// CGraphicsObject::__get_pixel_size 0x10002b2b (jump table at 0x100b41a4); riwc 0x1002a7e0 is
// `mov eax, 2` whatever the depth
int pixelSize(int bpp) {
    if (engine::game().pixelSizeAlways2) return 2;
    switch (bpp) {
    case 15: case 16: return 2;
    case 24: return 3;
    case 32: return 4;
    default: return 1;
    }
}

// CGraphicsObject::__get_data_size 0x1000244b
int dataSize(int w, int h, int bpp) { return pixelSize(bpp) * w * h; }

// CGraphicsObject::_convert15to16 0x100016b8: (w*h)>>1 dwords in place, an odd last pixel
// is left alone. the mask keeps bit 15 of the low pixel, it lands on bit 0 of the high one
static void convert15to16Bytes(uint8_t* p, size_t pairs) {
    for (size_t i = 0; i < pairs; i++, p += 4) {
        uint32_t v;
        std::memcpy(&v, p, 4);
        v = (v & 0x1f001fu) | ((v & 0xffc0ffc0u) << 1);
        std::memcpy(p, &v, 4);
    }
}

// CGraphicsObject::_convert32to16 0x100079aa: a new buffer of n 16 bit pixels from 3 bytes each
// (b0 & 0xf8) << 8 | (b1 & 0xfc) << 3 | b2 >> 3; the char sign extension of b0 & 0xf8 falls off
// the 16 bits. the old buffer is not freed. what lies past a short buffer is the heap's, zero here
std::vector<uint8_t> convert32to16Bytes(const std::vector<uint8_t>& in, size_t n) {
    std::vector<uint8_t> out(n * 2);
    auto at = [&](size_t i) -> uint8_t { return i < in.size() ? in[i] : 0; };
    for (size_t i = 0; i < n; i++) {
        uint8_t b0 = at(3 * i), b1 = at(3 * i + 1), b2 = at(3 * i + 2);
        uint16_t v = (uint16_t)((((int16_t)(int8_t)(b0 & 0xf8) << 5 | (b1 & 0xfc)) * 8) | (b2 >> 3));
        out[2 * i] = (uint8_t)v;
        out[2 * i + 1] = (uint8_t)(v >> 8);
    }
    return out;
}

void convert15to16(std::vector<uint16_t>& px) {
    size_t pairs = px.size() >> 1;
    for (size_t i = 0; i < pairs; i++) {
        uint32_t v = (uint32_t)px[2 * i] | ((uint32_t)px[2 * i + 1] << 16);
        v = (v & 0x1f001fu) | ((v & 0xffc0ffc0u) << 1);
        px[2 * i] = (uint16_t)v;
        px[2 * i + 1] = (uint16_t)(v >> 16);
    }
}

// CGraphicsObject::DeCompress 0x10001677, Convert 0x10005bf0 with the 16 bit screen,
// DeCompressRLE2 0x100058f8, in that order (img load: CImage::Load 0x100c1820 calls
// DeCompress then CGraphicsObject::Load(CFile*) 0x100019e2, which only returns +8; Convert comes
// from CGraphicsObject::Load(CXString) 0x10007a31, reached through CImage::Load(CXString, bool)
// 0x10005a38 on the ".IMG" path when its bool is set)
Bitmap decodePixels(const PackedPixels& p, const Bitmap* base) {
    Bitmap b;
    b.w = p.w;
    b.h = p.h;
    if (p.webp) {
        // assetpack's copy: the stages below were run when it was packed
        if ((p.webpFlags & kWebpFrameRleNoAlpha) && objects::strictMode())
            objects::strictCrash("CRLECompression::__decompresschar 0x100f4da0 (no alpha)");
        if (!(p.webpFlags & kWebpFramePixels)) return b;
        if (p.webpMode == kWebpKey)
            decodeWebpFrame(p.data.data(), p.data.size(), p.w, p.h, p.webpFlags & kWebpFrameAlpha, b);
        else if (base && !decodeWebpDelta(p, *base, b)) {
            b.px.clear();
            b.alpha.clear();
        }
        return b;
    }
    std::vector<uint8_t> data = p.data;
    std::vector<uint8_t> alpha = p.alpha;
    int comp = p.compression;
    int bpp = p.bpp;
    int alphaSize = (int)p.alpha.size();  // +0xa0

    // Convert(16) as the PAK and old ann layouts run it: on the frame as loaded, before the
    // DeCompress of CFrame::redraw N 0x100a7d00; skipped when the animo's +0xc4 is set
    auto convert16 = [&]() {
        if (bpp != 16 && !data.empty() && 3 < p.h * p.w) {
            if (bpp == 15) {
                size_t pairs = ((size_t)p.w * p.h) >> 1;
                pairs = std::min(pairs, data.size() / 4);
                convert15to16Bytes(data.data(), pairs);
                bpp = 16;
            } else if (bpp == 32) {
                data = convert32to16Bytes(data, (size_t)p.w * p.h);
                bpp = 16;
            }
        }
    };
    if (p.convertFirst && p.convert) convert16();

    // DeCompress
    if (comp == CompLzo || comp == CompLzoRle) {
        data = lzoBlockDecompress(p.data.data(), p.data.size());
        if (0 < alphaSize) {
            alpha = lzoBlockDecompress(p.alpha.data(), p.alpha.size());
            alphaSize = p.h * p.w;
        }
        comp = (comp != CompLzoRle) ? 0 : CompRle;
    }
    // comp 5 (JPEG::decompress 0x100011b3) is not ported, no game file uses it

    // Convert(16) N 0x100b8ad0: the 24/32 branch is not taken for a 16 bit screen; below that a
    // depth other than 16 with pixels and more than 3 of them goes to __convert_bpp N 0x100b4270,
    // whose __get_convert_code 0x1000438b has 15 -> 16 and 32 -> 16 (any other depth: code 0,
    // nothing done). it runs before the rle stage, on whatever the buffer holds
    if (!p.convertFirst) convert16();

    // DeCompressRLE2
    if (comp == CompRle) {
        int ds = dataSize(p.w, p.h, bpp);
        data = rleDecompress16(data.data(), data.size(), (size_t)std::max(ds, 0));
        if (p.alpha.empty() && objects::strictMode())
            objects::strictCrash("CRLECompression::__decompresschar 0x100f4da0 (no alpha)");
        if (!alpha.empty()) alpha = rleDecompress8(alpha.data(), alpha.size(), (size_t)p.w * p.h);
        alphaSize = p.w * p.h;
    }
    (void)alphaSize;

    size_t n = (size_t)p.w * (size_t)p.h;
    b.px.assign(n, 0);
    size_t m = std::min(n, data.size() / 2);
    for (size_t i = 0; i < m; i++) b.px[i] = (uint16_t)(data[2 * i] | (data[2 * i + 1] << 8));
    if (!alpha.empty()) {
        alpha.resize(n, 0);
        b.alpha = std::move(alpha);
    }
    return b;
}

// the CImage after CImage::Load(CFile*) and DeCompress, through Convert(16) (CGraphicsObject::
// Load(CXString) 0x10007a31, reached with the bool CImage::Load(CXString, bool) is given) to the
// bitmap. no DeCompressRLE2: nothing on a CImage's load path calls it (vt 0x44 is reached only
// through unpack vt 0x2c from the rotation kernels and from FlipH), so compression 3 and 4 stay
// packed, +0xc4 is 4 and the buffers hold the RLE bytes
static Bitmap imgBitmap(int w, int h, std::vector<uint8_t> data, std::vector<uint8_t> alpha, bool hasAlpha, int bpp) {
    Bitmap b;
    b.w = w;
    b.h = h;
    if (bpp != 16 && 3 < h * w) {
        if (bpp == 15) {
            size_t pairs = ((size_t)w * h) >> 1;
            pairs = std::min(pairs, data.size() / 4);
            convert15to16Bytes(data.data(), pairs);
        } else if (bpp == 32) {
            data = convert32to16Bytes(data, (size_t)w * h);
        }
    }
    size_t n = (size_t)std::max(w, 0) * (size_t)std::max(h, 0);
    b.px.assign(n, 0);
    size_t m = std::min(n, data.size() / 2);
    for (size_t i = 0; i < m; i++) b.px[i] = (uint16_t)(data[2 * i] | (data[2 * i + 1] << 8));
    if (hasAlpha) {
        // a plane shorter than w * h: what lies past it is the heap's, zero here
        alpha.resize(std::max(n, alpha.size()), 0);
        b.alpha = std::move(alpha);
    }
    return b;
}

// CGraphicsObject::DeCompress N 0x100bae80 on the loaded CImage: 2 and 3 lzo (CLZWCompression2)
// the pixels and, when +0xa0 > 0, the alpha (+0xa0 then w * h), +0xc4 = 0 for 2, 4 for 3.
// 5: JPEG(data, +0xbc) (the in memory ctor N 0x100c2d20 writes +0xbc bytes of the buffer to a
// temporary file and decodes that), the buffer freed, +0xbc = 0, JPEG::decompress(+0x48) the new
// pixels, the alpha lzo when +0xa0 > 0 (+0xa0 = w * h), +0xc4 = 0. +0x38 / +0x3c stay the
// header's, whatever size the JPEG has
static void imgDecompress(ImgFile& f, std::vector<uint8_t>& data, std::vector<uint8_t>& alpha) {
    int comp = f.compression;
    // ric 0x1002b7b0 knows only 2 and 3: a compression 5 picture keeps its packed bytes and +0xc4 5
    // (RiC ships none)
    if (comp == CompJpeg && engine::game().deCompressNoJpeg) return;
    if (comp == CompJpeg) {
        std::string bytes((const char*)data.data(), std::min<size_t>(data.size(), f.jpegSize));
        if (f.jpegSize > data.size()) {
            // fwrite reads on past the buffer into the heap
            if (objects::strictMode()) objects::strictCrash("JPEG::JPEG(char*, long) 0x100c2d20 (size past the data)");
            bytes.resize(f.jpegSize, '\0');
        }
        JpegImage j = jpegDecompress(bytes, f.packed.bpp);
        if (j.failed && objects::strictMode()) objects::strictCrash("JPEG::decompress 0x100c2e50 (error_exit)");
        data = std::move(j.pixels);
        f.jpegSize = 0;
        if (0 < (int32_t)f.alphaSize) {
            alpha = lzoBlockDecompress(alpha.data(), alpha.size());
            f.alphaSize = (uint32_t)(f.packed.h * f.packed.w);
        }
        f.compression = 0;
        return;
    }
    if (comp == CompLzo || comp == CompLzoRle) {
        data = lzoBlockDecompress(data.data(), data.size());
        if (0 < (int32_t)f.alphaSize) {
            alpha = lzoBlockDecompress(alpha.data(), alpha.size());
            f.alphaSize = (uint32_t)(f.packed.h * f.packed.w);
        }
        f.compression = comp != CompLzoRle ? 0 : CompRle;
    }
}

// CImage::Load(CFile*) N 0x100c1820 (lst), a magic neither "PIK" nor "NVI": Seek(0x28, current)
// past the 0x28 bytes already read, then a 0xc byte header at 0x50: i16 width (+0x38, +0x40), i16
// height (+0x3c), and the low nibble of byte 0xa as the depth code, 2 / 4 / 8 -> 15 / 16 / 24
// (any other leaves +0x48 at the ctor's 0). the alpha size stays 0 (the w * h branch behind a
// test of bit 10 after "& 0xf" is never taken), the position, +0xbc and +0xc4 keep the ctor's 0.
// the pixels are file length - 0x28 bytes read from 0x5c, and a size other than the data size
// turns +0xc4 to 2 (lzo) as for PIK
static std::optional<ImgFile> loadOldImg(const std::string& file) {
    ImgFile f;
    if (file.size() < 0x5c) {
        // the 0xc byte read comes up short: the rest of the header is the stack's
        if (objects::strictMode()) objects::strictCrash("CImage::Load(CFile*) 0x100c1820 (short old header)");
    }
    auto at = [&](size_t i) -> uint8_t { return i < file.size() ? (uint8_t)file[i] : 0; };
    f.packed.w = (int16_t)(at(0x50) | (at(0x51) << 8));
    f.packed.h = (int16_t)(at(0x52) | (at(0x53) << 8));
    int code = at(0x5a) & 0xf;
    int bpp = code == 2 ? 15 : code == 4 ? 16 : code == 8 ? 24 : 0;
    f.packed.bpp = bpp;
    int64_t size = (int64_t)file.size() - 0x28;
    if (file.size() > 0x5c) f.packed.data.assign(file.begin() + 0x5c, file.end());
    // fread stops at the end of the file: the last 0x34 bytes of the new[] are never written
    f.packed.data.resize((size_t)std::max<int64_t>(size, 0), 0);
    if (size != dataSize(f.packed.w, f.packed.h, bpp)) f.packed.compression = CompLzo;
    f.compression = f.packed.compression;
    std::vector<uint8_t> px = f.packed.data, al;
    imgDecompress(f, px, al);
    f.bmp = imgBitmap(f.packed.w, f.packed.h, std::move(px), std::move(al), false, bpp);
    return f;
}

// CImage::Load3 N 0x100c1e70 (lst; W 0x100c1ef0 the same), "NVI" files: CImage::Load(CFile*)
// seeks back to 0 and reads a 0x25 byte header: i16 width at 4 (+0x38), i16 height at 6 (+0x3c),
// the u8 depth at 8 taken as it is (+0x48), u32 packed size at 9 (+0xbc, +0xc0), u32 alpha size
// at 0xd (+0xa0), i16 x at 0x11, i16 y at 0x13, u32 compression at 0x15 (+0xc4). the pixels go to
// new[data size] (+0xb8), packed size bytes read into it; an alpha size above 0 reads the plane.
// compression 0: nothing more; 2: CLZWCompression (not CLZWCompression2) on the pixels and, with
// a plane, on it (+0xa0 = w * h), then 0; any other stays as it is: no DeCompress on this path
static std::optional<ImgFile> loadNviImg(const std::string& file) {
    ImgFile f;
    if (file.size() < 0x25 && objects::strictMode())
        objects::strictCrash("CImage::Load3 0x100c1e70 (short header)");
    auto at = [&](size_t i) -> uint8_t { return i < file.size() ? (uint8_t)file[i] : 0; };
    auto u32 = [&](size_t i) { return (uint32_t)at(i) | ((uint32_t)at(i + 1) << 8) | ((uint32_t)at(i + 2) << 16) | ((uint32_t)at(i + 3) << 24); };
    f.packed.w = (int16_t)(at(4) | (at(5) << 8));
    f.packed.h = (int16_t)(at(6) | (at(7) << 8));
    int bpp = at(8);
    f.packed.bpp = bpp;
    uint32_t packedSize = u32(9);
    uint32_t alphaSize = u32(0xd);
    f.x = (int16_t)(at(0x11) | (at(0x12) << 8));
    f.y = (int16_t)(at(0x13) | (at(0x14) << 8));
    f.compression = f.packed.compression = (int32_t)u32(0x15);
    f.alphaSize = alphaSize;
    int ds = dataSize(f.packed.w, f.packed.h, bpp);
    size_t pos = 0x25;
    // risp (game().fileRead): Load3 0x10023f80's Read(0x25) and the block reads through its CFile::Read
    OpenReader open(file);
    Reader& r = open.r();
    if (r.onFile()) (void)r.bytes(0x25);
    auto take = [&](size_t n) {
        std::vector<uint8_t> v;
        if (r.onFile()) {
            const size_t at = r.pos(), rest = r.size() - std::min(at, r.size());
            v = r.read((int32_t)std::min<size_t>(n, 0x7fffffff), std::min(n, rest), "CImage::Load3 0x10023f80 (fread)");
            v.resize(r.pos() - at);
            return v;
        }
        if (pos < file.size()) v.assign(file.begin() + (std::ptrdiff_t)pos, file.begin() + (std::ptrdiff_t)std::min(file.size(), pos + n));
        pos += n;
        return v;
    };
    if (r.onFile() && (int32_t)packedSize < 0) {
        // new(packed size) of 2 GB or more, then a Read of a negative count into what it gave
        if (objects::strictMode()) objects::strictCrash("CImage::Load3 0x10023f80 (a packed size of 2 GB or more)");
        packedSize = 0;
    }
    std::vector<uint8_t> px = take(packedSize);
    // more packed bytes than the data size run over the new[]
    if ((int64_t)packedSize > (int64_t)ds && objects::strictMode())
        objects::strictCrash("CImage::Load3 0x100c1e70 (packed size above the data size)");
    if (px.size() < (size_t)std::max(ds, 0)) px.resize((size_t)std::max(ds, 0), 0);
    std::vector<uint8_t> al;
    bool hasAlpha = 0 < (int32_t)alphaSize;
    if (hasAlpha) {
        al = take(alphaSize);
        al.resize(alphaSize, 0);
    }
    // risp's Load3 0x10023f80 has no decompress branch: the blocks stay as read (GameProfile::nviNoLzw)
    if (f.compression == CompLzo && !engine::game().nviNoLzw) {
        px = lzwDecompress(px.data(), px.size());
        if (hasAlpha) {
            f.alphaSize = (uint32_t)(f.packed.w * f.packed.h);
            al = lzwDecompress(al.data(), al.size());
        }
        f.compression = 0;
    } else if (f.compression == 0 || engine::game().nviNoLzw) {
        // risp writes +0xd0 / +0xcc with the packed size before the compression test too
        f.jpegSize = packedSize;
    }
    f.packed.data = px;
    f.bmp = imgBitmap(f.packed.w, f.packed.h, std::move(px), std::move(al), hasAlpha, bpp);
    return f;
}

// CImage::Load(CFile*) 0x100c1820 (N 0x100c1820): 0x28 byte header, "NVI" goes to CImage::Load3
// and any other magic to the old 0xc byte layout (loadOldImg). the pixel size is the file length minus the header and the alpha, the header's +0x10 is
// only kept for jpeg
int64_t imgPixels(const std::string& file) {
    size_t at = isWebpImg(file) ? 12 : 0;
    if (file.size() < at + 0x28 || std::memcmp(file.data() + at, "PIK", 4) != 0) return 0;
    const uint8_t* p = (const uint8_t*)file.data() + at;
    int64_t w = (int32_t)rd32le(p + 4), h = (int32_t)rd32le(p + 8);
    return w > 0 && h > 0 ? w * h : 0;
}

// CImage::load(CXString) N 0x100c1aa0 (lst; W 0x100c1b20 the same): JPEG(path) N 0x100c2c90,
// +0xc4 = 0, +0x48 = the window's depth, +0x44 = JPEG::decompress(that depth), +0x38 / +0x3c =
// the decoder's output size; the position, the alpha and the file name are not touched, and it
// returns 0. a file fopen cannot open leaves the JPEG object unset: the dll decodes garbage
std::optional<ImgFile> loadJpegFile(const std::optional<std::string>& file, int bpp) {
    ImgFile f;
    if (!file) {
        if (objects::strictMode()) objects::strictCrash("JPEG::JPEG(char*) 0x100c2c90 (no file)");
        return f;
    }
    JpegImage j = jpegDecompress(*file, bpp);
    if (j.failed && objects::strictMode()) objects::strictCrash("JPEG::decompress 0x100c2e50 (error_exit)");
    f.packed.w = j.width;
    f.packed.h = j.height;
    f.packed.bpp = bpp;
    f.bmp = imgBitmap(j.width, j.height, std::move(j.pixels), {}, false, bpp);
    return f;
}

std::optional<ImgFile> loadCImage(const std::string& file) {
    // the 0x28 byte read of a shorter file leaves the rest of the header the stack's; the NVI
    // path only needs the magic
    if (!isWebpImg(file)) {
        if (file.size() >= 4 && std::memcmp(file.data(), "NVI", 4) == 0) return loadNviImg(file);
        if (file.size() >= 0x28 && std::memcmp(file.data(), "PIK", 4) != 0) return loadOldImg(file);
    }
    return loadImg(file);
}

std::optional<ImgFile> loadImg(const std::string& file) {
    // assetpack's webp copy keeps the header and the original's size, the pixels follow it
    bool webp = isWebpImg(file);
    std::string head = webp ? file.substr(12, 0x28) : std::string();
    const std::string& data = webp ? head : file;
    if (data.size() < 0x28 || std::memcmp(data.data(), "PIK", 4) != 0) return std::nullopt;
    size_t fileSize = webp ? rd32le((const uint8_t*)file.data() + 8) : data.size();
    OpenReader open(data);
    Reader& r = open.r();
    ImgFile f;
    r.skip(4);
    f.packed.w = r.i32();         // +0x04 -> +0x38
    f.packed.h = r.i32();         // +0x08 -> +0x3c
    int bpp = r.i32();            // +0x0c -> +0x48
    uint32_t jpegSize = r.u32();  // +0x10 -> +0xbc when jpeg
    r.skip(4);                    // +0x14
    f.packed.compression = r.i32();   // +0x18 -> +0xc4
    uint32_t alphaSize = r.u32();     // +0x1c -> +0xa0
    f.x = r.i32();                // +0x20 -> +0x7c
    f.y = r.i32();                // +0x24 -> +0x80
    // ric 0x1002f870 reads neither +0x10 nor +0x18: only the size test below sets the compression (ric-img)
    if (engine::game().imgHeaderNoCompression) f.packed.compression = 0;
    // risp 0x100239f0 (GameProfile::imgPikRaw): no compression, no size test
    const bool raw = engine::game().imgPikRaw;
    if (raw) f.packed.compression = 0;
    if (f.packed.compression == CompJpeg) f.jpegSize = jpegSize;
    if (bpp == 2) bpp = 15;
    else if (bpp == 4) bpp = 16;
    else if (bpp == 8) bpp = 24;
    f.packed.bpp = bpp;
    int64_t size = (int64_t)fileSize - (int64_t)alphaSize - 0x28;
    if (size < 0) size = 0;  // the dll's new[] would fail here
    if (raw) size = std::max(dataSize(f.packed.w, f.packed.h, bpp), 0);
    // risp: CFile::Read of the data size, then of the alpha size; a short file leaves the rest of each new[] buffer
    // as it was (0 here)
    if (!webp) {
        f.packed.data = r.bytes((size_t)size);
        if (alphaSize && r.onFile() && (int32_t)alphaSize < 0) {
            // risp 0x100239f0: +0xac = the size, new(size) of 2 GB or more, then Read(+0xbc, +0xac): a negative
            // count, fread of the rest of the file into what the new gave
            if (objects::strictMode()) objects::strictCrash("CImage::Load 0x100239f0 (an alpha size of 2 GB or more)");
        } else if (alphaSize) {
            f.packed.alpha = r.bytes(alphaSize);
        }
    }
    if (!raw && size != dataSize(f.packed.w, f.packed.h, bpp) && f.packed.compression == 0)
        f.packed.compression = CompLzo;
    f.compression = f.packed.compression;
    f.alphaSize = alphaSize;
    if (webp) {
        f.packed.webp = true;
        f.packed.webpFlags = (uint8_t)file[kWebpImgHead - 1];
        f.packed.data.assign(file.begin() + (std::ptrdiff_t)kWebpImgHead, file.end());
        // assetpack ran the stages when it packed (no game file is RLE)
        f.bmp = decodePixels(f.packed);
        if (f.compression == CompLzo || f.compression == CompLzoRle) {
            if (0 < (int32_t)f.alphaSize) f.alphaSize = (uint32_t)(f.packed.h * f.packed.w);
            f.compression = f.compression == CompLzoRle ? CompRle : 0;
        }
        return f;
    }
    std::vector<uint8_t> px = f.packed.data, al = f.packed.alpha;
    imgDecompress(f, px, al);
    f.bmp = imgBitmap(f.packed.w, f.packed.h, std::move(px), std::move(al), alphaSize != 0, bpp);
    return f;
}

}

// ---- riwc and ric (PIKLIB8 decompiles the same as riwc's), from convert_riwc.cpp ----
// riwc's depth conversion (RiWC-Patched/BlooMooDLL.dll, decompile read with rea ghidra): __get_convert_code
// 0x1002a810, __convert_bpp 0x1002a850 and CGraphicsObject::Convert(int) 0x1002de70. all three unreachable in riwc: no
// reached function, vtable or script handler names them. rikn's are font.cpp's

namespace bloomoo::formats {

// __get_convert_code 0x1002a810: 15 to 16 is 1, 16 to 15 2, a depth to itself (15, 16) 3, anything else 0. no 32 bit
// source (rikn: 32 to 15 3, 32 to 16 4, the same depth 5)
int convertCodeRiwc(int from, int to) {
    if (from == 15) return to == 15 ? 3 : to == 16 ? 1 : 0;
    if (from == 16) return to == 15 ? 2 : to == 16 ? 3 : 0;
    return 0;
}

// __convert_bpp 0x1002a850: code 0 false; 1 _convert15to16 0x1001a7c0, 2 _convert16to15 0x1001a810 (the same pair
// kernels as rikn's, a do-while: 0 pairs runs 2^32 times), 3 nothing; true for every code but 0
bool convertBppRiwc(std::vector<uint8_t>& d, int w, int h, int from, int to) {
    const int code = convertCodeRiwc(from, to);
    const size_t pairs = (size_t)(uint32_t)(w * h) >> 1;
    if ((code == 1 || code == 2) && pairs == 0 && objects::strictMode())
        objects::strictCrash("CGraphicsObject::__convert_bpp 0x1002a850 (no pixel pair)");
    switch (code) {
    case 0: return false;
    case 1: convert15to16Pairs(d, pairs); break;
    case 2: convert16to15Bytes(d, pairs); break;
    default: break;
    }
    return true;
}

// CGraphicsObject::Convert(int depth) 0x1002de70: a depth other than the object's, with pixels and more than 3 of
// them, goes through __convert_bpp(bpp, depth); +0x48 = depth afterwards whatever it answered (also
// without a conversion). rikn's Convert has the 24 / 32 bit window branch (15 to 16), converts only below 24 and keeps
// +0x48 when __convert_bpp gives false
void convertStripRiwc(std::vector<uint8_t>& d, int w, int h, int& bpp, int depth) {
    if (bpp != depth && !d.empty() && 3 < h * w) convertBppRiwc(d, w, h, bpp, depth);
    bpp = depth;
}

}
