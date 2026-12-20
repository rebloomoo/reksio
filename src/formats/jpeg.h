#pragma once
// the JPEG class of both bloomoo.dlls (N 0x100c2c90..0x100c2fc0, W the same code), with the
// statically linked decoder behind it (N 0x10132450..0x1013eb00), ported from the decompile
#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::formats {

struct JpegImage {
    // +4 / +8 of the JPEG object: the decoder's output width and height after the header
    int width = 0, height = 0;
    // JPEG::getWidth N 0x100b78a0 / getHeight N 0x100b78b0 (W 0x100b82d0 / 0x100b82e0): +4 / +8.
    // unreachable in RiKN/RiKwA: no reference but the export table
    int getWidth() const { return width; }
    int getHeight() const { return height; }
    // JPEG::decompress(bpp): width * height 16 bit pixels, 555 for 15, else 565
    std::vector<uint8_t> pixels;
    // the decoder hit a fatal error (its error_exit returns into a destroyed object in the
    // dll); what was decoded until then is kept
    bool failed = false;
};

// JPEG(char* data, long size) N 0x100c2d20 + decompress N 0x100c2e50: the bytes of a file or
// of a compression 5 .img's payload (the dll writes them to a temporary file and reads that)
JpegImage jpegDecompress(const std::string& data, int bpp);

}
