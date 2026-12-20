#pragma once
// JOYSTICK: CMC_Joystick, a DirectInput game controller polled once a frame
// (CMC_Joystick_Runner: GETBUTTONSTATE, GETPOSITION, ISLEFT, ISRIGHT)
#include "engine/input.h"
#include "objects/object.h"

#include <cstdint>
#include <deque>

namespace bloomoo::engine {
class Engine;
}

struct SDL_Joystick;

namespace bloomoo::objects {

class Joystick : public Object, public engine::Poller {
public:
    // ctor 0x10004b3d: PORT (1 without it), then initialize 0x1000682a
    Joystick(Container* c, const script::CnvElement* e);
    // CMC_Joystick(CWindow*) N 0x1006aa10 / W 0x1006aea0: CMC_Object("JOYSTICK", 0x7e7) with no
    // container, +0x4c the window, +0x50, +0x5c, +0x60 0, +0x64..+0x6c -1, +0x7c a new CXArray,
    // initialize; +0x54 (the port index) and +0x58 (the device counter), which initialize's
    // callback 0x10069b80 compares, are never written, so the match is what the heap left there:
    // strictCrash, the guard takes -1 (no controller). no behaviours.
    // unreachable in RiKN/RiKwA: the body's only reference is its stub, whose only one is the
    // export table
    explicit Joystick(engine::Engine* window);
    ~Joystick() override;

    // getBehavioursList 0x100011ef
    std::vector<std::string> signalNames() const override {
        return {"ONINIT", "ONDONE", "ONSIGNAL", "ONBUTTONUP", "ONBUTTONDOWN", "ONMOVE"};
    }
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    // one DIJOYSTATE2 worth of input: axes in -1000..1000, button bytes (0x80 = down)
    struct State {
        int x = 0, y = 0, z = 0;
        uint8_t buttons[128] = {};
    };
    // tick 0x10004458: poll the device, then queue the changes
    void tick() override;
    // the part of tick after GetDeviceState, also used by tests without a device
    void apply(const State& s);
    // ric 0x100794e0: the same read, its signals at once
    void applyDirect(const State& s);
    // flushSignals 0x10001113
    void flushSignals(bool fire) override;

    // getButtonState 0x1000440d (vtable 0xac), getAxis 0x10006b72 (0xb0)
    bool buttonState(int i) const;
    int axis(int i) const;

    // a device to read (initialize found the PORT-th controller); tests set one up by hand
    void attachTestDevice(int buttons);

    int port = 1;               // +0x54
    // riwc's CMC_Joystick::singleton 0x10330908: set by both ctors, cleared by any dtor
    static Joystick* singletonRiwc;
    int buttonCount = 0;        // +0x5c
    bool hasDevice = false;     // +0x50 != 0
    std::vector<uint8_t> prev;  // +0x60, empty until a device opens
    int x = -1, y = -1, z = -1; // +0x64 +0x68 +0x6c
    int cx = 0, cy = 0, cz = 0; // +0x70 +0x74 +0x78

private:
    template <class T>
    friend struct engine::state::StateIo;
    struct Event {
        int type;          // 1 button down, 2 button up, 3 move
        int button = 0;
        std::string axis, dir;
    };
    std::deque<Event> events_;  // +0x7c
    SDL_Joystick* dev_ = nullptr;
    engine::Engine* window_ = nullptr;  // +0x4c when there is no container (the window ctor)
    // initialize 0x1000682a
    void initialize();
    void makeSingletonRiwc();
    bool registered_ = false;
};

}
