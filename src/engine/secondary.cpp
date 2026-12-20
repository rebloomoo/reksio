#include "engine/secondary.h"

#include "gfx/ddsblt.h"

#include <algorithm>

namespace bloomoo::engine {

namespace {
// a plain copy of src's (sx, sy, w, h) to dst at (dx, dy), what falls outside either left out
void copyRect(gfx::Surface& dst, int dx, int dy, const gfx::Surface& src, int sx, int sy, int w, int h) {
    for (int y = 0; y < h; y++) {
        int ty = dy + y, fy = sy + y;
        if (ty < 0 || ty >= dst.h || fy < 0 || fy >= src.h) continue;
        for (int x = 0; x < w; x++) {
            int tx = dx + x, fx = sx + x;
            if (tx < 0 || tx >= dst.w || fx < 0 || fx >= src.w) continue;
            dst.px[(size_t)ty * dst.w + tx] = src.px[(size_t)fy * src.w + fx];
        }
    }
}
}

SecondaryDisplay::SecondaryDisplay(int screenW, int screenH, int delay) : delay_(delay) {
    shown.resize(screenW, screenH);
}

SecondaryDisplay::~SecondaryDisplay() { flush(-1, false); }

void SecondaryDisplay::update(const gfx::Surface& src, const gfx::Rect& r, uint32_t now) {
    auto info = std::make_unique<Info>();
    int w = r.x1 - r.x0, h = r.y1 - r.y0;
    info->surface.resize(std::max(w, 0), std::max(h, 0));
    // CDirectDrawSurface::Blt(src, rect, null) N 0x100b29a0
    gfx::ddsBlt(info->surface, src, &r, nullptr);
    info->time = now;
    info->rect = r;
    list_.push_back(std::move(info));
}

void SecondaryDisplay::redraw(Info* info) {
    const gfx::Rect& r = info->rect;
    // the client rect's origin is (0, 0) of `shown`; IsLost / Restore never fire here
    copyRect(shown, r.x0, r.y0, info->surface, 0, 0, r.x1 - r.x0, r.y1 - r.y0);
    pending_ = false;
}

void SecondaryDisplay::flush(int n, bool redrawThem) {
    if (n == 0) return;
    // vt 0x18: a copy of the list, walked while the list itself loses its infos
    std::vector<Info*> copy;
    for (auto& i : list_) copy.push_back(i.get());
    if (n == -1) n = (int)list_.size();
    // n past the copy reads the copy's zeroed slots: a null info, which redraw reads through
    for (int i = 0; i < n && i < (int)copy.size(); i++) {
        Info* info = copy[(size_t)i];
        if (redrawThem) redraw(info);
        // vt 0x40, then the surface (vt 0 (1)) and the info freed
        auto it = std::find_if(list_.begin(), list_.end(), [&](const std::unique_ptr<Info>& p) { return p.get() == info; });
        if (it != list_.end()) list_.erase(it);
    }
}

SecondaryDisplay::Info* SecondaryDisplay::surfaceToRedraw(uint32_t now) {
    int count = (int)list_.size();
    int c = 0;
    for (int i = 0;; i++) {
        c = i + 1;
        if (c >= count - 1) break;
        // time + delay against now, signed (JL)
        if (!((int32_t)(list_[(size_t)i]->time + (uint32_t)delay_) < (int32_t)now)) break;
    }
    if (c > 1) {
        Info* keep = list_[(size_t)(c - 2)].get();
        flush(c - 2, true);
        return keep;
    }
    if (pending_) return count > 0 ? list_[0].get() : nullptr;
    return nullptr;
}

void SecondaryDisplay::redraw(uint32_t now) {
    if (Info* i = surfaceToRedraw(now)) redraw(i);
}

}
