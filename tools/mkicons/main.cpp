// the web app icons from the exe's own icon (RT_GROUP_ICON in nemo.exe): 180 (apple touch),
// 192, 512 and a 512 maskable, nearest neighbour so the pixels stay sharp
// usage: mkicons <nemo.exe> <out dir>
//        mkicons --iconset <nemo.exe> <out.iconset>   (the mac sizes, for iconutil -c icns)
//        mkicons --ico <nemo.exe> <out.ico>           (the windows exe's icon, for the resource script)
#include "formats/cursor.h"
#include "formats/png.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace bloomoo;

namespace {

// the icon scaled by a whole factor that fits `inner`, centred on a size x size square of
// `bg` (transparent when bg alpha is 0)
std::vector<uint8_t> place(const formats::CursorImage& ic, int size, int inner, const uint8_t bg[4]) {
    std::vector<uint8_t> out((size_t)size * size * 4);
    for (size_t i = 0; i < out.size(); i += 4)
        for (int c = 0; c < 4; c++) out[i + c] = bg[c];
    int k = inner / std::max(ic.w, ic.h);
    // smaller than the icon: every m x m block averaged into one pixel
    int m = k < 1 ? (std::max(ic.w, ic.h) + inner - 1) / inner : 1;
    if (k < 1) k = 1;
    int w = ic.w * k / m, h = ic.h * k / m;
    int ox = (size - w) / 2, oy = (size - h) / 2;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int dx = ox + x, dy = oy + y;
            if (dx < 0 || dy < 0 || dx >= size || dy >= size) continue;
            uint8_t px[4];
            const uint8_t* s = px;
            if (m == 1) s = &ic.rgba[((size_t)(y / k) * ic.w + x / k) * 4];
            else {
                // alpha weighted, so clear pixels do not darken the edge
                int sum[4] = {0, 0, 0, 0}, cnt = 0;
                for (int yy = y * m; yy < y * m + m && yy < ic.h; yy++)
                    for (int xx = x * m; xx < x * m + m && xx < ic.w; xx++) {
                        const uint8_t* q = &ic.rgba[((size_t)yy * ic.w + xx) * 4];
                        for (int c = 0; c < 3; c++) sum[c] += q[c] * q[3];
                        sum[3] += q[3];
                        cnt++;
                    }
                for (int c = 0; c < 3; c++) px[c] = (uint8_t)(sum[3] ? sum[c] / sum[3] : 0);
                px[3] = (uint8_t)(cnt ? sum[3] / cnt : 0);
            }
            uint8_t* d = &out[((size_t)dy * size + dx) * 4];
            // straight alpha over the background
            int a = s[3];
            for (int c = 0; c < 3; c++) d[c] = (uint8_t)((s[c] * a + d[c] * (255 - a)) / 255);
            d[3] = (uint8_t)std::max<int>(a, d[3]);
        }
    return out;
}

bool write(const std::string& path, int size, const std::vector<uint8_t>& rgba) {
    std::ofstream f(path, std::ios::binary);
    std::string png = formats::encodePng(size, size, rgba);
    f.write(png.data(), (std::streamsize)png.size());
    return (bool)f;
}

}

// the sizes iconutil wants in a .iconset; the big ones keep apple's margin around the
// picture (824 of 1024), the small ones use the whole square so they stay readable
bool writeIconset(const formats::CursorImage& ic, const std::string& dir) {
    const uint8_t clear[4] = {0, 0, 0, 0};
    for (int pt : {16, 32, 128, 256, 512})
        for (int scale : {1, 2}) {
            int size = pt * scale;
            int inner = size >= 128 ? size * 824 / 1024 : size;
            std::string name = dir + "/icon_" + std::to_string(pt) + "x" + std::to_string(pt) +
                               (scale == 2 ? "@2x" : "") + ".png";
            if (!write(name, size, place(ic, size, inner, clear))) return false;
        }
    return true;
}

