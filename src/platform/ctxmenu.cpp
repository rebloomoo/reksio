#include "platform/ctxmenu.h"

#include "gfx/debugfont.h"

#include <algorithm>

namespace bloomoo::platform {

namespace {

// a 565 pixel with rgb (8 bits a channel) over it at a percent
uint16_t over(uint16_t p, int r8, int g8, int b8, int percent) {
    const int r = (p >> 11) * 255 / 31, g = ((p >> 5) & 63) * 255 / 63, b = (p & 31) * 255 / 31;
    auto mix = [percent](int top, int under) { return (top * percent + under * (100 - percent) + 50) / 100; };
    const int mr = mix(r8, r), mg = mix(g8, g), mb = mix(b8, b);
    return (uint16_t)(((mr * 31 + 127) / 255) << 11 | ((mg * 63 + 127) / 255) << 5 | (mb * 31 + 127) / 255);
}

void shade(gfx::Surface& s, const gfx::Rect& r, int r8, int g8, int b8, int percent) {
    const int x0 = std::max(r.x0, 0), x1 = std::min(r.x1, s.w), y0 = std::max(r.y0, 0), y1 = std::min(r.y1, s.h);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            uint16_t& p = s.px[(size_t)y * s.w + x];
            p = over(p, r8, g8, b8, percent);
        }
}

constexpr uint16_t kText = 0xffff, kGrey = 0x8410;

}

int ContextMenu::rowAt(int x, int y) const {
    if (!open_ || x < box_.x0 || x >= box_.x1 || y < box_.y0 || y >= box_.y1) return -1;
    const int row = (y - box_.y0) / kRowH;
    return row < (int)entries_.size() ? row : -1;
}

void ContextMenu::close() {
    open_ = pressed_ = false;
    entries_.clear();
    lit_ = col_ = -1;
}

void ContextMenu::pick(int row) {
    if (row < 0 || row >= (int)entries_.size() || !entries_[(size_t)row].enabled) return;
    std::function<void()> act = entries_[(size_t)row].action;
    close();
    if (act) act();
}

bool ContextMenu::handle(const MenuInput& in) {
    if (in.kind != MenuInput::Open && !open_) return false;
    if (recorded) recorded(in);
    switch (in.kind) {
    case MenuInput::Open: {
        close();
        entries_ = entriesAt ? entriesAt(in.x, in.y) : std::vector<MenuEntry>{};
        if (entries_.empty()) return false;
        int w = 0;
        for (auto& e : entries_) w = std::max(w, (int)e.label.size() * 6 - 1);
        w += 2 * kMargin;
        const int h = (int)entries_.size() * kRowH;
        // at the pointer, turned to its left or above it where the picture ends
        int x = in.x, y = in.y;
        if (x + w > screenW) x = std::max(0, x - w);
        if (y + h > screenH) y = std::max(0, y - h);
        box_ = {x, y, x + w, y + h};
        openX_ = in.x, openY_ = in.y;
        open_ = true;
        hover_ = HoverOwner{};
        // the point it opened at counts as where the mouse is: nothing lit until it moves or a key comes
        hover_.mouseButton(in.x, in.y);
        return true;
    }
    case MenuInput::Move:
        if (hover_.mouseMove(in.x, in.y)) {
            const int r = rowAt(in.x, in.y);
            lit_ = r >= 0 && entries_[(size_t)r].enabled ? r : -1;
            col_ = -1;
        }
        return true;
    case MenuInput::Press:
        hover_.mouseButton(in.x, in.y);
        if (rowAt(in.x, in.y) < 0 && !(in.x >= box_.x0 && in.x < box_.x1 && in.y >= box_.y0 && in.y < box_.y1)) {
            close();
            return true;
        }
        pressed_ = true;
        {
            const int r = rowAt(in.x, in.y);
            lit_ = r >= 0 && entries_[(size_t)r].enabled ? r : -1;
        }
        return true;
    case MenuInput::Lift: {
        hover_.mouseButton(in.x, in.y);
        const int r = rowAt(in.x, in.y);
        if (pressed_ && r >= 0) pick(r);
        pressed_ = false;
        return true;
    }
    case MenuInput::Up:
    case MenuInput::Down: {
        hover_.key();
        std::vector<int> line(entries_.size());
        std::vector<bool> can(entries_.size());
        for (size_t i = 0; i < entries_.size(); i++) line[i] = (int)i, can[i] = entries_[i].enabled;
        lit_ = navLines(line, can, lit_, in.kind == MenuInput::Up ? NavDir::Up : NavDir::Down, col_);
        return true;
    }
    case MenuInput::Pick: pick(lit_); return true;
    case MenuInput::Close: close(); return true;
    }
    return true;
}

void ContextMenu::draw(gfx::Surface& s) const {
    if (!open_) return;
    shade(s, box_, 0, 0, 0, 70);
    for (size_t i = 0; i < entries_.size(); i++) {
        const int y = box_.y0 + (int)i * kRowH;
        // (#aaa)
        if ((int)i == lit_) shade(s, {box_.x0, y, box_.x1, y + kRowH}, 0xaa, 0xaa, 0xaa, 80);
        gfx::drawDebugText(s, box_.x0 + kMargin, y + kMargin, entries_[i].label, entries_[i].enabled ? kText : kGrey);
    }
}

}
