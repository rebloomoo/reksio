#pragma once
// the touch screen's tap toggle (riu's workshop blueprint): a button animo that opens on the hover
// (ONFOCUSON) and folds on the click (ONCLICK) cannot be opened by a tap, which is a move and then a click. in a
// scene that names such an animo (GameProfile::touchToggleAnimo) a press that would go to it is held back when the
// animo was folded before the touch's move: it is shown instead, and the next tap's press folds it. moving off it
// still folds it, as a mouse leaving it does. a mouse is never asked
namespace bloomoo::platform {

class TouchToggle {
public:
    // a finger's move with no press of it down: whether the animo was open before it (the first such move of a touch
    // counts, the press ends the touch's part)
    void move(bool open) {
        if (down_ || snapped_) return;
        snapped_ = true;
        wasOpen_ = open;
    }
    // the press, onIt: it would go to the animo. true: held back, the caller shows the animo
    bool press(bool onIt) {
        const bool before = snapped_ ? wasOpen_ : true;
        snapped_ = false;
        down_ = true;
        held_ = onIt && !before;
        return held_;
    }
    // the press let go: true when it was held back
    bool release() {
        const bool h = held_;
        held_ = down_ = false;
        return h;
    }
    // the touch given up (more fingers): nothing of it counts
    void reset() { held_ = down_ = snapped_ = false; }
    bool held() const { return held_; }

private:
    bool snapped_ = false, wasOpen_ = false, down_ = false, held_ = false;
};

}
