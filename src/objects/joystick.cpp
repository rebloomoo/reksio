#include "objects/joystick.h"

#include "crt/msvcrt_xp.h"
#include "engine/game_riwc.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "script/cnv.h"
#include "script/xstring.h"

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_joystick.h>

#include <algorithm>
#include <cstdlib>

namespace bloomoo::objects {

namespace {
// DIPROP_RANGE set by the axis callback 0x100053e9 (body 0x10069c20): -1000..1000 on the axis
// it is called for, then it returns 0 (DIENUM_STOP), so only the first enumerated axis gets the
// range. the others keep directinput's default 0..65535
int scaleAxis(int16_t v) { return std::clamp((int)v * 1000 / 32767, -1000, 1000); }
int rawAxis(SDL_Joystick* d, int axis) {
    if (axis >= SDL_GetNumJoystickAxes(d)) return 0;  // a missing axis reads 0 in DIJOYSTATE2
    return (int)SDL_GetJoystickAxis(d, axis) + 32768;
}
}

Joystick* Joystick::singletonRiwc = nullptr;

// riwc 0x1007e120 (unreachable in riwc: no JOYSTICK in its scripts): CMC_Object named "JOYSTICK",
// +0x48 the window, no PORT, singleton = this, the CXArray, initialize 0x1007df90, behaviours
Joystick::Joystick(Container* c, const script::CnvElement* e)
    : Object(c, e && !engine::game().joystickSingleton ? e->name : "JOYSTICK", TJoystick) {
    if (engine::game().joystickSingleton) {
        port = 0;
        makeSingletonRiwc();
        initialize();
        if (e) initHandlers(c, e);
        return;
    }
    if (e) {
        std::string p = e->get("PORT");
        if (!p.empty()) port = script::toNumber(p);
    }
    initialize();
    if (e) initHandlers(c, e);
}

Joystick::Joystick(engine::Engine* window) : Object(nullptr, "JOYSTICK", TJoystick), window_(window) {
    // riwc 0x1007e060: the fields all written, singleton = this, initialize: no unset read
    if (engine::game().joystickSingleton) {
        port = 0;
        makeSingletonRiwc();
        initialize();
        return;
    }
    if (strictMode()) strictCrash("CMC_Joystick(CWindow*) N 0x1006aa10 (+0x54 / +0x58 never written, read by initialize)");
    port = -1;
    initialize();
}

void Joystick::initialize() {
    // initialize 0x1000682a: EnumDevices(DI8DEVCLASS_GAMECTRL, attached), the callback
    // 0x10069b80 creates each device and keeps the one whose 0-based index equals PORT
    // (so PORT=1 is the second controller). sdl joysticks stand in for DirectInput; the
    // subsystem is only brought up next to a real window (not in headless runs and tests)
    if (SDL_WasInit(SDL_INIT_VIDEO) && (SDL_WasInit(SDL_INIT_JOYSTICK) || SDL_InitSubSystem(SDL_INIT_JOYSTICK))) {
        int n = 0;
        if (SDL_JoystickID* ids = SDL_GetJoysticks(&n)) {
            if (port >= 0 && port < n) dev_ = SDL_OpenJoystick(ids[port]);
            SDL_free(ids);
        }
    }
    if (dev_) attachTestDevice(std::min(SDL_GetNumJoystickButtons(dev_), 128));
}

// riwc: no addIPoller; CWindow::Tick 0x100e9ae0 ticks and flushes CMC_Joystick::singleton (vt 0xa4,
// flushSignals) after the keyboard and the mouse. the port's poller list stands for that call: only
// the singleton is in it
void Joystick::makeSingletonRiwc() {
    auto* en = container_ ? container_->engine() : window_;
    if (singletonRiwc && singletonRiwc->registered_)
        if (auto* oe = singletonRiwc->container_ ? singletonRiwc->container_->engine() : singletonRiwc->window_) {
            oe->input().removePoller(singletonRiwc);
            singletonRiwc->registered_ = false;
        }
    singletonRiwc = this;
    // ric: CMC_Application::domodal 0x1003f2a0 ticks the singleton itself (vt 0x9c), the window has no pollers
    if (en && !engine::game().joystickDirect) {
        en->input().addPoller(this);
        registered_ = true;
    }
}

void Joystick::attachTestDevice(int buttons) {
    // the device found: button bytes zeroed, counters 0, addIPoller
    hasDevice = true;
    buttonCount = buttons;
    prev.assign((size_t)std::max(buttons, 0), 0);
    cx = cy = cz = 0;
    if (!registered_ && !engine::game().joystickSingleton)
        if (auto* en = container_ ? container_->engine() : window_) {
            en->input().addPoller(this);
            registered_ = true;
        }
}

// ~CMC_Joystick 0x1000243c: removeIPoller, flushSignals(false), device released
Joystick::~Joystick() {
    // riwc ~CMC_Joystick 0x1007e5b0: flushSignals(false), the array, the device, singleton = 0
    // (whoever it was: a joystick made after this one is not ticked any more)
    if (engine::game().joystickSingleton) {
        if (singletonRiwc && singletonRiwc != this && singletonRiwc->registered_)
            if (auto* oe = singletonRiwc->container_ ? singletonRiwc->container_->engine() : singletonRiwc->window_) {
                oe->input().removePoller(singletonRiwc);
                singletonRiwc->registered_ = false;
            }
        singletonRiwc = nullptr;
    }
    if (registered_)
        if (auto* en = container_ ? container_->engine() : window_) en->input().removePoller(this);
    flushSignals(false);
    if (dev_) SDL_CloseJoystick(dev_);
}

void Joystick::tick() {
    if (!hasDevice || !dev_) return;
    if (engine::game().joystickDirect) {
        // ric 0x100794e0: Poll (vt 0x64), a failure Acquire until it stops answering DIERR_INPUTLOST; GetDeviceState
        // (vt 0x24), no DIPROP_RANGE set by initialize 0x10078ed0: every axis directinput's 0..65535
        SDL_UpdateJoysticks();
        if (!SDL_JoystickConnected(dev_)) return;
        State s;
        s.x = rawAxis(dev_, 0);
        s.y = rawAxis(dev_, 1);
        s.z = rawAxis(dev_, 2);
        for (int i = 0; i < buttonCount; i++) s.buttons[i] = SDL_GetJoystickButton(dev_, i) ? 0x80 : 0;
        applyDirect(s);
        return;
    }
    // Poll / Acquire / GetDeviceState(DIJOYSTATE2); a lost device returns without events
    SDL_UpdateJoysticks();
    if (!SDL_JoystickConnected(dev_)) return;
    State s;
    s.x = scaleAxis(SDL_GetJoystickAxis(dev_, 0));
    s.y = rawAxis(dev_, 1);
    s.z = rawAxis(dev_, 2);
    for (int i = 0; i < buttonCount; i++) s.buttons[i] = SDL_GetJoystickButton(dev_, i) ? 0x80 : 0;
    apply(s);
}

void Joystick::apply(const State& s) {
    // buttons: a release of a held one queues up (2), a press of a free one down (1)
    for (int i = 0; i < buttonCount && i < 128; i++) {
        uint8_t b = s.buttons[i];
        if (b == 0 && prev[i] == 1) events_.push_back({2, i, "", ""});
        else if ((b & 0x80) && prev[i] == 0) events_.push_back({1, i, "", ""});
        prev[i] = b >> 7;
    }
    // x: a change over 50 moves at once, RIGHT above 5 else LEFT
    if (std::abs(x - s.x) > 50) {
        events_.push_back({3, 0, "X", s.x > 5 ? "RIGHT" : "LEFT"});
        x = s.x;
    } else {
        cx = 0;
    }
    // y and z: a change over 300 has to last four polls; the counter is not reset after
    // the move, so later changes go out at once
    if (std::abs(y - s.y) > 300) {
        if (++cy > 3) {
            events_.push_back({3, 0, "Y", s.y > 0 ? "DOWN" : "UP"});
            y = s.y;
        }
    } else {
        cy = 0;
    }
    if (std::abs(z - s.z) > 300) {
        if (++cz > 3) {
            events_.push_back({3, 0, "Z", s.z > 0 ? "IN" : "OUT"});
            z = s.z;
        }
    } else {
        cz = 0;
    }
}

// ric's tick 0x100794e0 after GetDeviceState, the signals at once (no queue, no flushSignals): each button, a byte 0
// after 1 ONBUTTONUP^<n> else ONBUTTONUP, bit 0x80 after 0 ONBUTTONDOWN^<n> else ONBUTTONDOWN, the byte >> 7 kept;
// then X, Y, Z: not the first read (-1, the ctors' value) and |new - last| & ~0x3ff (1024 or more):
// ONMOVE^X / ^Y / ^Z else ONMOVE; the three new values kept whatever came of it
void Joystick::applyDirect(const State& s) {
    for (int i = 0; i < buttonCount && i < 128; i++) {
        uint8_t b = s.buttons[i];
        if (b == 0 && prev[i] == 1) {
            if (!onSignal("ONBUTTONUP^" + std::to_string(i))) onSignal("ONBUTTONUP");
        } else if ((b & 0x80) && prev[i] == 0) {
            if (!onSignal("ONBUTTONDOWN^" + std::to_string(i))) onSignal("ONBUTTONDOWN");
        }
        prev[i] = b >> 7;
    }
    auto moved = [](int last, int now) {
        if (last == -1) return false;
        uint32_t d = (uint32_t)now - (uint32_t)last;
        uint32_t sgn = (uint32_t)((int32_t)d >> 31);
        return (((d ^ sgn) - sgn) & 0xfffffc00u) != 0;
    };
    if (moved(x, s.x) && !onSignal("ONMOVE^X")) onSignal("ONMOVE");
    if (moved(y, s.y) && !onSignal("ONMOVE^Y")) onSignal("ONMOVE");
    if (moved(z, s.z) && !onSignal("ONMOVE^Z")) onSignal("ONMOVE");
    x = s.x;
    y = s.y;
    z = s.z;
}

void Joystick::flushSignals(bool fire) {
    // ONBUTTONDOWN^<n> else ONBUTTONDOWN; ONMOVE^<axis>, else ONMOVE^<dir>, else ONMOVE
    auto q = std::move(events_);
    events_.clear();
    if (!fire) return;
    for (auto& ev : q) {
        if (ev.type == 1) {
            if (!onSignal("ONBUTTONDOWN^" + std::to_string(ev.button))) onSignal("ONBUTTONDOWN");
        } else if (ev.type == 2) {
            if (!onSignal("ONBUTTONUP^" + std::to_string(ev.button))) onSignal("ONBUTTONUP");
        } else if (!onSignal("ONMOVE^" + ev.axis) && !onSignal("ONMOVE^" + ev.dir)) {
            onSignal("ONMOVE");
        }
    }
}

bool Joystick::buttonState(int i) const {
    // reads +0x60[i] unchecked: a null array without a device, past the end otherwise
    if (i >= 0 && i < (int)prev.size()) return prev[i] != 0;
    if (strictMode()) strictCrash("CMC_Joystick::getButtonState 0x1001fb30");
    return false;
}

int Joystick::axis(int i) const {
    if (i == 0) return x;
    if (i == 1) return y;
    return -1;
}

// CMC_Joystick_Runner::run 0x10003c88
Value Joystick::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    if (m == "GETBUTTONSTATE") {
        // getButtonState 0x10003ca1: integer 1 when the byte is 1
        if (a.empty()) {
            if (strictMode()) strictCrash("CMC_Joystick_Runner::getButtonState 0x1006a490");
            return Value::ofInt(0);
        }
        return Value::ofInt(buttonState(a[0].toInt()) ? 1 : 0);
    }
    if (m == "GETPOSITION") {
        // getPosition 0x1000600a (body 0x1006a500, W 0x1006a990): "X" axis 0, "Y" 1, "Z" getAxis(2)
        // = -1 (case sensitive); the value / 65535.0 * 800.0, truncated (_ftol2). any other name
        // skips vtable 0xb0 and FILDs the stack slot of the third argument, the argument vector's
        // address (0x1006a5b3): no stable value to give, 0 here and a visible stop under strict
        if (a.empty()) {
            if (strictMode()) strictCrash("CMC_Joystick_Runner::getPosition 0x1006a500");
            return Value::ofInt(0);
        }
        std::string n = a[0].toStr();
        int v;
        if (n == "X") v = axis(0);
        else if (n == "Y") v = axis(1);
        else if (n == "Z") v = axis(2);
        else {
            if (strictMode()) strictCrash("CMC_Joystick_Runner::getPosition 0x1006a500 (an axis other than X, Y, Z)");
            return Value::ofInt(0);
        }
        // riwc 0x1007f330 (unreachable in riwc: no JOYSTICK in its scripts): one multiply by 800 / 65535 and
        // xp's _ftol, through the row
        if (auto f = engine::game().joystickPosition) return Value::ofInt(f(v));
        return Value::ofInt((int)((double)v / 65535.0 * 800.0));
    }
    // ric's CMC_Joystick_Runner (prepareMthHashSet 0x10079fb0, run 0x10079f20) knows GETBUTTONSTATE and GETPOSITION
    // only: anything else is CMC_Runner::run's -1, null
    if (engine::game().joystickDirect) return {};
    if (m == "ISLEFT") return Value::ofBool(axis(0) < 0);   // isLeft 0x1000478c
    if (m == "ISRIGHT") return Value::ofBool(axis(0) > 0);  // isRight 0x100061c2
    return Object::call(ctx, m, a);
}

}

namespace bloomoo::engine {

// riwc getPosition 0x1007f330 / ric 0x10079e20 (unreachable in both: no JOYSTICK in their scripts; ric's fmul [0x1010d000] holds the
// same bytes): fild of getAxis (vt 0x9c), fmul by the
// double [0x101170f0] 0.012207217517357137 (800 / 65535 rounded once, bytes 19 00 19 00 19 00 89 3f), _ftol
// 0x10100f1a. rikn / rikwa divide by 65535.0 and then multiply by 800.0 (two roundings, _ftol2): the same integer
// for every axis value up to about 2^31 in size, a different one for a few past that (-2147463987 is -26214560
// here, -26214559 there)
int joystickPositionRiwc(int v) { return riwc::crt::ftol((double)v * 0.012207217517357137); }

}
