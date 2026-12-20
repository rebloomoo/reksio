#pragma once
// CRefreshScreen: priority ordered draw list over a (scrollable) background
#include "engine/state/io.h"
#include "gfx/surface.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace bloomoo::gfx {

class Canvas;

// the refresh regions run (gfx/refreshregion_riwc_ric_riu_risp.cpp): the game's dll redraws by regions
// (engine::GameProfile::refreshRegions) and strict mode is on;
// otherwise every frame is drawn whole, each object once
bool regionsActive();
// GameProfile::refreshRegions while the regions run (1 risp, 2 riu), else 0: what each invalidation site tests
int regionDll();
// CXRect::Sum (risp 0x1004b2c0, riu 0x10089bc0): the smaller x0 / y0 and the larger x1 / y1, no empty test
inline Rect rectSum(const Rect& a, const Rect& b) {
    return Rect{std::min(a.x0, b.x0), std::min(a.y0, b.y0), std::max(a.x1, b.x1), std::max(a.y1, b.y1)};
}
// CXRect::IsEmpty (risp 0x1004b230): Width or Height 0
inline bool isEmptyRect(const Rect& r) { return r.x1 == r.x0 || r.y1 == r.y0; }

// what the canvas needs from a CGraphicsObject
class Drawable {
public:
    virtual ~Drawable() = default;
    virtual bool isVisible() const = 0;
    // what the object shows besides its rect and visibility (an animo's image, an image's bitmap), for
    // Runtime::canvasKey; 0 when the type has nothing more
    virtual uint64_t drawKey() const { return 0; }
    // CGraphicsObject::Visible (vtable 0x7c)
    virtual void setVisible(bool v) = 0;
    // GetBoundingBox (vtable 0xe8), screen coordinates
    virtual Rect boundingBox() const = 0;
    // getRect (vtable 0xdc): position plus size, not clamped (the bounding box here unless a type differs)
    virtual Rect getRect() const { return boundingBox(); }
    virtual void draw(Surface& dst) = 0;
    // what draw(dst) leaves on the object itself, without a pixel of dst: the hidden passes
    // of a presented frame (only the shown one composes the screen). dst is w x h
    virtual void redrawState(int w, int h) {}
    // draw as if setPosition(x, y) was in effect (position saved and restored)
    virtual void drawAt(Surface& dst, int x, int y) = 0;
    // CMC_CanvasObserver_Runner::paste N 0x1004cce0 / W 0x1004d160: getPosition (vtable 0xd4),
    // setPosition(x, y) (0x58), redraw into dst (0xa8), setPosition(the saved point) (0x5c). a
    // type whose setPosition takes an anchor off overrides it; without one this is drawAt
    virtual void pasteInto(Surface& dst, int x, int y) { drawAt(dst, x, y); }
    // CGraphicsObject::redraw(dest) 0x10001933: own pixels at the own position into dst's pixels
    // (a validation queue entry); an object without pixels of its own draws nothing
    virtual void redrawInto(Surface& dst) { drawAt(dst, getRect().x0, getRect().y0); }
    // CGraphicsObject::SetDestiny 0x10006654 (+0x2c): the surface it draws into, which
    // GetBoundingBox 0x1000553d cuts the box to; the size is all that is read
    virtual void setDestiny(int w, int h) {}
    // CGraphicsObject+0xb0: the current bitmap has an alpha channel
    virtual bool hasAlpha() const { return false; }
    // GetPixel(alpha channel, point) (vtable 0x88) at screen coordinates
    virtual uint8_t alphaAt(int x, int y) const { return 0xff; }
    // risp's CRefreshScreen::getGraphicsAt 0x1004d640: GetPixel(-1, ClientCoords(point)) 0x10020cc0 as it indexes
    // (an IMAGE overrides it); everything else as alphaAt. riu's 0x1008c640 reads it the same way (0x10024d70)
    virtual uint8_t getPixelAlphaRisp(int x, int y) const { return alphaAt(x, y); }
    // a class's own testHit slot (CGraphicsObject vt 0x50 in riwc): 0 / 1, or -1 for CGraphicsObject's own
    // (the bounding box, then the alpha: engine::gfxTestHit)
    virtual int testHitOwn(int x, int y, bool ignoreAlpha) const { return -1; }
    // alphaAt of n pixels from x,y on
    virtual void alphaRow(int x, int y, int n, uint8_t* out) const {
        for (int i = 0; i < n; i++) out[i] = alphaAt(x + i, y);
    }
    // false while the picture it would draw is still being decoded in the background; it
    // asks for that decode to go first (the runtime then holds the frame, game clock stopped)
    virtual bool readyToDraw() { return true; }
    // CGraphicsObject::SetClippingRect (vtable 0xfc), object-local; false when the type does not clip
    virtual bool setClippingRect(const Rect&) { return false; }
    // CGraphicsObject Width/Height (vtable 0xc4/0xc8) and the alpha plane (+0xb0, null when
    // there is none or it is compressed) the collision inspector reads
    virtual int gfxWidth() const { return boundingBox().x1 - boundingBox().x0; }
    virtual int gfxHeight() const { return boundingBox().y1 - boundingBox().y0; }
    virtual const uint8_t* gfxAlpha() const { return nullptr; }
    // the bytes the object's own alpha pointer holds as the dll's direct reads of it index them (risp +0xbc, riu
    // +0x9c: the collision walk, getAlpha, mergeAlpha's mask), n their count: the plane, or for a frame risp / riu
    // keep rle packed its stream (objects::Animo, GameProfile::annRleAlpha)
    virtual const uint8_t* gfxAlphaBytes(size_t& n) const {
        const uint8_t* a = gfxAlpha();
        n = a ? (size_t)std::max(0, gfxWidth()) * (size_t)std::max(0, gfxHeight()) : 0;
        return a;
    }

