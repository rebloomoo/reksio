#include "gfx/refreshscreen.h"

#include "objects/behaviour.h"

namespace bloomoo::gfx {

namespace {
struct RefusedDdsMaker : DdsMaker {
    std::unique_ptr<Surface> make() override {
        if (objects::strictMode())
            objects::strictCrash("CDirectDrawSurface::CDirectDrawSurface (refused: DirectDraw, CRefreshScreen::_catch 0x100cb570)");
        return nullptr;
    }
};
}

DdsMaker& refusedDdsMaker() {
    static RefusedDdsMaker m;
    return m;
}

bool Canvas::setElementFlags(const Drawable* d, int v) {
    for (auto& i : items_)
        if (i.d == d) {
            i.flags = v;
            return true;
        }
    return false;
}

int Canvas::elementFlags(const Drawable* d) const {
    for (auto& i : items_)
        if (i.d == d) return i.flags;
    return 0;
}

int Canvas::indexOf(const Drawable* d) const {
    for (size_t i = 0; i < items_.size(); i++)
        if (items_[i].d == d) return (int)i;
    return -1;
}

void refreshValidate(Canvas& c) {
    c.regions.flag = 0;
    c.regions.rects.clear();
}

Surface* refreshCatch(Canvas& c, DdsMaker& make) {
    if (c.catchSource) {
        if (!c.catchSurface) c.catchSurface = make.make();
        if (!c.catchSurface) {
            if (objects::strictMode())
                objects::strictCrash("CRefreshScreen::_catch 0x100cb570 (Blt on a null +0x170: its +0x15c read through null)");
        } else
            ddsBltExport(*c.catchSurface, *c.catchSource, 0, 0, nullptr);
    }
    return c.catchSurface.get();
}

void refreshRelease(Canvas& c) { c.catchSurface.reset(); }

void refreshSetBackground(Canvas& c, const Surface* s, int x, int y) {
    if (s && s == c.background()) {
        // the old surface deleted, then the same pointer stored and read by checkScrollMode
        if (objects::strictMode())
            objects::strictCrash("CRefreshScreen::setBackground 0x100cb840 (the current background: deleted, then kept)");
        return;
    }
    c.setBackgroundSurface(s, x, y);
}

void ddsBltExport(Surface& dst, const Surface& src, int x, int y, const Rect* rect) {
    bltFast(dst, src, x, y, rect ? *rect : Rect{0, 0, src.w, src.h});
}

}
