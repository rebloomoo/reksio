#pragma once
// IMAGE: CMC_Image wrapping a CImage (single bitmap with absolute position)
#include "engine/collision.h"
#include "engine/dllmisc.h"
#include "engine/input.h"
#include "engine/resources.h"
#include "gfx/canvas.h"
#include "gfx/databuffer.h"
#include "objects/archive.h"
#include "objects/object.h"

#include <functional>
#include <optional>

namespace bloomoo::engine {
class Engine;
}

namespace bloomoo::objects {

class Image : public Object,
              public gfx::Drawable,
              public engine::MouseListener,
              public engine::CollisionObserver {
public:
    Image(Container* c, const script::CnvElement* e);
    ~Image() override;

    std::vector<std::string> signalNames() const override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    std::unique_ptr<Object> cloneObject() override;
    void verifyBehaviour(const std::string& key) override { (void)key; verifyMouse(); }

    // CMElementCreator::createObject N 0x100da410 / W 0x100da490 (masked the same): a bare
    // CImage of an element. unreachable in RiKN/RiKwA: no reference but the export table
    static std::unique_ptr<Image> createObject(Container* window, const script::CnvElement& e);
    // CImage(CWindow*, CMElement*) N 0x100c23d0 / W 0x100c2450 (image_element.cpp). unreachable in
    // RiKN/RiKwA: no reference but the export table
    static std::unique_ptr<Image> fromElement(Container* window, const script::CnvElement& e);
    // CImage(CWindow*, CGraphicsObject*) N 0x100c1590 / W 0x100c1610 for a CImage source
    // (image_element.cpp). unreachable in RiKN/RiKwA: the only caller is CImageFile::Save N
    // 0x100c2a70 (objects/imagefile.cpp), export table only
    static std::unique_ptr<Image> fromObject(Container* window, const Image& src);
    // vt 0xbc, CGraphicsObject::Save(CXString, compression) N 0x100bc040 / W 0x100bc4c0: CFile::Open
    // (mode 0x16) of the path, then Save(CFile*, compression) N 0x100bc120 (graphicsSaveData) into it.
    // unreachable in RiKN/RiKwA from here: its caller is CImageFile::Save (imagefile.cpp)
    void saveFile(const std::string& path, int compression) const;
    // CMC_Image::load 0x10003de6 (body N 0x100631c0, W 0x10063640)
    void load(const std::string& file, bool b = true);
    // CMC_Image::done N 0x100630f0 (W 0x10063570, the same code)
    void done() override;
    // CMC_Image +0x54 (getImage N 0x10062490): the CImage this IMAGE holds. its own (this
    // object's CImage side), or in a scene the CImage the unit's CResourcesManager lists under
    // the file name, which can be another IMAGE's own or one made for a load
    Image* cimage() { return img_; }
    const Image* cimage() const { return img_; }
    // CMC_Image::serialize N 0x10063570 / W 0x100639f0 (vt 0x98, STOREBINARY's tree); the
    // CMC_Object part 0x100016bd is not written, as for CMC_Array and CMC_EditBox
    void serialize(XArchive& ar);
    // vt 0x98: CMC_Object::serialize 0x100016bd first, then the body above
    void archive(XArchive& ar) override {
        serializeBase(ar);
        serialize(ar);
    }

    bool isVisible() const override { return visible && bmp_; }
    uint64_t drawKey() const override { return (uint64_t)(uintptr_t)bmp_.get() ^ (uint64_t)opacity << 56; }
    void setVisible(bool v) override { gfxVisible(v); }
    // CGraphicsObject::Visible (risp 0x10020670 / riu 0x10024760): the byte, then Invalidate (vt 0x8c / 0x94) while
    // the refresh regions run (gfx/refreshregion_riwc_ric_riu_risp.cpp)
    void gfxVisible(bool v) {
        visible = v;
        if (gfx::regionDll()) gfx::Canvas::gfxInvalidate(*this);
    }
    // CGraphicsObject::GetBoundingBox 0x1000553d
    gfx::Rect boundingBox() const override;
    gfx::Rect getRect() const override;
    void draw(gfx::Surface& dst) override;
    // a hidden pass: Redraw 0x100058cb's own part, the DRAWONTO queue into the own pixels
    void redrawState(int, int) override { redrawOwn(); }
    void redrawInto(gfx::Surface& dst) override;
    void setDestiny(int w, int h) override { destW_ = w, destH_ = h; }
    void drawAt(gfx::Surface& dst, int x, int y) override;
    void pasteInto(gfx::Surface& dst, int x, int y) override;
    bool hasAlpha() const override { return bmp_ && bmp_->hasAlpha(); }
    uint8_t alphaAt(int x, int y) const override;
    uint8_t getPixelAlphaRisp(int x, int y) const override;
    // CGraphicsObject::SetClippingRect 0x10003fd0 (+0x58..+0x64)
    bool setClippingRect(const gfx::Rect& r) override {
        clip = r;
        return true;
    }
    gfx::Rect clippingRect() const override { return clip; }
    // Width/Height +0x38/+0x3c, the alpha plane +0xb0 (the collision inspector)
    int gfxWidth() const override { return bmp_ ? bmp_->w : 0; }
    int gfxHeight() const override { return bmp_ ? bmp_->h : 0; }
    const uint8_t* gfxAlpha() const override { return bmp_ && bmp_->hasAlpha() ? bmp_->alpha.data() : nullptr; }
    const uint8_t* gfxAlphaBytes(size_t& n) const override {
        n = bmp_ && bmp_->hasAlpha() ? bmp_->alpha.size() : 0;
        return gfxAlpha();
    }
    // CCollisionObserver
    void onCollision(gfx::Drawable* a, gfx::Drawable* b) override;
    void onCollisionFinished(gfx::Drawable* a, gfx::Drawable* b) override;
    void sceneMonitorCollisions(bool alpha);  // CMC_Scene::monitorCollisions 0x100036e8
    void removeCollisionsMonitoring();        // CMC_Image::removeCollisionsMonitoring 0x10004f7a

    // CMC_Image mouse listener (registered by verifyBehaviour 0x100624a0)
    bool onMouseMove(int x, int y) override;
    bool onClick(int button, int x, int y) override;
    bool onRelease(int button, int x, int y) override;

    const formats::Bitmap* bitmap() const { return bmp_.get(); }
    // the file it loaded, for the debug overlay's labels only (read, nothing set)
    const std::string& debugFile() const { return file_; }
    // the CImage's own +0x44 buffer for a writer (GRBUFFER DESTINY, SCROLL): the bitmap shared
    // with the resource cache is copied on the first write
    formats::Bitmap* writableBitmap();
    // a STATICFILTER takes the pixels (+0x44/+0xb0) away and gives them back
    std::shared_ptr<formats::Bitmap> bitmapRef() const { return bmp_; }
    bool bitmapOwned() const { return owned_; }
    void setBitmapRef(std::shared_ptr<formats::Bitmap> b, bool owned) {
        bmp_ = std::move(b);
        owned_ = owned;
    }
    int x = 0, y = 0;          // CImage +0x7c/+0x80
    int fileX = 0, fileY = 0;  // CMC_Image +0x58/+0x5c, the reset position
    // CMC_Image::GetStartingPosition N 0x1001f4a0 / W 0x1001f7f0 (+0x58, +0x5c into the CXPoint)
    // and SetStartingPosition N 0x1001f4c0 / W 0x1001f810 (+0x58, +0x5c = the two ints).
    // unreachable in RiKN/RiKwA: each body's only reference is its stub, whose only one is the
    // export table
    void GetStartingPosition(int& px, int& py) const {
        px = fileX;
        py = fileY;
    }
    void SetStartingPosition(int px, int py) {
        fileX = px;
        fileY = py;
    }
    bool visible = true;       // CImage +0x154
    uint8_t opacity = 0xff;    // CImage +0xf8
    int priority = 0;          // CMC_Image +0x60, PRIORITY
    bool toCanvas = false;
    int anchorX = 0, anchorY = 0;  // CImage +0x84/+0x88
    gfx::Rect clip;                // CImage +0x58..+0x64, bitmap coordinates, empty = none
    bool flippedH = false;         // +0x8c, FlipH swaps the rows
    bool flippedV = false;         // +0x8d, FlipV mirrors the columns
    bool monitorCollisions = false;  // CImage +0x140
    bool monitorCollision = false, monitorCollisionAlpha = false;  // CMC_Image +0x68/+0x69
    bool preload = false;          // +0x6a
    // CImage +0x16d (CFileResolver +0x15), FLUSHAFTERPLAYED through toRelease (CPlayable vt 0x10).
    // releaseAfterUse (vt 0x14) reads it in CImage::hide N 0x100c21e0, which flushes the pixels
    // first, and in serialize. that hide runs only from CResourcesManager::remove N 0x100df0d0 when
    // the last user lets go, right before the CImage is deleted, so nothing shows it but serialize
    bool releaseAfterUse = false;
    bool asButton = false;         // +0x66
    bool hover = false;            // +0x64
    bool listening = false;        // +0x65, the mouse listener is registered
    bool activeCursor = true;      // +0x67
    // CMC_Image::setAsButton(bool, bool) N 0x1001f4e0 / W 0x1001f830: +0x66 = 1 whatever the first
    // argument, +0x67 = the second. no listener is registered (ASBUTTON's runner does that).
    // unreachable in RiKN/RiKwA: the body's only reference is its stub, whose only one is the
    // export table
    void setAsButton(bool, bool cursorOn) {
        asButton = true;
        activeCursor = cursorOn;
    }
    // CGraphicsObject +0xb4, set only by setAlphaAsMask 0x10005466 (no dll caller, the export
    // table only; neither exe imports it): redraw copies through __copy_alpha_as_mask
    bool alphaAsMask = false;
    // risp's CGraphicsObject +0x60 / +0x64, written only by setScaleFactor 0x10022100 (float, the runner's
    // integer * 0.001); GetBoundingBox 0x10020730 scales the width and height by them. CGraphicsObject::initialize
    // 0x1001f5d0 sets both to 1.0
    float scaleX = 1.0f, scaleY = 1.0f;

    // CGraphicsObject::isAt 0x10001023 / isInside 0x10004601
    bool isAt(int px, int py, bool alpha) const;
    bool isInside(int px, int py, bool alpha) const;
    // CGraphicsObject::isNear(CXRect, int) 0x100028dd
    bool isNear(const gfx::Rect& r, int percent) const;
    // CGraphicsObject::FlipH 0x1000745f / FlipV 0x10005e20 / resetFlips 0x10006235
    void flipRows();
    void unpackForFlip();
    void flipColumns();
    void resetFlips();

    // CGraphicsObject::addObject 0x10004c50: the validation queue (+0x144) drawn into the
    // pixels by Redraw 0x100058cb, which first restores them from the backup (+0x30)
    void addObject(gfx::Drawable* d) override;
    void removeObject(gfx::Drawable* d) override;
    // a queued object's dtor: onDestroy's one removeObject, any second entry of it dropped (strict stops there)
    void queuedObjectGone(gfx::Drawable* d);
    // every entry for d dropped, the +0x30 copy kept (the port's cleanup for an ANIMO, whose dtor the dll leaves
    // in the queue)
    void dropQueued(gfx::Drawable* d);
    std::vector<gfx::Drawable*> queue;

    // SetPosition(x, y) 0x100076f8 (CGraphicsObject vt 0x64, reached through vt 0x58): the point
    // minus the anchor, then the collision notice
    void setPosition(int px, int py);
    // port-rikn-2: CGraphicsObject::GetPixel(int, int) N 0x100b9280 / W 0x100b9c90 (vt 0x90) of this CImage side:
    // CColor(0, 0, 0); with 0 <= x <= +0x38 and 0 <= y <= +0x3c (both ends in) and +0xc4 0, by +0x48: 16 (every
    // bitmap the port loads) Set(the word at w * y + x, 7); 15 the same with 6; 24 the three bytes; any other depth
    // nothing. a read past the pixels (x == w or y == h at the end) is foreign memory: strict stop, the guard 0.
    // unreachable in RiKN/RiKwA: the vtable slot and the export table only (doc line 2089)
    engine::DllColor gfxGetPixel(int px, int py) const;
    // CImage::show N 0x100c2170 (the CPlayable side's vt 0xa0), fromElement's VISIBLE: image_element.cpp
    void showPlayable(const std::string& name);
    // CMC_Image::GetPixel(int, int) N 0x1001f500 / W 0x1001f850: +0x54's vt 0x90 with the hidden CColor;
    // unreachable: its stub only from the export table
    engine::DllColor getPixelColor(int px, int py) const { return img_ ? img_->gfxGetPixel(px, py) : engine::DllColor(); }

private:
    template <class T>
    friend struct engine::state::StateIo;
    // CGraphicsObject::Move's inspector notice (objects/gfxref.cpp)
    friend void gfxMove(gfx::Drawable* d, int dx, int dy);
    // ric's CMC_Image::done (image_ric.cpp, GameProfile::imageDone)
    friend void imageDoneRic(Image& im);
    friend void imageDoneRiu(Image& im);
    friend void imageDoneRisp(Image& im);
    friend void imageDtorRisp(Image& im);
    friend void imageInitVisibilityRisp(Image& im, bool visible);
void showRisp(Image* p);
void hideRisp(Image* p);
    friend void showRisp(Image* p);
    friend void hideRisp(Image* p);
    friend void imageLoadInPlaceRiu(Image& im, const std::string& file);
    friend void imageDtorRiu(Image& im);
    friend std::string imageSave3DataRiu(const Image& im, int compression);
    friend bool imageRunnerRisp(Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                                script::Value& out);
    friend void imageCollisionRisp(Image& im, const char* sig, gfx::Drawable* a, gfx::Drawable* b);
    // risp's CImage +0x164 cleared by flush 0x10023df0 (CImage::hide 0x10024380 with releaseAfterUse): show
    // 0x10024320 loads the file again
    bool flushedRisp_ = false;
    // +0x54: this object's own CImage side, or another Image object's
    Image* img_ = this;
    bool hasImg_ = false;
    // this object's CImage side is in use (from initImage to its delete)
    bool selfLive_ = false;
    // a CImage made for a load while this object's own was still held, kept alive by it
    std::shared_ptr<Image> imgRef_;
    // the handle the unit's list keeps of this object's own CImage (the container owns it)
    std::shared_ptr<Image> unitRef_;
    // CImages this IMAGE let go of that nobody lists (remove found nothing): the dll leaks them,
    // on the screen
    std::vector<std::shared_ptr<Image>> leaked_;
    // the IMAGEs whose +0x54 is this object's own CImage
    std::vector<Image*> holders_;
    // the CImage's CPlayable name (CFileResolver +4: setFileName vt 4, getFileName vt 8 N
    // 0x10012670), the name the unit's list keeps it under
    std::string playName_;
    Value callImpl(script::Ctx& ctx, const std::string& m, script::Args& a, bool forward);
    std::shared_ptr<Image> selfRef();
    Image* freshImage();
    // new CImage(window), the file name (CPlayable vt 4 with cplay, else CGraphicsObject::
    // setFileName N 0x10012f50, +0x14), Load (vt 0x11c) with b
    void initImage(const std::string& file, bool b, bool cplay);
    // +0x54 let go of: hidden, off the screen and deleted
    void leaveImage();
    void dieAsImage();
    void positionChanged();
    void collisionSignal(const char* sig, gfx::Drawable* a, gfx::Drawable* b);
    engine::Engine* eng() const;
    formats::Bitmap& own();
    void paint(gfx::Surface& dst, int px, int py, bool writeBack);
    void redrawOwn();
    void redrawSelf(gfx::Surface& s);
    void verifyMouse();
    void pushLink();
    void syncLink();
    // LINK of a different size: the other's buffer, read with linkW_ x linkH_
    std::shared_ptr<formats::Bitmap> linkSrc_;
    int linkW_ = 0, linkH_ = 0;
    void unlinkDrawn();
    bool hasSignal(const std::string& sig) const;
    std::string file_;
    // CGraphicsObject +0x14 (getFileName 0x1000382d): the name CImage::Load(CXString, bool) sets
    // on an IMG load without error, and CGraphicsObject::setFileName N 0x10012f50 on CMC_Image::
    // load's branch without the unit's list; a clone (the copy ctor N 0x100c1640) and the JPEG
    // path keep ""
    std::string gfxFileName_;
    std::shared_ptr<formats::Bitmap> bmp_;
    // the loaded file, held as the scene's CResourcesManager holds its CImage
    std::shared_ptr<engine::ImgData> data_;
    // CGraphicsObject +0xc4 and +0xa0 of the loaded CImage: GetPixel(channel) decodes an RLE (4)
    // alpha plane for the read and leaves +0xa0 at w * h
    mutable int comp_ = 0;
    mutable int64_t alphaSize_ = -1;  // -1: the plane's own size (a bitmap given, not loaded)
    bool owned_ = false;
    int destW_ = -1, destH_ = -1;  // +0x2c, -1 = none
    // the images whose queue holds this one, +0x30 the pixels from before the first queued
    std::vector<Image*> drawnOnto_;
    std::vector<Image*> queuedImages_;  // the IMAGE entries of queue
    std::optional<gfx::DataBuffer2Dim> base_;
};

// a game that starts again in the process (platform/restart.h): no merge region kept, by object address, from before
void resetMergeStates();
// the merge states for a save state (gfx/canvas_state.cpp): the object each is kept on, the region, the saved alpha
struct MergeStateView {
    const gfx::Drawable* on = nullptr;
    int l = 0, t = 0, r = 0, b = 0;
    bool held = false;
    std::vector<uint8_t> saved;
};
std::vector<MergeStateView> mergeStateList();
void setMergeStateList(const std::vector<MergeStateView>& v);
// CGraphicsObject::mergeAlpha N 0x10006136 (body 0x100bba60, W 0x100bbee0) on self, whose +0x38
// and +0x3c are w and h: the mask's alpha copied into self's at (px, py). the region and the
// bytes it replaced stay on the mask (+0x104..+0x118), so the next merge with that mask, into
// any object, puts them back there first (restoreAlpha 0x10001bbd). alpha hands out self's
// writable alpha plane and its length, null without one
void mergeAlpha(const gfx::Drawable* self, int w, int h, const std::function<uint8_t*(size_t&)>& alpha, int px, int py,
                const gfx::Drawable* mask);
// CGraphicsObject::Save(CFile*, compression) N 0x100bc120: the file an IMAGE's SAVE writes (compression
// 0; any other only goes into the header, the pixels raw)
std::string graphicsSaveData(const formats::Bitmap& b, int x, int y, const gfx::Rect& clip, int compression = 0);
// a deleted object's +0x104..+0x118 go with it
void dropMergeState(const gfx::Drawable* mask);

// ric's CMC_Image::done 0x10073020 and the message box of CImage::Load 0x1002fb10 (image_ric.cpp; set into
// GameProfile::imageDone / imageFileMissing by engine/game_img_ric.cpp)
void imageDoneRic(Image& im);
// GameProfile::imageDone of riu (image_riu.cpp): CMC_Image::done 0x10054280
void imageDoneRiu(Image& im);
// GameProfile::imageNameIsImg / imageFileMissing of riu (image_riu.cpp): CImage::Load(CXString, bool) 0x10028c50
bool imageNameIsImgRiu(const std::string& name);
void imageFileMissingRiu(const std::string& name);
void imageFileMissingRic(const std::string& name);
// riu (image_riu.cpp): CMC_Image_Runner::load 0x100547a0 (Load(name, true) on the IMAGE's CImage), the teardown of
// ~CMC_Image 0x10053190, and CImage::Save3(CFile*, _compression) 0x10029300 (the 0x25 byte NVI header and the data)
void imageLoadInPlaceRiu(Image& im, const std::string& file);
void imageDtorRiu(Image& im);
std::string imageSave3DataRiu(const Image& im, int compression);
// risp (image_risp.cpp): CMC_Image_Runner::run 0x100333a0's own cases, CMC_CanvasObserver_Runner::run 0x1002dc80's,
// CImage::Load(CXString, bool) 0x10023bb0's name test and missing file, CMC_Image::onCollision 0x10033180
bool imageRunnerRisp(Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                     script::Value& out);
bool observerRunnerRisp(Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                        script::Value& out);
bool imageNameIsImgRisp(const std::string& name);
void imageCollisionRisp(Image& im, const char* sig, gfx::Drawable* a, gfx::Drawable* b);
void imageDoneRisp(Image& im);
void imageDtorRisp(Image& im);
void imageInitVisibilityRisp(Image& im, bool visible);

}