    // CGraphicsObject::addObject N 0x100bc720 (vt of any graphics object): d goes into the
    // validation queue (+0x144) every time (CXVector::contains 0x10004ca5 compares the element
    // wrappers with d, so it never finds it), d gets this as an invalidate observer, this a
    // +0x30 copy of its pixels when it has none. only CGraphicsObject::Redraw, an IMAGE's,
    // paints the queue (Image overrides these); CAnimo::Redraw and CMultilineText6::Redraw do
    // not, so here the queue is only kept
    virtual void addObject(Drawable* d) {
        if (!d) return;
        validationQueue.push_back(d);
        hasBackup = true;
    }
    // onDestroy 0x100017da, which the queued object's dtor (~CGraphicsObject 0x100bd960) calls
    // on its observers: removeObject
    virtual void removeObject(Drawable* d) { std::erase(validationQueue, d); }
    std::vector<Drawable*> validationQueue;
    bool hasBackup = false;

    // the refresh regions of risp / riu (gfx/refreshregion_riwc_ric_riu_risp.cpp, engine::GameProfile::refreshRegions).
    // CGraphicsObject +0x3c (risp) / +0x1c (riu), the canvas: SetCanvas (risp 0x10021e60) in CRefreshScreen::put,
    // never set back (operator>> leaves it), so a removed object still invalidates its old canvas
    Canvas* canvas3c = nullptr;
    // CRefreshScreen::Invalidate(r) of that canvas, when there is one (the dll sites test +0x3c / +0x1c)
    void regionInvalidate(const Rect& r);
    // riu's +0x108, the invalidated flag: CGraphicsObject::Invalidate 0x10025b60, Move 0x10024c50, CAnimo::Move
    // 0x100050d0 and SetFrame 0x10006600 set it, isInvalidated 0x10025bc0 (__redraw's first branch) reads and clears it
    bool invalidated108 = false;
    // CGraphicsObject::GetClippingRect (risp 0x100027b0, +0x6c; riu +0x54): the rect setClippingRect wrote, object
    // local; empty for a type that keeps none
    virtual Rect clippingRect() const { return {}; }
    // CGraphicsObject::Size (risp vt 0x6c 0x10002720, riu vt 0x70 0x10002bc0): +0x48 / +0x4c, what __redraw's drawn
    // mark compares with the region's part of the box
    virtual int regionSizeW() const { return gfxWidth(); }
    virtual int regionSizeH() const { return gfxHeight(); }
    // the type's Redraw draws only inside its clipping rect (CGraphicsObject::Redraw risp 0x100210a0, CAnimo::Redraw
    // 0x10003470 hands it to the frame): __redraw's clip to the region holds. false: the whole object each time
    virtual bool redrawHonoursClip() const { return true; }
    // ~CButton N 0x100a3130 / W 0x100a38f0 deleted this graphic while its owner still holds it
    // (the port keeps it alive). strict stops where the dll next reads through it
    // (objects/freedgfx.h)
    bool deletedByDll = false;
};

