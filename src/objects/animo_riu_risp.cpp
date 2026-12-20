// riu: the ANIMO runner handlers and CMC_Animo::done of PIKLIB71.dll (RiU-piklib71, linked 2003-04-08) where they
// are not any later dll's. read with rea ghidra (job server u7)
// against WC / C. the runner is CMC_Animo_Runner::run 0x1002e940, a switch over prepareMthHashSet 0x10030900's ids
// into one function per method; the runner's getParameter family sits 8 below PIKLIB8's in the vtable (0x28 the
// variable, 0x2c bool, 0x34 int, 0x38 string), and the argument count is the CXVector's vt 0x50
#include "objects/animo.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/resources.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/freedgfx.h"
#include "objects/sequence.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <algorithm>
#include <cstdlib>

namespace bloomoo::objects {

using script::Value;
using script::VType;

namespace {

bool isInt(const Value& v) { return v.type == VType::Int; }

}  // namespace

bool Animo::runnerRiu(script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    (void)ctx;
    // getParameter n past the vector reads garbage (CMC_Runner::getParameter 0x10061200 has no bound)
    auto missing = [&](size_t i, const char* fn) {
        if (i >= a.size() && strictMode()) strictCrash(fn);
        return i >= a.size();
    };
    // CAnimo::getFrameNo(CXString) 0x1000ab30: the first event whose name equals it ignoring case (0x1000abd9 CMP
    // AL,1 / JZ 0x1000abfa stores the index and leaves the loop), 0 when none: eventNo, as the other games'
    auto eventNoRiu = [&](const std::string& n) { return eventNo(n); };
    if (m == "GETPIXEL") {
        // getPixel 0x100301e0: GetDataPtr (vt 0x20) [x + Width * y] as a short, no bound test at all (PIKLIB8 gives
        // 0 outside the animo); past the buffer it reads the heap. unreachable in riu
        int x = missing(0, "CMC_Runner::getParameter (CMC_Animo_Runner::getPixel 0x100301e0)") ? 0 : a[0].toInt();
        int y = missing(1, "CMC_Runner::getParameter (CMC_Animo_Runner::getPixel 0x100301e0)") ? 0 : a[1].toInt();
        const formats::Bitmap* b = frameBitmap(image);
        long long i = (long long)w_ * y + x;
        if (!b || i < 0 || i >= (long long)b->px.size()) {
            if (strictMode()) strictCrash("CMC_Animo_Runner::getPixel 0x100301e0 (outside the frame's pixels)");
            out = Value::ofInt(0);
            return true;
        }
        out = Value::ofInt((int16_t)b->px[(size_t)i]);
        return true;
    }
    if (m == "GETEVENTNAME") {
        // getEventName 0x1002fa10 (listing): +0x1c0, or with exactly one argument getParameterInteger(0), into
        // GetEventName(int) 0x1000a880, which indexes +0x184 with no GetEventNo: -1 is not the current event
        int n = a.size() == 1 ? a[0].toInt() : ev;
        if (n < 0 || n >= numEvents()) {
            if (strictMode()) strictCrash("CAnimo::GetEventName 0x1000a880 (+0x184 outside the events)");
            out = Value::ofStr("");
            return true;
        }
        out = Value::ofStr(eventName(n));
        return true;
    }
    if (m == "GETPOSITIONX" || m == "GETPOSITIONY") {
        // getPositionX 0x1002f580 / getPositionY 0x1002f5c0: GetPosition (vt 0x7c, 0x10007a00) whatever the
        // arguments; PIKLIB8 takes getPosition (the global one) when there is an argument
        out = Value::ofInt(m == "GETPOSITIONX" ? drawnX() : drawnY());
        return true;
    }
    if (m == "SETFPS") {
        // setFPS 0x10030270: getParameterInteger(0) into +0x1e4 as it is, no raise of 0 or less to 1
        int v = missing(0, "CMC_Runner::getParameter (CMC_Animo_Runner::setFPS 0x10030270)") ? 0 : a[0].toInt();
        fps = v;
        out = {};
        return true;
    }
    if (m == "GETNOFINEVENT") {
        // getNOFInEvent 0x10030550: no argument 0; an INTEGER indexes +0x184 itself (no GetEventNo, so -1 is
        // not the current event, and no bound: a null record gives 0, past the table it reads garbage);
        // anything else CMC_String::getValue and GetNOFInEvent(CXString) 0x1000ac90
        int r = 0;
        if (!a.empty()) {
            if (isInt(a[0])) {
                int n = a[0].toInt();
                if (n < 0 || n >= numEvents()) {
                    if (strictMode()) strictCrash("CMC_Animo_Runner::getNOFInEvent 0x10030550 (+0x184 past the events)");
                } else {
                    r = eventFrames(n);
                }
            } else {
                int e = eventByName(a[0].toStr());
                r = e == -1 ? 0 : eventFrames(e);
            }
        }
        out = Value::ofInt(r);
        return true;
    }
    if (m == "SETFRAME") {
        // setFrame 0x1002f300: two arguments take the first raw (an INTEGER as it is, anything else
        // CMC_String::getValue into getFrameNo(CXString) 0x1000ab30) and the second always through
        // getParameterInteger (vt 0x34), SetEventFrame(int, int) 0x10006490; PIKLIB8 lets a string second
        // name the frame. one argument SetFrame(getParameterInteger(0)), none SetFrame(0)
        if (a.size() == 2) {
            int fr = a[1].toInt();
            int e = isInt(a[0]) ? a[0].toInt() : eventNoRiu(a[0].toStr());
            setEventFrame(e, fr);
        } else {
            setFrame(a.empty() ? 0 : a[0].toInt());
        }
        out = {};
        return true;
    }
    if (m == "GETFRAMENO") {
        // getFrameNo 0x1002f900: no argument is CXString::operator int (atoi) of getFrameName(-1, ...) 0x1000aa00,
        // the current frame's name as a number; with arguments GetFrameNo(int, int) 0x10007bd0 of the event
        // (INTEGER, else getFrameNo(CXString) 0x1000ab30) and getParameterInteger(1): -3 the last, -2 0, -1 the
        // current frame, anything else itself. no frame by name as PIKLIB8 has
        if (a.empty()) {
            auto* r = frameRef(ev, frame);
            out = Value::ofInt(r ? std::atoi(frameName(ev, frame).c_str()) : 0);
            return true;
        }
        int fr = missing(1, "CMC_Runner::getParameter (CMC_Animo_Runner::getFrameNo 0x1002f900)") ? 0 : a[1].toInt();
        int e = isInt(a[0]) ? a[0].toInt() : eventNoRiu(a[0].toStr());
        if (e == -1) e = ev;
        int r = fr;
        if (fr == -3) r = eventFrames(e) - 1;
        else if (fr == -2) r = 0;
        else if (fr == -1) r = frame;
        out = Value::ofInt(r);
        return true;
    }
    if (m == "LOAD") {
        // load 0x1002f090: CAnimo::Load(CXString) 0x10006040 (vt 0x58) on getAnimo's CAnimo6 itself, no
        // CMC_Animo::load (PIKLIB71 has none): the same player reads the file, keeps its observers, its place in the
        // refresh screen's list and its listing, but Load's Flush puts it back at (0, 0). unreachable in riu (no LOAD on
        // an ANIMO in the 177 scripts); reached in risp (PALISADA13's rats, CMC_Animo_Runner::run 0x100266e0 -> vt 0x54)
        if (missing(0, "CMC_Runner::getParameter (CMC_Animo_Runner::load 0x1002f090)")) {
            out = {};
            return true;
        }
        std::string f = a[0].toStr();
        Animo* p = player_;
        // Load(CXString) starts with Flush (riu 0x100060f1 vt 0x44 = 0x10004cd0; risp 0x10005e86 vt 0x40 = 0x10004ab0)
        if (engine::game().animoLoadFlush) p->loadFlushRiu();
        p->file_ = f;
        if (auto* en = eng()) {
            std::string path = engine::resolveFile(f, container_ ? container_->fileDir() : "");
            auto d = en->resources().ann(path, p->packState());
            const bool opened = d != nullptr;
            p->loadAnnFile(std::move(d));
            // Visible(true) after the open, the load and the close (riu 0x100061a4 vt 0x40 = 0x10024760; risp
            // 0x10005f6e vt 0x3c = CGraphicsObject::Visible 0x10020670); a missing file skips it
            if (engine::game().animoLoadFlush && opened) p->setVisible(true);
        }
        out = {};
        return true;
    }
    if (m == "SETONFF") {
        // setOnFirstFrame 0x10030780: getParameterBool(0) with no count test into +0x53; PIKLIB8 takes 1 without
        // an argument. unreachable in riu
        bool v = !missing(0, "CMC_Runner::getParameter (CMC_Animo_Runner::setOnFirstFrame 0x10030780)") && a[0].toBool();
        onFirstFrame = v;
        out = {};
        return true;
    }
    if (m == "MONITORCOLLISION") {
        // monitorCollision 0x1002ff30: CMC_Scene::monitorCollisions (vt 0xa0) with getParameterBool(0), no vt 0x34
        // monitor flag on the player afterwards. unreachable in riu
        bool alpha = !missing(0, "CMC_Runner::getParameter (CMC_Animo_Runner::monitorCollision 0x1002ff30)") &&
                     a[0].toBool();
        sceneMonitorCollisions(alpha);
        out = {};
        return true;
    }
    if (m == "REMOVEMONITORCOLLISION") {
        // removeMonitorCollision 0x1002ff90: removeCollisionsMonitoring (vt 0x60) only, the flag stays. unreachable
        removeCollisionsMonitoring();
        out = {};
        return true;
    }
    if (m == "SETOPACITY") {
        // setOpacity 0x100307a0: the int's low byte straight into +0xe0 (no SetOpacity call, no % 257).
        // unreachable in riu
        int v = missing(0, "CMC_Runner::getParameter (CMC_Animo_Runner::setOpacity 0x100307a0)") ? 0 : a[0].toInt();
        opacity = (uint8_t)v;
        out = {};
        return true;
    }
    return false;
}

// CAnimo::Flush, the first call of CAnimo::Load(CXString) (riu 0x10004cd0 from 0x10006040 vt 0x44; risp 0x10004ab0
// from 0x10005e30 vt 0x40) and of Load(CFile*) (riu 0x100054d0, risp 0x100052b0): the frames and events freed (the
// load puts the new ones in: attach), their counts 0, the image (riu +0x1b4, risp +0x248) and the frame (+0x194,
// +0x200) -1, the global position (+0x1d0 / +0x1d4, +0x260 / +0x264) (0, 0), +0x1d8 / +0x268 1 (stopped), the
// CSndStream (+0x190, +0x1fc) deleted, the loaded byte (+0x128, +0x164) 0. no collision notice, no invalidate, the
// CPlayable status stays
void Animo::loadFlushRiu() {
    image = -1;
    frame = -1;
    gx_ = gy_ = 0;
    state = 1;
    stream_.reset();
}

// CMC_Animo::done 0x1002e530: CMC_Object::done 0x1005e5c0 (ONDONE) first; then, with a player (+0x48),
// CResourcesManager::remove 0x1008cb30 (it only takes the CXPair of the name out of the list and deletes the pair:
// no use count), the player's hide (CPlayable vt 0x8c), CRefreshScreen::operator>> and the delete (vt 0 with 1),
// +0x48 = 0. no removeCollisionsMonitoring, no substAnimation of sequence nodes (PIKLIB71's CMC_Animo has no +0x68
// list). a player another ANIMO got through CResourcesManager::get 0x1008cba0 is deleted under it
void Animo::doneRiu() {
    Object::done();
    if (!hasPlayer_) return;
    Animo* p = player_;
    auto* en = eng();
    // the sequence nodes keep the deleted CAnimo6 in the dll; here they let go of it
    auto seqs = seqs_;
    for (auto& s : seqs)
        if (s.subst && s.gone && !s.freed) s.gone();
    seqs_.erase(std::remove_if(seqs_.begin(), seqs_.end(), [](const SeqRef& s) { return s.subst != nullptr; }),
                seqs_.end());
    bool others = p == this ? !holders_.empty()
                            : (p->hasPlayer_ && p->player_ == p) ||
                                  std::any_of(p->holders_.begin(), p->holders_.end(), [&](Animo* h) { return h != this; });
    if (others) {
        // the other holders keep the freed CAnimo6: their next call reads freed memory
        if (strictMode()) strictCrash("CMC_Animo::done 0x1002e530 (a shared CAnimo6 deleted under its other holders)");
        leavePlayer(true);
        return;
    }
    if (en) unitResources(*en).forget(p);
    touchFreedGfx(p, "CMC_Animo::done 0x1002e530 (hide of a CAnimo6 ~CButton 0x100a3130 deleted)");
    p->hide();
    leavePlayer(false);
}

// the GameProfile hooks (game_animo_riu.cpp)
bool animoRunnerRiu(Animo& an, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    return an.runnerRiu(ctx, m, a, out);
}

void animoDoneRiu(Animo& an) { an.doneRiu(); }

}  // namespace bloomoo::objects
