// risp: the ANIMO runner of PIKLib61.dll (RiSP-piklib61, linked 2002-10-03) where it is not PIKLIB71's
//. read with rea ghidra (job server p6, decompile and listing)
// against riu's handlers (job server u7). CMC_Animo_Runner::run 0x100266e0 is one if / else chain of
// CXString::equalsIgnoreCase over 37 names (animoLacksRisp has them; the rest go to CMC_Runner::run 0x10037f60). each
// branch calls toDebug (vt 0x24, empty) with the name; the getParameter family is vt 0x28 (the variable), 0x2c bool,
// 0x34 int, 0x38 string, the count the CXVector's vt 0x58. a branch that is riu's handler body goes on to runnerRiu
// or the shared handlers (objects/animo_riu_risp.cpp, objects/animo.cpp):
// - SHOW / HIDE / PAUSE / RESUME: the CPlayable side's vt 0x88 / 0x8c / 0x34 / 0x38, as riu
// - SETPOSITION / MOVE: getParameterInteger 0 and 1; Invalidate (vt 0x8c), setPosition (vt 0x24), Invalidate, and
//   Move (vt 0x38), as riu
// - LOAD: getParameterString(0), CAnimo::Load(CXString) (vt 0x54) on getAnimo's player, as riu's load 0x1002f090
// - CLEARCLIPPING / SETCLIPPING: SetClippingRect(0, 0, 0, 0); one argument that object's GetBoundingBox (vt 0x78),
//   else four integers, into SetClippingRect (vt 0x88), as riu
// - PLAY: no argument the CPlayable side's play (vt 0x2c), else Play(getParameterString(0), 0) 0x10007940 (vt 0xb0),
//   no addNotifier: as riu (animoPlayNoNotifier)
// - ISPLAYING: IsPlaying (vt 0x4c of the CPlayable side) and with an argument the current event's name
//   equalsIgnoreCase getParameterString(0): riu's (animoIsPlayingByName)
// - GETPOSITIONX / Y: GetPosition (vt 0x74) whatever the arguments; GETWIDTH / GETHEIGHT vt 0x64 / 0x68; GETFRAME
//   vt 0xcc; as riu
// - GETEVENTNAME: exactly one argument getParameterInteger(0), else the current event, into GetEventName(int)
//   0x1000abb0, as riu's getEventName 0x1002fa10
// - ISNEAR: two arguments (name, percent) isNear(CGraphicsObject*, int) (vt 0x80), else five integers into a CXRect
//   and isNear(CXRect, int) (vt 0x7c), as riu (its vt 0x88 / 0x84); ISINSIDE CAnimo::isInside(int, int, bool)
// - PLAYRAND: getParameterString 0, getParameterInteger 1 and 2, the scene's unit vt 0x94 with the CPlayable side,
//   (double) the first integer, the second and the name, as riu's playRand 0x1002fe40 (its vt 0x74)
// - MONITORCOLLISION: the scene's vt 0x6c with getParameterBool(0), no flag; REMOVEMONITORCOLLISION the CMC_Animo's
//   vt 0x3c removeCollisionsMonitoring: as riu
// - SETFORWARD / SETBACKWARD: +0x26c = 0 / 1; NEXTFRAME / PREVFRAME vt 0xd4 / 0xd0
// - SETPRIORITY: CRefreshScreen::SetPriority of the window's +0x98 with getParameterInteger(0), as riu
// - GETPIXEL: the short at GetDataPtr (vt 0x20) [x + Width * y], no bound test: riu's
// - SETFPS: +0x274 = getParameterInteger(0) as it is: riu's
// - MERGEALPHA: getParameterInteger 0 and 1, getParameterString 2, getGraphicsObject, mergeAlpha when found: as riu
// - INVALIDATE: vt 0x8c
#include "objects/animo.h"
#include "engine/game.h"
#include "objects/freedgfx.h"
#include "script/interp.h"

#include <cstdlib>