class Canvas;
// risp's CRefreshScreen::getGraphicsAt 0x1004d640 (canvas_risp.cpp): x, y, min, max only
// (engine::GameProfile::canvasGraphicsAt)
Drawable* graphicsAtRisp(const Canvas& c, int x, int y, int minPrio, int maxPrio);

class Canvas {
public:
    int width = 800, height = 600;

    // CRefreshScreen::put 0x10004151 / operator<< 0x10003dd7, ignored when already present
    void put(Drawable* d, int priority);
    // CRefreshScreen::operator>> 0x100012d0
    void remove(Drawable* d);
    // CRefreshScreen::SetPriority 0x10004444: remove + add, so it lands after equal priorities
    void setPriority(Drawable* d, int priority);
    // CRefreshScreen::GetPriority 0x10007a90
    int priority(const Drawable* d) const;
    // CValidationQuene::find 0x100053df
    bool contains(const Drawable* d) const;

    // CBackgroundManager+0x14 is a surface of its own. an image file or a graphics object is
    // drawn into a fresh one at its own position (SetBackground(CGraphicsObject*) 0x1000523b);
    // the surface itself sits at 0,0 and its position is the scroll offset
    void setBackground(const formats::Bitmap& bmp, int x = 0, int y = 0);
    void setBackgroundObject(Drawable* d);
    // SetBackground(CColor*) 0x10004291 with no colour: a screen sized surface of CColor(7,7,7)
    void blankBackground();
    // riu's CBackgroundManager::SetBackground(CColor*) 0x1008ae00 (canvas_riu.cpp): the old surface deleted and
    // +0x10 0; a colour (its GetInBPP value here): a screen sized CDirectDrawSurface, Fill (vt 0x48, 0x100180a0)
    // with it. null leaves no surface (no CColor(7, 7, 7)); the mode (+0x20) is not touched. unreachable in riu:
    // CRefreshScreen::SetBackground(CColor*) 0x1008b92b is its only caller, and nothing calls that
    void setBackgroundColorRiu(const uint16_t* color);
    // SetBackground((CGraphicsObject*)0) as in CUnit6::done 0x10003a8a: no surface at all
    void clearBackground();
    // CBackgroundManager::setBackground(CDirectDrawSurface*) N 0x100ca300 (W 0x100ca380, the
    // same): the old surface deleted, +0x14 = the given one (its own position, the scroll
    // offset, stays as it is), mode 0, checkScrollMode. a null one is called through by
    // checkScrollMode. unreachable in RiKN/RiKwA: no dll caller, neither exe imports it
    void setBackgroundSurface(const Surface* s, int x, int y);
    // setPosition / Move (vtable 0x58 / 0x6c) on getBackgroundIfc (SETBKGPOS / MOVEBKG)
    void setBackgroundPos(int x, int y);
    void moveBackground(int dx, int dy);
    int backgroundX() const { return bkgX_; }
    int backgroundY() const { return bkgY_; }
    Surface* background() { return hasBkg_ ? &bkg_ : nullptr; }
    // for a save state (gfx/canvas_state.cpp): the picture file the background's pixels are, "" once anything
    // else set them or wrote into them. nothing else reads it
    std::string bkgFile;
    // the same for a background that may have been written into since (PASTE, GRBUFFER): the picture file its
    // surface was made of (the scene's BACKGROUND or a script's SETBACKGROUND) and the name it was given as, ""
    // once another setter made it. a state then holds the changes only
    std::string bkgMade, bkgMadeName;
    // the picture file (its vfs key, its generation when read) the background's pixels are bit by bit, as
    // SetBackground(CXString) drew them of its img picture: "" once another setter made them or anything could
    // have written into them (PASTE, GRBUFFER, a state's changes). a script's MOVEBKG leaves it, where bkgFile
    // goes. for the two below and a state's parts that draw the file again (canvasobserver.cpp)
    std::string bkgPixelsOf;
    uint64_t bkgPixelsGen = 0;
    // what hands the background's surface to a writer calls this first: neither mark holds from then on
    void backgroundWritten() { bkgFile.clear(), bkgPixelsOf.clear(); }
    bool bkgPlain() const { return bkg_.alpha.empty(); }
    // setBackground without its blit: the pixels are a surface setBackground(bmp, 0, 0) made before of the same
    // picture (this canvas's or another's), so the copy it would make of them is them
    void setBackgroundPixels(int w, int h, std::vector<uint16_t>&& px);
    // the background's pixels, for a copy
    const std::vector<uint16_t>& bkgPixels() const { return bkg_.px; }
    // a state loaded into the running game of its scene (app_main.cpp gKeptPictures): when the background is
    // dropped (the scene's end) and its pixels are still a file's, they are moved here in place of freed, once
    KeptBackground* keepBkg = nullptr;
    int scrollMode() const { return mode_; }
    // CRefreshScreen+0x188: the notifier calls are made (ENABLENOTIFY), 0 from the constructor
    bool notify = false;
    // CRefreshScreen+0x48, the window depth (GETBPP 0x10005fd8); 16 here, 15 picks the 555
    // branches of the runners
    int bpp = 16;
    // CRefreshScreen +0x160, written only by SetFlags(null, v) 0x10002324 (neither dll nor exe
    // calls it with null); __redraw ends with ToGrayScale when bit 2 is set
    int flags = 0;
    // a ~CButton (0x100a3130) deleted this CRefreshScreen as a CANVASOBSERVER's graphic: strict
    // stops at its next use (objects/freedgfx.h)
    bool screenDeleted = false;

