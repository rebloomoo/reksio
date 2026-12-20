// BUTTON, MOUSE and KEYBOARD in a save state (engine/state/registry.h).
//
// BUTTON, version 1: flag it has a CButton (what the maker of a script made button reads: CREATEOBJECT's has one,
// @CREATE's has none), the hot spot (CHotSpotButton: +0x30 enabled, +0x32 focused, +0x18 the rect, +0x1c the graphic,
// +0x40 the alpha flag, +0x38 the priority), then the CButton: +0x1c enabled, +0x2c..+0x38 its rect, +0x6c pressed,
// +0x6d frozen, "a graphic went away under +0x6f", the five graphics +0x7c standard, +0x80 on move, +0x84 on click,
// +0x88 accent, +0x8c dragged (each a name, objects/gfx_state.h), +0x90 / +0x94 the last click, +0x98 / +0x9c the
// two sounds as SOUND names, +0xa5 draggable, +0xa6, the hot spot's +0x48 (the move sound is on); last a text of
// what no script call writes (the element's strings, the ctor's constants), told apart from the start's.
// the button's place among the hot spots and a drag it is the target of are the input's (INPT).
//
// MOUSE, version 1: +0x4c enabled, +0x4d signals, +0x54 / +0x58 the point, +0x5c / +0x60 the last click, +0x64 shown,
// riu's +0x44 last cursor, +0x6c..+0x78 the active rect, +0x7c the last button.
// KEYBOARD, version 1: +0x5d enabled, +0x4c the latest key, +0x5c the latest character.
// both sit in the window's listener lists, whose order is the input's (INPT)
#include "objects/button.h"
#include "objects/gfx_state.h"
#include "objects/object_state.h"

namespace bloomoo::engine::state {

using objects::Button;
using objects::Keyboard;
using objects::Mouse;

template <>
struct StateIo<Button> {
    // what the element and the ctors give and only an export or serialize would change
    static std::string made(const Button& o) {
        std::string t;
        for (const std::string* s : {&o.props.accent, &o.props.gfxStandard, &o.props.gfxOnMove, &o.props.gfxOnClick, &o.props.sndStandard,
                                     &o.props.sndOnMove, &o.props.sndOnClick, &o.props.drag, &o.props.rect, &o.hotKey, &o.hotKeyTyped})
            t += *s + "|";
        for (bool b : {o.props.enable, o.props.draggable, o.hasCButton, o.deleteGfx, o.deleteSnd, o.soundLocked, o.hideStdOnMove,
                       o.playOnlyWhenSilence, o.stdPlays, o.movePlays, o.clickPlays, o.hotKeyEnds, o.x40, o.cursorEnabled, o.unitBound,
                       o.parent != nullptr, o.mcButton != nullptr, o.setArg != nullptr, o.unitRetCode != nullptr, o.prioStd != nullptr,
                       o.bareProps_})
            t += b ? '1' : '0';
        for (int v : {o.props.priority, o.controlFlags, o.hotKeyRetCode, o.x3c, o.x74, o.id}) t += " " + std::to_string(v);
        return t;
    }

    static void save(SaveCtx& c, Writer& w, const Button& o) {
        const std::string path = c.pathOf(&o);
        w.flag(o.hasCButton);
        w.flag(o.enabled), w.flag(o.focused);
        putRect(w, o.rect);
        putGfx(c, w, o.gfx, "the hot spot of " + path);
        w.flag(o.ignoreAlpha);
        w.i32(o.prio);
        w.flag(o.btnEnabled);
        putRect(w, o.btnRect);
        w.flag(o.pressed), w.flag(o.frozen), w.flag(o.gfxFreed);
        putGfx(c, w, o.gfxStd, "GFXSTANDARD of " + path);
        putGfx(c, w, o.gfxOnMove, "GFXONMOVE of " + path);
        putGfx(c, w, o.gfxOnClick, "GFXONCLICK of " + path);
        putGfx(c, w, o.gfxAccent, "the accent of " + path);
        putGfx(c, w, o.gfxDrag, "the dragged graphic of " + path);
        w.i32(o.lastClickX), w.i32(o.lastClickY);
        w.str(o.sndOnMove), w.str(o.sndOnClick);
        w.flag(o.draggable), w.flag(o.synHit), w.flag(o.moveSoundOn);
        w.str(made(o));
    }

    static void load(LoadCtx& c, Reader& r, Button& o) {
        // the fields themselves: no Enable, no Force, no Set (they show and hide graphics, play sounds and end the
        // active cursor; what they left is in the graphics' own blocks and in INPT)
        r.flag();
        o.enabled = r.flag(), o.focused = r.flag();
        o.rect = getRect(r);
        o.gfx = getGfx(c, r);
        o.ignoreAlpha = r.flag();
        o.prio = r.i32();
        o.btnEnabled = r.flag();
        o.btnRect = getRect(r);
        o.pressed = r.flag(), o.frozen = r.flag(), o.gfxFreed = r.flag();
        o.gfxStd = getGfx(c, r);
        o.gfxOnMove = getGfx(c, r);
        o.gfxOnClick = getGfx(c, r);
        o.gfxAccent = getGfx(c, r);
        o.gfxDrag = getGfx(c, r);
        o.lastClickX = r.i32(), o.lastClickY = r.i32();
        o.sndOnMove = r.str(), o.sndOnClick = r.str();
        o.draggable = r.flag(), o.synHit = r.flag(), o.moveSoundOn = r.flag();
        std::string was = r.str();
        if (r.bad) return;
        c.sameAsStart("the button " + c.pathOf(&o) + " as no script call makes it (a bare or serialized CMC_Button, the CButton exports)", was, made(o));
    }
};

template <>
struct StateIo<Mouse> {
    static void save(SaveCtx&, Writer& w, const Mouse& o) {
        w.flag(o.enabled), w.flag(o.signals);
        w.i32(o.x), w.i32(o.y), w.i32(o.lastClickX), w.i32(o.lastClickY);
        w.flag(o.shown);
        w.i32(o.cursorState);
        putRect(w, o.activeRect);
        w.i32(o.lastButton);
    }
    static void load(LoadCtx&, Reader& r, Mouse& o) {
        o.enabled = r.flag(), o.signals = r.flag();
        o.x = r.i32(), o.y = r.i32(), o.lastClickX = r.i32(), o.lastClickY = r.i32();
        o.shown = r.flag();
        o.cursorState = r.i32();
        o.activeRect = getRect(r);
        o.lastButton = r.i32();
    }
};

template <>
struct StateIo<Keyboard> {
    static void save(SaveCtx&, Writer& w, const Keyboard& o) {
        w.flag(o.enabled);
        w.str(o.latestKey);
        w.i32(o.latestChar);
    }
    static void load(LoadCtx&, Reader& r, Keyboard& o) {
        o.enabled = r.flag();
        o.latestKey = r.str();
        o.latestChar = r.i32();
    }
};

void registerButtonState(Registry& reg) {
    reg.type<Button>("BUTTON", 1, kObjs);
    reg.type<Mouse>("MOUSE", 1, kObjs);
    reg.type<Keyboard>("KEYBOARD", 1, kObjs);
}

}
