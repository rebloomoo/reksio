#pragma once
// touch -> mouse / key events:
//   1 finger: tap = left click, drag = move with the button held
//   2 fingers: the joystick as soon as the second lands, a held first finger's button let go
//              (arrow keys, diagonals press two), a quick lift of both = space, spreading them
//              with the stick in its dead zone (pinch out) = enter fullscreen, the joystick stays.
//              a third finger within landMs of the second means a three to five finger gesture:
//              the joystick is cancelled. a fourth and later ones on a running joystick are ignored.
//              on a running joystick a finger landing far from the steering ones holds space from
//              landing to lifting; a nearer one is space when it lifts quickly. with one finger
//              left the joystick goes on, driven by it, and a second finger does the same
//   3 fingers: tap (all up within fastDelayMs) = the debug overlay's next mode (off, outlines, all, all + hidden); landing together
//              (in landMs) and held longer = fast forward (like holding F7) until one of the
//              three lifts. while it runs a fourth finger is a plain mouse (click, drag), sped
//              up with the rest; a fifth is ignored
//   5 fingers: tap = the web page's save box (download / load the saves)
// the kind of a multi finger touch is decided once and kept until every finger is up
#include "platform/keymerge.h"

#include <cstdint>
#include <vector>

namespace bloomoo::platform {

// Land, LandOver: a lone finger touched down and what it might be is no longer open (only with landEvents). key is 1
// for a landing off the picture
struct GestureEvent {
    enum Type { MouseMove, MouseDown, MouseUp, KeyDown, KeyUp, ToggleOverlay, EnterFullscreen, FastOn, FastOff, ToggleDiag, SaveBox, Land, LandOver, RightClick } type;
    int x = 0, y = 0;  // mouse position (game pixels)
    int key = 0;       // DIK code for key events
    KeySource src = KeySource::Joystick;  // whose key it is, the joystick's or the action key's (keymerge.h)
};

// the two finger joystick as it is now, for the page's overlay (web/joystick.js)
struct JoystickState {
    enum { Left = 1, Right = 2, Up = 4, Down = 8 };
    bool engaged = false;
    float ox = 0, oy = 0;  // where the midpoint started (game pixels)
    float x = 0, y = 0;    // where it is now
    int keys = 0;          // the arrow keys held down, Left | Right | Up | Down
    bool operator==(const JoystickState&) const = default;
};

// who holds the mouse button when a pen and fingers are on the screen together: the first to press
// has it until it lifts, the other's press, lift and moves do not reach the mouse meanwhile
class MouseOwner {
public:
    // whether this event of the pen goes through
    bool penDown();
    bool penMove() const { return who_ != Finger; }
    bool penUp();
    // and this one of the gesture classifier
    bool finger(GestureEvent::Type t);

private:
    enum { Nobody, Pen, Finger } who_ = Nobody;
};

class GestureClassifier {
public:
    // tuning, in game pixels and ms
    float slop = 8;             // a single finger moving further is a drag
    uint32_t threeLandMs = 250; // three deliberate fingers land at most this far apart, one after the other
    uint32_t landMs = 150;      // the fingers of one touch land this far apart: a single finger drag
                                // presses only after it (a second finger may still come), and a
                                // third finger later than this after the last one leaves a running
                                // joystick alone
    uint32_t holdMs = 150;      // a single finger kept still this long presses the button; a second
                                // finger before that turns the touch into a two finger gesture
    uint32_t tapMs = 500;       // multi finger taps must end this fast (nothing else is a two finger hold)
    float tapSlop = 32;         // and no finger may move further than this (more than the dead zone,
                                // so a touch that is not a joystick is still a tap)
    float joystickApart = 400;  // two fingers further apart than this are two hands, no joystick
    float farFinger = 200;      // a finger landing further than this from the ones steering a joystick
                                // is space at once (a quarter of the picture's width)
    float deadZone = 24;        // joystick dead zone around the start point
    float pinchRatio = 0.25f;   // spread change that makes a pinch
    float pinchMin = 30;        // and at least this much of it (fingers held close together)
    float pinchDrift = 0.35f;   // max midpoint motion for a pinch, relative to the start spread
    uint32_t fastDelayMs = 250;  // three fingers down this long start fast forward (a quicker
                                 // three finger tap is the overlay's)
    uint32_t saveTapMs = 500;    // the five finger tap, from the first finger down to the last up
    uint32_t spaceMs = 50;       // the two finger tap holds space this long (a press and release in
                                 // one frame is lost with auto repeat on, and isKeyDown never sees it)

