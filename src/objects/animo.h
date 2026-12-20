#pragma once
#include <map>
// ANIMO: CMC_Animo wrapping the CAnimo6 player (frame state machine, canvas drawable)
#include "engine/anim.h"
#include "engine/collision.h"
#include "engine/input.h"
#include "engine/resources.h"
#include "engine/sound.h"
#include "gfx/canvas.h"
#include "objects/object.h"

#include <functional>

namespace bloomoo::engine {
class Engine;
}

namespace bloomoo::objects {

class Animo;

// a CFrame of the player's +0x228 (vtable 0x1019bfb4, CFrame(CWindow*) 0x100a7250) as a graphics
// object of its own: what getGraphicsObject gives for `ANIMO!FRAME`. its slots are
// CGraphicsObject's but for SetPosition (0x60 / 0x64), Move (0x68 / 0x6c), redraw (0xa8),
// GetPosition (0xd8, +0x164) and SetPosOffset (0x118). the position (+0x7c, which LoadHeaderNew
// writes with +0x164) is the image's, so the player's frame data is read through
class FrameObject : public gfx::Drawable {
public:
    FrameObject(Animo& a, int img) : a_(a), img_(img) {}
    // +0x154, 1 from CGraphicsObject(CWindow*) 0x10004471
    bool isVisible() const override { return visible_; }
    // CGraphicsObject::Visible 0x10006f82: +0x24 (the window) is set for every frame
    void setVisible(bool v) override { visible_ = v; }
    // CGraphicsObject::GetBoundingBox 0x1000553d: the frame's own rect, cut by a clipping rect
    gfx::Rect boundingBox() const override;
    // CGraphicsObject::getRect 0x100027bb
    gfx::Rect getRect() const override;
    // CGraphicsObject::Redraw 0xac (0x100058cb): with a destiny, redraw (0xa8) into it: CFrame::redraw
    // 0x10001d89, the frame's pixels at its own position with its own opacity and clip
    void draw(gfx::Surface& dst) override;
    void drawAt(gfx::Surface& dst, int x, int y) override;
    bool hasAlpha() const override;
    uint8_t alphaAt(int x, int y) const override;
    bool setClippingRect(const gfx::Rect& r) override {
        clip_ = r;
        return true;
    }
    gfx::Rect clippingRect() const override { return clip_; }
    int gfxWidth() const override;
    int gfxHeight() const override;
    int image() const { return img_; }
    // the player whose frame this is (a save state names a frame object by it and the image)
    const Animo& animo() const { return a_; }
    // +0xf8: 0xff from initialize 0x100076da; CAnimo6::redraw 0x100af330 sets it to the player's
    // (SetOpacity, vt 0x3c) each time it draws the frame, and does not set it back
    uint8_t opacity = 0xff;
    // +0x15c / +0x160, the position offset: 0 from every CFrame ctor and SetPosition(int, int);
    // only CFrame::Move (vt 0x6c) and SetPosOffset (vt 0x118) change it, which no port path calls
    // on a frame object
    int32_t posOffX = 0, posOffY = 0;
    // CFrame::getPosOffset N 0x10013e30 / W 0x10013fe0: +0x15c, +0x160 into the point. unreachable
    // in RiKN/RiKwA: the body's only reference is its stub, whose only one is the export table
    void getPosOffset(int32_t* p) const {
        p[0] = posOffX;
        p[1] = posOffY;
    }

private:
    template <class T>
    friend struct engine::state::StateIo;
    Animo& a_;
    int img_;
    bool visible_ = true;
    gfx::Rect clip_;
};
// the scene unit's CRandomPlayable (PLAYRAND): CUnit6::initialize 0x100011cc makes it with its
// 1 s timer, CUnit6::done 0x10003a8a deletes it
void startRandomPlayable(engine::Engine& en);
// the unit's PLAYRAND entries now (a save state has no form for them yet)
size_t randomPlayableEntries(engine::Engine& en);
void stopRandomPlayable(engine::Engine& en);

class Animo : public Object,
              public gfx::Drawable,
              public engine::Playable,
              public engine::MouseListener,
              public engine::CollisionObserver {
public:
    Animo(Container* c, const script::CnvElement* e);
    ~Animo() override;

    std::vector<std::string> signalNames() const override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    std::unique_ptr<Object> cloneObject() override;
    void verifyBehaviour(const std::string& key) override { (void)key; verifyHandlers(); }

    // CMC_Animo::load 0x10002ff9
    void load(const std::string& file, bool preload);
    // the part of load past the file name compare: a fresh or listed player
    void loadPlayer(const std::string& file, bool preload);
    // a CAnimo6 of its own for the file (new CAnimo6, setFileName, Load when preload), no unit
    // list: what a sequence or the canvas observer makes for a file
    void loadFile(const std::string& file, bool preload);
    // a plain CAnimo (CAnimo(CWindow*, CXString) N 0x100af030), not a CAnimo6: a SPEAKING's file
    // animation (CSpeakingAnimation::setAnimation N 0x100e0c80). CAnimo::Redraw N 0x10014100 does
    // not copy +0x148..+0x150 into the frame as CAnimo6::redraw 0x100af330 does, so the frame keeps
    // its own scale 1, 1 and angle 0: it is never turned
    bool plainCAnimo = false;
    // the tail of CAnimo::Load with already decoded data (also used by tests)
    void attach(std::shared_ptr<engine::AnnData> d);
    // CAnimo::Load(CXString)'s tail with +8 clear: frame 0, getFirstEvent, SetEventFrame
    void loadTail();
    // CAnimo::Load(CXString) N 0x100aede0 / W 0x100af5d0 on decoded data (null: Open failed):
    // the stack CFile's Close, the tail, then ~CFile's second fflush / fclose of the same FILE
    void loadAnnFile(std::shared_ptr<engine::AnnData> d);
    // what ~CFile's second fclose meets: 0 a freed stream (fflush 0, fclose EOF, nothing
    // changes), 1 the stream PlaySoundFX opened during the tail, in the slot Close freed
    int lastLoadSecondClose() const { return lastSecondClose_; }
    // getAnimo 0x100063f2 is +0x58: null until a load
    bool hasPlayer() const { return hasPlayer_; }
    // the CAnimo6 at +0x58: this object's own, or in a scene the listed player of the file that
    // another ANIMO made first (CResourcesManager::get 0x10004f66, shared by reference count)
    Animo* player() { return player_; }
    const Animo* player() const { return player_; }
    // a test's load: a player, with its data already decoded
    void attachPlayer(std::shared_ptr<engine::AnnData> d) {
        hasPlayer_ = selfLive_ = true;
        attach(std::move(d));
    }

    // ---- CAnimo -----------------------------------------------------------
    bool loaded() const { return data_ != nullptr; }
    int numEvents() const;
    int numImages() const;
    int eventFrames(int ev) const;               // GetNOFInEvent
    std::string eventName(int ev) const;         // GetEventName, -1 = current
    int eventByName(const std::string& n) const; // resolveEventName, -1 when missing
    int eventNo(const std::string& n) const;     // getFrameNo/GetEventNo(name), 0 when missing

    void play(int ev, int frame);                 // Play(_animoevent, int, int)
    void play(const std::string& ev, int frame);  // Play(CXString, int, int)
    void playCurrent();                           // CPlayable::play
    void playReverse(const std::string& ev, int frame);  // CAnimo::playReverse
    void stopNoNotify();                          // StopNoNotify
    void continuePlay();                          // CAnimo::Continue
    void stop(bool notify);                       // CPlayable::stop
    void pause();
    void resume();
    void setEventFrame(int ev, int frame);
    int setEventFrame(int ev, const std::string& frameName);
    void setFrame(int image);                     // SetFrame(int)
    int next();
    int prev();
    void show();
    void hide();
    void flush();  // CAnimo::Flush 0x100073c9
    void loadFlushRiu();  // riu's / risp's CAnimo::Flush (0x10004cd0 / 0x10004ab0) as Load(CXString) runs it
    // CAnimo::getFrame N 0x100a8880 (W 0x100a9050): over the events in order (+0x21c), each frame
    // record (+0x1e0) whose name (a null name pointer reads "") equals the name ignoring case
    // gives the frame object +0x228[the event's image index]; else null. the frame objects are
    // this player's (a clone's are its own here, the dll's share them)
    gfx::Drawable* getFrame(const std::string& name);
    // the frame object of image img when one was handed out, else null
    FrameObject* frameObject(int img) const { return img >= 0 && img < (int)frameObjs_.size() ? frameObjs_[(size_t)img].get() : nullptr; }
    void setVisible(bool v) override;             // CGraphicsObject::Visible

    // geometry
    int imageW() const { return w_; }
    int imageH() const { return h_; }
    int drawnX() const;  // GetPosition
    int drawnY() const;
    int globalX() const { return gx_; }
    int globalY() const { return gy_; }
    void setGlobalPosition(int x, int y);
    // CAnimo::SetPosition(int, int) 0x10003eb3 (vtable 0x64): every frame image moved to (x, y)
    void setFramePositions(int x, int y);
    void move(int dx, int dy);
    // CAnimo::alwaysOnTop N 0x100ab100 / W 0x100ab8d0 (the CPlayable side's vt 0xa8, this - 0x158):
    // with a window (+0x24) and a refresh screen (+0x28), SetFlags(this, 1) on it: the element of
    // the screen's list holding this animo gets 1 (none: nothing). no code caller (vt only)
    void alwaysOnTop();
    // CFrame GetBoundingBox (CGraphicsObject 0x1000553d): the image's own rect, left/top >= 0
    gfx::Rect frameBox(int image) const;
    bool isInside(int x, int y, bool alpha) const;  // CAnimo::isInside 0x100014c4
    bool isAt(int x, int y, bool alpha) const;      // CAnimo6::isAt 0x10004665
    bool isNear(const gfx::Rect& r, int percent) const;  // CGraphicsObject::isNear 0x100028dd

    // state, public for tests and the debug overlay
    int ev = 0;         // +0x220
    int frame = 0;      // +0x1ec
    int image = -1;     // +0x214
    int state = 1;      // +0x238: 0 playing, 1 stopped, 2 paused
    // CPlayable+0x1c at +0x174 (getStatus): 0 from the ctors, Release and StopNoNotify, 1 from
    // Play, Resume and CPlayable::play(CXString), 2 from Pause
    int pstatus = 0;
    int32_t reverse = 0;  // +0x23c, the direction: step() takes previous when non zero (0x100ab390)
    int lastPlayed = 0; // +0x240
    int fps = 15;       // +0x244
    uint32_t flags = 0; // +0x224
    bool visible = false;  // +0x154
    uint8_t opacity = 0xff;  // +0xf8
    int priority = 0;   // CMC_Animo+0x5c, the PRIORITY property (also the mouse listener priority)
    bool toCanvas = false;
    bool flushAfterPlayed = false;  // the player's releaseAfterUse
    int anchorX = 0, anchorY = 0;  // +0x84/+0x88
    gfx::Rect clip;                // +0x58..+0x64, relative to GetPosition
    bool monitorCollisions = false;  // CGraphicsObject+0x140
    // the inspector entry (CCollisionInspector::addMonitoredObject): active, alpha test
    bool collisionMonitored() const;
    bool collisionAlpha() const;
    void sceneMonitorCollisions(bool alpha);  // CMC_Scene::monitorCollisions 0x100036e8
    void removeCollisionsMonitoring();        // CMC_Animo::removeCollisionsMonitoring 0x10005f51
    // CCollisionObserver
    void onCollision(gfx::Drawable* a, gfx::Drawable* b) override;
    void onCollisionFinished(gfx::Drawable* a, gfx::Drawable* b) override;
    bool monitorCollisionProp = false;       // CMC_Animo+0x65 MONITORCOLLISION
    bool monitorCollisionAlphaProp = false;  // CMC_Animo+0x66 MONITORCOLLISIONALPHA
    // the animo as a button (CMC_Animo as CMouseListener)
    bool focused = false;       // +0x60
    bool listening = false;     // +0x61 registered with the window
    bool asButton = false;      // +0x62 ASBUTTON
    bool preloadProp = true;    // +0x67 PRELOAD (the ctor's: empty or missing is true)
    // CMC_Animo::serialize N 0x1002f520 / W 0x1002f870 (vt 0x98, the same listing): CMC_Object::
    // serialize; storing: the CRefreshScreen priority of +0x58, the bytes +0x62, +0x65, +0x66, the
    // player's getFileName, (priority == -1), the player's +0x154, the int +0x5c, the player's
    // releaseAfterUse (+0x158 vt 0x14), +0x67. loading reads them back in that order, then load(name,
    // +0x67) (vt 0xa8), releaseAfterUse (vt 0x10), Visible (vt 0x7c), the scene's monitor call when
    // +0x65 or +0x66, and put at +0x5c when the stored (priority == -1) is set. unreachable in
    // RiKN/RiKwA: vt 0x98 runs only from CMC_Scene::serialize under STOREBINARY (no ^STOREBINARY(
    // in either game)
    void archive(XArchive& ar) override;
    bool onFirstFrame = false;  // +0x63 ONFIRSTFRAME
    // CMC_Animo::setOnFirstFrame N 0x1001c040 / W 0x1001c390: +0x63 = the byte. unreachable in
    // RiKN/RiKwA: the body's only reference is its stub, whose only one is the export table
    void setOnFirstFrame(bool v) { onFirstFrame = v; }
    bool activeCursor = true;   // +0x64

    // Drawable
    bool isVisible() const override { return visible && image >= 0; }
    uint64_t drawKey() const override { return (uint64_t)(uint32_t)image | (uint64_t)opacity << 32; }
    gfx::Rect boundingBox() const override;
    // CAnimo6::getRect N 0x100af770 / W 0x100aff30 (vt 0xdc): +0x228[+0x214]'s getRect (vt 0xdc,
    // CGraphicsObject 0x100027bb) plus the global position (+0x230, +0x234; CXRect::operator+
    // N 0x100fb870). a plain CAnimo (plainCAnimo) keeps the bounding box here as before
    gfx::Rect getRect() const override;
    void draw(gfx::Surface& dst) override;
    void drawAt(gfx::Surface& dst, int x, int y) override;
    void pasteInto(gfx::Surface& dst, int x, int y) override;
    // queued on an IMAGE: vtable 0xa8 is CAnimo6::redraw 0x10006686, the same frame draw
    // (current frame, own position, opacity, clip) into the image's pixels
    void redrawInto(gfx::Surface& dst) override { draw(dst); }
    const std::string& fileName() const { return file_; }
    bool hasAlpha() const override;
    uint8_t alphaAt(int x, int y) const override;
    // CGraphicsObject::GetPixel(-1, point) 0x100020cc on frame object img
    uint8_t frameAlpha(int img, int lx, int ly) const;
    // +0x22c: the frame object the last redraw drew, -1 before one (and after Flush)
    int drawnImage_ = -1;
    // +0x44 / +0xb0 (GetDataPtr, vt 0x4c, not overridden): CAnimo6::redraw 0x100af330 (W
    // 0x100afb30) sets them to the drawn frame's own (its vt 0x4c and +0xb0, a RiKN frame's turned
    // copy) after the frame's redraw; null before the first. a dynamic filter (WAVING) may put a
    // buffer of its own there, which the next redraw replaces
    formats::Bitmap* gobjData44();
    // +0x44 set to a buffer of the filter's own, or (frame >= 0) back to frame image frame's
    void setGobjData44(std::shared_ptr<formats::Bitmap> b, int frame = -1) {
        data44_ = std::move(b);
        data44Own_ = frame < 0;
        data44Frame_ = frame;
    }
    // the frame whose buffer +0x44 is (-1: none, or the filter's own)
    int gobjData44Frame() const { return data44Own_ ? -1 : data44Frame_; }
    std::shared_ptr<formats::Bitmap> data44_;
    bool data44Own_ = false;
    int data44Frame_ = -1;
    void setData44Frame(int i) {
        data44Own_ = false;
        data44_.reset();
        data44Frame_ = i;
    }
    // a presented frame that is not composed still runs CAnimo6::redraw 0x100af330
    void redrawState(int, int) override {
        if (!imageBitmap(image)) return;
        drawnImage_ = image;
        setData44Frame(image);
        if (image < (int)frameObjs_.size() && frameObjs_[image]) frameObjs_[image]->opacity = opacity;
    }
    void alphaRow(int x, int y, int n, uint8_t* out) const override;
    // CGraphicsObject::SetClippingRect 0x10003fd0: +0x58..+0x64
    bool setClippingRect(const gfx::Rect& r) override {
        clip = r;
        return true;
    }
    gfx::Rect clippingRect() const override { return clip; }
    int gfxWidth() const override { return w_; }
    int gfxHeight() const override { return h_; }
    const uint8_t* gfxAlpha() const override;
    // risp / riu (GameProfile::annRleAlpha): what CAnimo::Set (risp 0x1000a600, riu updateWithCurrentFrame 0x1000ae30)
    // copied from the current frame's alpha pointer: a frame kept rle packed gives its stream (engine::AnnData
    // rleAlpha), any other the plane; the other games the plane
    const uint8_t* gfxAlphaBytes(size_t& n) const override;
    // riu (GameProfile::animoRleDrawnDecoded): the current frame was the drawn one (+0x1cc) when Set copied it, so
    // decoded (CFrame::Redraw 0x10004300's DeCompressRLE2 0x10025ee0 until bringBackCompressed 0x10025f60)
    bool rleViewDecoded_ = false;
    // GetPixel(-1, point) of risp 0x10020cc0 / riu 0x10024d70 on the animo itself (its copied buffers), the point
    // local to the current frame
    uint8_t pikPixelAlpha(int lx, int ly) const;
    // the last such decode (pikPixelAlpha), kept while its input stays the same
    struct PikRle {
        const uint8_t* src = nullptr;
        size_t inLen = 0;
        long long n = -1;
        std::vector<uint8_t> out;
        bool past = false;
    };
    mutable PikRle pikRle_;
    // Playable
    bool isPlaying() const override { return state == 0; }
    // CPlayable vtable 0x4c / 0x50 / 0x68 for CAnimationManager::pause / resume
    void pausePlayable() override { pause(); }
    void resumePlayable() override { resume(); }
    // CPlayable::isPaused 0x10007a6d: bit 1 of +0x174
    bool isPausedPlayable() const override { return (pstatus >> 1) & 1; }
    // CMC_Animo_Runner::isPaused N 0x10030e20 / W 0x10031170: run id 14. no name maps to it in
    // prepareMthHashSet of either dll, so the parser never calls it
    Value isPausedRunner() const;
    int playableFps() const override { return fps; }
    void step() override { reverse ? prev() : next(); }
    // MouseListener: CMC_Animo::onMouseMove 0x10001d52, onClick 0x100058c1, onRelease 0x10003869
    bool onMouseMove(int x, int y) override;
    bool onClick(int button, int x, int y) override;
    bool onRelease(int button, int x, int y) override;
    bool takesClickAt(int x, int y) const override;
    // the touch screen's tap toggle (platform/touchtoggle.h): the last of ONFOCUSON / ONFOCUSOFF / ONCLICK the button
    // played was ONFOCUSON (the port's own, not saved), and showing it again
    bool touchOpen = false;
    void touchShow();

    const engine::AnnData* data() const { return data_.get(); }
    const formats::Bitmap* currentBitmap() const;
    const formats::Bitmap* frameBitmap(int i) const;  // the frame's +0x44, +0xb0, turned or not
    // for the debug overlay, read only: true when the frame shown is a turned copy (rikn's redraw 0x100be600), with
    // the angle and scales it was turned by
    bool turnOfFrame(float& angle, float& sx, float& sy) const;
    int frameW(int i) const;  // the frame's +0x38, +0x3c
    int frameH(int i) const;
    const formats::Bitmap* imageBitmap(int i) const;
    // the frame image's position (+0x7c/+0x80) and size (+0x38/+0x3c): the file's, unless a
    // STATICFILTER rewrote that image
    int imageX(int i) const;
    int imageY(int i) const;
    int imageW(int i) const;
    int imageH(int i) const;
    // what a filter takes from and gives back to one frame image (data +0x44, alpha +0xb0,
    // size, position); a null bitmap is the file's own
    struct ImageState {
        std::shared_ptr<formats::Bitmap> bmp;
        bool geo = false;
        int x = 0, y = 0, w = 0, h = 0;
    };
    ImageState imageState(int i) const;
    void setImageState(int i, const ImageState& st);
    // new pixels for image i (setSize to theirs), then Move(dx, dy) on that image
    void replaceImage(int i, formats::Bitmap bmp, int dx, int dy);
    // the current frame's pixels to write into (GetDataPtr 0x10002c0c of the CAnimo6, the frame's
    // buffer): this player's copy off the ANN cache, which drawing then uses; null without a frame
    formats::Bitmap* writableFrame() { return mutableImage(image); }
    // frame image i's own buffer (GetFrame(i)'s GetDataPtr): this player's copy off the ANN cache
    formats::Bitmap* writableImage(int i) { return mutableImage(i); }
    // +0x1e0[ev][i], the record of event ev's frame i (its +0 the name pointer, null when the
    // file had none): null here where the dll reads through a null table or row, or past the row
    const formats::AnnFrameRef* frameRecord(int ev, int i) const;
    // CAnimo +0xc4: CAnimo::LoadNew N 0x100a9e80 ends with +0xc4 = frames[0]->+0xc4, the first
    // image's compression from its header; the CGraphicsObject ctor's 0 before a load
    int packState() const;
    // CAnimo::Flush N 0x100a7f40: the walk over the frame refs (strictCrash on an old layout's garbage)
    void flushRefs() const;
    // CAnimo Get/SetAttachedFilter N 0x10013fe0 / 0x10014000 (+0x24c, +0x24a) and
    // Get/SetAttachedChangeFilter N 0x10014020 / 0x10014040: the change getter reads the
    // attached filter's +0x24c / +0x24a, not the +0x250 / +0x24b its setter writes. no ctor sets
    // them (heap bytes in the dll, 0 here) and nothing calls them: no dll caller, neither exe
    // imports them
    bool getAttachedFilter(uintptr_t* f) const {
        *f = attachedFilter_;
        return attachedFilterOn_;
    }
    void setAttachedFilter(bool on, uintptr_t f) {
        attachedFilter_ = f;
        attachedFilterOn_ = on;
    }
    bool getAttachedChangeFilter(uintptr_t* f) const {
        *f = attachedFilter_;
        return attachedFilterOn_;
    }
    void setAttachedChangeFilter(bool on, uintptr_t f) {
        attachedChange_ = f;
        attachedChangeOn_ = on;
    }
    bool readyToDraw() override;
    const formats::AnnFrameRef* frameRef(int ev, int fr) const;
    // the frame's name as SETFRAMENAME left it
    std::string frameName(int ev, int fr) const;

    // ---- CAnimo's export-only accessors (port wave 9b, animo_access.cpp). unreachable in
    // RiKN/RiKwA: each body's only reference is its stub, whose only one is the export table
    // Author N 0x10013f90 / Description N 0x10013fa0: this + 0x1f0 / + 0x200, the CXStrings
    std::string* Author() { return &author_; }
    std::string* Description() { return &description_; }
    // SetAnimoFlags N 0x10013fb0 / GetAnimoFlags N 0x10013fc0: +0x224
    void SetAnimoFlags(uint32_t f) { flags = f; }
    uint32_t GetAnimoFlags() const { return flags; }
    // RandomFramesNumber N 0x10013fd0: this + 0x248
    uint16_t* RandomFramesNumber() { return &randomFrames_; }
    // the CAnimo as CAnimo::Save3 N 0x100aa9b0 / W 0x100ab180 reads it (formats::AnnSaveAnimo), for the
    // vt 0xbc save CImageFile::Save N 0x100c2a70 makes (animo_save.cpp). unreachable in RiKN/RiKwA
    formats::AnnSaveAnimo saveModel() const;
    // GetGlobalPosition N 0x10014080: +0x230, +0x234 into the point
    void GetGlobalPosition(int32_t* p) const {
        p[0] = gx_;
        p[1] = gy_;
    }
    // GetCurrentFrameInSequence N 0x10014370: +0x1ec
    int GetCurrentFrameInSequence() const { return frame; }
    // SetDirection N 0x10014380 / GetDirection N 0x10014390: +0x23c as it is given
    void SetDirection(int32_t d) { reverse = d; }
    int32_t GetDirection() const { return reverse; }
    // SetFPS N 0x100143e0: below 1 is 1
    // riu 0x100038c0: the value as it is (GameProfile::animoSetFpsRaw)
    void SetFPS(int f);
    // GetNOE N 0x10014430: +0x21c
    int GetNOE() const { return numEvents(); }
    // GetCurrentEvent N 0x10014480 / SetCurrentEvent N 0x10014490: +0x220, no test
    int GetCurrentEvent() const { return ev; }
    void SetCurrentEvent(int e) { ev = e; }
    // GetEventInfo N 0x100144a0: +0x1dc[GetEventNo(e)], the record
    const formats::AnnEvent* GetEventInfo(int e) const;
    // GetFrameInfo(int, int) N 0x100144c0 and GetFrameInfo(int) N 0x10017d80 (the current event)
    const formats::AnnFrameRef* GetFrameInfo(int e, int fr) const;
    const formats::AnnFrameRef* GetFrameInfo(int fr) const { return GetFrameInfo(ev, fr); }
    // GetEventFrame N 0x100ab130: GetFrame (vt 0x11c, W 0x120: N 0x100a89b0) of the event's
    // image index
    gfx::Drawable* GetEventFrame(int e, int fr);
    // CAnimo::GetFrame(int) N 0x100a89b0: -1 the current image, below +0x210 its frame object
    gfx::Drawable* GetFrame(int i);
    // getLoadAtStart N 0x100ab160 / setLoadAtStart N 0x100ab170: the byte +0x218
    bool getLoadAtStart() const;
    void setLoadAtStart(bool b) { loadAtStart_ = b ? 1 : 0; }
    // getCurrentEventName N 0x100ad6f0: the name of +0x1dc[+0x220]
    std::string getCurrentEventName() const;
    // SetEventFrame(CXString, int) N 0x100ae7c0: resolveEventName, not -1: SetEventFrame(int, int)
    void setEventFrame(const std::string& event, int frame);
    // CAnimo6(CWindow*, CMElement*) N 0x100afd80 / W 0x100b0760
    static std::unique_ptr<Animo> fromElement(Container* window, const script::CnvElement& e);
    // CAnimo6(CWindow*, CXString) N 0x100af240 / W 0x100afa40: CAnimo(window, name) N 0x100af030
    // (the defaults, then Load(name) whatever the name), the CAnimo6 vtables. unreachable in
    // RiKN/RiKwA: its stub's only caller is CMElementCreator::createPlayable N 0x100da715
    static std::unique_ptr<Animo> fromFile(Container* window, const std::string& name);
    // CAnimo::getCenterPoint N 0x100ab8e0 / W 0x100ac0b0: +0x228[0]'s vt 0x54 (CGraphicsObject
    // N 0x100bb730: w / 2, h / 2, truncated). only in the CAnimo and CAnimo6 vtables (vt 0x54)
    void getCenterPoint(int32_t* p) const;

    // other CPlayableObservers (speaking sequences); told after the script signals
    void addObserver(const void* key, std::function<void(int)> fn) { observers_.push_back({key, std::move(fn)}); }
    void removeObserver(const void* key) {
        for (auto& o : observers_)
            if (o.first == key) o.first = nullptr;
    }
    bool hasObserver(const void* key) const {
        for (auto& o : observers_)
            if (o.first == key) return true;
        return false;
    }
    // CPlayable::setNotifier on the player (riu's CSpeakingAnimation::play 0x10092a40): every notifier goes, the
    // CMC_Animos' too (their signals stop until one adds itself again), then this one
    void setNotifier(const void* key, std::function<void(int)> fn);

    // CMC_Animo::addSeq 0x1000702c (once per playable) / removeSeq 0x1000163b: the sequence
    // playables holding this animation (+0x68); load 0x10002ff9 gives each the new CAnimo
    // (CPlayable::substAnimation, vtable 0x24)
    // gone: told when this object is deleted first (the dll's +0x68 holders would dangle)
    void addSeq(const void* key, std::function<void()> subst, std::function<void()> gone = {});
    void removeSeq(const void* key);
    // strict: the node died without leaving this list; the dll's next pass over it calls freed memory
    void seqFreed(const void* key);
    // CMC_Animo::done 0x10002847 (rikwa 0x10002860): every playable of +0x68 gets substAnimation(0)
    void done() override;

    // CRandomPlayableEntry (PLAYRAND), public for tests
    struct RandomEntry {
        double perMinute = 0;  // +0x20
        int repeats = 0;       // +0x28
        int countdown = 0;     // +0x2c, seconds
        int target = 0;        // +0x30
        int played = 0;        // +0x34
        std::string name;      // +0x38
    };
    const std::vector<std::unique_ptr<RandomEntry>>& randomEntries() const { return random_; }
    void randomTick(RandomEntry& e);  // CRandomPlayableEntry::tick 0x1000538a
    // the frame CSound settings from SETVOLUME/SETPAN/SETFREQ, for tests
    int soundVolume() const { return own_->volumeCb; }
    int soundPan() const { return own_->panCb; }
    int soundFrequency() const { return own_->freq; }
    // the last frame sound played: the stream with 0x400000, else +0x254
    const engine::SoundPlayer* frameSound() const { return (flags & 0x400000) ? stream_.get() : slot_; }
    // CAnimo+0x254, the frame CSound PlaySoundFX last played (null once StopNoNotify lets go of it)
    const engine::SoundPlayer* soundSlot() const { return slot_; }
    void set(int img, bool notify);   // Set(int, bool)

    // riu's CMC_Animo_Runner handlers and CMC_Animo::done (PIKLIB71, objects/animo_riu_risp.cpp), reached through
    // GameProfile::animoRunner / animoDone
    bool runnerRiu(script::Ctx& ctx, const std::string& m, script::Args& a, Value& out);
    void doneRiu();
    // risp's CMC_Animo_Runner::run 0x100266e0 where it is not riu's (objects/animo_risp.cpp); the rest goes on to
    // runnerRiu
    bool runnerRisp(script::Ctx& ctx, const std::string& m, script::Args& a, Value& out);

private:
    template <class T>
    friend struct engine::state::StateIo;
    friend class StaticFilter;  // CAnimo::Set / updateWithCurrentFrame from the filter
    // the runner; forward false: reached as the player of another ANIMO's +0x58
    Value callImpl(script::Ctx& ctx, const std::string& method, script::Args& args, bool forward);
    // its later cases (getPixel on), a function of their own as Variable::callLater is (variable.h)
    virtual Value callLater(script::Ctx& ctx, const std::string& method, script::Args& args, engine::Engine* en, Container* cont);
    // PlaySoundFX N 0x100a8bd0
    void playFrameSound(int ev, int frame);
    void applySoundSettings(engine::SoundPlayer& s) const;
    std::unique_ptr<engine::SoundPlayer> makeFrameSound(engine::Engine& en, const std::string& sound) const;
    // CAnimo::Next 0x100adb80: the stream or +0x254 still playing
    bool soundBusy() const { return (stream_ && stream_->isPlaying()) || (slot_ && slot_->isPlaying()); }
    std::unique_ptr<engine::SoundPlayer> stream_;  // +0x1e8 CSndStream
    // for a save state: the frame's sound name +0x1e8 was made of (the dll keeps it nowhere), and the stream as
    // PlaySoundFX makes it. nothing else reads the name
    std::string streamSound_;
    std::unique_ptr<engine::SoundPlayer> makeStream(engine::Engine& en, const std::string& sound) const;
    // CSndStreams PlaySoundFX made (each opens its file through a CFile: an fopen)
    int streamOpens_ = 0;
    int lastSecondClose_ = 0;
    engine::SoundPlayer* slot_ = nullptr;          // +0x254, one of own_->frameSounds
    std::vector<std::pair<const void*, std::function<void(int)>>> observers_;
    struct SeqRef {
        const void* key;
        std::function<void()> subst, gone;
        bool freed = false;
    };
    std::vector<SeqRef> seqs_;  // +0x68
    std::vector<std::string> drawnOnto_;  // the IMAGEs a DRAWONTO queued this on
    // +0x1f0 / +0x200: CAnimo(CWindow*) N 0x100a7db0's "Piotr Krasuski" and "", the file's
    // (Load3, LoadNew, ReadChunk's EXT chunk) when it has them; a clone copies them
    std::string author_ = "Piotr Krasuski", description_;
    // +0x248: 0 from the ctors and the clone, Load3 the header's word at 0x20
    uint16_t randomFrames_ = 0;
    // +0x218: no ctor writes it (heap bytes in the dll), only setLoadAtStart: -1 unset here
    int8_t loadAtStart_ = -1;
    void updateWithCurrentFrame();
    void notify(int code);            // CPlayable::notify: CMC_Animo first, then other observers
    void notifyScript(int code);
    const formats::AnnEvent* event(int e) const;
    engine::Engine* eng() const;
    void detach();
    // CMC_Animo::verifyBehaviour 0x1002ddc0
    void verifyHandlers();
    // ownNameFirst: the first try ends in this object's own name, not the other's
    void collisionSignal(const char* sig, gfx::Drawable* a, gfx::Drawable* b, bool ownNameFirst);
    bool anyHandler(const std::string& base) const;
    gfx::Rect buttonBox() const;
    void onFocusOn();   // CMC_Animo::onFoncusOn 0x10001f5a
    void onFocusOff();  // CMC_Animo::onFocusOff 0x10005af1
    bool isPlayingEvent(const char* name) const;  // CAnimo6::isPlaying(char*) 0x10003f17
    void addRandom(double perMinute, int repeats, const std::string& name);
    void initRandom(RandomEntry& e);
    void dropRandom();

    // what the script can change in the (shared) file data is copied first, per player
    // what a clone shares with its original (the frame objects +0x228, their CSounds +0x1e4 and
    // name buffers): the images as the script or a filter changed them, per image
    struct Own {
        std::vector<std::shared_ptr<formats::Bitmap>> images;
        std::vector<uint8_t> flipH, flipV;  // CGraphicsObject+0x8c/+0x8d per frame
        struct Geo {
            bool set = false;
            int x = 0, y = 0, w = 0, h = 0;
        };
        std::vector<Geo> geo;  // per image, written by a STATICFILTER
        // +0x1e4: a CSound per frame with a sound name, made on its first play
        std::map<std::pair<int, int>, std::unique_ptr<engine::SoundPlayer>> frameSounds;
        // CAnimo6 setVolume / setPanning / setFrequency, kept for the sounds made later
        bool hasVolume = false, hasPan = false, hasFreq = false;
        int volumeCb = 0, panCb = 0, freq = 0;
        // RiKN: the frames a redraw turned (their +0x130 state), until SetEventFrame comes to them again
        std::map<int, formats::Bitmap> rotated;
        // the frame names SETFRAMENAME wrote, by name buffer (nameKey)
        std::map<std::pair<int, int>, std::string> names;
        // the name buffers playReverse makes for its frames, keyed {freshNameKey, frame}
        int freshNameKey = -2;
    };
    // the event records (+0x1dc, +0x1e0), copied per player, the file's until changed
    struct Evs {
        std::vector<formats::AnnEvent> events;
        bool has = false;
        std::vector<bool> noSound;  // events built at run time have no frame CSounds
        std::vector<std::vector<std::pair<int, int>>> nameKeys;  // a reversed event's frames
    };
    Evs evs_;
    std::pair<int, int> nameKey(int e, int fr) const;
    static const Own::Geo* geoOf(const std::shared_ptr<Own>& o, int i);
    const std::vector<formats::AnnEvent>& events() const;
    std::vector<formats::AnnEvent>& mutableEvents();
    formats::Bitmap* mutableImage(int i);
    // the frame object's own data (+0x228[i] +0x44, +0xb0): the turned copy of a RiKN frame
    // once it was turned, else the image
    formats::Bitmap* mutableFrame(int i);
    // CGraphicsObject::FlipH 0x1000745f (rows) / FlipV 0x10005e20 on frame object i
    void flipFrame(int i, bool rows);
    std::shared_ptr<Own> own_ = std::make_shared<Own>();
    std::vector<std::unique_ptr<RandomEntry>> random_;

    std::string file_;
    bool hasPlayer_ = false;  // CMC_Animo+0x58 set
    // the CMC_Animo side: +0x58, this object's own player or another one (a listed player some
    // other ANIMO made, or one made here while this object's own was still held by others),
    // kept alive by playerRef_ (a handle without ownership when it is a scene object's own)
    Animo* player_ = this;
    // CAnimo +0x24a, +0x24c (attached filter) and +0x24b, +0x250 (attached change filter)
    bool attachedFilterOn_ = false, attachedChangeOn_ = false;
    uintptr_t attachedFilter_ = 0, attachedChange_ = 0;
    std::shared_ptr<Animo> playerRef_;
    // the CAnimo6 side: this object's own player is in use (from initPlayer to its delete)
    bool selfLive_ = false;
    // the handle the unit's list keeps of this object's own player (the container owns this)
    std::shared_ptr<Animo> unitRef_;
    // the CMC_Animo observers of this player, in the order addNotifier put them
    std::vector<Animo*> cmcObs_;
    // the players this CMC_Animo is an observer of (taken off them when it goes)
    std::vector<Animo*> observed_;
    // the other CMC_Animos whose +0x58 is this object's own player
    std::vector<Animo*> holders_;
    void addCmcObserver(Animo* cmc);  // CPlayable::addNotifier 0x100053f8
    void setCmcNotifier(Animo* cmc);
    void removeCmcObserver(Animo* cmc);
    // a fresh CAnimo6 for this CMC_Animo: its own when no one holds it, else a new one
    Animo* freshPlayer();
    // CAnimo6 ctor + setFileName + Load: the player's state from scratch
    void initPlayer(const std::string& file, bool preload);
    // the delete of this player (CResourcesManager::remove at 0, or a non scene load): hidden,
    // off the screen, its sounds and notifiers gone
    void dieAsPlayer();
    // CMC_Animo side: +0x58 let go of (the unit's remove when listed, or the delete)
    void leavePlayer(bool listed);
    // +0x58 = 0 with no remove and no delete (CMC_Animo::done in a scene, the player not listed):
    // the CAnimo6 is kept here, still on the screen and in the animation manager
    void releasePlayer();
    std::vector<std::shared_ptr<Animo>> leaked_;
    // the handle the unit's list keeps of this object's own player
    std::shared_ptr<Animo> selfRef();
    std::shared_ptr<engine::AnnData> data_;
    std::vector<uint16_t> loopCounters_;  // event +0x2c
    int px_ = 0, py_ = 0;   // +0x7c/+0x80: image position plus frame offset
    // RiKN: +0x150, +0x148, +0x14c, kept from the last frame that has the block (nothing resets them)
    float rotAngle_ = 0.0f, rotSx_ = 1.0f, rotSy_ = 1.0f;
    // the turned copy read with the animo's own +0x38, which stays the old width until its next Set
    mutable formats::Bitmap strideView_;
    mutable const formats::Bitmap* strideViewOf_ = nullptr;
    mutable int strideViewW_ = 0, strideViewH_ = 0;
    int baseX_ = 0, baseY_ = 0;  // +0x258/+0x25c in the dlls that have rotateRZ
    int w_ = 0, h_ = 0;     // +0x38/+0x3c
    int gx_ = 0, gy_ = 0;   // +0x230/+0x234
    // the frame objects getFrame handed out, by image; gone (off the canvas) with the data
    std::vector<std::unique_ptr<FrameObject>> frameObjs_;
    void dropFrameObjects();
    // the CFrame of image img, or every one, read where a ~CButton deleted it (an ANIMO!FRAME
    // given to a CREATEOBJECT button; freedgfx.h)
    void touchFrame(int img, const char* where) const;
    void touchFrames(const char* where) const;
    friend class FrameObject;
};

// the unit's CRandomPlayable as a save state reads it: whether there is one, whether CUnit6::initialize made it, its
// entries in their order
struct RandomPlayableView {
    bool exists = false, unit = false;
    std::vector<std::pair<Animo*, Animo::RandomEntry*>> entries;
};
RandomPlayableView randomPlayableView(engine::Engine& en);

}
