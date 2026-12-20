// riwc's CKeyboard (keyboard_riwc.cpp) in a save state, a GAME block of riwc.
//
// version 1: the device state table (0x100 bytes, 0x80 down), the press time of each key on the game clock (0x100
// u32, 0: not held: the 199 ms / 9 ms repeat), the repeat bytes (0x103, the three spare ones kept), +0x14 auto
// repeat and the language as the last tick copied them, the three lists a tick fills and the flush of the same
// pass empties (downs, ups, characters). the device records since the last tick are Input's (INPT)
#include "engine/game_riwc.h"
#include "engine/runtime.h"
#include "engine/state/registry.h"

namespace bloomoo::engine::state {

namespace {
KeyboardRiwc& model(Input& in) {
    if (!in.keyboardModel) in.keyboardModel = std::make_shared<KeyboardRiwc>();
    return *static_cast<KeyboardRiwc*>(in.keyboardModel.get());
}
void ints(Writer& w, const std::vector<int>& v) {
    w.u32((uint32_t)v.size());
    for (int x : v) w.i32(x);
}
std::vector<int> ints(Reader& r) {
    std::vector<int> v;
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) v.push_back(r.i32());
    return v;
}
}

void registerKeyboardStateRiwc(Registry& reg) {
    GameIo g;
    g.name = "keyboard_riwc";
    g.game = "riwc";
    g.version = 1;
    g.save = [](SaveCtx& c, Writer& w) {
        const KeyboardRiwc& kb = model(c.rt.input());
        w.raw(kb.state, sizeof kb.state);
        for (uint32_t t : kb.pressedAt) w.u32(t);
        w.raw(kb.repeating, sizeof kb.repeating);
        w.flag(kb.autoRepeat);
        w.i32(kb.language);
        ints(w, kb.downs), ints(w, kb.ups), ints(w, kb.chars);
    };
    g.load = [](LoadCtx& c, Reader& r) {
        KeyboardRiwc& kb = model(c.rt.input());
        r.raw(kb.state, sizeof kb.state);
        for (uint32_t& t : kb.pressedAt) t = r.u32();
        r.raw(kb.repeating, sizeof kb.repeating);
        kb.autoRepeat = r.flag();
        kb.language = r.i32();
        kb.downs = ints(r), kb.ups = ints(r), kb.chars = ints(r);
    };
    reg.game(std::move(g));
}

}
