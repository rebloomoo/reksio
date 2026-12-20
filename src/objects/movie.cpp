#include "objects/movie.h"

#include "engine/engine.h"
#include "objects/container.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <optional>

namespace bloomoo::objects {

namespace {
// a COM, DirectDraw or thread call of CMovie: the port has no Windows media interface
void external(const char* fn) {
    if (strictMode()) strictCrash(fn);
}
}

engine::Engine* Movie::eng() const { return container_ ? container_->engine() : nullptr; }

Movie::Movie(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "temp", TMovie) {
    std::string file;
    int px = 0, py = 0;
    if (e) {
        file = e->get("FILENAME");
        priority = e->getInt("PRIORITY");
        if (e->has("POSITION")) {
            auto p = e->getList("POSITION");
            if (p.size() < 2) {
                // getPointValue reads the list's [0] and [1] with no count test
                if (strictMode()) strictCrash("CMProperty::getPointValue 0x100dc0c0 (fewer than two items)");
                p.resize(2);
            }
            px = script::toNumber(p[0]);
            py = script::toNumber(p[1]);
        }
    } else {
        priority = 0;
    }
    // CMovie(window) / CMovie(window, name): the named one opens the file
    if (!file.empty()) open(file);
    if (priority >= 0)
        if (auto* en = eng()) {
            en->canvas().put(this, priority);
            put_ = true;
        }
    // vt 0x60 SetPosition(POSITION)
    x = px;
    y = py;
    if (e) initHandlers(c, e);
}

Movie::~Movie() {
    // ~CMovie: +0x221 0, the thread (none), CXTimer::remove, the stream's SetState(0), release
    ended = false;
    if (stream) external("~CMovie 0x100c3cf0 (IMultiMediaStream::SetState)");
    release();
    if (put_)
        if (auto* en = eng()) en->canvas().remove(this);
}

void Movie::notify(int what) {
    // the observer's slot by the code; 4 (resumed) is CPlayableObserver's own, nothing
    if (what == 1 && signalFlag("ONSTARTED")) onSignal("ONSTARTED");
    else if (what == 2 && signalFlag("ONFRAMEUPDATED")) onSignal("ONFRAMEUPDATED");
    else if (what == 3 && signalFlag("ONFINISHED")) onSignal("ONFINISHED");
}

bool Movie::open(const std::string& name) {
    (void)name;
    release();
    // openStream N 0x100c3210: CoCreateInstance(CLSID_AMMultiMediaStream), the first external call
    external("CMovie::openStream 0x100c3210 (CoCreateInstance of the AMMultiMediaStream)");
    const bool ok = false;
    release();
    return ok;
}

void Movie::release() {
    // each COM pointer Released when set; none is ever set here
    if (stream) {
        external("CMovie::release 0x100c3620 (IUnknown::Release)");
        stream = false;
    }
}

void Movie::play() {
    if (stream) {
        external("CMovie::play 0x100c3880 (IMultiMediaStream::Seek / SetState, CreateThread)");
        return;
    }
    stop(true);
}

void Movie::stop(bool b) {
    ended = false;
    thread = false;
    if (stream) external("CMovie::stop 0x100c39a0 (IMultiMediaStream::SetState)");
    if (b) notify(3);
}

void Movie::pause() {
    if (stream) external("CMovie::pause 0x100c3a70 (IMultiMediaStream::SetState)");
}

void Movie::resume() {
    if (stream) external("CMovie::resume 0x100c3a90 (IMultiMediaStream::SetState)");
}

bool Movie::isPlaying() {
    // GetState through +0x1f4, null when nothing opened
    if (!stream) {
        if (strictMode()) strictCrash("CMovie::isPlaying 0x100c3a40 (GetState through a null stream)");
        return false;
    }
    external("CMovie::isPlaying 0x100c3a40 (IMultiMediaStream::GetState)");
    return false;
}

void Movie::seek(int64_t t) {
    (void)t;
    if (!stream) {
        if (strictMode()) strictCrash("CMovie::seek 0x100c3ab0 (Seek through a null stream)");
        return;
    }
    external("CMovie::seek 0x100c3ab0 (IMultiMediaStream::Seek)");
}

void Movie::setLoop(int64_t a, int64_t b) {
    loopStart = a * 10000;
    loopEnd = b * 10000;
}

void Movie::onTimer() {
    if (frameUpdated) frameUpdated = false;
    if (ended) stop(true);
}

// CMC_Movie_Runner::run N 0x1006f880 / W 0x1006fd10: LOAD 1, SETPOSITION 2, PLAY 3, STOP 4, SETLOOP
// 5, SEEK 6, ISPLAYING 7, PAUSE 8, RESUME 9 (names N 0x1006f300), the rest CMC_Runner::run. the
// movie is the object's vt 0xa0 (N 0x1006ed20, +0x4c)
Value Movie::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    // one getParameter of argument i (the typed getter's convert is the caller's)
    auto param = [&](size_t i, const char* fn) -> std::optional<Value> {
        if (i >= a.size()) {
            if (strictMode()) strictCrash(fn);
            return std::nullopt;
        }
        Value v = a[i];
        if (v.obj) {
            if (strictMode()) strictCrash(fn);
            return std::nullopt;
        }
        return v;
    };
    if (m == "LOAD") {
        // N 0x1006efd0: a pooled bool of the movie's open (vt 0x128) of getParameterString 0
        const std::optional<Value> p = param(0, "CMC_Movie_Runner::load 0x1006efd0 (getParameterString 0)");
        return Value::ofBool(open(p ? p->toStr() : std::string()));
    }
    if (m == "SETPOSITION") {
        // N 0x1006f050: int 0, int 1; Invalidate (vt 0x104), SetPosition (vt 0x64)
        const std::optional<Value> px = param(0, "CMC_Movie_Runner::setPosition 0x1006f050 (getParameterInteger 0)");
        const std::optional<Value> py = param(1, "CMC_Movie_Runner::setPosition 0x1006f050 (getParameterInteger 1)");
        x = px ? px->toInt() : 0;
        y = py ? py->toInt() : 0;
        return {};
    }
    if (m == "PLAY") {
        play();
        return {};
    }
    if (m == "STOP") {
        // N 0x1006f100: getParameterBool 0 when there are arguments, else true; vt 0x48
        bool b = true;
        if (!a.empty()) {
            const std::optional<Value> p = param(0, "CMC_Movie_Runner::stop 0x1006f100 (getParameterBool 0)");
            b = p ? p->toBool() : false;
        }
        stop(b);
        return {};
    }
    if (m == "SETLOOP") {
        // N 0x1006f170: (0, -1) unless there are two or more arguments; vt 0x130 with both as 64 bit
        int s = 0, t = -1;
        if (a.size() > 1) {
            const std::optional<Value> p0 = param(0, "CMC_Movie_Runner::setLoop 0x1006f170 (getParameterInteger 0)");
            const std::optional<Value> p1 = param(1, "CMC_Movie_Runner::setLoop 0x1006f170 (getParameterInteger 1)");
            s = p0 ? p0->toInt() : 0;
            t = p1 ? p1->toInt() : 0;
        }
        setLoop(s, t);
        return {};
    }
    if (m == "SEEK") {
        // N 0x1006f200: getParameterInteger 0 * 10000 (32 bit), the CPlayable's vt 0x70
        const std::optional<Value> p = param(0, "CMC_Movie_Runner::seek 0x1006f200 (getParameterInteger 0)");
        seek((int32_t)((uint32_t)(p ? p->toInt() : 0) * 10000u));
        return {};
    }
    // N 0x1006f260: a pooled bool of vt 0x64
    if (m == "ISPLAYING") return Value::ofBool(isPlaying());
    if (m == "PAUSE") {
        pause();
        return {};
    }
    if (m == "RESUME") {
        resume();
        return {};
    }
    return Object::call(ctx, m, a);
}

}
