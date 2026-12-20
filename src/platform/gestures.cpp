#include "platform/gestures.h"

#include <algorithm>
#include <cmath>

namespace bloomoo::platform {

static constexpr int kLeft = 0xcb, kRight = 0xcd, kUp = 0xc8, kDown = 0xd0;

bool MouseOwner::penDown() {
    if (who_ == Finger) return false;
    who_ = Pen;
    return true;
}

bool MouseOwner::penUp() {
    if (who_ != Pen) return false;
    who_ = Nobody;
    return true;
}

bool MouseOwner::finger(GestureEvent::Type t) {
    if (t == GestureEvent::MouseMove || t == GestureEvent::Land) return who_ != Pen;
    if (t == GestureEvent::MouseDown) {
        if (who_ == Pen) return false;
        who_ = Finger;
        return true;
    }
    if (t == GestureEvent::MouseUp) {
        if (who_ != Finger) return false;
        who_ = Nobody;
        return true;
    }
    return true;
}

GestureClassifier::Finger* GestureClassifier::find(int64_t id) {
    for (auto& f : fingers_)
        if (f.id == id) return &f;
    return nullptr;
}

std::vector<GestureEvent> GestureClassifier::take() {
    std::vector<GestureEvent> r;
    r.swap(out_);
    return r;
}

int GestureClassifier::heldKeys() const {
    int n = 0;
    for (bool k : keyHeld_) n += k;
    return n;
}

JoystickState GestureClassifier::joystick() const {
    JoystickState j;
    if (mode_ != Joystick) return j;
    j.engaged = true;
    j.ox = mx0_;
    j.oy = my0_;
    stick(j.x, j.y);
    for (int i = 0; i < 4; i++)
        if (keyHeld_[i]) j.keys |= 1 << i;
    return j;
}

void GestureClassifier::midpoint(float& mx, float& my) const {
    mx = my = 0;
    int n = 0;
    for (auto& f : fingers_) {
        // a finger that may still be a tap does not steer, nor one holding space
        if (n == 2 || (tapLive_ && f.id == tapId_) || f.id == spaceId_) continue;
        mx += f.x;
        my += f.y;
        n++;
    }
    if (n) {
        mx /= n;
        my /= n;
    }
}

bool GestureClassifier::steers(int64_t id) const {
    int n = 0;
    for (auto& f : fingers_) {
        if (n == 2 || (tapLive_ && f.id == tapId_) || f.id == spaceId_) continue;
        if (f.id == id) return true;
        n++;
    }
    return false;
}

void GestureClassifier::stick(float& x, float& y) const {
    midpoint(x, y);
    x += jx_;
    y += jy_;
}

float GestureClassifier::spread() const {
    if (fingers_.size() < 2) return 0;
    return std::hypot(fingers_[0].x - fingers_[1].x, fingers_[0].y - fingers_[1].y);
}

void GestureClassifier::down(int64_t id, float x, float y, uint32_t t) {
    if (find(id)) return;
    bool outside = outsideNext_;
    outsideNext_ = false;
    float sx = 0, sy = 0;
    if (mode_ == Joystick) stick(sx, sy);
    fingers_.push_back({id, x, y, x, y});
    if (fast_) {
        // a finger more on a running fast forward is a plain mouse, sped up with the rest; a
        // fifth and later ones are ignored
        if (!clickId_) {
            clickId_ = id;
            emit(GestureEvent::MouseMove, (int)x, (int)y);
            emit(GestureEvent::MouseDown, (int)x, (int)y);
        }
        return;
    }
    if (fingers_.size() >= 4 && !five_ && !heldKeys()) {
        // the save box whatever the hand's spread: what wide fingers made of it so far goes
        five_ = true;
        releaseKeys();
        if (spaceHeld_) releaseSpace();
        spaceId_ = 0;
    }
    if (mode_ == Joystick && !spaceId_ && !tapLive_ && farFromSteering(id, x, y, t - lastDown_ <= threeLandMs ? 2 * farFinger : farFinger)) {
        // far from the fingers steering: space from the moment it lands until it lifts. one landing with them has
        // twice the room to be their three finger touch
        spaceId_ = id;
        tapped_ = true;
        pressSpace(t);
        maxFingers_ = std::max(maxFingers_, (int)fingers_.size());
        lastDown_ = t;
        return;
    }
    if (mode_ == Joystick) {
        // a second finger on a joystick one finger is driving may be a quick tap (space): it only
        // steers once it stays or moves. the stick stays put either way
        if (fingers_.size() == 2 && !tapLive_ && !spaceId_) {
            tapLive_ = tapped_ = true;
            tapId_ = id;
            tapAt_ = t;
        }
        float mx, my;
        midpoint(mx, my);
        jx_ = sx - mx;
        jy_ = sy - my;
    }
    maxFingers_ = std::max(maxFingers_, (int)fingers_.size());
    uint32_t sinceLast = t - lastDown_;
    lastDown_ = t;
    if (fingers_.size() == 2) {
        twoAt_ = t;
        for (int i = 0; i < 2; i++) two_[2 * i] = fingers_[(size_t)i].x, two_[2 * i + 1] = fingers_[(size_t)i].y;
        twoKeyed_ = false;
    }
    if (fingers_.size() == 1 && (mode_ == Idle || mode_ == Dead)) {
        mode_ = SinglePending;
        start_ = t;
        moved_ = false;
        dragWanted_ = false;
        fullscreenSent_ = false;
        holdClicked_ = extraFinger_ = false;
        // the mouse is under the finger before anything else is known about this touch
        outside_ = outside;
        if (moveOnLand && !outside_) emit(GestureEvent::MouseMove, (int)x, (int)y);
        if (landEvents) emit(GestureEvent::Land, (int)x, (int)y, outside_ ? 1 : 0);
        return;
    }
    // the fourth and later ones on a running joystick are not there at all: no gesture, no tap
    if (mode_ == Joystick && fingers_.size() >= 4) return;
    if (fingers_.size() >= 4) {
        // four down: whatever the touch was turning into is dropped (a held button goes up,
        // joystick keys are let go, no tap fires at the end), a three finger fast forward not
        // started yet included. one already running keeps the touch: nothing else comes of it
        if (!crowd_) {
            crowd_ = true;
            crowdTap_ = mode_ == Multi;
            fourAt_ = t;
            if (mode_ == SingleActive) emit(GestureEvent::MouseUp, (int)fingers_[0].x, (int)fingers_[0].y);
            releaseKeys();
            mode_ = Dead;
        }
        fastPending_ = false;
        return;
    }
    if (fingers_.size() == 2 && (mode_ == SinglePending || mode_ == SingleActive)) {
        // two hands tapping far apart are no joystick, and the map has none
        float apart = std::hypot(fingers_[0].x - x, fingers_[0].y - y);
        if (rightClicks || apart > joystickApart) {
            extraFinger_ = true;
            twist0_ = twistNow();
            // (a press made on landing goes on; with no landing presses the touch stays undecided)
            if (landEvents && mode_ == SinglePending && !outside_) pressSingle();
            return;
        }
    }
    if (extraFinger_ && fingers_.size() == 3) {
        // three landing together are still their gesture, a third one later is one more stray
        if (sinceLast > threeLandMs) return;
        extraFinger_ = false;
        if (landEvents) emit(GestureEvent::LandOver);
        if (mode_ == SingleActive) {
            if (!landEvents) emit(GestureEvent::MouseMove, -1, -1);
            emit(GestureEvent::MouseUp, -1, -1);
            if (landEvents && moveOnLand && !outside_ && beforeX_ >= 0) emit(GestureEvent::MouseMove, beforeX_, beforeY_);
        }
        mode_ = Multi;
        heldJoy_ = false;
        fastArmed_ = fastPending_ = true;
        threeAt_ = t;
        rebase();
        return;
    }
    if (fingers_.size() >= 2) {
        if (mode_ == SinglePending || mode_ == SingleActive) {
            // first: a press made on landing lets go where the finger is, that click stays
            if (landEvents) emit(GestureEvent::LandOver);
            // the joystick, right away. a held button lets go out of the picture: under the finger
            // that would be a click, or a drop on whatever is there
            // with presses made on landing the mouse is only ever put back, never off the picture: a game's
            // clip would hold it at its corner, and the mouse stays where the player had it
            if (mode_ == SingleActive) {
                if (!landEvents) emit(GestureEvent::MouseMove, -1, -1);
                emit(GestureEvent::MouseUp, -1, -1);
                if (landEvents && moveOnLand && !outside_ && beforeX_ >= 0) emit(GestureEvent::MouseMove, beforeX_, beforeY_);
            } else if (moveOnLand && !outside_ && (!landEvents || beforeX_ >= 0)) {
                emit(GestureEvent::MouseMove, beforeX_, beforeY_);
            }
            bool pressed = mode_ == SingleActive;
            heldPress_ = pressed;
            beginJoystick(t);
            // it was no tap, whatever comes
            moved_ = pressed;
        } else if (mode_ == Multi && fingers_.size() >= 3) {
            // a third finger: only the three finger tap is left, or fast forward when the three
            // landed together and stay down a moment (a fourth or fifth finger right after makes
            // it their gesture instead)
            if (sinceLast <= threeLandMs && !fastArmed_) {
                fastArmed_ = fastPending_ = true;
                threeAt_ = t;
            }
        } else if (mode_ == Multi) {
            // a finger put back after one lifted: measure from here
            rebase();
        } else if (mode_ == Joystick && fingers_.size() >= 3) {
            // a third finger right after the others meant a three finger touch: let go of the
            // keys. one much later is a stray touch, the joystick keeps to its first two, and
            // when it lifts again quickly and close to where it landed it was a tap: space
            // (only the first one: quick taps one after the other are all taps)
            if (sinceLast <= threeLandMs && !tapLive_ && !tapped_) {
                // they landed together: a three, four or five finger gesture, the joystick never was
                releaseKeys();
                mode_ = Multi;
                heldJoy_ = false;
                fastArmed_ = fastPending_ = true;
                threeAt_ = t;
                rebase();
            } else if (fingers_.size() == 3 && !tapLive_ && !spaceId_) {
                tapLive_ = tapped_ = true;
                tapId_ = id;
                tapAt_ = t;
            }
        }
    }
}

bool GestureClassifier::farFromSteering(int64_t id, float x, float y, float far) const {
    if (fingers_.size() > 3) return false;
    bool any = false;
    for (auto& f : fingers_) {
        if (f.id == id || !steers(f.id)) continue;
        any = true;
        if (std::hypot(f.x - x, f.y - y) <= far) return false;
    }
    return any;
}

void GestureClassifier::beginJoystick(uint32_t t) {
    mode_ = Joystick;
    start_ = std::min(start_, t);
    // what the first finger did on its own before the others came does not count
    moved_ = false;
    dragWanted_ = false;
    tapped_ = false;
    heldJoy_ = true;
    tapLive_ = false;
    jx_ = jy_ = 0;
    rebase();
}

void GestureClassifier::rebase() {
    for (auto& f : fingers_) {
        f.x0 = f.x;
        f.y0 = f.y;
    }
    spread0_ = spread();
    midpoint(mx0_, my0_);
}

float GestureClassifier::twistNow() const {
    if (fingers_.size() < 2) return 0;
    return std::atan2(fingers_[1].y - fingers_[0].y, fingers_[1].x - fingers_[0].x) * 180 / 3.14159265f;
}

void GestureClassifier::move(int64_t id, float x, float y, uint32_t t) {
    Finger* f = find(id);
    if (!f) return;
    if (extraFinger_ && fingers_.size() >= 2) {
        // only the first finger moves the mouse
        f->x = x;
        f->y = y;
        if (rightClicks && !holdClicked_) {
            float d = std::fabs(std::remainder(twistNow() - twist0_, 360.0f));
            if (d >= rightTwistDeg) {
                holdClicked_ = true;
                emit(GestureEvent::RightClick, (int)fingers_[0].x, (int)fingers_[0].y);
            }
        }
        if (id == fingers_[0].id && mode_ == SingleActive) emit(GestureEvent::MouseMove, (int)x, (int)y);
        return;
    }
    if (rightClicks && std::hypot(x - f->x0, y - f->y0) > rightHoldSlop) holdClicked_ = true;
    // past the slop a tap is over: it steers from where it was, this move already counts
    if (tapLive_ && id == tapId_ && std::hypot(x - f->x0, y - f->y0) > tapSlop) settleTap();
    f->x = x;
    f->y = y;
    if (fast_ && id == clickId_) {
        emit(GestureEvent::MouseMove, (int)x, (int)y);
        return;
    }
    if (std::hypot(f->x - f->x0, f->y - f->y0) > tapSlop) moved_ = true;
    if (std::hypot(f->x - f->x0, f->y - f->y0) > 2 * tapSlop) movedFar_ = true;
    switch (mode_) {
    case SinglePending:
        if (outside_) break;
        // the hand keeps up from the first pixel, what the touch is gets decided all the same
        if (moveOnLand) emit(GestureEvent::MouseMove, (int)x, (int)y);
        if (std::hypot(x - f->x0, y - f->y0) > slop) {
            // a drag: press where the finger landed, then follow it. not before landMs, a
            // second finger landing a little late would find the button already down
            dragWanted_ = true;
            if (t - start_ >= landMs) pressSingle();
        }
        break;
    case SingleActive:
        emit(GestureEvent::MouseMove, (int)x, (int)y);
        break;
    case Joystick:
        // one finger left keeps steering it
        updateJoystick();
        pinchOut();
        break;
    default:
        break;
    }
}

// the two first fingers spreading against each other with the stick still in its dead zone: a
// pinch out, once. it takes no key and leaves the joystick on
void GestureClassifier::pinchOut() {
    if (fullscreenSent_ || !heldJoy_ || tapped_ || fingers_.size() != 2 || heldKeys()) return;
    float s = spread();
    const Finger& a = fingers_[0];
    const Finger& b = fingers_[1];
    float ax = a.x - a.x0, ay = a.y - a.y0, bx = b.x - b.x0, by = b.y - b.y0;
    if (s - spread0_ > pinchMin && s - spread0_ > pinchRatio * spread0_ && ax * bx + ay * by < 0) {
        emit(GestureEvent::EnterFullscreen);
        fullscreenSent_ = true;
    }
}

void GestureClassifier::updateJoystick() {
    float mx, my;
    stick(mx, my);
    float dx = mx - mx0_, dy = my - my0_;
    bool want[4] = {};
    if (std::hypot(dx, dy) > deadZone) {
        const float t = diagonalTan;
        want[0] = dx < 0 && std::fabs(dx) > t * std::fabs(dy);
        want[1] = dx > 0 && std::fabs(dx) > t * std::fabs(dy);
        want[2] = dy < 0 && std::fabs(dy) > t * std::fabs(dx);
        want[3] = dy > 0 && std::fabs(dy) > t * std::fabs(dx);
    }
    static const int codes[4] = {kLeft, kRight, kUp, kDown};
    for (int i = 0; i < 4; i++) {
        if (want[i] == keyHeld_[i]) continue;
        keyHeld_[i] = want[i];
        if (want[i]) twoKeyed_ = true;
        emit(want[i] ? GestureEvent::KeyDown : GestureEvent::KeyUp, 0, 0, codes[i]);
    }
}

void GestureClassifier::releaseKeys() {
    static const int codes[4] = {kLeft, kRight, kUp, kDown};
    for (int i = 0; i < 4; i++)
        if (keyHeld_[i]) {
            keyHeld_[i] = false;
            emit(GestureEvent::KeyUp, 0, 0, codes[i]);
        }
}

void GestureClassifier::drown() {
    if (landEvents) emit(GestureEvent::LandOver);
    if (mode_ == SingleActive && !fingers_.empty()) emit(GestureEvent::MouseUp, (int)fingers_[0].x, (int)fingers_[0].y);
    releaseKeys();
    if (fast_) { fast_ = false; emit(GestureEvent::FastOff); }
    fastPending_ = five_ = false;
    tapLive_ = tapped_ = heldJoy_ = false;
    spaceId_ = 0;
    mode_ = Dead;
}

void GestureClassifier::up(int64_t id, float x, float y, uint32_t t) {
    Finger* f = find(id);
    if (!f) return;
    f->x = x;
    f->y = y;
    if (id == clickId_) releaseClick(x, y);
    if (extraFinger_ && fingers_.size() >= 2) {
        bool first = id == fingers_[0].id;
        if (first && mode_ == SingleActive) emit(GestureEvent::MouseUp, (int)x, (int)y);
        if (first) mode_ = Dead;
        else if (fingers_.size() == 2) extraFinger_ = false;
        fingers_.erase(std::remove_if(fingers_.begin(), fingers_.end(), [id](const Finger& g) { return g.id == id; }),
                       fingers_.end());
        if (fingers_.empty()) { mode_ = Idle; maxFingers_ = 0; extraFinger_ = false; }
        return;
    }
    switch (mode_) {
    case SinglePending:
        // after any click below: a click the scene's key took over ends there, off the picture none comes
        if (outside_) {
            if (landEvents) emit(GestureEvent::LandOver);
            break;
        }
        if (dragWanted_) {
            // a flick quicker than landMs is still a drag
            pressSingle();
            emit(GestureEvent::MouseUp, (int)x, (int)y);
            break;
        }
        // a tap: click where the finger landed
        emit(GestureEvent::MouseMove, (int)f->x0, (int)f->y0);
        emit(GestureEvent::MouseDown, (int)f->x0, (int)f->y0);
        emit(GestureEvent::MouseUp, (int)f->x0, (int)f->y0);
        if (moveOnLand && ((int)x != (int)f->x0 || (int)y != (int)f->y0)) emit(GestureEvent::MouseMove, (int)x, (int)y);
        break;
    case SingleActive:
        emit(GestureEvent::MouseMove, (int)x, (int)y);
        emit(GestureEvent::MouseUp, (int)x, (int)y);
        break;
    case Joystick: {
        // the stick as it is, before this finger's going changes who counts
        float sx, sy, mx, my;
        stick(sx, sy);
        if (id == spaceId_) {
            spaceId_ = 0;
        }
        if (tapLive_ && id == tapId_) {
            tapLive_ = false;
            if (t - tapAt_ <= tapMs && std::hypot(x - f->x0, y - f->y0) <= tapSlop) pressSpace(t);
        } else if (tapLive_ && steers(id)) {
            // one of the others lifted first: the tapping finger steers now, it is no tap
            tapLive_ = false;
        }
        // the joystick runs until the last finger is up; one lifting keeps the stick where it
        // is, the fingers still down move it on from there
        if (fingers_.size() <= 1) {
            releaseKeys();
            mode_ = Dead;
        } else {
            fingers_.erase(std::remove_if(fingers_.begin(), fingers_.end(), [id](const Finger& g) { return g.id == id; }),
                           fingers_.end());
            midpoint(mx, my);
            jx_ = sx - mx;
            jy_ = sy - my;
        }
        break;
    }
    default:
        break;
    }
    fingers_.erase(std::remove_if(fingers_.begin(), fingers_.end(), [id](const Finger& g) { return g.id == id; }),
                   fingers_.end());
    if (fingers_.size() < 3) fastPending_ = false;
    // fast forward ends when one of its three fingers lifts, the mouse finger is let go with it
    if (fast_ && std::find(std::begin(fastIds_), std::end(fastIds_), id) != std::end(fastIds_)) {
        fast_ = false;
        if (clickId_)
            if (Finger* c = find(clickId_)) releaseClick(c->x, c->y);
        emit(GestureEvent::FastOff);
    }
    if (!fingers_.empty()) return;
    // the whole touch is over
    // only three that landed together
    if (mode_ == Multi && fastArmed_ && !movedFar_ && t - start_ <= tapMs && maxFingers_ == 3) emit(GestureEvent::ToggleOverlay);
    // two fingers lifted again quickly, nothing else came of them: their tap
    if (heldJoy_ && !tapped_ && !moved_ && !heldKeys() && maxFingers_ == 2 && t - start_ <= tapMs) pressSpace(t);
    if (five_ && !heldPress_ && t - start_ <= saveTapMs) emit(GestureEvent::SaveBox);
    releaseKeys();
    mode_ = Idle;
    maxFingers_ = 0;
    moved_ = movedFar_ = heldPress_ = false;
    dragWanted_ = false;
    tapLive_ = tapped_ = heldJoy_ = false;
    spaceId_ = 0;
    resetCrowd();
}

void GestureClassifier::pressSingle() {
    auto& f = fingers_[0];
    mode_ = SingleActive;
    dragWanted_ = false;
    if (landEvents && moveOnLand) {
        // the button went down where it landed, with the land (app_main.cpp), and the hand has followed the finger
        // since: a move back there would pull the hand to the landing for a pass of the game (the drag's rubber
        // band). the press stays where the hand is
        emit(GestureEvent::MouseDown, (int)f.x, (int)f.y);
        return;
    }
    emit(GestureEvent::MouseMove, (int)f.x0, (int)f.y0);
    emit(GestureEvent::MouseDown, (int)f.x0, (int)f.y0);
    if (f.x != f.x0 || f.y != f.y0) emit(GestureEvent::MouseMove, (int)f.x, (int)f.y);
}

void GestureClassifier::releaseSpace() {
    if (!spaceHeld_) return;
    spaceHeld_ = false;
    emit(GestureEvent::KeyUp, 0, 0, spaceSent_, KeySource::Action);
}

// let go of it in update, a few frames on
void GestureClassifier::pressSpace(uint32_t t) {
    releaseSpace();
    spaceSent_ = spaceKey;
    emit(GestureEvent::KeyDown, 0, 0, spaceSent_, KeySource::Action);
    spaceHeld_ = true;
    spaceAt_ = t;
}

void GestureClassifier::resetCrowd() {
    diagSent_ = false;
    crowd_ = crowdTap_ = fastPending_ = fastArmed_ = five_ = false;
}

void GestureClassifier::releaseClick(float x, float y) {
    emit(GestureEvent::MouseMove, (int)x, (int)y);
    emit(GestureEvent::MouseUp, (int)x, (int)y);
    clickId_ = 0;
}

void GestureClassifier::cancel(uint32_t t) {
    if (mode_ == SingleActive && !fingers_.empty())
        emit(GestureEvent::MouseUp, (int)fingers_[0].x, (int)fingers_[0].y);
    if (clickId_)
        if (Finger* c = find(clickId_)) releaseClick(c->x, c->y);
    releaseKeys();
    releaseSpace();
    if (fast_) {
        fast_ = false;
        emit(GestureEvent::FastOff);
    }
    fingers_.clear();
    spaceId_ = 0;
    mode_ = Idle;
    maxFingers_ = 0;
    dragWanted_ = false;
    tapLive_ = tapped_ = heldJoy_ = false;
    resetCrowd();
}

// the finger that may have been a tap stayed or moved: it steers from here, the stick stays put
void GestureClassifier::settleTap() {
    float sx, sy, mx, my;
    stick(sx, sy);
    tapLive_ = false;
    midpoint(mx, my);
    jx_ = sx - mx;
    jy_ = sy - my;
}

void GestureClassifier::debugHold(uint32_t t) {
    if (!debugRightClicks || holdClicked_ || fingers_.size() != 2 || t - twoAt_ < debugHoldMs) return;
    if (!(mode_ == Joystick && heldJoy_ && !twoKeyed_) && !extraFinger_) return;
    for (int i = 0; i < 2; i++)
        if (std::hypot(fingers_[(size_t)i].x - two_[2 * i], fingers_[(size_t)i].y - two_[2 * i + 1]) > rightHoldSlop) {
            holdClicked_ = true;
            return;
        }
    holdClicked_ = true;
    emit(GestureEvent::RightClick, (int)fingers_[0].x, (int)fingers_[0].y);
    // nothing else of this touch: no joystick, no tap, a held button let go where it is
    if (mode_ == SingleActive) emit(GestureEvent::MouseUp, (int)fingers_[0].x, (int)fingers_[0].y);
    releaseKeys();
    tapLive_ = heldJoy_ = false;
    mode_ = Dead;
}

void GestureClassifier::update(uint32_t t) {
    debugHold(t);
    // a finger holding it: until the finger is up, and the frames a press needs to be seen
    if (spaceHeld_ && !spaceId_ && t - spaceAt_ >= spaceMs) releaseSpace();
    if (tapLive_ && mode_ == Joystick && t - tapAt_ > tapMs) settleTap();
    // three fingers held: fast forward, the rest of the touch does nothing else (no overlay at
    // the end, no size panel or save box from more fingers)
    if (fastPending_ && fingers_.size() == 3 && t - threeAt_ >= fastDelayMs) {
        fastPending_ = false;
        fast_ = true;
        for (int i = 0; i < 3; i++) fastIds_[i] = fingers_[i].id;
        clickId_ = 0;
        mode_ = Dead;
        emit(GestureEvent::FastOn);
    }
    if (rightClicks && !holdClicked_ && !extraFinger_ && fingers_.size() == 1 && t - start_ >= rightHoldMs &&
        (mode_ == SinglePending || mode_ == SingleActive)) {
        holdClicked_ = true;
        emit(GestureEvent::RightClick, (int)fingers_[0].x, (int)fingers_[0].y);
    }
    // a finger held still becomes a press after a while (long press drags work too), a
    // dragging one once no second finger came in landMs
    if (mode_ == SinglePending && !outside_ && fingers_.size() == 1 &&
        (t - start_ >= holdMs || (dragWanted_ && t - start_ >= landMs)))
        pressSingle();
}

}
