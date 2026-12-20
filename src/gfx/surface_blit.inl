#include <cstring>

// the blit loop, one instance per game's __copy_alpha16 (BlendAlpha is that game's), so the per
// pixel call stays inline
#include <algorithm>

namespace bloomoo::gfx {

template <uint16_t (*BlendAlpha)(uint16_t, uint16_t, uint8_t)>
static void blitWith(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect* clip) {
    if (src.px.empty()) return;
    Rect area{0, 0, src.w, src.h};
    if (clip && !clip->empty()) area = area.intersect(*clip);
    // clip to the destination
    Rect onDst{dx + area.x0, dy + area.y0, dx + area.x1, dy + area.y1};
    onDst = onDst.intersect(Rect{0, 0, dst.w, dst.h});
    if (onDst.empty()) return;
    bool alpha = src.hasAlpha();
    for (int y = onDst.y0; y < onDst.y1; y++) {
        int sy = y - dy;
        const uint16_t* sp = &src.px[(size_t)sy * src.w];
        const uint8_t* ap = alpha ? &src.alpha[(size_t)sy * src.w] : nullptr;
        uint16_t* dp = &dst.px[(size_t)y * dst.w];
        uint8_t* dap = dst.alpha.empty() ? nullptr : &dst.alpha[(size_t)y * dst.w];
        int x = onDst.x0;
        // the plain case, what a scene is mostly made of: the same result as the loop below, a
        // row at once and eight pixels at a time over what is all clear or all solid
        if (opacity == 0xff && !dap) {
            if (!alpha) {
                std::memcpy(dp + x, sp + (x - dx), (size_t)(onDst.x1 - x) * 2);
                continue;
            }
            while (x < onDst.x1) {
                int sx = x - dx;
                if (onDst.x1 - x >= 8) {
                    uint64_t run;
                    std::memcpy(&run, ap + sx, 8);
                    if (run == 0) {
                        x += 8;
                        continue;
                    }
                    if (run == ~(uint64_t)0) {
                        std::memcpy(dp + x, sp + sx, 16);
                        x += 8;
                        continue;
                    }
                    for (int e = x + 8; x < e; x++) dp[x] = BlendAlpha(dp[x], sp[x - dx], ap[x - dx]);
                    continue;
                }
                dp[x] = BlendAlpha(dp[x], sp[sx], ap[sx]);
                x++;
            }
            continue;
        }
        for (; x < onDst.x1; x++) {
            int sx = x - dx;
            if (opacity == 0xff && dap) {
                // copyToCanvas 0x100018c5: no source alpha copies and makes it opaque; else
                // 0 skips, 255 copies, onto alpha 0 copies with the source alpha, otherwise
                // the alphas added up to 255 and RiKN's __copy_alpha16 blend (+1, clamped),
                // which W 0x100b6d60 has as well, not the MMX one of its own __copy_alpha16
                if (!alpha) {
                    dp[x] = sp[sx];
                    dap[x] = 0xff;
                    continue;
                }
                uint8_t a = ap[sx];
                if (a == 0) continue;
                if (a == 0xff) {
                    dp[x] = sp[sx];
                    dap[x] = 0xff;
                } else if (dap[x] == 0) {
                    dp[x] = sp[sx];
                    dap[x] = a;
                } else {
                    dp[x] = blendAlpha16Rikn(dp[x], sp[sx], a);
                    unsigned t = (unsigned)dap[x] + a;
                    dap[x] = (uint8_t)(t > 0xff ? 0xff : t);
                }
            } else if (opacity == 0xff) {
                if (!alpha) dp[x] = sp[sx];
                else dp[x] = BlendAlpha(dp[x], sp[sx], ap[sx]);
            } else if (!alpha) {
                dp[x] = blendOpacity16(dp[x], sp[sx], opacity);
            } else {
                uint8_t b = (uint8_t)(((unsigned)ap[sx] * opacity) >> 8);
                dp[x] = blendOpacity16(dp[x], sp[sx], b);
            }
        }
    }
}

}