    // what CRefreshScreen's dead exports read and write (port wave 9c, gfx/refreshscreen.h).
    // +0x168: __redraw N 0x100cc990 adds 1 at its start (render and redrawState here, once each)
    int32_t refreshCounter = 0;
    // +0x17c, the CRefreshRegion (a CXArray of CXRect*, +0x20 a flag byte): the ctor's
    // (N 0x100c9470 with 1) holds one null rect and the flag 1. the port keeps no dirty regions
    // (its redraw is the whole screen; Invalidate N 0x100cbc80 and __redraw's region pass do not
    // write this list here), so only validate changes it
    struct RefreshRegions {
        std::vector<std::optional<Rect>> rects{std::nullopt};
        uint8_t flag = 1;
    };
    RefreshRegions regions;
    // +0x170 the surface _catch makes, +0x174 its source (0 from the ctor, no dll code writes it
    // again), +0x178 the local surface (made only with the ctor's bool, which both callers pass
    // false)
    std::unique_ptr<Surface> catchSurface;
    const Surface* catchSource = nullptr;
    Surface* localDestiny = nullptr;
    // CValidationQuene::removeAll (vt 0x50) N 0x10007608: every element deleted (~CValidationElement
    // is memory only), the vector emptied; the objects themselves untouched
    void empty() { items_.clear(); }
    // CValidationQuene::find N 0x100cba20, then the element's +0x1c: SetFlags(object, v) N
    // 0x100cc040's element side (a null object writes +0x160, `flags`); false when not queued
    bool setElementFlags(const Drawable* d, int v);
    // GetFlags N 0x100cbfe0: the first element holding d, its +0x1c; none: 0
    int elementFlags(const Drawable* d) const;
    // getIndex N 0x100cc140: the index of the first element holding d; none: -1
    int indexOf(const Drawable* d) const;

    // CRefreshScreen::__redraw 0x10001f82: background then every visible object low to high
    void render(Surface& dst);

