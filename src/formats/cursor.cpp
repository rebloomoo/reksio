#include "formats/cursor.h"

#include "formats/peres.h"

#include <cstring>

namespace bloomoo::formats {

static uint32_t rd32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }

std::optional<CursorImage> decodeCursorResource(const uint8_t* p, size_t n) {
    if (n < 4 + 40) return std::nullopt;
    CursorImage c;
    c.hotX = rd16(p);
    c.hotY = rd16(p + 2);
    const uint8_t* bi = p + 4;
    size_t left = n - 4;
    uint32_t hdr = rd32(bi);
    int w = (int32_t)rd32(bi + 4);
    int h2 = (int32_t)rd32(bi + 8);
    int bpp = rd16(bi + 14);
    uint32_t comp = rd32(bi + 16);
    uint32_t used = rd32(bi + 32);
    // BI_RGB only, the height counts the xor image and the and mask
    if (hdr < 40 || hdr > left || w <= 0 || w > 256 || h2 <= 0 || (h2 & 1) || comp != 0) return std::nullopt;
    if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32) return std::nullopt;
    int h = h2 / 2;
    size_t colors = bpp <= 8 ? (used ? used : 1u << bpp) : used;
    size_t xorStride = ((size_t)w * bpp + 31) / 32 * 4;
    size_t andStride = ((size_t)w + 31) / 32 * 4;
    const uint8_t* pal = bi + hdr;
    const uint8_t* xorBits = pal + colors * 4;
    const uint8_t* andBits = xorBits + xorStride * h;
    if ((size_t)(andBits + andStride * h - bi) > left) return std::nullopt;
    c.w = w;
    c.h = h;
    c.rgba.assign((size_t)w * h * 4, 0);
    // a 32 bpp image with any alpha set carries its own transparency, the mask is not used
    bool alpha = false;
    if (bpp == 32)
        for (int y = 0; y < h && !alpha; y++)
            for (int x = 0; x < w; x++)
                if (xorBits[y * xorStride + x * 4 + 3]) {
                    alpha = true;
                    break;
                }
    for (int y = 0; y < h; y++) {
        // bottom-up rows
        const uint8_t* xr = xorBits + (size_t)(h - 1 - y) * xorStride;
        const uint8_t* ar = andBits + (size_t)(h - 1 - y) * andStride;
        for (int x = 0; x < w; x++) {
            uint8_t b = 0, g = 0, r = 0, a = 255;
            if (bpp <= 8) {
                int idx = bpp == 8 ? xr[x] : bpp == 4 ? (xr[x / 2] >> (x & 1 ? 0 : 4)) & 15 : (xr[x / 8] >> (7 - x % 8)) & 1;
                if ((size_t)idx < colors) {
                    b = pal[idx * 4];
                    g = pal[idx * 4 + 1];
                    r = pal[idx * 4 + 2];
                }
            } else {
                const uint8_t* s = xr + x * (bpp / 8);
                b = s[0];
                g = s[1];
                r = s[2];
                if (alpha) a = s[3];
            }
            if (!alpha && (ar[x / 8] >> (7 - x % 8)) & 1) {
                // and 1: the screen shows through, xored with the image. black leaves it as it
                // is; anything else would invert it, which sdl cannot draw: black then, as
                // SDL_CreateCursor does for its inverted pixels
                if (r | g | b) r = g = b = 0;
                else a = 0;
            }
            uint8_t* d = &c.rgba[((size_t)y * w + x) * 4];
            d[0] = r;
            d[1] = g;
            d[2] = b;
            d[3] = a;
        }
    }
    return c;
}

