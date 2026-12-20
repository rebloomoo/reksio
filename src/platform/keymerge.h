#pragma once
// a key is down for the game while anything holds it: the keyboard, the two finger joystick, its action key, a
// finger's scene key, the page's stick and the page's buttons, each its own source. the game gets the key down of
// the first to hold it and the key up of the last to let go
#include <cstdint>

namespace bloomoo::platform {

enum class KeySource : uint8_t { Keyboard, Joystick, Action, Finger, PageStick, PageButton, Count };

class KeyMerge {
public:
    // this source's key went down or up: whether the game is told (no other source holds it). a source alone goes
    // through as it comes, repeats too
    bool set(KeySource s, int code, bool down) {
        if (code <= 0 || code >= 256) return true;
        const uint8_t bit = (uint8_t)(1u << (int)s);
        uint8_t& h = held_[code];
        h = down ? h | bit : h & ~bit;
        return !(h & ~bit);
    }
    bool holds(KeySource s, int code) const { return code > 0 && code < 256 && (held_[code] >> (int)s & 1); }
    // every key this source holds, in code order: told(code) for each, to let it go (enhanced mode's release on the
    // focus going away, app_main.cpp)
    template <class F>
    void eachHeld(KeySource s, F told) const {
        for (int code = 1; code < 256; code++)
            if (holds(s, code)) told(code);
    }

private:
    uint8_t held_[256] = {};  // a bit for each source
};

}  // namespace bloomoo::platform
