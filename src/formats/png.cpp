#include "formats/png.h"

#include <zlib.h>

namespace bloomoo::formats {

static void put32(std::string& s, uint32_t v) {
    s += (char)(v >> 24);
    s += (char)(v >> 16);
    s += (char)(v >> 8);
    s += (char)v;
}

static void chunk(std::string& out, const char* type, const std::string& data) {
    put32(out, (uint32_t)data.size());
    std::string td = std::string(type, 4) + data;
    out += td;
    put32(out, (uint32_t)crc32(0, (const Bytef*)td.data(), (uInt)td.size()));
}

std::string encodePng(int w, int h, const std::vector<uint8_t>& rgba) {
    std::string raw;
    raw.reserve((size_t)h * (w * 4 + 1));
    for (int y = 0; y < h; y++) {
        raw += '\0';
        raw.append((const char*)rgba.data() + (size_t)y * w * 4, (size_t)w * 4);
    }
    uLongf cl = compressBound((uLong)raw.size());
    std::string comp(cl, '\0');
    compress2((Bytef*)comp.data(), &cl, (const Bytef*)raw.data(), (uLong)raw.size(), 6);
    comp.resize(cl);
    std::string out = "\x89PNG\r\n\x1a\n";
    std::string ihdr;
    put32(ihdr, (uint32_t)w);
    put32(ihdr, (uint32_t)h);
    ihdr += (char)8;
    ihdr += (char)6;
    ihdr += std::string(3, '\0');
    chunk(out, "IHDR", ihdr);
    chunk(out, "IDAT", comp);
    chunk(out, "IEND", "");
    return out;
}

std::vector<uint8_t> toRgba(const std::vector<uint16_t>& px, const std::vector<uint8_t>& alpha) {
    std::vector<uint8_t> o(px.size() * 4);
    for (size_t i = 0; i < px.size(); i++) {
        uint16_t p = px[i];
        uint8_t r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
        o[4 * i] = (uint8_t)((r << 3) | (r >> 2));
        o[4 * i + 1] = (uint8_t)((g << 2) | (g >> 4));
        o[4 * i + 2] = (uint8_t)((b << 3) | (b >> 2));
        o[4 * i + 3] = alpha.empty() ? 255 : alpha[i];
    }
    return o;
}

}