std::vector<CursorImage> loadPeCursors(const std::string& image) {
    std::vector<CursorImage> out;
    auto cursors = peResources(image, 1);  // RT_CURSOR
    for (auto& [gid, g] : peResources(image, 12)) {  // RT_GROUP_CURSOR
        const uint8_t* p = (const uint8_t*)g.data();
        size_t n = g.size();
        if (n < 6 || rd16(p + 2) != 2) continue;
        int count = rd16(p + 4);
        // a group with several sizes: the 32 wide one (SM_CXCURSOR) with the most bits per
        // pixel, else the first. nemo.exe's groups have one entry each
        int pick = -1, best = -1;
        for (int i = 0; i < count && 6 + (size_t)(i + 1) * 14 <= n; i++) {
            const uint8_t* e = p + 6 + i * 14;
            int score = (rd16(e) == 32 ? 1000 : 0) + rd16(e + 6);
            if (score > best) {
                best = score;
                pick = i;
            }
        }
        if (pick < 0) continue;
        uint16_t cid = rd16(p + 6 + pick * 14 + 12);
        auto it = cursors.find(cid);
        if (it == cursors.end()) continue;
        if (auto c = decodeCursorResource((const uint8_t*)it->second.data(), it->second.size())) {
            c->id = (int)gid;
            out.push_back(std::move(*c));
        }
    }
    return out;
}

std::optional<CursorImage> loadPeIcon(const std::string& image) {
    auto icons = peResources(image, 3);  // RT_ICON
    auto groups = peResources(image, 14);  // RT_GROUP_ICON
    if (groups.empty()) return std::nullopt;
    const uint8_t* p = (const uint8_t*)groups.begin()->second.data();
    size_t n = groups.begin()->second.size();
    if (n < 6 || rd16(p + 2) != 1) return std::nullopt;
    int count = rd16(p + 4);
    std::optional<CursorImage> best;
    int bestScore = -1;
    for (int i = 0; i < count && 6 + (size_t)(i + 1) * 14 <= n; i++) {
        const uint8_t* e = p + 6 + i * 14;
        auto it = icons.find(rd16(e + 12));
        if (it == icons.end()) continue;
        // no hotspot in front of an icon's dib
        std::string buf(4, '\0');
        buf.append(it->second.data(), it->second.size());
        auto c = decodeCursorResource((const uint8_t*)buf.data(), buf.size());
        if (!c) continue;
        int score = c->w * 64 + rd16(e + 6);
        if (score > bestScore) {
            bestScore = score;
            c->id = (int)groups.begin()->first;
            best = std::move(c);
        }
    }
    return best;
}

std::string packCursors(const std::vector<CursorImage>& cs) {
    std::string s = "BMCU";
    auto put32 = [&](uint32_t v) {
        for (int i = 0; i < 4; i++) s += (char)(v >> (i * 8));
    };
    auto put16 = [&](uint16_t v) {
        s += (char)v;
        s += (char)(v >> 8);
    };
    put32((uint32_t)cs.size());
    for (auto& c : cs) {
        put32((uint32_t)c.id);
        put16((uint16_t)c.w);
        put16((uint16_t)c.h);
        put16((uint16_t)c.hotX);
        put16((uint16_t)c.hotY);
        s.append((const char*)c.rgba.data(), c.rgba.size());
    }
    return s;
}

std::vector<CursorImage> unpackCursors(const std::string& data) {
    std::vector<CursorImage> out;
    const uint8_t* p = (const uint8_t*)data.data();
    size_t n = data.size(), o = 8;
    if (n < 8 || std::memcmp(p, "BMCU", 4) != 0) return out;
    uint32_t count = rd32(p + 4);
    for (uint32_t i = 0; i < count; i++) {
        if (n - o < 12) break;
        CursorImage c;
        c.id = (int)rd32(p + o);
        c.w = rd16(p + o + 4);
        c.h = rd16(p + o + 6);
        c.hotX = rd16(p + o + 8);
        c.hotY = rd16(p + o + 10);
        o += 12;
        size_t sz = (size_t)c.w * c.h * 4;
        if (n - o < sz) break;
        c.rgba.assign(p + o, p + o + sz);
        o += sz;
        out.push_back(std::move(c));
    }
    return out;
}

}
