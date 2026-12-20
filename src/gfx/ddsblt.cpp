#include "gfx/ddsblt.h"

#include "objects/behaviour.h"

namespace bloomoo::gfx {

void ddsBlt(Surface& dst, const Surface& src, const Rect* srcRect, const Rect* dstRect) {
    Rect s = srcRect ? *srcRect : Rect{0, 0, src.w, src.h};
    Rect d = dstRect ? *dstRect : Rect{0, 0, dst.w, dst.h};
    int w = s.x1 - s.x0, h = s.y1 - s.y0;
    bool inside = s.x0 >= 0 && s.y0 >= 0 && s.x1 <= src.w && s.y1 <= src.h && d.x0 >= 0 && d.y0 >= 0 &&
                  d.x1 <= dst.w && d.y1 <= dst.h;
    if (!inside || w != d.x1 - d.x0 || h != d.y1 - d.y0) {
        if (objects::strictMode())
            objects::strictCrash("CDirectDrawSurface::Blt N 0x100b29a0 (a stretch or a rect outside: the driver's)");
    }
    for (int y = 0; y < h; y++) {
        int ty = d.y0 + y, fy = s.y0 + y;
        if (ty < 0 || ty >= dst.h || fy < 0 || fy >= src.h) continue;
        for (int x = 0; x < w; x++) {
            int tx = d.x0 + x, fx = s.x0 + x;
            if (tx < 0 || tx >= dst.w || fx < 0 || fx >= src.w) continue;
            dst.px[(size_t)ty * dst.w + tx] = src.px[(size_t)fy * src.w + fx];
        }
    }
}

}
