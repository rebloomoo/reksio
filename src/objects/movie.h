#pragma once
// MOVIE: CMC_Movie (type 0x7e8) and its CMovie (0x228 bytes: a CDirectDrawSurface with a CPlayable at
// +0x16c and a CTimerNotificator at +0x1f0) that plays the file through DirectShow's
// IAMMultiMediaStream (+0x1f4), its video stream (+0x1f8), IDirectDrawMediaStream (+0x1fc) and a
// sample (+0x200) drawn into a DirectDraw surface (+0x15c), with a thread (+0x218) updating it.
// the logic is ported; every COM, DirectDraw or thread call it reaches stops in strict mode (and
// fails here otherwise): the port has no Windows media interface.
// unreachable in RiKN/RiKwA: CMC_Movie is made only by CMC_ObjectsContainer::resolve 0x100239c0
// for TYPE=MOVIE, CMovie only by CMC_Movie; no element of either game has TYPE=MOVIE
#include "engine/state/io.h"
#include "gfx/canvas.h"
#include "objects/object.h"

#include <cstdint>

namespace bloomoo::engine {
class Engine;
}

namespace bloomoo::objects {

class Movie : public Object, public gfx::Drawable {
public:
    // N 0x1006eb00 / W 0x1006ef90: CMC_Object(container, element, 0x7e8), +0x48 the CPlayableObserver
    // (CMC_Movie's vtable N 0x10199f80), +0x4c 0; FILENAME, PRIORITY, POSITION (getPropertyPointValue
    // N 0x100da040: (0, 0) without one, toVector's first two items as numbers); a FILENAME of length
    // 0: new CMovie(window) N 0x100c3480, else new CMovie(window, FILENAME) N 0x100c3bb0 (which
    // opens it); PRIORITY >= 0: CRefreshScreen::put(movie, PRIORITY); the observer added to the
    // CPlayable (+0x16c); vt 0x60 SetPosition(POSITION); initializeBehaviours
    Movie(Container* c, const script::CnvElement* e);
    // N 0x1006ed30 (W the vtable's): +0x4c deleted (CMovie N 0x100c3e10 -> ~CMovie N 0x100c3cf0:
    // +0x221 0, the thread terminated, CXTimer::remove, the stream's SetState(0), release)
    ~Movie() override;

    // getBehavioursList N 0x1006edc0
    std::vector<std::string> signalNames() const override {
        return {"ONINIT", "ONDONE", "ONSIGNAL", "ONSTARTED", "ONFINISHED", "ONFRAMEUPDATED"};
    }
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    // the CPlayableObserver side (vtable N 0x10199f80): slot 0 N 0x1006eee0 ONSTARTED (flag [3]),
    // 4 N 0x1006ef30 ONFRAMEUPDATED ([5]), 8 N 0x1006ef80 ONFINISHED ([4]); CPlayable::notify
    // N 0x100ddbf0 calls slot 0 / 4 / 8 / 0xc for 1 / 2 / 3 / 4
    void notify(int what);

    // CMovie (the main vtable N 0x1019c99c, the CPlayable one N 0x1019c89c)
    // vt 0x128 open N 0x100c36d0: release (vt 0x124); vt 0x11c openStream(the window's +0x6c, name,
    // &+0x1f4) N 0x100c3210 (CoCreateInstance of the AMMultiMediaStream, Initialize, the video and
    // audio streams, OpenFile, QueryInterface into +0x1f4); true: vt 0x120 init N 0x100c3370 (the
    // video stream, IDirectDrawMediaStream, GetFormat into +0x38 / +0x3c, vt 0x118 the surface
    // N 0x100c3130, CreateSample into +0x200); else release again
    bool open(const std::string& name);
    // vt 0x124 release N 0x100c3620: Release of +0x15c, +0x200, +0x1fc, +0x1f8, +0x1f4 when set
    void release();
    // CPlayable vt 0x44 play N 0x100c3880: a stream: Seek(0), SetState(1), the thread restarted
    // (TerminateThread, CreateThread of N 0x100c2fe0), the 40 ms CXTimer entry, notify(1),
    // Invalidate; no stream: vt 0x48 stop(true)
    void play();
    // N 0x100c3580 (a CMovie vtable slot taking a CXString by value, port-rikn-2): vt 0x44 play, the string freed;
    // unreachable in RiKN/RiKwA: no MOVIE element
    void play(const std::string&) { play(); }
    // vt 0x48 stop N 0x100c39a0: +0x221 0, the thread terminated, CXTimer::remove, a stream's
    // SetState(0); b: notify(3)
    void stop(bool b);
    // vt 0x4c pause N 0x100c3a70 / vt 0x50 resume N 0x100c3a90: a stream's SetState(0) / (1)
    void pause();
    void resume();
    // vt 0x64 isPlaying N 0x100c3a40 (lst): the stream's GetState == 1, the stream not tested
    bool isPlaying();
    // vt 0x70 seek N 0x100c35f0: vt 0x12c N 0x100c3ab0, the stream's Seek(the 64 bit time)
    void seek(int64_t t);
    // vt 0x130 setLoop N 0x100c3ae0: +0x208 = a * 10000, +0x210 = b * 10000 (64 bit)
    void setLoop(int64_t a, int64_t b);
    // the CTimerNotificator side N 0x100c3b40: +0x220: Invalidate, 0; +0x221: stop (vt 0x48)
    void onTimer();

    // gfx::Drawable: the surface's redraw N 0x100c37b0 blits +0x15c only for a non-empty rect,
    // and no surface is ever made here
    bool isVisible() const override { return visible_; }
    void setVisible(bool v) override { visible_ = v; }
    gfx::Rect boundingBox() const override { return {x, y, x, y}; }
    void draw(gfx::Surface&) override {}
    void drawAt(gfx::Surface&, int, int) override {}

    bool stream = false;          // +0x1f4 (and the COM objects after it)
    bool thread = false;          // +0x218
    int64_t loopStart = 0;        // +0x208
    int64_t loopEnd = 0;          // +0x210
    bool frameUpdated = false;    // +0x220
    bool ended = false;           // +0x221
    int x = 0, y = 0;             // the CGraphicsObject position
    int priority = -1;

private:
    template <class T>
    friend struct engine::state::StateIo;
    engine::Engine* eng() const;
    bool visible_ = false;
    bool put_ = false;
};

}