    // the refresh regions of risp and riu (gfx/refreshregion_riwc_ric_riu_risp.cpp; engine::GameProfile::refreshRegions 1
    // risp, 2 riu, 0 the other games, whose render draws every frame whole). the screen surface keeps its pixels
    // from one redraw to the next: __redraw puts the background back and draws the objects only inside the
    // regions invalidated since, an object once for every region its box touches (an alpha edge where two regions
    // overlap is blended twice)
    // CRefreshScreen::Invalidate(CXRect*) risp 0x1004d0e0 / riu 0x1008c2d0: the rect cut to the screen (null: all
    // of it) into the regions (risp also the background's rect list)
    void invalidate(const Rect* r);
    // CRefreshScreen::Invalidate(CGraphicsObject*) risp 0x1004d070 / riu 0x1008c260: a visible queued object's box
    void invalidateObject(const Drawable* d);
    // CGraphicsObject::Invalidate risp 0x10021a20 (vt 0x8c) / riu 0x10025b60 (vt 0x94) of d: its box on its canvas
    // (+0x3c / +0x1c), riu sets +0x108 first. no canvas: nothing
    static void gfxInvalidate(Drawable& d);
    // the region list's add (risp vt 0x60 0x1004bc60, riu vt 0x58 0x1008a520) and clear (risp vt 0x4c 0x1004bc00,
    // riu vt 0x48 0x1008a4e0); exposed for the tests
    void regionAdd(const Rect* r);
    void regionClear();
    // risp's CBackgroundManager rect list (+0x18 / +0x1c): Invalidate 0x1004c140 appends, Redraw 0x1004c310 blits
    // each, Validate 0x1004bf00 (CWindow::Redraw 0x10062910 after presenting) empties it
    std::vector<Rect> bgRects;
    void bgInvalidate(const Rect* r);
    // CWindow::Redraw's part after CRefreshScreen::Redraw (risp 0x10062910, riu 0x100a43c0): risp Validate, riu
    // the regions cleared on the blit path (no "pf" flip chain) and Invalidate(null) when the redraw asked for it
    void presented();
    // risp / riu: the whole picture now (a save state's load, Runtime::composeNow): the regions made full and the
    // background's list the whole screen for one redraw, then the pending ones as they were (the dll's screen
    // pixels are not in a state)
    void renderWhole(Surface& dst);
    // riu's CRefreshScreen::Redraw 0x1008bf60 sets the bool CWindow::Redraw then invalidates the screen with
    bool reinvalidate = false;
    // riu: the window's CSurface has a back buffer (fullscreen with "pf", CSurface ctor 0x10096390 with
    // isPageFlippingEnabled): CWindow::Redraw flips and never clears the regions
    bool flipChain = false;
    // the same redraw without composing dst: the background position wrap, then SetDestiny
    // and the objects' own redraw state (Drawable::redrawState) for every visible object
    void redrawState(Surface& dst);
    // CRefreshScreen +0x15c: the surface __redraw last drew into (0 from the constructor
    // 0x100cc5e0, set at 0x100cc9f4), SAVE 0x10002aa9 reads it. stale: the last redraw was a
    // redrawState, so the surface does not hold its picture yet
    Surface* lastFrame = nullptr;
    bool lastFrameStale = false;
    // redrawState calls that composed in full (no background over the whole screen)
    long stateFallbacks = 0;
    // CBackgroundManager::Redraw 0x100049d0 for one refresh region (null: the whole screen)
    void drawBackground(Surface& dst, const Rect* region = nullptr);
    // every visible item can draw without decoding on the spot
    bool readyToDraw();

    // CRefreshScreen::getGraphicsAt 0x10004624: highest priority hit, last of equals wins
    Drawable* graphicsAt(int x, int y, bool onlyVisible, int minPrio, int maxPrio, bool ignoreAlpha) const;

