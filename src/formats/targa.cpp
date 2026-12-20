// riwc's CTarga (RiWC-Patched/BlooMooDLL.dll, decompile and listing read with rea ghidra): the CImageFile
// "tga" object a scene background can be
#include "formats/targa_riwc.h"
#include "engine/game_riwc.h"
#include "formats/image.h"
#include "objects/behaviour.h"
#include "platform/vfs.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <utility>

namespace bloomoo::formats {

// CTarga(CWindow*, CXString) 0x100e08a0 -> Load(CXString) 0x100e0a50 -> Load(CFile*) 0x100e09b0:
// - CFile::Read(+0x13c, 0x12): the 18 byte header (bytes the file does not have are the heap's: 0 here)
// - id length (+0x13c) 0: width = the short at 12, height the short at 14, depth the signed byte at
//   16 (+0x38, +0x3c, +0x48). depth 24 only: __get_data_size(size, 24) bytes allocated and read,
//   which in riwc is 2 * w * h (__get_pixel_size 0x1002a7e0 is always 2), then FlipH 0x1002e9d0
//   (vt 0x94): the rows swapped top for bottom, Width() * 2 bytes each
// - any other header: no pixels
// SetBackground draws it with Convert(16) 0x1002de70, whose __get_convert_code 0x1002a810 has no 24
// case: the bytes stay as they are and count as 16 bit pixels. a short read leaves the rest of the
// buffer as the heap had it (0 here). w or h below 0 is a negative allocation in the dll: a strict
// stop, no pixels here. out.px stays empty when there are no pixels
void targaLoadRiwc(const std::string& file, formats::Bitmap& out) {
    uint8_t h[18] = {};
    std::memcpy(h, file.data(), file.size() < 18 ? file.size() : 18);
    out = {};
    if (h[0] != 0) return;
    const int w = (int16_t)(h[12] | h[13] << 8);
    const int ht = (int16_t)(h[14] | h[15] << 8);
    const int depth = (int8_t)h[16];
    out.w = w;
    out.h = ht;
    if (depth != 24) return;
    if (w < 0 || ht < 0) {
        if (objects::strictMode()) objects::strictCrash("CTarga::Load 0x100e09b0 (negative size)");
        return;
    }
    const size_t bytes = (size_t)formats::dataSize(w, ht, 24);
    std::string data(bytes, '\0');
    if (file.size() > 18) std::memcpy(data.data(), file.data() + 18, std::min(bytes, file.size() - 18));
    // FlipH: row r and row h - 1 - r swapped for r < h / 2, rows of w * 2 bytes
    const size_t row = (size_t)w * 2;
    for (int r = 0; r < ht / 2; r++) {
        char* a = data.data() + row * r;
        char* b = data.data() + row * (ht - 1 - r);
        for (size_t i = 0; i < row; i++) std::swap(a[i], b[i]);
    }
    out.px.resize((size_t)w * ht);
    for (size_t i = 0; i < out.px.size() && 2 * i + 1 < data.size(); i++)
        out.px[i] = (uint16_t)((uint8_t)data[2 * i] | (uint8_t)data[2 * i + 1] << 8);
}

EmptyGfxRiwc emptyGfxRiwc(const void* window) {
    EmptyGfxRiwc o;
    o.window = window;
    return o;
}

EmptyGfxRiwc xbitmapCopyRiwc(const EmptyGfxRiwc& src) { return emptyGfxRiwc(src.window); }

int32_t xbitmapLoadFileRiwc(const EmptyGfxRiwc& o) { return o.error; }

int32_t xbitmapLoadNameRiwc(EmptyGfxRiwc& o, int32_t screenBpp) {
    // Convert: +0x44 is 0, so no __convert_bpp; +0x48 = the depth asked
    if (o.window && screenBpp >= 0) o.bpp = screenBpp;
    return o.error;
}

void targaSaveRiwc(EmptyGfxRiwc& o, const std::string& path) {
    // the vfs write is the open and the close: what it cannot write leaves +8 0 as a failed Open does
    platform::vfs().write(path, "");
    o.error = 0;
}

}
