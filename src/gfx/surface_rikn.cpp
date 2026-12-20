#include "gfx/surface.h"

#include "gfx/surface_blit.inl"

namespace bloomoo::gfx {

void blitRikn(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect* clip) {
    blitWith<blendAlpha16Rikn>(dst, src, dx, dy, opacity, clip);
}

}