    struct Item {
        Drawable* d;
        int priority;
        // CValidationElement +0x1c: 0 from CValidationQuene::add N 0x100cb9b0, SetFlags(object, v)
        // N 0x100cc040 writes it (CAnimo::alwaysOnTop's 1), GetFlags N 0x100cbfe0 reads it
        int flags = 0;
        // port-rikn-2: +0x10 (1 from add N 0x100cb9b0) and +0x11 (0), which no code reads, and the element's
        // accessors no code calls (no reference at all; W twins 0x100cb960 .. 0x100cb9d0, port-rikwa): N 0x100cb8e0
        // +0x18 = v, 0x100cb8f0 +0x1c = v, 0x100cb900 the byte +0x10, 0x100cb910 +0x18, 0x100cb920 bit 0 of +0x1c,
        // 0x100cb930 +0x1c, 0x100cb940 the byte +0x11, 0x100cb950 +0x11 = b
        bool x10 = true;
        bool x11 = false;
        void setPriority(int v) { priority = v; }
        void setFlagsOf(int v) { flags = v; }
        bool getX10() const { return x10; }
        int getPriority() const { return priority; }
        bool flagBit0() const { return (flags & 1) != 0; }
        int getFlagsOf() const { return flags; }
        bool getX11() const { return x11; }
        void setX11(bool b) { x11 = b; }
    };
    // CRefreshScreen::SetFlags(CGraphicsObject*, int) 0x10002324: null sets +0x160 (flags), else
    // the element of +0x190 holding the object (CValidationQuene::find) gets +0x1c = v; false when
    // none holds it. nothing the port draws reads the element's +0x1c
    bool setFlags(const Drawable* d, int v);
    const std::vector<Item>& items() const { return items_; }
    // after a launcher pick the hand is drawn where the pick was: the game's own one, the top thing
    // drawn when it is small, stays off the picture while it is still at 0,0. only drawing changes
    void hideHandAtOrigin(bool on) { hideHand_ = on; }
    // that top thing is the hand and has left 0,0
    bool handMoved() const;
    // checks: the box of that top thing when it is small (the game's hand), else false
    bool handBox(Rect& r) const;
    // the game's own cursor as its scripts draw it (a hand the mouse moves): the top thing drawn when it is small and
    // the point x, y (the game's mouse) lies in its box or within 2 px of it; null for none
    const Drawable* cursorAt(int x, int y) const;
    // the picture render would make, without skip, for what is shown over the game while a save state loads
    // (platform/overlay.h drawLoadingState): nothing of the canvas is changed, no counter, no last frame
    void composeWithout(Surface& dst, const Drawable* skip);

private:
    template <class T>
    friend struct engine::state::StateIo;
    // __redraw with the regions (risp 0x1004c9d0, riu 0x1008ba60)
    void renderRegions(Surface& dst);
    // the launcher's hand at 0,0 that render leaves out (hideHandAtOrigin), null for none
    const Drawable* hiddenHand() const;
    const Drawable* topDrawn() const;
    bool hideHand_ = false;
    void checkScrollMode();
    // the start of CBackgroundManager::Redraw 0x100049d0: the position taken modulo the size
    // and written back, mode 0 to 1 or 2; false without a surface or with a zero size
    bool wrapBackground(int& px, int& py);
    // CBackgroundManager::Redraw's blits per mode for one region at the wrapped position
    template <class Blt>
    void backgroundBlits(int dstH, int px, int py, const Rect* region, Blt blt) const;
    // backgroundBlits of one region straight into dst (bltFast), for the refresh regions
    void backgroundRegion(Surface& dst, int px, int py, const Rect* region) const;
    // riu's CBackgroundManager::Redraw 0x1008afc0 (canvas_riu.cpp) for one refresh region (null: the whole
    // screen) at the background position as it is: blt(x, y, source rect). a region that wraps neither way is
    // taken modulo the background size in place, as the dll does to the region's own rect
    void backgroundBlitsRiu(int dstW, int dstH, int bx, int by, Rect* region,
                            const std::function<void(int, int, const Rect&)>& blt) const;
    // the background blits leave no pixel of dst from before
    bool backgroundCovers(const Surface& dst, int px, int py) const;

    std::vector<Item> items_;
    Surface bkg_;
    bool hasBkg_ = false;
    int bkgX_ = 0, bkgY_ = 0;
    int mode_ = 3;  // CBackgroundManager+0x20, 3 from the constructor 0x100013c0
};

// the window's CRefreshScreen (CWindow+0x70) as a CGraphicsObject, what getGraphicsObject
// N 0x10023520 / W 0x10023870 gives for a CANVASOBSERVER's name. the ctor N 0x100cc5e0 (stub
// 0x10003026, called by the CWindow ctor at 0x10101036 and CreateSurface at 0x10100e14, both with
// false) runs CGraphicsObject(window, GetScreenSize, bpp) 0x10003b39: +0x38/+0x3c the screen
// size, +0x7c/+0x80 0, +0x154 visible 1, +0x2c destiny 0; then +0x44 is freed and, the bool being
// false, left null. its vtable 0x1019459c is CGraphicsObject's but for Visible (0x7c), Redraw
// (0xac), Save (0xbc), Invalidate (0x100) and the refresh slots 0x118 / 0x11c
class ScreenObject : public Drawable {
public:
    explicit ScreenObject(Canvas& c) : canvas_(c) {}
    // +0x154: only CGraphicsObject::Visible writes it, which this class overrides
    bool isVisible() const override { return true; }
    // CRefreshScreen::Visible N 0x10007838: vt 0x7c (v) on every element of the validation queue
    // (+0x190) in order, its own +0x154 untouched. listed in its own queue it calls itself
    // again from the start until the stack runs out
    void setVisible(bool v) override;
    // CGraphicsObject::GetBoundingBox 0x1000553d: (0, 0) and the screen size, cut to the
    // destiny's size (+0x2c, set by __redraw's SetDestiny) and to a clipping rect
    Rect boundingBox() const override;
    // CGraphicsObject::getRect 0x100027bb: the position and the size
    Rect getRect() const override { return {posX, posY, posX + gfxWidth(), posY + gfxHeight()}; }
    // CRefreshScreen::Redraw 0x1000300d: __redraw only when +0x164 (the ctor's bool) is set
    void draw(Surface&) override {}
    // CGraphicsObject::redraw 0x10001933 with +0x44 null draws nothing
    void drawAt(Surface&, int, int) override {}
    void redrawInto(Surface&) override {}
    // CGraphicsObject::SetDestiny 0x10006654
    void setDestiny(int w, int h) override {
        destW_ = w;
        destH_ = h;
        hasDest_ = true;
    }
    // CGraphicsObject::SetClippingRect 0x10003fd0: +0x58..+0x64
    bool setClippingRect(const Rect& r) override {
        clip_ = r;
        return true;
    }
    // Width / Height (vt 0xc4 / 0xc8): +0x38 / +0x3c, the screen size from the ctor until a
    // setSize (vt 0xd0) writes them
    int gfxWidth() const override { return sizeSet ? w38 : canvas_.width; }
    int gfxHeight() const override { return sizeSet ? h3c : canvas_.height; }
    // the clipping rect +0x58..+0x64 (the ctor's empty one until SetClippingRect)
    Rect clip() const { return clip_; }

