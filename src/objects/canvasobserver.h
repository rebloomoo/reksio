#pragma once
// CANVAS_OBSERVER: script access to the screen canvas (CMC_CanvasObserver)
#include "objects/object.h"

#include <cstdint>
#include <functional>
#include <string>

namespace bloomoo::formats {
struct Bitmap;
}

namespace bloomoo::gfx {
class Canvas;
class Drawable;
struct Rect;
}

namespace bloomoo::objects {

// CCanvasObserver vtable 0x10194700 slots, in order
enum class CanvasEvent { InitialUpdate, InitialUpdated, Update, Updated, FocusOn, FocusOff };

class CanvasObserver : public Object {
public:
    // CMC_CanvasObserver::CMC_CanvasObserver 0x100015c8: type 0x67, CRefreshScreen::addNotifier
    CanvasObserver(Container* c, std::string name);
    ~CanvasObserver() override;
    // getBehavioursList 0x100075db; riwc's 0x1005da60 has 8 names, no ONINITIALUPDATED (canvasobserver.cpp)
    std::vector<std::string> signalNames() const override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    // onInitialUpdate 0x10002a4f .. onFocusOff 0x10003f76: the signal when a handler is there
    void onCanvasEvent(CanvasEvent e);
    gfx::Canvas* canvas() const;
    // CMC_CanvasObserver::enableNotify(bool) N 0x1001d0d0 (W 0x1001d420, the same): +0x4c's
    // +0x188 = b, the store the runner's ENABLENOTIFY makes inline. unreachable in RiKN/RiKwA:
    // no dll caller (stub 0x1000520e, export table only), neither exe imports it
    void enableNotify(bool b);
};

// CRefreshScreen+0x188 (gfx::Canvas::notify), cleared by its constructor, set by ENABLENOTIFY
bool& canvasNotify(gfx::Canvas& cv);
// the CRefreshScreen side of the notifier list: every observer on this canvas.
// InitialUpdated is not gated by +0x188 (0x100cd16a), the rest are
void fireCanvasEvent(const gfx::Canvas& cv, CanvasEvent e);
// CRefreshScreen::notify(code) N 0x100cb6c0 (W 0x100cb740, the same): every notifier in +0x180,
// the list and its count read again each step, gets slot 0 for 0, 4 for 5, 8 for 1, 0xc for 2,
// 0x10 for 3, 0x14 for 4, any other code nothing; not gated by +0x188. unreachable in
// RiKN/RiKwA: no dll caller (stub 0x10003bd9, export table only), neither exe imports it
void refreshScreenNotify(const gfx::Canvas& cv, int code);
// CRefreshScreen::Save(CXString, _compression) N 0x100cc380 (W 0x100cc400, the same): with +0x15c
// set, its vt 0xbc CGraphicsObject::Save(name, compression) 0x10003350: CFile::Open, then vt 0xc0
// Save(CFile*, compression) 0x100070cc, the header's compression field set, the pixels as they
// are. path is the name as CFile::Open gets it. unreachable in RiKN/RiKwA: only CRefreshScreen
// vtable slot 0xbc and the export table name it; the exes import it only for their own vtable
// copy, written only by an uncalled copy ctor
void refreshScreenSave(gfx::Canvas& cv, const std::string& path, int compression);

// CBackgroundManager::SetBackground(CGraphicsObject*) 0x1000523b: a new surface of the
// object's Size(), the object Redraw()n into it at its own position, surface position 0.
// null clears the background
void setBackgroundCopy(gfx::Canvas& cv, gfx::Drawable* d);
// the same for a loaded image file (CRefreshScreen::SetBackground(CXString) 0x1000299b)
void setBackgroundCopy(gfx::Canvas& cv, const formats::Bitmap& bmp, int x, int y);
// CRefreshScreen::SetBackground(CXString) 0x1000299b with CImageFile::Load N 0x100c27a0 (W
// 0x100c2820): the file `name` (read from `path`) by its lowered extension, the old background
// kept unless the new object loaded without error (+8 == 0). the scene's BACKGROUND
// (CUnit6::setBackground 0x100032ce) and CANVASOBSERVER^SETBACKGROUND of a file both come here
void setBackgroundFile(gfx::Canvas& cv, Container* cont, const std::string& name, const std::string& path);
// CBackgroundManager::SetBackground(CColor*) 0x10004291: a screen sized surface filled with the
// colour (Fill 0x10003896, GetInBPP 0x10005add); null is CColor(7, 7, 7)
void setBackgroundFill(gfx::Canvas& cv, uint16_t color);

// CRefreshScreen 0x100cd0c0, the frame's redraw. initial: the default unit's +0x58
// (wasInitiallyUpdated 0x10006c03) is still 0, then InitialUpdate (gated by +0x188),
// onInitialUpdate (CUnit6 0x10005f1f, the caller's), CWindow::Invalidate; else
// onCanvasRefreshed 0x10007b17 (empty). then __redraw 0x100cc990: Update before and Updated
// after the drawing when the screen's queue (+0x190) holds an object, both gated; last
// InitialUpdated, not gated (0x100cd16a)
void canvasRedrawFrame(gfx::Canvas& cv, bool initial, const std::function<void()>& onInitialUpdate,
                       const std::function<void()>& draw);

// CGraphicsObject::Save(CFile*, _compression) 0x100070cc, uncompressed: the PIK header
// (w, h, bpp 16, size, 0, compression, alpha size, x, y) then pixels and alpha
// (the header's compression field at +0x18 is the parameter; the data stays uncompressed)
std::string imgFileData(const formats::Bitmap& bmp, int x, int y, int compression = 0);

// CGraphicsObject::Copy(CGraphicsObject*) N 0x100b81d0 / W 0x100b8be0 (stub 0x100042fa), the
// pixels and alpha it gives the copy. src is the decoded data: compression 4 (RLE) is unpacked
// (vtable 0x44), copied raw with the copy's +0xc4 0 and packed again, so that branch is the
// whole copy here. a clip (+0x58..+0x64) with x0 != x1 and y0 != y1: the copy is the clip's
// rows (from (y0 * w + x0), no bound test), and the copy's clip (and +0x6c..+0x78) cleared;
// else the whole data and alpha. a clip past the data or of a negative size reads outside it
// (or new[]s a negative size): nothing here, strictCrash under BLOOMOO_STRICT=1
formats::Bitmap graphicsCopy(const formats::Bitmap& src, gfx::Rect& clip);

// CMC_ObjectsContainer::getGraphicsObject 0x10001785: the drawable behind a script name
gfx::Drawable* graphicsObject(Container* c, const std::string& name);
// CMC_ObjectsContainer::getGraphicsObjectName 0x10003850, "UNKNOWN" when not found
std::string graphicsObjectName(Container* c, const gfx::Drawable* d, bool searchParents);

}
