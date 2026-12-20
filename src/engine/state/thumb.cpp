#include "engine/state/thumb.h"

#include <webp/decode.h>
#include <webp/encode.h>

#include <vector>

namespace bloomoo::engine::state {

std::string thumbOf(const gfx::Surface& s) {
    if (s.w < kThumbW || s.h < kThumbH || s.px.size() < (size_t)s.w * s.h) return {};
    // each thumb pixel the mean of its box of the picture (565 to 888 as the presenter widens it)
    std::vector<uint8_t> rgb((size_t)kThumbW * kThumbH * 3);
    for (int y = 0; y < kThumbH; y++) {
        const int y0 = y * s.h / kThumbH, y1 = (y + 1) * s.h / kThumbH;
        for (int x = 0; x < kThumbW; x++) {
            const int x0 = x * s.w / kThumbW, x1 = (x + 1) * s.w / kThumbW;
            uint32_t r = 0, g = 0, b = 0, n = 0;
            for (int v = y0; v < y1; v++)
                for (int u = x0; u < x1; u++, n++) {
                    const uint16_t p = s.px[(size_t)v * s.w + u];
                    r += (p >> 11) << 3 | (p >> 13);
                    g += ((p >> 5) & 63) << 2 | ((p >> 9) & 3);
                    b += (p & 31) << 3 | ((p >> 2) & 7);
                }
            uint8_t* o = &rgb[((size_t)y * kThumbW + x) * 3];
            o[0] = (uint8_t)(r / n);
            o[1] = (uint8_t)(g / n);
            o[2] = (uint8_t)(b / n);
        }
    }
    uint8_t* out = nullptr;
    size_t size = WebPEncodeRGB(rgb.data(), kThumbW, kThumbH, kThumbW * 3, 80.0f, &out);
    std::string webp(out ? (const char*)out : "", out ? size : 0);
    WebPFree(out);
    return webp;
}

std::string cursorWebp(const std::vector<uint8_t>& rgba, int w, int h) {
    if (w <= 0 || h <= 0 || rgba.size() < (size_t)w * h * 4) return {};
    uint8_t* out = nullptr;
    size_t size = WebPEncodeLosslessRGBA(rgba.data(), w, h, w * 4, &out);
    std::string webp(out ? (const char*)out : "", out ? size : 0);
    WebPFree(out);
    return webp;
}

bool cursorPixels(const std::string& webp, std::vector<uint8_t>& rgba, int& w, int& h) {
    uint8_t* px = WebPDecodeRGBA((const uint8_t*)webp.data(), webp.size(), &w, &h);
    if (!px) return false;
    rgba.assign(px, px + (size_t)w * h * 4);
    WebPFree(px);
    return true;
}

static int appendTo(const uint8_t* d, size_t n, const WebPPicture* p) {
    ((std::string*)p->custom_ptr)->append((const char*)d, n);
    return 1;
}

std::string screenshotWebp(const std::vector<uint8_t>& rgb, int w, int h) {
    if (w <= 0 || h <= 0 || rgb.size() < (size_t)w * h * 3) return {};
    WebPConfig c;
    if (!WebPConfigInit(&c)) return {};
    c.lossless = 1, c.method = 2, c.quality = 50, c.exact = 1;
    WebPPicture p;
    if (!WebPPictureInit(&p)) return {};
    std::string out;
    p.use_argb = 1, p.width = w, p.height = h, p.writer = appendTo, p.custom_ptr = &out;
    const bool ok = WebPPictureImportRGB(&p, rgb.data(), w * 3) && WebPEncode(&c, &p);
    WebPPictureFree(&p);
    return ok ? out : std::string();
}

bool screenshotPixels(const std::string& webp, std::vector<uint8_t>& rgb, int& w, int& h) {
    uint8_t* px = WebPDecodeRGB((const uint8_t*)webp.data(), webp.size(), &w, &h);
    if (!px) return false;
    rgb.assign(px, px + (size_t)w * h * 3);
    WebPFree(px);
    return true;
}

}