namespace bloomoo::objects {

using script::Value;
using script::VType;

bool Animo::runnerRisp(script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    auto missing = [&](size_t i, const char* fn) {
        if (i >= a.size() && strictMode()) strictCrash(fn);
        return i >= a.size();
    };
    auto isInt = [](const Value& v) { return v.type == VType::Int; };
    if (m == "STOP") {
        // stop (listing 0x10026eb4): the CPlayable side's stop (vt 0x30) with 1 whatever the arguments; riu and the
        // later dlls take getParameterBool(0) when there is one
        stop(true);
        out = {};
        return true;
    }
    if (m == "ISPAUSED") {
        // isPaused: the CPlayable side's status (vt 0x48) & 2, a CMC_Bool (riu's isPaused 0x1002f540 too, which the
        // port's riu has no name for)
        out = isPausedRunner();
        return true;
    }
    if (m == "GETALPHA") {
        // getAlpha: getParameterInteger 0 and 1, the signed byte at +0xbc [x + Width (vt 0x64) * y]: no bounding box
        // test and no offset by the position (riu 0x10030080 gives 0 outside the box and indexes from its corner).
        // past the plane it reads the heap. unreachable in risp (no GETALPHA in its scripts). +0xbc is what CAnimo::Set
        // 0x1000a600 copied: a frame of compression 4 keeps its rle stream there (gfxAlphaBytes), read as it is
        int x = missing(0, "CMC_Runner::getParameter (CMC_Animo_Runner::run 0x100266e0 getAlpha)") ? 0 : a[0].toInt();
        int y = missing(1, "CMC_Runner::getParameter (CMC_Animo_Runner::run 0x100266e0 getAlpha)") ? 0 : a[1].toInt();
        size_t n = 0;
        const uint8_t* al = gfxAlphaBytes(n);
        long long i = (long long)w_ * y + x;
        size_t plane = frameBitmap(image) ? frameBitmap(image)->alpha.size() : 0;
        if (!al || i < 0 || i >= (long long)n) {
            // past a packed frame's stream but in its plane: the heap, no fault (0 here)
            if (strictMode() && !(al && i >= 0 && i < (long long)plane)) strictCrash("CMC_Animo_Runner::run 0x100266e0 getAlpha (outside the alpha plane)");
            out = Value::ofInt(0);
            return true;
        }
        out = Value::ofInt((int8_t)al[(size_t)i]);
        return true;
    }
    if (m == "GETFRAMENAME") {
        // getFrameName: no vector or no argument getFrameName(-1, -1) 0x1000acc0 (= N / W: -1 the current event
        // +0x254 and frame +0x200, no bound test, a null frame record ""); else the first argument raw (an INTEGER
        // as it is, anything else CMC_String::getValue into getFrameNo(CXString) 0x1000adb0: the first event of that
        // name, 0 when none) and getParameterInteger(1)
        int e = -1, fr = -1;
        if (!a.empty()) {
            fr = missing(1, "CMC_Runner::getParameter (CMC_Animo_Runner::run 0x100266e0 getFrameName)") ? 0 : a[1].toInt();
            e = isInt(a[0]) ? a[0].toInt() : eventNo(a[0].toStr());
        }
        if (e == -1) e = ev;
        if (fr == -1) fr = frame;
        if (e < 0 || e >= numEvents()) {
            if (strictMode()) strictCrash("CAnimo::getFrameName 0x1000acc0 (an event past the table)");
            out = Value::ofStr("");
            return true;
        }
        out = Value::ofStr(frameRef(e, fr) ? frameName(e, fr) : "");
        return true;
    }
    if (m == "GETFRAMENO" && !a.empty()) {
        // getFrameNo with arguments: GetFrameNo(int, int) 0x10008480 (= riu's 0x10007bd0) of the event (INTEGER, else
        // getFrameNo(CXString) 0x1000adb0: the first of that name, riu's 0x1000ab30 takes the last) and
        // getParameterInteger(1). no argument: riu's (atoi of getFrameName(-1, -1))
        int fr = missing(1, "CMC_Runner::getParameter (CMC_Animo_Runner::run 0x100266e0 getFrameNo)") ? 0 : a[1].toInt();
        int e = isInt(a[0]) ? a[0].toInt() : eventNo(a[0].toStr());
        if (e == -1) e = ev;
        int r = fr;
        if (fr == -3) r = eventFrames(e) - 1;
        else if (fr == -2) r = 0;
        else if (fr == -1) r = frame;
        out = Value::ofInt(r);
        return true;
    }
    if (m == "SETFRAME" && a.size() == 2 && !isInt(a[0])) {
        // setFrame with two arguments, the first a name: getFrameNo(CXString) 0x1000adb0 (the first event of that
        // name), then SetEventFrame(int, int) 0x10006210 with getParameterInteger(1). the other forms are riu's
        const int e = eventNo(a[0].toStr());
        setEventFrame(e, a[1].toInt());
        out = {};
        return true;
    }
    return runnerRiu(ctx, m, a, out);
}

bool animoRunnerRisp(Animo& an, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    return an.runnerRisp(ctx, m, a, out);
}

}