    // the CGraphicsObject part a STATICFILTER's LINK reaches (CGraphStaticFilter::apply N
    // 0x1008cf40 / W 0x1008d3d0, every kind's vt 0x24 on the object itself): setSize writes
    // +0x38 / +0x3c, GetPosition reads +0x7c / +0x80 (0 from the ctor), GetDataPtr (vt 0x4c, not
    // overridden) reads +0x44, which the ctor N 0x100cc5e0 frees and, its bool false, leaves null:
    // no dll code writes it again (__redraw N 0x100cc990 zeroes and locks its destination's +0x44,
    // not its own). so every kernel that reads a source pixel reads through null
    bool sizeSet = false;
    int w38 = 0, h3c = 0;
    int posX = 0, posY = 0;
    std::shared_ptr<formats::Bitmap> data44;
    uint8_t opacity = 0xff;  // +0xf8

private:
    template <class T>
    friend struct engine::state::StateIo;
    Canvas& canvas_;
    Rect clip_;
    bool hasDest_ = false;
    int destW_ = 0, destH_ = 0;
    bool inVisible_ = false;
};

// CDirectDrawSurface::Blt(src, x, y, rect) 0x1000196a: BltFast of rect of src to x, y; a
// rect bigger than src is replaced by all of src, centred
void bltFast(Surface& dst, const Surface& src, int x, int y, Rect r);

// CDirectDrawSurface::Redraw N 0x100b2fd0 / W 0x100b39e0 (the same code), the plain surface's vt
// 0xac: onto its destiny (+0x2c) at its position (+0x7c, +0x80) when -dest w < x < dest w and
// -dest h < y < dest h (vt 0xcc), the source rect x0 = -x for x <= 0 (else 0), y0 the same; x1 the
// width (+0x38) unless x + width reaches the destiny's width (vt 0xc4), then 800 - x; y1 the
// height unless y + height reaches the destiny's height (vt 0xc8), then 600 - y: the screen size
// written in (lst 0x100b30d9 `mov edx, 0x320`, 0x100b3107 `mov edx, 0x258`), not the destiny's;
// then Blt(dest, this, x + x0, y + y0, rect). no virtual call reaches it: the plain surfaces are
// the window's, the screen's, the backgrounds', _catch's and the second display's, none of which
// is on a refresh list or the owner (+0x158) Blt redraws after a lost surface
void ddsRedraw(Surface& dest, const Surface& src, int x, int y);
// risp's CDirectDrawSurface::Redraw 0x10016e40 (canvas_risp.cpp): r is the surface's CXRect at +0x80 (+0x84 ..
// +0x90), x / y its position (+0x94 / +0x98), the width +0x48 is src.w. unreachable in risp, as N's (above): no
// virtual call reaches a plain surface's vt 0x4c
void ddsRedrawRisp(Surface& dest, const Surface& src, int x, int y, Rect r);

inline void Drawable::regionInvalidate(const Rect& r) {
    if (canvas3c) canvas3c->invalidate(&r);
}

}