    // where the mouse is when a touch begins: its first finger takes it there at once, a second one
    // making it a joystick gives it back
    bool moveOnLand = false;
    bool landEvents = false;
    // a diagonal is 20 degrees wide round its 45, a straight direction 70: both joysticks, web/joystick.js asks
    // for this (bloomoo_diagonal_tan). a key counts when |its axis| > this * |the other axis|, tan(35)
    static constexpr float diagonalTan = 0.70020754f;
    // this scene needs the right button (RiKN's map): a finger held still a second, or two twisting, is one right click,
    // and a second finger never makes a joystick. the left stays down, what it holds is what the click acts on
    bool rightClicks = false;
    uint32_t rightHoldMs = 200;
    // the debug overlay is on (debugmenu.h): two fingers held still this long are one right click at the first, for
    // its menu. longer than tapMs, so the two finger tap stays space; a joystick that has pressed a key, or fingers
    // moved further than rightHoldSlop, make none. the touch is over then (no joystick, no tap after it)
    bool debugRightClicks = false;
    uint32_t debugHoldMs = 600;
    // what the far finger and the two finger tap press, a dinput code: space, or the scene's own action key
    // (GameProfile::touchActionKey, riwc's SAMOCHODZIK drives with up)
    int spaceKey = 0x39;
    float rightHoldSlop = 10;   // game pixels
    float rightTwistDeg = 30;
    // the next finger, if it begins a touch, is off the picture: no mouse comes of it alone
    void landingOutside() { outsideNext_ = true; }
    // where the mouse was before this touch: its first finger's landing, a later one finds it moved
    void mouseBefore(int x, int y) {
        if (fingers_.empty()) beforeX_ = x, beforeY_ = y;
    }
    void down(int64_t id, float x, float y, uint32_t t);
    void move(int64_t id, float x, float y, uint32_t t);
    void up(int64_t id, float x, float y, uint32_t t);
    void cancel(uint32_t t);
    // the page saw this touch go on outside the picture: nothing of it is for the game any more
    void drown();
    // advance timers (call every frame)
    void update(uint32_t t);

    std::vector<GestureEvent> take();

    enum Mode { Idle, SinglePending, SingleActive, Multi, Joystick, Dead };
    Mode mode() const { return mode_; }
    int heldKeys() const;
    bool fast() const { return fast_; }
    // the ids of the fingers down now
    std::vector<int64_t> fingerIds() const {
        std::vector<int64_t> r;
        for (auto& f : fingers_) r.push_back(f.id);
        return r;
    }
    // engaged only while the touch is a joystick; keys are the ones sent
    JoystickState joystick() const;

private:
    struct Finger {
        int64_t id;
        float x0, y0, x, y;
    };
    std::vector<Finger> fingers_;
    std::vector<GestureEvent> out_;
    Mode mode_ = Idle;
    uint32_t start_ = 0;
    int maxFingers_ = 0;
    bool moved_ = false;
    bool outsideNext_ = false, outside_ = false;
    bool heldPress_ = false;    // this touch began as a held button: no tap
    bool movedFar_ = false;     // twice the slop: all a three finger tap minds
    bool holdClicked_ = false;  // this touch's right click is done, or moved too far for one
    bool extraFinger_ = false;  // a second finger that does nothing: far away, or the map's
    float twist0_ = 0;
    // debugRightClicks: when the second finger landed and where both were then
    uint32_t twoAt_ = 0;
    float two_[4] = {};
    bool twoKeyed_ = false;  // a joystick key went down since
    void debugHold(uint32_t t);
    float twistNow() const;
    bool dragWanted_ = false;   // the single finger moved past the slop before landMs
    uint32_t lastDown_ = 0;     // when the latest finger landed
    bool spaceHeld_ = false;
    int spaceSent_ = 0;         // the key pressSpace sent, spaceKey may change while it is down
    uint32_t spaceAt_ = 0;
    float spread0_ = 0, mx0_ = 0, my0_ = 0;
    // added to the fingers' midpoint while the joystick runs, so it does not jump when a
    // finger lifts or comes back: the stick is where the fingers left it
    float jx_ = 0, jy_ = 0;
    bool keyHeld_[4] = {};  // left right up down
    bool fullscreenSent_ = false;
    bool fast_ = false;
    // while three fingers hold fast forward: the three that started it, and the one extra finger
    // that works as a plain mouse (0 when none)
    int64_t fastIds_[3] = {};
    int64_t clickId_ = 0;
    bool diagSent_ = false;
    bool crowd_ = false;        // four or more fingers came down in this touch
    bool crowdTap_ = false;     // and the touch was still a clean multi finger one then
    bool fastPending_ = false;  // three down together since threeAt_, fast forward not started yet
    bool fastArmed_ = false;    // that was tried in this touch already
    bool five_ = false;         // a fifth finger came
    uint32_t threeAt_ = 0;
    uint32_t fourAt_ = 0;       // when the fourth finger landed
    // a finger more on a running joystick (the third, or the second of one finger left), which may
    // still be a tap (space)
    bool tapLive_ = false;
    int64_t spaceId_ = 0;       // the finger holding space, landed far from the steering ones
    bool tapped_ = false;       // this joystick has seen such a finger
    bool heldJoy_ = false;      // two fingers made it and none other came: a quick lift is their tap
    int64_t tapId_ = 0;
    uint32_t tapAt_ = 0;
    int beforeX_ = -1, beforeY_ = -1;

    Finger* find(int64_t id);
    void emit(GestureEvent::Type t, int x = 0, int y = 0, int key = 0, KeySource src = KeySource::Joystick) { out_.push_back({t, x, y, key, src}); }
    void beginJoystick(uint32_t t);
    void rebase();
    void pressSingle();
    void releaseSpace();
    void pressSpace(uint32_t t);
    void pinchOut();
    bool steers(int64_t id) const;
    bool farFromSteering(int64_t id, float x, float y, float far) const;
    void updateJoystick();
    void settleTap();
    void stick(float& x, float& y) const;
    void releaseClick(float x, float y);
    void releaseKeys();
    void resetCrowd();
    void midpoint(float& mx, float& my) const;
    float spread() const;
};

}
