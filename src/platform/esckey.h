#pragma once
// the escape key in a game on a keyboard (desktop web, the mac app): the game options box, the one a five finger
// tap opens on a touch screen (web/saves.js), from the keyboard.
// the launcher has its own loop (gamepicker.cpp) and keeps its own escape.
//
// no script of the six games names ESC: what the game sees of it is a key like any other,
// for the bare ONKEYDOWN / ONKEYUP handlers (the cheat strings, ric's DRAGON, riu's Plat scenes) and GETLATESTKEY.
// one setting, kEscMode, picks how escape shares itself between the game and the box:
//   Hold   a tap reaches the game unchanged, held kHoldMs it opens the box and the game gets nothing of it
//   Always escape opens the box at once and never reaches the game
//   Key    escape is the game's alone, kBoxKey opens the box (and never reaches the game)
//
// the hold keeps the game's behaviour: the press waits until escape is let go or the hold is reached. let go first,
// the press goes to the game then and the release kTapMs later (a press and release in one pass would be lost to the
// dll's auto repeat lists, as the two finger tap's space). held, nothing at all: no press, no repeats, no release.
// sending the press at once would give the game a real escape on every hold (and with auto repeat on, a stream of
// ONKEYDOWN for the whole hold)
#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

namespace bloomoo::platform {

enum class EscMode { Hold, Always, Key };

// the setting: always (no game and no dll uses escape by name, keys-census.md); hold and key stay
constexpr EscMode kEscMode = EscMode::Always;
// a hold this long opens the box
constexpr uint64_t kHoldMs = 500;
// a tap's press is this long for the game
constexpr uint64_t kTapMs = 50;
// the box's own key in Key mode
constexpr SDL_Scancode kBoxKey = SDL_SCANCODE_F2;

class EscKey {
public:
    explicit EscKey(EscMode mode = kEscMode) : mode_(mode) {}
    struct Event {
        enum Type { KeyDown, KeyUp, OpenBox } type;
        int key = 0;  // dinput code for the key events (escape: 0x01)
        bool operator==(const Event&) const = default;
    };
    // a key's press (repeat: the system's repeated key down) and release at nowMs; true when it is this class's and
    // the caller does nothing more with it
    bool down(SDL_Scancode sc, bool repeat, uint64_t nowMs);
    bool up(SDL_Scancode sc, uint64_t nowMs);
    // once a frame: the hold reached, the tap's release due
    void update(uint64_t nowMs);
    // what to do now, in order
    std::vector<Event> take();
    EscMode mode() const { return mode_; }

private:
    enum State { Idle, Pending, Opened, Tapped };
    EscMode mode_;
    State state_ = Idle;
    uint64_t at_ = 0;  // Pending: the press; Tapped: when the release is due
    bool boxKeyDown_ = false;
    std::vector<Event> out_;
};

// web: § and ` are escape: the browser keeps escape itself while the page is fullscreen or holds the
// pointer, and ends those instead. by the physical key, SDL's scancode from the event's code: Backquote (grave) and
// IntlBackslash (non us backslash), the two keys left of 1 and of z; a mac's iso keyboard has § on IntlBackslash and `
// on Backquote, other layouts the other way round or other characters there. by the character too (SDL's keycode
// from the event's key), for a layout that has them elsewhere. no script of the six games reads either key: neither
// has a name in the dll's key table (input.cpp keyName: dinput 0x29 and 0x56 give ""), no ONKEYDOWN^ names them and
// the ONCHAR^ and GETLATESTKEY ones are letters and digits
bool escAlias(SDL_Scancode sc, SDL_Keycode key);
// the key event made escape when it is one of them (the web's event loops, before anything reads it)
void webEscAlias(SDL_Event& ev);

}
