// CSwitchButton and CHotSpotSwitchButton of ric (switchbutton_ric_riu_risp.h): RiC-Patched/PIKLIB8.dll, read with rea ghidra
#include "objects/switchbutton_ric_riu_risp.h"

#include "engine/game.h"
#include "engine/sound.h"
#include "objects/object.h"

#include <vector>

namespace bloomoo::objects {

namespace {
// CSound4 vt 0xc4 (Play) / vt 0xc8 (Stop) / vt 0xd0 (IsPlaying), the calls the shared CButton makes too
void soundPlay(engine::SoundPlayer* s) {
    if (s) s->playFromKept();
}
void soundStop(engine::SoundPlayer* s) {
    if (s) s->stop(true);
}
// Visible (vt 0x78) on a pointer the dll does not test: null faults
void visibleUnchecked(gfx::Drawable* g, bool on, const char* where) {
    if (!g) {
        if (strictMode()) strictCrash(where);
        return;
    }
    g->setVisible(on);
}
}

SwitchButtonRicRiuRisp::SwitchButtonRicRiuRisp(engine::Input* in, gfx::Canvas* c, int id_, int flags_)
    : input(in), canvas(c), flags(flags_) {
    // FUN_100d7ff0: CHotSpot(window, null, 3, ..) 0x1002eb80 (no parent: CHotSpot::add), +0x3c the button, +0x40 0,
    // then CHotSpot::SetActiveRect of the (empty) rect
    // CHotSpot: +0x30 (enabled) and +0x31 (cursor) 1
    hs->enabled = true;
    hs->cursorEnabled = true;
    hs->rect = rect();
    hs->gfx = nullptr;
    if (input) input->addHotSpot(hs.get());
    hs->id = id_;
    id = id_;
}

SwitchButtonRicRiuRisp::SwitchButtonRicRiuRisp(engine::Input* in, gfx::Canvas* c, const gfx::Rect& r, int id_, int flags_)
    : input(in), canvas(c), flags(flags_) {
    rect() = r;
    // CHotSpot: +0x30 (enabled) and +0x31 (cursor) 1
    hs->enabled = true;
    hs->cursorEnabled = true;
    hs->rect = rect();
    hs->gfx = nullptr;
    if (input) input->addHotSpot(hs.get());
    hs->id = id_;
    id = id_;
}

SwitchButtonRicRiuRisp::~SwitchButtonRicRiuRisp() {
    // a hotspot a riu copy shares and the other dtor already deleted: the deleting dtor is called through the
    // vtable of freed memory (riu 0x10097180 / ric 0x100d7a50, the call through +0x78's vtable)
    if (hst->deleted) {
        if (strictMode()) strictCrash("~CSwitchButton riu 0x10097180 / ric 0x100d7a50 (the hotspot a copy shares, deleted twice)");
        return;
    }
    // the hotspot's dtor takes it out of the list
    if (input) input->removeHotSpot(hs.get());
    hst->deleted = true;
}

namespace {
// the hotspots riu's operator= leaves behind: never deleted, still in the window's list
std::vector<std::shared_ptr<engine::HotSpot>>& leakedHotSpots() {
    static std::vector<std::shared_ptr<engine::HotSpot>> v;
    return v;
}
}

SwitchButtonRicRiuRisp::SwitchButtonRicRiuRisp(const SwitchButtonRicRiuRisp& o) : engine::DragTarget() {
    // a copy ctor's this has no hotspot of its own
    hs.reset();
    *this = o;
}

SwitchButtonRicRiuRisp& SwitchButtonRicRiuRisp::operator=(const SwitchButtonRicRiuRisp& o) {
    if (this == &o) return *this;
    if (hs && hs != o.hs && !hst->deleted) leakedHotSpots().push_back(hs);
    input = o.input;
    canvas = o.canvas;
    hs = o.hs;
    hst = o.hst;
    enabled = o.enabled;
    id = o.id;
    // ric shares the +0x2c pointer (its own rect left behind); riu's CXRect::operator= copies the inline rect
    if (engine::game().switchButtonSharesRect) rectRef = o.rectRef;
    else rectRef = std::make_shared<gfx::Rect>(*o.rectRef);
    flags = o.flags;
    event = o.event;
    priority = o.priority;
    state = o.state;
    frozen = o.frozen;
    deleteGfx = o.deleteGfx;
    deleteSnd = o.deleteSnd;
    draggable = o.draggable;
    flag41 = o.flag41;
    locked = o.locked;
    current = o.current;
    onMove = o.onMove;
    clickA = o.clickA;
    clickB = o.clickB;
    onMoveA = o.onMoveA;
    onMoveB = o.onMoveB;
    accentGfx = o.accentGfx;
    sndMove = o.sndMove;
    sndA = o.sndA;
    sndB = o.sndB;
    return *this;
}

int SwitchButtonRicRiuRisp::onClick(int x, int y, bool st) {
    state = st;
    if (!draggable || !hs->unit) return 0;
    gfx::Drawable* g = accentGfx ? accentGfx : current;
    if (!g) return 0;
    enable(false);
    g->setVisible(true);
    if (!canvas) return 0;
    return hs->unit->startDragging(*canvas, g, x, y, this) ? 1 : 0;
}

void SwitchButtonRicRiuRisp::setID(int v) {
    hs->id = v;
    id = v;
}

void SwitchButtonRicRiuRisp::setUnit(engine::Unit* u) {
    hs->unit = u;
    hs->unitBound = u != nullptr;
}

void SwitchButtonRicRiuRisp::setActiveRect(const gfx::Rect& r) {
    rect() = r;
    // CHotSpot::SetActiveRect: the rect, the graphics object dropped
    hs->rect = r;
    hs->gfx = nullptr;
}

void SwitchButtonRicRiuRisp::setOnMove(gfx::Drawable* g, engine::SoundPlayer* s) {
    if (g) {
        onMove = g;
        if (canvas) canvas->put(g, priority);
    }
    sndMove = s;
}

void SwitchButtonRicRiuRisp::setOnClickA(gfx::Drawable* g, engine::SoundPlayer* s) {
    if (g) {
        clickA = g;
        if (canvas) canvas->put(g, priority + 1);
        g->setVisible(true);
        current = clickA;
    }
    sndA = s;
}

void SwitchButtonRicRiuRisp::setOnClickB(gfx::Drawable* g, engine::SoundPlayer* s) {
    if (g) {
        clickB = g;
        if (canvas) canvas->put(g, priority + 1);
        g->setVisible(false);
    }
    sndB = s;
}

// Force 0x100d7d40: frozen (+0x3d) gives the argument back; a change hides a visible onMove graphic (its +0x138) and
// stops the move sound while it plays (vt 0xd0), then the state. pressed: the current one hidden, click B the
// current one and shown, sound A stopped and sound B played. released: the current one hidden, click A current and
// shown, sound A played, sound B stopped (then false). no null test of the current one is needed: each is tested
bool SwitchButtonRicRiuRisp::force(bool p) {
    if (frozen) return p;
    if (state == p) return p;
    if (onMove && onMove->isVisible()) onMove->setVisible(false);
    if (sndMove && sndMove->isPlaying()) soundStop(sndMove);
    state = p;
    if (p) {
        if (current) current->setVisible(false);
        current = clickB;
        if (current) current->setVisible(true);
        soundStop(sndA);
        soundPlay(sndB);
        return p;
    }
    if (current) current->setVisible(false);
    current = clickA;
    if (current) current->setVisible(true);
    soundPlay(sndA);
    if (sndB) {
        soundStop(sndB);
        return false;
    }
    return p;
}

void SwitchButtonRicRiuRisp::freeze(bool on) {
    frozen = on;
    if (onMove) onMove->setVisible(on);
}

// DisableButVisible 0x100d7e60: only when enabled, CHotSpot::Enable(false) and +0x1c cleared; nothing is hidden
void SwitchButtonRicRiuRisp::disableButVisible() {
    if (!enabled) return;
    hotspotEnable(false);
    enabled = false;
}

// Enable 0x100d7e80: only on a change; off clears +0x3d, hides onMove and shows the current one; then CHotSpot::Enable
void SwitchButtonRicRiuRisp::enable(bool on) {
    if (enabled == on) return;
    enabled = on;
    if (!on) {
        frozen = false;
        if (onMove) onMove->setVisible(false);
        if (current) current->setVisible(true);
    }
    hotspotEnable(enabled);
}

// CHotSpot::Enable 0x1002eeb0: an enabled hotspot going off, not focused, with the active cursor ends that cursor
void SwitchButtonRicRiuRisp::hotspotEnable(bool on) {
    if (hs->enabled && !on && !hs->focused && hs->cursorEnabled && input) input->endActiveCursor();
    hs->enabled = on;
}

// CHotSpot::Set(gfx, +0x34, +0x30): the hotspot follows the graphic, its rect emptied
void SwitchButtonRicRiuRisp::accent(int which) {
    gfx::Drawable* g = nullptr;
    if (which == 1) g = onMove;
    else if (which == 3) g = clickA;
    else if (which == 4) g = clickB;
    else return;
    hs->gfx = g;
    hs->rect = {};
}

void SwitchButtonRicRiuRisp::accent(gfx::Drawable* g) {
    accentGfx = g;
    hs->gfx = g;
    hs->rect = {};
}

// Tag 0x100d7f50: not locked (+0x42) and the tagged state not already as asked: the current one (no null test) and
// onMove hidden; on: click B current, onMove +0x58, state 1, B shown (no null test); off: onMove +0x54, click A
// current, state 0, A shown
void SwitchButtonRicRiuRisp::tag(bool on) {
    if (locked) return;
    if ((current == clickB) == on) return;
    visibleUnchecked(current, false, "CSwitchButton::Tag 0x100d7f50 (+0x44 null)");
    if (onMove) onMove->setVisible(false);
    if (on) {
        current = clickB;
        onMove = onMoveB;
        state = true;
        visibleUnchecked(clickB, true, "CSwitchButton::Tag 0x100d7f50 (+0x50 null)");
        return;
    }
    onMove = onMoveA;
    current = clickA;
    state = false;
    visibleUnchecked(clickA, true, "CSwitchButton::Tag 0x100d7f50 (+0x4c null)");
}

// 0x100d75c0: enabled only; a unit not yet updated (vt 0x34) skips to the button's OnFocusOn; onMove set: the current
// one hidden and onMove shown; the move sound once (+0x40); then OnFocusOn (vt 0x68), its result
int SwitchButtonRicRiuRisp::hotspotFocusOn(int x, int y) {
    if (!enabled) return 0;
    if (!hs->unit || hs->unit->updated) {
        if (onMove) {
            if (current) current->setVisible(false);
            onMove->setVisible(true);
        }
        if (sndMove && !hst->moveSoundOn) soundPlay(sndMove);
        hst->moveSoundOn = true;
    }
    return onFocusOnButton();
}

// 0x100d7650: enabled: onMove set and not frozen hides it and shows the current one; +0x40 cleared; then OnFocusOff
void SwitchButtonRicRiuRisp::hotspotFocusOff(int x, int y) {
    if (enabled) {
        if (onMove && !frozen) {
            onMove->setVisible(false);
            if (current) current->setVisible(true);
        }
        hst->moveSoundOn = false;
    }
    onFocusOffButton();
}

// 0x100d76e0: not locked, enabled, not frozen: the current one hidden (no null test), onMove hidden; the current one
// click A: state 0, onMove +0x58, click B current, sound B; else state 1, onMove +0x54, click A current, sound A; the
// new current one shown (no null test). then OnClick (vt 0x70) with whether the current one is click B
int SwitchButtonRicRiuRisp::hotspotLButtonDown(int x, int y) {
    if (!locked && enabled && !frozen) {
        visibleUnchecked(current, false, "CHotSpotSwitchButton 0x100d76e0 (+0x44 null)");
        if (onMove) onMove->setVisible(false);
        if (current == clickA) {
            state = false;
            onMove = onMoveB;
            current = clickB;
            soundPlay(sndB);
        } else {
            state = true;
            onMove = onMoveA;
            current = clickA;
            soundPlay(sndA);
        }
        visibleUnchecked(current, true, "CHotSpotSwitchButton 0x100d76e0 (the new +0x44 null)");
    }
    return onClick(x, y, current == clickB);
}

// 0x100d76b0: the button's CControl +0x1c (enabled) 1: its onAction (vt 0x58, 0x100d7fd0) with the point; 0
int SwitchButtonRicRiuRisp::hotspotLButtonUp(int x, int y) {
    if (enabled) onAction(x, y);
    return 0;
}

}