// a windows .ico: 16, 32 and 48 as 32 bit dibs (bottom up bgra, then the 1 bit mask rows, all clear: the alpha
// decides), 256 as a png (vista on)
std::string encodeIco(const formats::CursorImage& ic) {
    const uint8_t clear[4] = {0, 0, 0, 0};
    auto u16 = [](std::string& o, uint32_t v) { o += (char)(v & 0xff), o += (char)(v >> 8 & 0xff); };
    auto u32 = [&](std::string& o, uint32_t v) { u16(o, v & 0xffff), u16(o, v >> 16); };
    const int sizes[] = {16, 32, 48, 256};
    std::vector<std::string> images;
    for (int size : sizes) {
        std::vector<uint8_t> px = place(ic, size, size, clear);
        if (size == 256) {
            images.push_back(formats::encodePng(size, size, px));
            continue;
        }
        std::string d;
        u32(d, 40), u32(d, (uint32_t)size), u32(d, (uint32_t)size * 2), u16(d, 1), u16(d, 32);
        for (int i = 0; i < 6; i++) u32(d, 0);
        for (int y = size - 1; y >= 0; y--)
            for (int x = 0; x < size; x++) {
                const uint8_t* q = &px[((size_t)y * size + x) * 4];
                d += (char)q[2], d += (char)q[1], d += (char)q[0], d += (char)q[3];
            }
        d.append((size_t)((size + 31) / 32 * 4) * size, '\0');
        images.push_back(std::move(d));
    }
    std::string out;
    u16(out, 0), u16(out, 1), u16(out, (uint32_t)images.size());
    uint32_t at = 6 + 16 * (uint32_t)images.size();
    for (size_t i = 0; i < images.size(); i++) {
        // a width or height of 256 is written 0
        out += (char)(sizes[i] & 0xff), out += (char)(sizes[i] & 0xff), out += '\0', out += '\0';
        u16(out, 1), u16(out, 32), u32(out, (uint32_t)images[i].size()), u32(out, at);
        at += (uint32_t)images[i].size();
    }
    for (auto& im : images) out += im;
    return out;
}

int main(int argc, char** argv) {
    if (argc > 1 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) {
        std::puts("usage: mkicons [--iconset] GAME.exe OUT_DIR\n"
                  "       mkicons --ico GAME.exe OUT.ico\n"
                  "the app icons from the exe's own icon: 180, 192, 512 and a 512 maskable for the web.\n"
                  "\n"
                  "  --iconset    the mac sizes instead, into OUT_DIR for iconutil -c icns\n"
                  "  --ico        one windows .ico instead (16, 32, 48, 256), for the exe's resource script\n"
                  "  -h, --help   this text\n"
                  "\n"
                  "examples:\n"
                  "  mkicons ../RiKN-Patched/nemo.exe build/web/dist\n"
                  "  mkicons --iconset ../RiKN-Patched/nemo.exe build/mac/AppIcon.iconset\n"
                  "  mkicons --ico ../RiKN-Patched/nemo.exe build/windows-x86_64/bloomoo.ico");
        return 0;
    }
    bool iconset = argc > 1 && std::string(argv[1]) == "--iconset";
    bool ico = argc > 1 && std::string(argv[1]) == "--ico";
    if (iconset || ico) {
        argv++;
        argc--;
    }
    if (argc < 3) {
        std::fprintf(stderr, "usage: mkicons [--iconset] <nemo.exe> <out dir> | --ico <nemo.exe> <out.ico>\n");
        return 1;
    }
    std::ifstream in(argv[1], std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    auto ic = formats::loadPeIcon(ss.str());
    if (!ic) {
        std::fprintf(stderr, "mkicons: no icon in %s\n", argv[1]);
        return 1;
    }
    std::string dir = argv[2];
    if (ico) {
        std::ofstream f(dir, std::ios::binary);
        std::string d = encodeIco(*ic);
        f.write(d.data(), (std::streamsize)d.size());
        if (!f) {
            std::fprintf(stderr, "mkicons: cannot write %s\n", dir.c_str());
            return 1;
        }
        std::printf("mkicons: %dx%d icon -> %s\n", ic->w, ic->h, dir.c_str());
        return 0;
    }
    if (iconset) {
        std::filesystem::create_directories(dir);
        if (!writeIconset(*ic, dir)) {
            std::fprintf(stderr, "mkicons: cannot write to %s\n", dir.c_str());
            return 1;
        }
        std::printf("mkicons: %dx%d icon -> %s\n", ic->w, ic->h, dir.c_str());
        return 0;
    }
    // padding takes the icon's corner colour so the square around it blends in
    const uint8_t clear[4] = {0, 0, 0, 0};
    uint8_t edge[4] = {ic->rgba[0], ic->rgba[1], ic->rgba[2], 255};
    if (ic->rgba[3] == 0) edge[0] = edge[1] = edge[2] = 0;
    bool ok = write(dir + "/icon-192.png", 192, place(*ic, 192, 192, clear)) &&
              write(dir + "/icon-512.png", 512, place(*ic, 512, 512, clear)) &&
              // the maskable safe zone is the middle 80% circle: the icon's square inside it
              write(dir + "/icon-maskable-512.png", 512, place(*ic, 512, 512 * 56 / 100, edge)) &&
              // ios fills transparency with black itself, an opaque square is predictable
              write(dir + "/apple-touch-icon.png", 180, place(*ic, 180, 180, edge));
    if (!ok) {
        std::fprintf(stderr, "mkicons: cannot write to %s\n", dir.c_str());
        return 1;
    }
    std::printf("mkicons: %dx%d icon -> %s\n", ic->w, ic->h, dir.c_str());
    return 0;
}
