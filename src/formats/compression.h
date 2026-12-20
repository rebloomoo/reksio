#pragma once
// decompressors used by img/ann (CLZWCompression2 is lzo1x, CRLECompression)
#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::formats {

// CRLECompression(data, size) N 0x100f48a0 / W 0x100f4920: the CXObject members 0, +0x10 the size,
// +0x14 the data, the vtable. CRLECompression2::Compress N 0x100f4ef0 / W 0x100f4f70: 0, nothing
// packed. no reference but the export table (unreachable in RiKN/RiKwA)
struct RleCompression {
    int32_t size = 0;               // +0x10
    const uint8_t* data = nullptr;  // +0x14
    RleCompression(const uint8_t* d, int32_t n) : size(n), data(d) {}
};
// CRLECompression2(w, h, rows, data, size) N 0x100f4e30 / W 0x100f4eb0: the CXObject members 0,
// +0x18 w, +0x1c h, +0x20 the per row counts, +0x14 the data, +0x10 the size, the vtable; what
// Decompress N 0x100f4f00 reads (gfx/psd.cpp rleDecompress, which CPSD::Load inlines the use of).
// unreachable in RiKN/RiKwA: its caller CPSD::Load is unreachable (its row)
struct Rle2Compression {
    int32_t size = 0;                // +0x10
    const uint8_t* data = nullptr;   // +0x14
    int32_t w = 0, h = 0;            // +0x18, +0x1c
    const int16_t* rows = nullptr;   // +0x20
    Rle2Compression() = default;
    Rle2Compression(int32_t w_, int32_t h_, const int16_t* rows_, const uint8_t* data_, int32_t size_)
        : size(size_), data(data_), w(w_), h(h_), rows(rows_) {}
    static int32_t Compress() { return 0; }
};

// raw lzo1x stream. returns false on corrupt input. out is sized by the caller
bool lzo1xDecompress(const uint8_t* in, size_t inLen, std::vector<uint8_t>& out, size_t* consumed = nullptr);

// CLZWCompression2 block: u32 outSize, u32 inSize, lzo stream
std::vector<uint8_t> lzoBlockDecompress(const uint8_t* in, size_t inLen);

// a compressor's result: heapBits when some bits of it are malloc's (the code buffer's last byte),
// overrun when the dll wrote past the buffer it allocated (both strict stops)
struct Compressed {
    std::vector<uint8_t> bytes;
    bool heapBits = false;
    bool overrun = false;
};
// CLZWCompression::compress(&size) N 0x100fa290 / W 0x100faae0 on the object's data (+0x14) and size
// (+0x10): __compress N 0x100f9a90 into new[](size) (the header and the codes may run past it), then
// a new[] of the result's length with a copy. the bytes: u32 size, u32 the codes' bytes, u32 the
// code count + 1, the codes (9 to 16 bits, 0x100 a clear), as lzwDecompress reads them
Compressed lzwCompress(const uint8_t* data, uint32_t size);
// lzo1x compress N 0x1012ea30 / W 0x1012f2d0 (the inner loop N 0x1012e6c0 / W 0x1012ef60): the dll's embedded lzo1x_1, the codes
// lzo1xDecompress reads; returns the length (the dll's *out_len, its result is 0)
uint32_t lzo1xCompress(const uint8_t* in, uint32_t inLen, std::vector<uint8_t>& out);
// CLZWCompression2::compress(&size) N 0x100fa380 / W 0x100fabd0: lzo1x into new[](size * 2), then
// u32 size, u32 the packed length, the packed bytes (the block lzoBlockDecompress reads)
Compressed lzoCompress(const uint8_t* data, uint32_t size);

// CLZWCompression::decompress: u32 outSize, u32 (unread), u32 code count, the LZW codes
std::vector<uint8_t> lzwDecompress(const uint8_t* in, size_t inLen);
// CRLECompression::__decompress, 16 bit units, stops at outBytes
std::vector<uint8_t> rleDecompress16(const uint8_t* in, size_t inLen, size_t outBytes);
// CRLECompression::__decompresschar, 8 bit units
std::vector<uint8_t> rleDecompress8(const uint8_t* in, size_t inLen, size_t outBytes);
// CRLECompression::__compress N 0x100f48e0 / W 0x100f4960: `bytes` bytes as 16 bit units
std::vector<uint8_t> rleCompress16(const std::vector<uint8_t>& in, int bytes, bool lastRunOne = true);
// CRLECompression::__compresschar N 0x100f4b10 / W 0x100f4b90: `n` bytes
std::vector<uint8_t> rleCompress8(const std::vector<uint8_t>& in, int n, bool lastRunOne = true);
// the same with the byte past the buffer taken as `past` (0..255; -1 a byte that differs from every one). the
// games' authoring tool coded their rle alpha streams this way, the byte past its buffer whatever its heap held
// there: one of these gives each shipped stream again (formats/ann.h annRleAlpha)
std::vector<uint8_t> rleCompress8(const std::vector<uint8_t>& in, int n, bool lastRunOne, int past);
// risp's CRLECompression::Compress 0x100147c0 (vt 0x20, the bytes) and Compress2 0x10014d60 (the 16 bit units of a
// buffer of `bytes` bytes): __compresschar / __compress without the run of 1 at the last unit
// (formats/compression_risp.cpp)
std::vector<uint8_t> rleCompressRisp(const std::vector<uint8_t>& in, int n);
std::vector<uint8_t> rleCompress2Risp(const std::vector<uint8_t>& in, int bytes);

}
