#pragma once
// the window's three cursors as sdl colour cursors. nemo.exe (FUN_00407380 0x4076a1) loads
// them from its own resources: LoadCursorA(hInstance, 103) -> CWindow+0x5c active (0x408025),
// 105 -> +0x60 wait (0x408028), 104 -> the CWindow ctor's HICON, kept at +0x58 main
// (0x10102747) and ::SetCursor'ed there unless LockCursor (0x101028bd). 217 is never loaded.
// another exe's ids are its row's (GameProfile::cursorIds); a GameProfile::drawnCursor game has them drawn
// into the picture (draw) instead of set as the system's pointer (apply)
#include "formats/cursor.h"
#include "formats/image.h"
#include "gfx/surface.h"

#include <map>
#include <utility>
#include <vector>

struct SDL_Cursor;

namespace bloomoo::platform {

class CursorSet {
public:
    ~CursorSet();
    // cursors.dat of the packed data (assetpack takes it from nemo.exe), or nemo.exe itself in
    // a raw game folder; false without either
    bool load();
    // the same from already decoded images (tests, tools)
    void setImages(std::vector<formats::CursorImage> imgs) { imgs_ = std::move(imgs); }
    bool has(int group) const { return find(group) != nullptr; }
    const formats::CursorImage* find(int group) const;

    // engine::CursorShape (1 main, 2 active, 3 wait) -> the group cursor id behind that handle, from the running
    // game's row (GameProfile::cursorIds)
    static int groupFor(int shape);

    // ::SetCursor of a shape, the image grown by a whole factor so it keeps its size against
    // the game picture (scale: window points per game pixel). false when it is not there
    bool apply(int shape, float scale);

    // the same cursor drawn into the picture instead (engine::GameProfile::drawnCursor): the image at one game
    // pixel per cursor pixel, as the system draws it over the 800 x 600 screen, its hotspot on (x, y). the
    // cursors are 1 bpp with no inverted pixel, so opaque or clear is all there is. false when it is not there
    bool draw(gfx::Surface& dst, int shape, int x, int y);

private:
    std::vector<formats::CursorImage> imgs_;
    std::map<std::pair<int, int>, SDL_Cursor*> made_;  // (group, factor)
    std::map<int, formats::Bitmap> bitmaps_;          // group -> rgb565 with its alpha
};

// the factor a cursor is drawn at for a picture scale: rounded, at least 1, and no wider than
// 128 pixels (what browsers still take for a css cursor)
int cursorFactor(float scale, int w);

}
