#include "platform/cursor.h"

#include "engine/game.h"
#include "engine/input.h"
#include "platform/games.h"
#include "platform/vfs.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace bloomoo::platform {

CursorSet::~CursorSet() {
    for (auto& [k, c] : made_)
        if (c) SDL_DestroyCursor(c);
}

bool CursorSet::load() {
    if (auto d = vfs().readPlain("cursors.dat")) imgs_ = formats::unpackCursors(*d);
    // a raw game folder mounted as it is: straight from the exe
    else if (auto exe = vfs().readPlain(currentGame().exe)) imgs_ = formats::loadPeCursors(*exe);
    return !imgs_.empty();
}

const formats::CursorImage* CursorSet::find(int group) const {
    for (auto& c : imgs_)
        if (c.id == group) return &c;
    return nullptr;
}

int CursorSet::groupFor(int shape) {
    return shape >= engine::CursorMain && shape <= engine::CursorWait ? engine::game().cursorIds[shape - 1] : 0;
}

int cursorFactor(float scale, int w) {
    int k = (int)std::lround(scale);
    if (k < 1) k = 1;
    while (k > 1 && w * k > 128) k--;
    return k;
}

// nearest neighbour, the same as the picture
static SDL_Surface* grown(const formats::CursorImage& c, int k) {
    SDL_Surface* s = SDL_CreateSurface(c.w * k, c.h * k, SDL_PIXELFORMAT_RGBA32);
    if (!s) return nullptr;
    for (int y = 0; y < c.h * k; y++) {
        uint8_t* row = (uint8_t*)s->pixels + (size_t)y * s->pitch;
        for (int x = 0; x < c.w * k; x++) {
            const uint8_t* p = &c.rgba[((size_t)(y / k) * c.w + x / k) * 4];
            std::memcpy(row + x * 4, p, 4);
        }
    }
    return s;
}

bool CursorSet::draw(gfx::Surface& dst, int shape, int x, int y) {
    const formats::CursorImage* c = find(groupFor(shape));
    if (!c) return false;
    auto it = bitmaps_.find(c->id);
    if (it == bitmaps_.end()) {
        formats::Bitmap b;
        b.w = c->w;
        b.h = c->h;
        b.px.resize((size_t)c->w * c->h);
        b.alpha.resize(b.px.size());
        for (size_t i = 0; i < b.px.size(); i++) {
            const uint8_t* p = &c->rgba[i * 4];
            b.px[i] = (uint16_t)((p[0] >> 3) << 11 | (p[1] >> 2) << 5 | p[2] >> 3);
            b.alpha[i] = p[3];
        }
        it = bitmaps_.emplace(c->id, std::move(b)).first;
    }
    // a plain copy of the opaque pixels, clipped to the picture (not the game's blit, whose kernels are the dll's)
    const formats::Bitmap& b = it->second;
    const int x0 = x - c->hotX, y0 = y - c->hotY;
    for (int cy = std::max(0, -y0); cy < b.h && y0 + cy < dst.h; cy++)
        for (int cx = std::max(0, -x0); cx < b.w && x0 + cx < dst.w; cx++) {
            size_t i = (size_t)cy * b.w + cx;
            if (b.alpha[i]) dst.px[(size_t)(y0 + cy) * dst.w + (x0 + cx)] = b.px[i];
        }
    return true;
}

bool CursorSet::apply(int shape, float scale) {
    const formats::CursorImage* c = find(groupFor(shape));
    if (!c) return false;
    int k = cursorFactor(scale, c->w);
    auto key = std::make_pair(c->id, k);
    auto it = made_.find(key);
    if (it == made_.end()) {
        SDL_Cursor* cur = nullptr;
        if (SDL_Surface* s = grown(*c, k)) {
#ifndef __EMSCRIPTEN__
            // a sharper copy for high density screens (the browser one stays at one size,
            // css cursors past 128 pixels are dropped)
            if (SDL_Surface* hi = grown(*c, k * 2)) {
                SDL_AddSurfaceAlternateImage(s, hi);
                SDL_DestroySurface(hi);
            }
#endif
            cur = SDL_CreateColorCursor(s, c->hotX * k, c->hotY * k);
            SDL_DestroySurface(s);
        }
        it = made_.emplace(key, cur).first;
    }
    if (!it->second) return false;
    SDL_SetCursor(it->second);
    return true;
}

}
