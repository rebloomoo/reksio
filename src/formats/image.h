#pragma once
// decoded 16 bit (rgb565) bitmaps from img/ann/fnt files
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bloomoo::formats {

struct Bitmap {
    int w = 0, h = 0;
    std::vector<uint16_t> px;     // rgb565, w*h
    std::vector<uint8_t> alpha;   // w*h or empty when the file has no alpha
    bool hasAlpha() const { return !alpha.empty(); }
};

// compression ids from CGraphicsObject (+0xc4)
enum Compression { CompNone = 0, CompLzo = 2, CompLzoRle = 3, CompRle = 4, CompJpeg = 5 };

// a piece of a frame stored over an earlier frame's pixels (formats/webpframes.h): its own
// lossless webp at (x, y) in the frame, bytes [off, off + len) of the frame's data. `add`: it
// holds the difference to what is under it (each of r, g, b and alpha added, wrapping)
struct WebpPatch {
    int x = 0, y = 0, w = 0, h = 0;
    uint32_t off = 0, len = 0;
    bool add = false;
};

// a frame's stored pixel payload before decoding
struct PackedPixels {
    int w = 0, h = 0, bpp = 16, compression = 0;
    std::vector<uint8_t> data, alpha;
    // the PAK and old ann layouts: CAnimo::Convert runs on the frame as loaded, before the
    // DeCompress that CFrame::redraw N 0x100a7d00 does when the frame is drawn (convertFirst),
    // and not at all when the animo's +0xc4 is set (convert false)
    bool convertFirst = false;
    bool convert = true;
    // assetpack's webp copy (formats/webpframes.h): data is the frame's lossless webp
    // bitstream, already decoded and converted; compression and the rest stay the original's
    bool webp = false;
    uint8_t webpFlags = 0;  // kWebpFrame*
    // an ann frame kept against an earlier frame of the same file, `webpBase`: kWebpSame takes
    // its pixels as they are, kWebpDelta takes them moved by (webpDx, webpDy) and puts the
    // patches over them
    uint8_t webpMode = 0;  // kWebpKey, kWebpSame, kWebpDelta
    int webpBase = -1;
    int webpDx = 0, webpDy = 0;
    std::vector<WebpPatch> webpPatches;
};

// CGraphicsObject::__get_pixel_size 0x10002b2b / __get_data_size 0x1000244b
int pixelSize(int bpp);
int dataSize(int w, int h, int bpp);

// turns packed data into rgb565 + alpha in the dll's order:
// DeCompress 0x10001677, Convert(16) 0x10005bf0, DeCompressRLE2 0x100058f8
// a frame kept against another one (webpMode not kWebpKey) needs that one's pixels as `base`
Bitmap decodePixels(const PackedPixels& p, const Bitmap* base = nullptr);

// CGraphicsObject::_convert15to16 0x100016b8, done on 32 bit pairs like the original
void convert15to16(std::vector<uint16_t>& px);
// CGraphicsObject::_convert32to16 0x100079aa: n pixels of 3 bytes into a new 16 bit buffer
std::vector<uint8_t> convert32to16Bytes(const std::vector<uint8_t>& in, size_t n);

struct ImgFile {
    int x = 0, y = 0;
    PackedPixels packed;  // packed.compression: the file's, 2 for a size mismatch
    Bitmap bmp;
    int compression = 0;     // +0xc4 after the load: 4 for RLE kept packed, else 0
    uint32_t alphaSize = 0;  // +0xa0: the file's alpha size, w * h once decompressed
    uint32_t jpegSize = 0;   // +0xbc, compression 5 only
};

// CImage::Load(CFile*) 0x10006122 for PIK files only (what the tools take as a picture)
std::optional<ImgFile> loadImg(const std::string& data);
// CImage::Load(CFile*) N 0x100c1820 as a CImage reads any file: NVI (Load3), PIK, and any other
// magic through the old 0xc byte header
std::optional<ImgFile> loadCImage(const std::string& data);
// CImage::load(CXString) N 0x100c1aa0: the JPEG decoder on a file (nullopt: fopen failed), at the
// window's depth
std::optional<ImgFile> loadJpegFile(const std::optional<std::string>& file, int bpp);
// width x height from the file's header, nothing decoded; 0 when it is no picture
int64_t imgPixels(const std::string& data);

}
