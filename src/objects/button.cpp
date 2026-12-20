#include "objects/button.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/animo.h"
#include "objects/archive.h"
#include "objects/behaviour.h"
#include "objects/canvasobserver.h"
#include "objects/container.h"
#include "objects/database.h"
#include "objects/variable.h"
#include "objects/freedgfx.h"
#include "objects/gfxref.h"
#include "objects/sound.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <algorithm>

namespace bloomoo::objects {

// CXString::toRect N 0x100fde80 / W 0x100fe700 (the same listing), what createButton 0x100470b0
// reads RECT with when it names no graphics object: a CStringTokenizer on ".|, " (no empty
// token) and four nextToken, each through atoi; an exhausted tokenizer gives "" (0)
static gfx::Rect toRect(const std::string& s) {
    auto parts = script::tokenize(s, ".|, ");
    auto at = [&](size_t i) { return i < parts.size() ? script::toNumber(parts[i]) : 0; };
    return {at(0), at(1), at(2), at(3)};
}

// CMC_Runner::getParameter 0x1007e540 reads past the argument vector when one is missing; the
// original crashes or runs on garbage. here a missing one reads as 0 / "" / FALSE
static bool hasArg(const script::Args& a, size_t i) {
    if (i < a.size()) return true;
    if (strictMode()) strictCrash("CMC_Runner::getParameter 0x1007e540");
    return false;
}
static int argInt(const script::Args& a, size_t i) { return hasArg(a, i) ? a[i].toInt() : 0; }
static bool argBool(const script::Args& a, size_t i) { return hasArg(a, i) && a[i].toBool(); }
static std::string argStr(const script::Args& a, size_t i) { return hasArg(a, i) ? a[i].toStr() : ""; }

static std::string dollarToCaret(std::string s) {
    for (char& c : s)
        if (c == '$') c = '^';
    return s;
}

// ---- CMC_Object signal flags ------------------------------------------------

// the flags are CMC_Object's +0x34 (Object::signalFlag): addBehaviour 0x1000183e sets
// +0x34[getSignalIndex] (getSignalIndex 0x10001546 cuts at '^'); removeBehaviour 0x10003e77,
// removeBehaviourForce 0x10006082 and onSceneDone 0x10002527 leave it, removeAllBehaviours
// 0x10002cd9 clears it and zeroes +0x28 (Object::noSignalList_), so later adds set no flag
// until initializeBehaviours 0x100019ce fetches the names again (vtable 0x60).
// CMC_Mouse::onClick 0x1000360c tests the object's +0x34[4] (ONCLICK): a scene's MOUSE:ONCLICK
// handler keeps the signal coming after the scene is gone, with nothing left to run
// (CUTSCENKI -> MENUSLOTY). these objects used to look at the handler table instead

bool InputObject::flagCall(script::Ctx& ctx, const std::string& m, script::Args& a) {
    if (m == "ADDBEHAVIOUR") {
        // +0x26 clear (MOUSE, KEYBOARD): no removeBehaviourForce first, handlers pile up
        if (replaceHandlers) return false;
        if (a.size() < 2) return true;
        std::string sig = dollarToCaret(a[0].toStr());
        Object* o = ctx.cont ? ctx.cont->getObject(a[1].toStr()) : nullptr;
        std::vector<std::string> params;
        for (size_t i = 2; i < a.size(); i++) params.push_back(a[i].toStr());
        if (auto* b = dynamic_cast<Behaviour*>(o)) addHandler(sig, b, std::move(params), ctx.cont);
        return true;
    }
    if (m == "OVERIDESIGNALS") {
        // CMC_Object::overideSignals 0x100068e3
        replaceHandlers = argBool(a, 0);
        return true;
    }
    return false;
}

bool InputObject::sigOn(const std::string& signal) const {
    return engine::game().btnSignalsNoFlag || signalFlag(signal);
}

// ---- BUTTON -----------------------------------------------------------------

// CMC_Button::CMC_Button 0x10005281 + createButton 0x10001276
Button::Button(Container* c, const script::CnvElement* e) : InputObject(c, e ? e->name : "", TButton, true) {
    auto* en = eng();
    if (en) en->input().addHotSpot(this);
    // the hotspot's unit is the scene's default unit
    unitBound = true;
    if (en) unit = &en->input().unit();
    // createButton's CButton(window, rect, -1, ...); CREATEOBJECT's (no element) passes 0
    if (e) id = -1;
    if (!e) return;
    props.accent = e->get("ACCENT");
    props.gfxStandard = e->get("GFXSTANDARD");
    props.gfxOnMove = e->get("GFXONMOVE");
    props.gfxOnClick = e->get("GFXONCLICK");
    props.sndStandard = e->get("SNDSTANDARD");
    props.sndOnMove = e->get("SNDONMOVE");
    props.sndOnClick = e->get("SNDONCLICK");
    props.drag = e->get("DRAG");
    props.rect = e->get("RECT");
    props.enable = e->getBool("ENABLE");
    props.draggable = e->getBool("DRAGGABLE");
    props.priority = e->getInt("PRIORITY");
    // riu 0x10041570 makes its CButton in the ctor, in its own order (button_riu.cpp)
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
    if (engine::game().buttonCtorRiu) createButtonRiu(e);
    else
#endif
    createButton();
    // risp's hotspot getPriority 0x10013120 reads the standard graphic (+0xa8)
    if (engine::game().buttonPrioFromStd) prioStd = &gfxStd;
    // N 0x1004793a: CButton::SYN when the CButton is there; riwc 0x10057000 has no such call
    if (hasCButton && !engine::game().buttonNoCtorSyn) syn();
    initHandlers(c, e);
}

Button::Button(Container* c, Bare) : InputObject(c, "", TButton, true) {
    hasCButton = false;
    deleteGfx = false;
    bareProps_ = true;
}

void Button::createButton() {
    Container* c = container_;
    auto* en = eng();
    // a bare CMC_Button gets its CButton (with its hotspot) here: new CButton 0x10003bf7, +0x4c
    if (!hasCButton) {
        hasCButton = true;
        if (en) en->input().addHotSpot(this);
        unitBound = true;
        if (en) unit = &en->input().unit();
        id = -1;
    }
    const std::string& rectStr = props.rect;
    prio = props.priority;
    if (!rectStr.empty()) {
        if (gfx::Drawable* g = graphicsObject(c, rectStr)) {
            // a graphics object names the area once, at creation, and lends its priority
            rect = g->boundingBox();
            if (en) prio = en->canvas().priority(g);
            // written back into +0xe4
            props.priority = prio;
        } else {
            rect = toRect(rectStr);
        }
    }
    btnRect = rect;
    draggable = props.draggable;
    if (draggable) gfxDrag = graphicsObject(c, props.drag);
    const std::string& std = props.gfxStandard;
    if (!std.empty()) setStd(graphicsObject(c, std), true, false);
    // SNDONMOVE goes to both the move and the click sound (createButton reads +0xa4 / +0xac,
    // the SNDONMOVE string, for the click one too); SNDONCLICK is never used
    std::string snd = props.sndOnMove;
    if (!snd.empty() && (!c || !dynamic_cast<Sound*>(c->getObject(snd)))) snd.clear();
    if (!snd.empty() || !props.gfxOnMove.empty()) setOnMove(graphicsObject(c, props.gfxOnMove), snd);
    setOnClick(graphicsObject(c, props.gfxOnClick), snd);
    // N 0x1004736b: +0x6f = +0x70 = 0, the button owns none of what it was given
    deleteGfx = false;
    deleteSnd = false;
    enable(props.enable);
    if (!props.accent.empty()) accent(graphicsObject(c, props.accent), false);
}

void Button::archive(XArchive& ar) {
    serializeBase(ar);
    std::string* s[] = {&props.accent,    &props.gfxStandard, &props.gfxOnMove, &props.gfxOnClick, &props.sndStandard,
                        &props.sndOnMove, &props.sndOnClick,  &props.drag,      &props.rect};
    if (ar.storing) {
        // a bare CMC_Button (0x10046540) never wrote +0xe0..+0xe4: operator new's bytes go out
        if (bareProps_ && strictMode())
            strictCrash("CMC_Button::serialize 0x10047aa0 (+0xe0..+0xe4 of a bare button: unwritten)");
        for (std::string* p : s) ar.putString(*p);
        ar.putBool(props.enable);
        ar.putBool(props.draggable);
        ar.putInt(props.priority);
        return;
    }
    for (std::string* p : s) ar.getString(*p);
    uint8_t en = props.enable, dr = props.draggable;
    int32_t pr = props.priority;
    ar.getBool(en);
    ar.getBool(dr);
    ar.getInt(pr);
    props.enable = en;
    props.draggable = dr;
    props.priority = pr;
    bareProps_ = false;
    createButton();
}

// ~CButton N 0x100a3130 / W 0x100a38f0 (the same listing), run by ~CMC_Button 0x100469c0
// through vt 0: +0x6f set (a CREATEOBJECT button): with a canvas (+0x78) each of +0x7c, +0x80,
// +0x84 is hidden (vt 0x7c Visible(0)) and taken off the canvas, then each is deleted (vt 0 (1))
// and cleared; +0x70 set: +0x98 and +0x9c deleted. the graphics and sounds belong to their
// IMAGE / ANIMO / SOUND objects, so the dll frees an object its owner still holds. the delete
// itself goes through: ~CImage / ~CGraphicsObject run on a live object and the memory goes back
// to the heap. what faults is the next read through it (freedgfx.h), so here the hide and the
// unlink run and each graphic is marked deleted. a graphic that is already deleted (by another
// button, or by an earlier slot of this one holding the same graphic) is called through here:
// Visible (vt 0x7c) when there is a canvas, else the delete (vt 0)
static void deleteNotOwned(const void* p, const char* what) {
    if (p && strictMode()) strictCrash(what);
}

Button::~Button() {
    if (deleteGfx) {
        if (gfxFreed && strictMode()) strictCrash("~CButton 0x100a3130 (a graphic already freed)");
        gfx::Drawable* slot[3] = {gfxStd, gfxOnMove, gfxOnClick};
        static const char* const hideOf[3] = {"~CButton 0x100a3130 (Visible of +0x7c, already deleted)",
                                              "~CButton 0x100a3130 (Visible of +0x80, already deleted)",
                                              "~CButton 0x100a3130 (Visible of +0x84, already deleted)"};
        static const char* const deleteOf[3] = {"~CButton 0x100a3130 (delete of +0x7c, already deleted)",
                                                "~CButton 0x100a3130 (delete of +0x80, already deleted)",
                                                "~CButton 0x100a3130 (delete of +0x84, already deleted)"};
        if (auto* en = eng()) {
            for (int i = 0; i < 3; i++) {
                gfx::Drawable* g = slot[i];
                if (!g) continue;
                touchFreedGfx(g, hideOf[i]);
                g->setVisible(false);
                en->canvas().remove(g);
            }
        }
        // the same graphic in two slots: the second delete is on the memory the first freed
        for (int i = 0; i < 3; i++) {
            if (!slot[i]) continue;
            touchFreedGfx(slot[i], deleteOf[i]);
            slot[i]->deletedByDll = true;
            auto* en = eng();
            if (!en || !strictMode()) continue;
            // ~CAnimo 0x10006636 (CAnimo6 0x10006a5a) takes it out of the CAnimationManager
            // (remove 0x1000259f): no more ticks. strict only, default keeps it playing
            if (auto* an = dynamic_cast<Animo*>(slot[i])) en->anims().remove(an);
            // the window's CRefreshScreen itself (a CANVASOBSERVER's graphic): every later use
            // of the screen reads freed memory
            if (slot[i] == &en->screenObject()) en->canvas().screenDeleted = true;
        }
        gfxStd = gfxOnMove = gfxOnClick = nullptr;
    }
    if (deleteSnd) {
        // SetDeleteFlags N 0x1001a070 is the only writer of +0x70 and nothing calls it: unreachable
        deleteNotOwned(sndOnMove.empty() ? nullptr : &sndOnMove, "~CButton 0x100a3130 (delete of +0x98)");
        deleteNotOwned(sndOnClick.empty() ? nullptr : &sndOnClick, "~CButton 0x100a3130 (delete of +0x9c)");
    }
    if (auto* en = eng(); en && hasCButton) {
        en->input().removeHotSpot(this);
        auto& u = en->input().unit();
        if (u.target == this) u.cancel();
    }
}

// ric's CButton bytes +0x7c / +0x84 / +0x8c (button.h, stdPlays ...): the graphic's CPlayable (+0x13c, vt 0x44 play /
// vt 0x48 stop(1)), a CAnimo's. a graphic of another class has no CPlayable there and the call goes through whatever
// +0x13c holds. the bytes are never set (false in every game), so none of these runs
void Button::playablePlay(gfx::Drawable* g, const char* where) {
    if (!g) return;
    if (auto* an = dynamic_cast<Animo*>(g)) {
        an->playCurrent();
        return;
    }
    if (strictMode()) strictCrash(where);
}

void Button::playableStop(gfx::Drawable* g, const char* where) {
    if (!g) return;
    if (auto* an = dynamic_cast<Animo*>(g)) {
        an->stop(true);
        return;
    }
    if (strictMode()) strictCrash(where);
}

engine::Engine* Button::eng() const { return container_ ? container_->engine() : nullptr; }

std::vector<std::string> Button::signalNames() const {
    // getBehavioursList 0x10005515
    return {"ONINIT", "ONDONE", "ONSIGNAL", "ONFOCUSON", "ONFOCUSOFF", "ONPAUSED", "ONCLICKED", "ONRELEASED",
            "ONACTION", "ONSTARTDRAGGING", "ONDRAGGING", "ONENDDRAGGING"};
}

void Button::forget(const gfx::Drawable* d) {
    HotSpot::forget(d);
    if (deleteGfx && d && (gfxStd == d || gfxOnMove == d || gfxOnClick == d)) gfxFreed = true;
    if (gfxStd == d) gfxStd = nullptr;
    if (gfxOnMove == d) gfxOnMove = nullptr;
    if (gfxOnClick == d) gfxOnClick = nullptr;
    if (gfxAccent == d) gfxAccent = nullptr;
    if (gfxDrag == d) gfxDrag = nullptr;
}

// CSound4::Play 0x10005bf5 on the button's sound
void Button::playSound(const std::string& name) {
    if (name.empty() || !container_) return;
    if (auto* s = dynamic_cast<Sound*>(container_->getObject(name)); s && s->player()) s->player()->playFromKept();
}

// CButton::Enable 0x100a3d50: the standard graphic follows the state
void Button::enable(bool on) {
    auto* en = eng();
    btnEnabled = on;
    touchFreedGfx(gfxStd, "CButton::Enable 0x100a3d50 (Visible of a graphic ~CButton 0x100a3130 deleted)");
    // ric 0x10015510: +0x7c set, the standard's CPlayable plays, or stops and then its vt 0xa4 (never set, below)
    if (gfxStd && stdPlays) {
        if (on) playablePlay(gfxStd, "CButton::Enable 0x10015510 (+0x80's CPlayable)");
        else playableStop(gfxStd, "CButton::Enable 0x10015510 (+0x80's CPlayable, then its vt 0xa4)");
    } else if (gfxStd) {
        gfxStd->setVisible(on);
    }
    if (!on) {
        // ric 0x10015510 has no EndActiveCursor of its own
        if (en && !engine::game().buttonNoEndCursor) en->input().endActiveCursor();
        // +0x6d is the freeze flag; the pressed flag +0x6c stays as it is
        frozen = false;
        touchFreedGfx(gfxOnMove, "CButton::Enable 0x100a3d50 (Visible of a graphic ~CButton 0x100a3130 deleted)");
        // ric: +0x84 set, the onMove one is stopped and not hidden; +0x8c set, the click one stopped, then hidden
        if (gfxOnMove && movePlays) playableStop(gfxOnMove, "CButton::Enable 0x10015510 (+0x88's CPlayable)");
        else if (gfxOnMove) gfxOnMove->setVisible(false);
        touchFreedGfx(gfxOnClick, "CButton::Enable 0x100a3d50 (Visible of a graphic ~CButton 0x100a3130 deleted)");
        if (gfxOnClick && clickPlays) playableStop(gfxOnClick, "CButton::Enable 0x10015510 (+0x90's CPlayable)");
        if (gfxOnClick) gfxOnClick->setVisible(false);
    }
    // CHotSpot::Enable 0x10004a8e
    if (enabled && !on && !focused && cursorEnabled && en) en->input().endActiveCursor();
    enabled = on;
}

// CButton::DisableButVisible 0x100a3ce0
void Button::disableButVisible() {
    auto* en = eng();
    btnEnabled = false;
    // risp 0x10012da0: +0x24 = 0 and CHotSpot::Enable(false), nothing shown or hidden
    if (engine::game().buttonDisableButVisibleBare) {
        if (enabled && !focused && cursorEnabled && en) en->input().endActiveCursor();
        enabled = false;
        return;
    }
    // ric 0x100154c0 has none: only CHotSpot::Enable's below
    if (en && !engine::game().buttonNoEndCursor) en->input().endActiveCursor();
    for (gfx::Drawable* g : {gfxOnClick, gfxOnMove, gfxStd})
        touchFreedGfx(g, "CButton::DisableButVisible 0x100a3ce0 (Visible of a graphic ~CButton 0x100a3130 deleted)");
    if (gfxOnClick) gfxOnClick->setVisible(false);
    if (gfxOnMove) gfxOnMove->setVisible(false);
    if (gfxStd) gfxStd->setVisible(true);
    if (enabled && !focused && cursorEnabled && en) en->input().endActiveCursor();
    enabled = false;
}

// CButton::Set 0x10002a40: the standard graphic, and without a rect of the CButton also the
// accent, the dragged graphic and the hit area (CHotSpot::Set 0x10004070 empties its rect)
void Button::setStd(gfx::Drawable* g, bool dropOld, bool noAlpha, void* arg) {
    auto* en = eng();
    setArg = arg;
    if (gfxStd && dropOld && en) en->canvas().remove(gfxStd);
    gfxStd = g;
    if (g && en) en->canvas().put(g, 0);
    // the hotspot's +0x10 = +0xa0 (N 0x100a43a0, W 0x100a4b60, riwc 0x10014e80)
    if (g) parent = setArg;
    // riu 0x10012660 tests the rect inside the non null branch: no graphic, no accent (GameProfile riu-coll)
    if (!g && engine::game().buttonSetAccentNeedsGfx) return;
    if (btnRect.x1 == btnRect.x0 || btnRect.y1 == btnRect.y0) {
        // riwc 0x10014e80 calls Accent 0x10015490: CHotSpot::Set(gfx, +0x3c, +0x20) 0x10033640,
        // +0x1c = gfx and the rect emptied; that hotspot has no alpha flag (+0x40)
        gfxDrag = gfxAccent = g;
        gfx = g;
        rect = {};
        if (!engine::game().buttonSetNoAlpha) ignoreAlpha = noAlpha;
    }
}

// SetOnMove 0x10003eef / SetOnClick 0x10001064: put on the canvas and hidden; the sound is
// taken either way
void Button::setOnMove(gfx::Drawable* g, const std::string& sound) {
    if (g) {
        gfxOnMove = g;
        if (auto* en = eng()) en->canvas().put(g, 0);
        g->setVisible(false);
    }
    sndOnMove = sound;
}

void Button::setOnClick(gfx::Drawable* g, const std::string& sound) {
    if (g) {
        gfxOnClick = g;
        if (auto* en = eng()) en->canvas().put(g, 0);
        g->setVisible(false);
    }
    sndOnClick = sound;
}

// CButton::SetActiveRect 0x100024c8 -> CHotSpot::SetActiveRect 0x10004fcf, which drops the
// graphics object
void Button::setActiveRect(const gfx::Rect& r) {
    btnRect = r;
    rect = r;
    gfx = nullptr;
}

// CButton::Accent 0x10006b6d
void Button::accent(gfx::Drawable* g, bool noAlpha) {
    gfxDrag = gfxAccent = g;
    gfx = g;
    rect = {};
    if (!engine::game().buttonSetNoAlpha) ignoreAlpha = noAlpha;
}

std::unique_ptr<Object> Button::cloneObject() {
    auto b = std::make_unique<Button>(container_, nullptr);
    b->setName("cloned");
    if (auto f = engine::game().buttonClone) f(*this, *b);
    else cloneInto(*b);
    return b;
}

void Button::setSound(int which, const std::string& sound) {
    if (which == 0) sndOnMove = sound;
    else if (which == 1) sndOnClick = sound;
}

void Button::accentOf(int which, bool noAlpha) {
    gfx::Drawable* g;
    if (which == 0) g = gfxStd;
    else if (which == 1) g = gfxOnMove;
    else if (which == 2) g = gfxOnClick;
    else return;
    // CHotSpot::Set 0x100f8460: +0x1c the graphics object, the rect emptied, +0x40 the bool
    gfx = g;
    rect = {};
    if (!engine::game().buttonSetNoAlpha) ignoreAlpha = noAlpha;
}

void Button::onHotKey(char c) {
    if (hotKey != "<ANY>") {
        hotKeyTyped.push_back(c);
        const int len = (int)hotKeyTyped.size();
        const int keep = std::min((int)hotKey.size(), len);
        hotKeyTyped = hotKeyTyped.substr((size_t)(len - keep));
        hotKeyTyped = script::upper(hotKeyTyped);
        if (hotKeyTyped != hotKey) return;
    }
    unitSetRetCode();
}

void Button::unitSetRetCode() {
    if (!unit || !hotKeyEnds) return;
    if (unitRetCode) *unitRetCode = hotKeyRetCode;
    else unit->setRetCode(hotKeyRetCode);
}

void Button::cloneInto(Button& to) const {
    to.btnEnabled = btnEnabled;
    to.controlFlags = controlFlags;
    to.btnRect = btnRect;
    to.x3c = x3c;
    to.x40 = x40;
    to.hotKey = hotKey;
    to.hotKeyTyped = hotKeyTyped;
    to.hotKeyEnds = hotKeyEnds;
    to.hotKeyRetCode = hotKeyRetCode;
    to.pressed = pressed;
    to.frozen = frozen;
    to.soundLocked = soundLocked;
    to.deleteGfx = deleteGfx;
    to.deleteSnd = deleteSnd;
    to.hideStdOnMove = hideStdOnMove;
    to.x74 = x74;
    to.gfxStd = gfxStd;
    to.gfxOnMove = gfxOnMove;
    to.gfxOnClick = gfxOnClick;
    to.gfxAccent = gfxAccent;
    to.gfxDrag = gfxDrag;
    to.sndOnMove = sndOnMove;
    to.sndOnClick = sndOnClick;
    to.setArg = setArg;
    to.playOnlyWhenSilence = playOnlyWhenSilence;
    to.draggable = draggable;
}

// CButton::Force 0x100a34f0: pressed look on (with the click sound), or back to the hover /
// standard look
bool Button::force(bool p) {
    if (auto f = engine::game().buttonForce) return f(*this, p);
    if (pressed == p) return p;
    pressed = p;
    static const char* const where = "CButton::Force 0x100a34f0 (a graphic ~CButton 0x100a3130 deleted)";
    if (p) {
        touchFreedGfx(gfxOnMove, where);
        touchFreedGfx(gfxOnClick, where);
        if (gfxOnMove && gfxOnMove->isVisible() && gfxOnClick) gfxOnMove->setVisible(false);
        if (gfxOnClick) gfxOnClick->setVisible(true);
        if (!sndOnClick.empty() && (!playOnlyWhenSilence || !unitBound) && !soundLocked) playSound(sndOnClick);
    } else {
        touchFreedGfx(gfxOnClick, where);
        touchFreedGfx(gfxOnMove, where);
        if (!gfxOnMove) touchFreedGfx(gfxStd, where);
        if (gfxOnClick) gfxOnClick->setVisible(false);
        if (gfxOnMove) gfxOnMove->setVisible(true);
        else if (gfxStd) gfxStd->setVisible(true);
    }
    return p;
}

// CButton::SYN 0x100053a8 (0x100a2d10): +0xa6 = TestHit at the CDXMouse point +0x10 / +0x14
// (the move of the last pass that queued one, not the cursor); nothing reads it
void Button::syn() {
    if (auto* en = eng()) synHit = testHit(en->input().dxPointX(), en->input().dxPointY());
}

// CHotSpotButton::OnFocusOn (thunk 0x100032d8 -> 0x100a35f0)
int Button::onFocusOn(int x, int y) {
    auto* en = eng();
    if (!btnEnabled) {
        synHit = false;
        return 0;
    }
    if (unitBound && en) {
        auto& u = en->input().unit();
        // an inactive unit or a drag swallows it, before the first redraw only the signal
        if (!u.active || u.dragging) {
            synHit = false;
            return 0;
        }
        if (!u.updated) {
            if (sigOn("ONFOCUSON")) onSignal("ONFOCUSON");
            synHit = false;
            return 0;
        }
    }
    if (gfxOnMove) {
        if (hideStdOnMove) touchFreedGfx(gfxStd, "CHotSpotButton::OnFocusOn 0x100a35f0 (a graphic ~CButton 0x100a3130 deleted)");
        // ric 0x10014d10: +0x7c set, the standard is stopped before it is hidden; +0x84 set, the onMove one
        // plays instead of being shown
        if (hideStdOnMove && gfxStd && stdPlays) playableStop(gfxStd, "CHotSpotButton::OnFocusOn 0x10014d10 (+0x80)");
        if (hideStdOnMove && gfxStd) gfxStd->setVisible(false);
        touchFreedGfx(gfxOnMove, "CHotSpotButton::OnFocusOn 0x100a35f0 (a graphic ~CButton 0x100a3130 deleted)");
        if (movePlays) playablePlay(gfxOnMove, "CHotSpotButton::OnFocusOn 0x10014d10 (+0x88)");
        else gfxOnMove->setVisible(true);
    }
    if (!sndOnMove.empty() && !moveSoundOn && (!playOnlyWhenSilence || !unitBound) && !soundLocked) playSound(sndOnMove);
    moveSoundOn = true;
    // CButton::OnMove 0x1000348b -> CControl::onMouseMove (CMC_Button::onControlOnMove does
    // nothing), then CControl::onFocusOn -> CMC_Button::onControlFocusOn 0x10006c71
    if (sigOn("ONFOCUSON")) onSignal("ONFOCUSON");
    synHit = false;
    return 0;
}

// CHotSpotButton::OnFocusOff (thunk 0x100029eb -> 0x100a37c0)
int Button::onFocusOff(int x, int y) {
    auto* en = eng();
    bool idle = true;
    if (unitBound && en) {
        auto& u = en->input().unit();
        idle = u.active && !u.dragging;
    }
    if (btnEnabled && idle) {
        force(false);
        if (gfxOnMove && !frozen) {
            if (hideStdOnMove) touchFreedGfx(gfxStd, "CHotSpotButton::OnFocusOff 0x100a37c0 (a graphic ~CButton 0x100a3130 deleted)");
            // ric 0x10014eb0: +0x7c set, the standard plays instead of being shown; +0x84 set, the onMove one is
            // hidden, then stopped
            if (hideStdOnMove && gfxStd && stdPlays) playablePlay(gfxStd, "CHotSpotButton::OnFocusOff 0x10014eb0 (+0x80)");
            else if (hideStdOnMove && gfxStd) gfxStd->setVisible(true);
            touchFreedGfx(gfxOnMove, "CHotSpotButton::OnFocusOff 0x100a37c0 (a graphic ~CButton 0x100a3130 deleted)");
            gfxOnMove->setVisible(false);
            if (movePlays) playableStop(gfxOnMove, "CHotSpotButton::OnFocusOff 0x10014eb0 (+0x88)");
        }
        // a move sound still playing is stopped
        if (!sndOnMove.empty() && container_)
            if (auto* s = dynamic_cast<Sound*>(container_->getObject(sndOnMove)); s && s->player() && s->player()->isPlaying())
                s->player()->stop(true);
        moveSoundOn = false;
    }
    synHit = true;
    // CMC_Button::onControlFocusOff 0x1000297d
    if (sigOn("ONFOCUSOFF")) onSignal("ONFOCUSOFF");
    return 0;
}

// CButton::OnClick 0x100a3b20: a draggable button lifts its graphic into the unit, then the
// click sound and ONCLICKED (CMC_Button::onControlClicked 0x10003cec)
int Button::onClick(int x, int y) {
    auto* en = eng();
    int r = 0;
    if (draggable && unitBound && en) {
        gfx::Drawable* g = gfxDrag ? gfxDrag : gfxStd ? gfxStd : gfxOnMove;
        if (g) {
            enable(false);
            touchFreedGfx(g, "CButton::OnClick 0x100a3b20 (the dragged graphic ~CButton 0x100a3130 deleted)");
            // ric 0x10015210: the standard with +0x7c, or the onMove one with +0x84, plays instead of being shown
            // (+0x98, the drag graphic, is always shown)
            bool plays = !gfxDrag && (gfxStd ? stdPlays : movePlays);
            if (plays) playablePlay(g, "CButton::OnClick 0x10015210 (the dragged graphic's CPlayable)");
            else g->setVisible(true);
            // CUnit6::onStartDragging's GetPosition (vt 0xd8) into +0x44 / +0x48
            gfxDrawnPosition(g, en->input().unit().startX, en->input().unit().startY);
            if (en->input().unit().startDragging(en->canvas(), g, x, y, this)) r = 1;
        }
    }
    if (!sndOnClick.empty() && !soundLocked) playSound(sndOnClick);
    if (sigOn("ONCLICKED")) onSignal("ONCLICKED");
    return r;
}

// CHotSpotButton::OnLButtonDown (thunk 0x10006294 -> 0x100a38e0)
int Button::onLButtonDown(int x, int y) {
    auto* en = eng();
    if (!btnEnabled) return 0;
    if (unitBound && en && en->input().unit().dragging) return 0;
    onClick(x, y);
    force(true);
    return 1;
}

// CHotSpotButton::OnLButtonUp (thunk 0x10007595 -> 0x100a39a0): release then action
int Button::onLButtonUp(int x, int y) {
    auto* en = eng();
    if (unitBound && en) {
        auto& u = en->input().unit();
        if (u.dragging || !u.active) return 0;
    }
    if (!btnEnabled) return 0;
    lastClickX = x;
    lastClickY = y;
    force(false);
    // CMC_Button::onControlReleased 0x10001acd, then CButton::onAction 0x100061e0 ->
    // CMC_Button::onControlAction 0x10005fab
    if (sigOn("ONRELEASED")) onSignal("ONRELEASED");
    unitSetRetCode();
    if (sigOn("ONACTION")) onSignal("ONACTION");
    // ric 0x10015060: +0x7c clear, the standard is shown when CControl::IsEnabled (vt 0x34, +0x1c) still says so;
    // set, its CPlayable plays (whatever the state)
    if (engine::game().buttonUpShowsStd) {
        if (stdPlays) {
            playablePlay(gfxStd, "CHotSpotButton::OnLButtonUp 0x10015060 (+0x80's CPlayable)");
        } else if (btnEnabled && gfxStd) {
            touchFreedGfx(gfxStd, "CHotSpotButton::OnLButtonUp 0x10015060 (a graphic ~CButton 0x10014870 deleted)");
            gfxStd->setVisible(true);
        }
    }
    return 1;
}

// CHotSpotButton::OnRButtonDown (thunk 0x10003107 -> 0x100a3960): CControl::onRClick, whose
// popup notification CMC_Button::onControlPopup 0x10006b09 ignores
int Button::onRButtonDown(int x, int y) { return 0; }

// CMC_Button::onStartDragging 0x100063ed: the scene's dragged name, then the signal
void Button::onStartDragging(int x, int y) {
    if (auto* en = eng())
        en->input().unit().draggedName = graphicsObjectName(container_, gfxDrag ? gfxDrag : gfxStd, true);
    if (sigOn("ONSTARTDRAGGING")) onSignal("ONSTARTDRAGGING");
}

// CMC_Button::onDragging 0x10006519
void Button::onDragging(int x, int y) {
    if (sigOn("ONDRAGGING")) onSignal("ONDRAGGING");
}

// CMC_Button::onEndDragging 0x1000178f: the signal, then the dragged name is cleared
void Button::onEndDragging(int x, int y) {
    if (sigOn("ONENDDRAGGING")) onSignal("ONENDDRAGGING");
    if (auto* en = eng()) en->input().unit().draggedName.clear();
}

void Button::move(int dx, int dy) {
    static const char* const where = "CButton::Move 0x100a3e00 (a graphic ~CButton 0x100a3130 deleted)";
    for (gfx::Drawable* g : {gfxStd, gfxOnMove, gfxOnClick})
        if (g) touchFreedGfx(g, where), gfxMove(g, dx, dy);
    for (gfx::Drawable* g : {gfxAccent, gfxDrag})
        if (g && g != gfxStd && g != gfxOnMove && g != gfxOnClick) touchFreedGfx(g, where), gfxMove(g, dx, dy);
    if (!gfxAccent) setActiveRect({btnRect.x0 + dx, btnRect.y0 + dy, btnRect.x1 + dx, btnRect.y1 + dy});
}

void Button::freeze(bool on) {
    frozen = on;
    if (!gfxOnMove) return;
    touchFreedGfx(gfxOnMove, "CButton::Freeze 0x100a3dd0 (a graphic ~CButton 0x100a3130 deleted)");
    gfxOnMove->setVisible(on);
    // ric 0x10015710: +0x84 set, vt 0x44 on, vt 0x48(1) off on the +0x88's CPlayable (never set)
    if (!movePlays) return;
    if (on) playablePlay(gfxOnMove, "CButton::Freeze 0x10015710 (+0x88's CPlayable)");
    else playableStop(gfxOnMove, "CButton::Freeze 0x10015710 (+0x88's CPlayable)");
}

void unitBringBack(engine::Unit& u) {
    if (!u.dragged) return;
    // vt 0x104 (W 0x108) Invalidate before and after: nothing to do, every pass redraws
    gfxSetPosition(u.dragged, u.startX, u.startY);
}

void unitPutOnCanvas(gfx::Canvas& canvas, gfx::Drawable* d, const script::CnvElement& e) {
    int priority = e.getBool("ALWAYSONTOP") ? 1000 : e.getInt("PRIORITY");
    if (e.getBool("TOCANVAS")) canvas.put(d, priority);
}

// CGraphicsObject::Move (vtable 0x68) on whatever object owns the graphic
void Button::moveDragged(gfx::Drawable* g, int dx, int dy) {
    auto* o = dynamic_cast<Object*>(g);
    if (!o) return;
    script::Ctx ctx;
    ctx.cont = container_;
    script::Args a{Value::ofInt(dx), Value::ofInt(dy)};
    o->call(ctx, "MOVE", a);
}

// CMC_Button_Runner::run 0x100045ca
Value Button::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    auto* en = eng();
    // risp's CMC_Button_Runner::run 0x1002d230: the button's own scene (runner +0x18)
    Container* cont = ctx.cont && !engine::game().runnersOwnScene ? ctx.cont : container_;
    if (flagCall(ctx, m, a)) return {};
    // CMC_Button_Runner::run N 0x10048ec0: every one of its 16 methods goes through getButton
    // (+0x4c), null for a bare CMC_Button (@CREATE): the call faults. guarded: nothing done
    static const char* own[] = {"SETRECT", "ENABLE", "DISABLE", "ENABLEDRAGGING", "DISABLEDRAGGING", "DISABLEBUTVISIBLE",
                                "ACCENT", "SETSTD", "SETONMOVE", "SETONCLICK", "SETPRIORITY", "GETPRIORITY",
                                "GETSTD", "GETONMOVE", "GETONCLICK", "SYN"};
    if (!hasCButton)
        for (const char* n : own)
            if (m == n) {
                if (strictMode()) strictCrash("CMC_Button_Runner::run 0x10048ec0 (a bare CMC_Button: +0x4c null)");
                return {};
            }
    // risp's runner by name (GameProfile::runnerOverrideColl, game_coll_risp.cpp); null or false for the others
    if (auto own = engine::game().runnerOverrideColl)
        if (Value r; own(*this, ctx, m, a, r)) return r;
    if (auto over = engine::game().runnerOverride)
        if (Value r; over(*this, ctx, m, a, r)) return r;
    // the game's own BUTTON cases (risp: ACCENT / SETSTD of one argument, btnRunnerRisp)
    if (auto own = engine::game().btnRunner)
        if (Value r; own(*this, ctx, m, a, r)) return r;
    // case 1 setRect 0x10004ad9: one argument names a graphics object (its bounding box, or an
    // empty rect when there is none), anything else is four numbers
    if (m == "SETRECT") {
        gfx::Rect r;
        if (a.size() == 1) {
            if (gfx::Drawable* g = graphicsObject(cont, a[0].toStr())) r = g->boundingBox();
        } else {
            r = {argInt(a, 0), argInt(a, 1), argInt(a, 2), argInt(a, 3)};
        }
        setActiveRect(r);
        return {};
    }
    // cases 2 / 3 enable 0x100030d5 / disable 0x10001ac3: vtable 0x30, CButton::Enable
    if (m == "ENABLE") return enable(true), Value{};
    if (m == "DISABLE") return enable(false), Value{};
    // cases 4 / 5 (inline): +0xa5
    if (m == "ENABLEDRAGGING") return draggable = true, Value{};
    if (m == "DISABLEDRAGGING") return draggable = false, Value{};
    // case 6 disableButVisible 0x10006438
    if (m == "DISABLEBUTVISIBLE") return disableButVisible(), Value{};
    // case 7 accent 0x100033c3: the second argument (skip alpha) defaults to FALSE
    if (m == "ACCENT") {
        gfx::Drawable* g = graphicsObject(cont, argStr(a, 0));
        accent(g, a.size() > 1 && a[1].toBool());
        return {};
    }
    if (m == "SETSTD") {
        // case 8 setStd 0x1000425a: drop the old one defaults to TRUE, no alpha to FALSE
        // getParameterString 0, getParameterBool 1, then 2 (0x1004809c / 0x100480b0 / 0x100480cd)
        gfx::Drawable* g = graphicsObject(cont, argStr(a, 0));
        const bool drop = a.size() > 1 ? a[1].toBool() : true;
        const bool noAlpha = a.size() > 2 && a[2].toBool();
        setStd(g, drop, noAlpha);
        return {};
    }
    // cases 9 / 10 setOnMove 0x1000533f / setOnClick 0x1000479b keep the sound
    if (m == "SETONMOVE") return setOnMove(graphicsObject(cont, argStr(a, 0)), sndOnMove), Value{};
    if (m == "SETONCLICK") return setOnClick(graphicsObject(cont, argStr(a, 0)), sndOnClick), Value{};
    // case 11 setPriority 0x100052d1 -> CHotSpot::setPriority 0x1000542a (+0x38)
    if (m == "SETPRIORITY") return prio = argInt(a, 0), Value{};
    // case 12 getPriority 0x100014d3 -> CHotSpot::getPriority 0x100019dd
    if (m == "GETPRIORITY") return Value::ofInt(en ? priority(en->canvas()) : prio);
    // cases 13-15 getStd 0x100015f5 / getOnMove 0x10003f26 / getOnClick 0x100010cd
    if (m == "GETSTD" || m == "GETONMOVE" || m == "GETONCLICK") {
        gfx::Drawable* g = m == "GETSTD" ? gfxStd : m == "GETONMOVE" ? gfxOnMove : gfxOnClick;
        return Value::ofStr(graphicsObjectName(cont, g, true));
    }
    // case 16 (inline): CButton::SYN
    if (m == "SYN") return syn(), Value{};
    return Object::call(ctx, m, a);
}

// ---- MOUSE (CMC_Mouse) ------------------------------------------------------

// the name CMC_Object gets: the element's; riwc 0x10081c30 "MOUSE"; risp 0x10035550 "Mouse" (CMC_Object("Mouse", 0x64))
static std::string mouseObjectName(const script::CnvElement* e) {
    if (engine::game().inputObjectsDllNames) return "Mouse";
    return e && !engine::game().mouseNoActiveRect ? e->name : "MOUSE";
}

// CMC_Mouse::CMC_Mouse 0x10006a1e: listener at 100002, GetCursorPos, +0x26 cleared
// riwc 0x10081c30: CMC_Object made with the name "MOUSE" whatever the element's, no active rect
Mouse::Mouse(Container* c, const script::CnvElement* e)
    : InputObject(c, mouseObjectName(e), TMouse, false) {
    if (auto* en = eng()) {
        en->input().addMouseListener(this, 100002);
        // riu 0x10058dd0 zeroes +0x48 / +0x4c and reads no cursor position
        if (!engine::game().mouseCtorNoPos) {
            x = en->input().mouseX();
            y = en->input().mouseY();
        }
    }
    if (e) initHandlers(c, e);
}

Mouse::~Mouse() {
    if (auto* en = eng()) en->input().removeMouseListener(this);
}

engine::Engine* Mouse::eng() const { return container_ ? container_->engine() : nullptr; }

std::vector<std::string> Mouse::signalNames() const {
    // getBehavioursList 0x100050dd
    return {"ONINIT", "ONDONE", "ONSIGNAL", "ONMOVE", "ONCLICK", "ONRELEASE", "ONDBLCLICK"};
}

// the active rect counts only when x1 != x0 and y1 != y0, then CXRect::IsInRect 0x10003ed1
bool Mouse::inActive(int px, int py) const {
    // riwc (0x100820e0, 0x100821d0, 0x10082350, 0x100824c0): no active rect, no gate
    if (engine::game().mouseNoActiveRect) return true;
    if (activeRect.x1 == activeRect.x0 || activeRect.y1 == activeRect.y0) return true;
    return activeRect.contains(px, py);
}

static const char* buttonName(int b) { return b == 0 ? "LEFT" : b == 1 ? "MIDDLE" : b == 2 ? "RIGHT" : ""; }

// CMC_Mouse::onMouseMove 0x10001bea: the position first; ONMOVE needs the object enabled,
// the signal switch (+0x4d) is not looked at
bool Mouse::onMouseMove(int px, int py) {
    x = px;
    y = py;
    // risp 0x10035870: +0x50 only
    if (engine::game().inputHandlersRisp) {
        if (enabled) onSignal("ONMOVE");
        return false;
    }
    if (!inActive(px, py)) return false;
    // riwc 0x1008210c also wants +0x4d (the signal switch)
    if (signalFlag("ONMOVE") && enabled && (signals || !engine::game().mouseNoActiveRect)) onSignal("ONMOVE");
    return false;
}

// CMC_Mouse::onClick 0x1000360c: ONCLICK^LEFT before the plain ONCLICK
bool Mouse::onClick(int button, int px, int py) {
    // risp 0x100358c0: the left button's point, then with +0x50 "onClick^" + getButton 0x10035c50 ("left",
    // "middle", "right", else "") and the plain one when nobody took it
    if (engine::game().inputHandlersRisp) {
        if (button == 0) {
            lastClickX = px;
            lastClickY = py;
        }
        if (enabled && !onSignal(std::string("ONCLICK^") + buttonName(button))) onSignal("ONCLICK");
        return false;
    }
    // riwc keeps no latest button (no ISLBUTTONDOWN / ISRBUTTONDOWN)
    if (!engine::game().mouseNoActiveRect) lastButton = button;
    if (button == 0) {
        lastClickX = px;
        lastClickY = py;
    }
    if (!inActive(px, py)) return false;
    if (signalFlag("ONCLICK") && enabled && signals)
        if (!onSignal(std::string("ONCLICK^") + buttonName(button))) onSignal("ONCLICK");
    return false;
}

// CMC_Mouse::onRelease 0x10002775
bool Mouse::onRelease(int button, int px, int py) {
    // risp 0x100359a0: no point kept, +0x50 only
    if (engine::game().inputHandlersRisp) {
        if (enabled && !onSignal(std::string("ONRELEASE^") + buttonName(button))) onSignal("ONRELEASE");
        return false;
    }
    if (!engine::game().mouseNoActiveRect) lastButton = button;
    if (!inActive(px, py)) return false;
    if (signalFlag("ONRELEASE") && enabled && signals)
        if (!onSignal(std::string("ONRELEASE^") + buttonName(button))) onSignal("ONRELEASE");
    return false;
}

// CMC_Mouse::onDblClick 0x10003c4c
bool Mouse::onDblClick(int px, int py) {
    // risp 0x10035a70: +0x50 only
    if (engine::game().inputHandlersRisp) {
        if (enabled) onSignal("ONDBLCLICK");
        return false;
    }
    if (!inActive(px, py)) return false;
    if (signalFlag("ONDBLCLICK") && enabled && signals) onSignal("ONDBLCLICK");
    return false;
}

// an intended exception: CUTSCENKI's __INIT__ starting one of the outro cutscenes (engine::OutroCutscenes). the name
// as BEHINITSCENE gets it right after the call: GSAVE^GET(name key), DBVARS^FIND("NAME", key, 0)'s row, its VALUE
// upper cased (clsSave BFITMP122 / rikwa BFITMP38); rikn first takes 00_INTRO_TYTUL when GGET("GAME_STATUS") is
// INTRO_TYTUL (cutscenki.cnv BFITMP123 / 124). read without the script (no FIND: it would map the cursor)
static bool saveValue(Container* save, const char* db, const char* key, std::string& out) {
    auto* d = dynamic_cast<Database*>(save->getLocal(db));
    if (!d) return false;
    for (auto& row : d->rows) {
        Variable* n = row->getField("NAME");
        if (!n || !n->value().equals(Value::ofStr(key))) continue;
        Variable* v = row->getField("VALUE");
        if (!v) return false;
        out = script::upper(v->value().toStr());
        return true;
    }
    return false;
}

bool outroCutsceneStarting(const Container* caller) {
    const engine::OutroCutscenes* oc = engine::game().outroCutscenes;
    if (!oc) return false;
    // the script's container up to the scene (the MOUSE object itself may be the application's)
    const Container* scene = caller;
    while (scene && script::upper(scene->name()) != oc->scene) scene = scene->parent();
    if (!scene) return false;
    auto* save = dynamic_cast<Container*>(scene->getObject(oc->saveObject));
    if (!save) return false;
    std::string status, name;
    if (oc->statusKey && saveValue(save, "DBGVARS", oc->statusKey, status) && status == oc->statusValue) return false;
    if (!saveValue(save, "DBVARS", oc->nameKey, name)) return false;
    for (int i = 0; i < oc->count; i++)
        if (name == oc->names[i]) return true;
    return false;
}

// CMC_Mouse::setPosition 0x100060d7 (riwc 0x10081ff0, ric 0x1007c440): +0x54/+0x58 as given (riwc /
// ric add the refresh screen's GetPosition, 0 here), then SetCursorPos of the same point, in screen
// coordinates: no ClientToScreen, no clamp, no focus check, directinput untouched
void Mouse::setPosition(int px, int py, const Container* caller) {
    // an intended exception: after a launcher pick the start-up call (rikn / rikwa cutscenki's
    // (50,550), riwc / ric Game.cnv's (400,300)) moves neither the pointer nor the game's cursor: the
    // mouse stays where the pointer is, and the game hears it there (Input::pointerArrived)
    if (auto* en = eng(); en && en->input().takeSeed()) {
        x = en->input().mouseX();
        y = en->input().mouseY();
        en->input().pointerArrived();
        return;
    }
    // the same for an outro cutscene's start in a game picked in the launcher
    if (auto* en = eng(); en && en->input().picked() && outroCutsceneStarting(caller)) {
        x = en->input().mouseX();
        y = en->input().mouseY();
        en->input().pointerArrived();
        return;
    }
    x = px;
    y = py;
    if (auto* en = eng()) en->input().setCursorPos(px, py);
}

void Mouse::setCursorKind(int k) {
    auto* en = eng();
    if (!en) return;
    if (k == 1) en->input().setMainCursor();
    else if (k == 2) en->input().beginWaitCursor();
    else if (k == 3) en->input().beginActiveCursor();
}

void Mouse::moveBy(int dx, int dy) {
    if (auto* en = eng()) en->input().setCursorPos(x + dx, y + dy);
    y += dy;
    x += dx;
}

void Mouse::onMouseMoveRel(int px, int py, char rel) {
    if (rel == 1) onMouseMove(x + px, y + py);
    else onMouseMove(px, py);
}

// CMC_Mouse_Runner::run 0x1000461f
Value Mouse::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    auto* en = eng();
    if (flagCall(ctx, m, a)) return {};
    if (auto over = engine::game().runnerOverride)
        if (Value r; over(*this, ctx, m, a, r)) return r;
    if (auto own = engine::game().btnRunner)
        if (Value r; own(*this, ctx, m, a, r)) return r;
    if (m == "SHOW" || m == "HIDE") {
        // cases 1 / 2, CMC_Mouse::show / hide 0x100037dd / 0x10006c30: once per object, then
        // ::ShowCursor(1 / 0)
        bool on = m == "SHOW";
        if (shown != on) {
            if (en) en->input().showCursor(on);
            shown = on;
        }
        return {};
    }
    if (m == "ENABLE" || m == "DISABLE") {
        // cases 3 / 4, CMC_Mouse::enable / disable 0x1000286a / 0x10002a59: also the window
        // wide switch (CWindow+0x2a) and the wait cursor
        enabled = m == "ENABLE";
        if (en) {
            en->input().mouseEnabled = enabled;
            if (enabled) en->input().endWaitCursor();
            else en->input().beginWaitCursor();
        }
        return {};
    }
    // cases 5-8 getPosX 0x10004002 / getPosY 0x10006c17 / getLastClickPosX 0x10001c03 /
    // getLastClickPosY 0x10005362
    if (m == "GETPOSX") return Value::ofInt(x);
    if (m == "GETPOSY") return Value::ofInt(y);
    if (m == "GETLASTCLICKPOSX") return Value::ofInt(lastClickX);
    if (m == "GETLASTCLICKPOSY") return Value::ofInt(lastClickY);
    if (m == "SET") {
        // case 9 set 0x10006767 -> CMC_Mouse::set 0x10001aff, names compared case sensitive
        std::string s = argStr(a, 0);
        if (en) {
            if (s == "ARROW") en->input().setMainCursor();
            else if (s == "WAIT") en->input().beginWaitCursor();
            else if (s == "ACTIVE") en->input().beginActiveCursor();
        }
        return {};
    }
    // case 10 setPosition 0x10006bf9
    if (m == "SETPOSITION") {
        // getParameterInteger 0, then 1 (rikn 0x1006d5d1 / 0x1006d5df, riwc 0x10082ffe / 0x1008300a, ric
        // 0x1007d4de / 0x1007d4ea)
        const int x = argInt(a, 0);
        const int y = argInt(a, 1);
        return setPosition(x, y, ctx.cont), Value{};
    }
    // case 11 move 0x100056e6: setPosition(posX + dx, posY + dy)
    if (m == "MOVE") {
        int dx = argInt(a, 0), dy = argInt(a, 1);
        // ric 0x1007d080 case 0xb calls getPosX 0x10071fa0 for both sums
        setPosition(x + dx, (engine::game().mouseMoveTwiceX ? x : y) + dy);
        return {};
    }
    if (m == "CLICK" || m == "MOUSERELEASE") {
        // cases 12 / 15 click 0x10006028 / mouse_release 0x100021c6: the window's button
        // handler right now, at the given point; the button name defaults to LEFT
        int px = argInt(a, 0), py = argInt(a, 1);
        std::string b = a.size() > 2 ? a[2].toStr() : "LEFT";
        if (!en) return {};
        auto& in = en->input();
        bool down = m == "CLICK";
        if (b == "LEFT") down ? in.onLButtonDown(en->canvas(), px, py) : in.onLButtonUp(en->canvas(), px, py);
        else if (b == "MIDDLE") in.onButton(down ? 4 : 5, px, py);
        else if (b == "RIGHT") in.onButton(down ? 6 : 7, px, py);
        return {};
    }
    // cases 13 / 14 (inline): +0x4d
    if (m == "ENABLESIGNAL") return signals = true, Value{};
    if (m == "DISABLESIGNAL") return signals = false, Value{};
    if (m == "SETCLIPRECT") {
        // case 16 setClipRect 0x10001b45: all four 0 is CMC_Mouse::reset(true), else ClipCursor
        int a0 = argInt(a, 0), a1 = argInt(a, 1), a2 = argInt(a, 2), a3 = argInt(a, 3);
        if (!en) return {};
        if (a0 == 0 && a1 == 0 && a2 == 0 && a3 == 0) {
            en->input().mouseReset(true);
        } else {
            gfx::Rect r{a0, a1, a2, a3};
            en->input().setClipRect(r);
        }
        return {};
    }
    // case 17 lockActiveCursor 0x10007108 -> CWindow::lockActiveCursor 0x1000768f
    if (m == "LOCKACTIVECURSOR") {
        bool on = argBool(a, 0);
        if (en) en->input().lockActiveCursor(on);
        return {};
    }
    // cases 18 / 19 isLButtonDown 0x10007441 / isRButtonDown 0x10002cb1: GetKeyState
    if (m == "ISLBUTTONDOWN") return Value::ofBool(en && en->input().buttonDown(0));
    if (m == "ISRBUTTONDOWN") return Value::ofBool(en && en->input().buttonDown(1));
    if (m == "SETACTIVERECT") {
        // case 20 setActiveRect 0x10005ff1 -> 0x100023d3
        activeRect = {argInt(a, 0), argInt(a, 1), argInt(a, 2), argInt(a, 3)};
        return {};
    }
    return Object::call(ctx, m, a);
}

// ---- KEYBOARD (CMC_Keyboard) ------------------------------------------------

// CMC_Keyboard::CMC_Keyboard 0x10006cf8: +0x5c 0xff, +0x5d 1, +0x26 cleared
Keyboard::Keyboard(Container* c, const script::CnvElement* e)
    // risp 0x10034a30: CMC_Object("Keyboard", 0x65)
    : InputObject(c, engine::game().inputObjectsDllNames ? "Keyboard" : e ? e->name : "KEYBOARD", TKeyboard, false) {
    if (auto* en = eng()) en->input().addKeyListener(this);
    if (e) initHandlers(c, e);
}

Keyboard::~Keyboard() {
    if (auto* en = eng()) en->input().removeKeyListener(this);
}

engine::Engine* Keyboard::eng() const { return container_ ? container_->engine() : nullptr; }

std::vector<std::string> Keyboard::signalNames() const {
    // getBehavioursList 0x100023e2
    return {"ONINIT", "ONDONE", "ONSIGNAL", "ONCHAR", "ONKEYDOWN", "ONKEYUP"};
}

// CMC_Keyboard::onKeyDown 0x10004b24: ONKEYDOWN^NAME first, the plain signal when nobody took it.
// without the ONKEYDOWN flag nothing happens, the latest key included
// riu's 0x10057e60 tests only the ONKEYDOWN flag (index 4 of +0x28): no +0x41 enabled test, and the name is a
// temporary (no latest key written; keyboardRiu)
void Keyboard::onKeyDown(int code) {
    // risp 0x10034fd0: no flag and no enabled test, no latest key; getKeySignal 0x10034ce0 has riu's codes
    if (engine::game().inputHandlersRisp) {
        const std::string name = engine::game().keySignal(code);
        if (name.empty() || !onSignal("ONKEYDOWN^" + name)) onSignal("ONKEYDOWN");
        return;
    }
    if (engine::game().keyboardRiu) {
        if (!signalFlag("ONKEYDOWN")) return;
        const std::string name = engine::game().keySignal(code);
        if (!name.empty() && onSignal("ONKEYDOWN^" + name)) return;
        onSignal("ONKEYDOWN");
        return;
    }
    if (!enabled || !signalFlag("ONKEYDOWN")) return;
    latestKey = engine::keySignalName(code);
    if (!latestKey.empty() && onSignal("ONKEYDOWN^" + latestKey)) return;
    onSignal("ONKEYDOWN");
}

// CMC_Keyboard::onKeyUp 0x10003e31; riu's 0x10058030 as its onKeyDown (the ONKEYUP flag, index 5, only)
void Keyboard::onKeyUp(int code) {
    // risp 0x100350c0, as its onKeyDown
    if (engine::game().inputHandlersRisp) {
        const std::string name = engine::game().keySignal(code);
        if (name.empty() || !onSignal("ONKEYUP^" + name)) onSignal("ONKEYUP");
        return;
    }
    if (engine::game().keyboardRiu) {
        if (!signalFlag("ONKEYUP")) return;
        const std::string name = engine::game().keySignal(code);
        if (!name.empty() && onSignal("ONKEYUP^" + name)) return;
        onSignal("ONKEYUP");
        return;
    }
    if (!enabled || !signalFlag("ONKEYUP")) return;
    latestKey = engine::keySignalName(code);
    if (!latestKey.empty() && onSignal("ONKEYUP^" + latestKey)) return;
    onSignal("ONKEYUP");
}

// CMC_Keyboard::onChar 0x10005ca9: +0x5c and the latest key become the character
void Keyboard::onChar(unsigned char c) {
    // risp 0x100351b0: +0x51 (enabled) only, +0x50 the character, "onChar^" + it then the plain one
    if (engine::game().inputHandlersRisp) {
        if (!enabled) return;
        latestChar = c;
        if (!onSignal("ONCHAR^" + std::string(1, (char)c))) onSignal("ONCHAR");
        return;
    }
    if (!enabled || !signalFlag("ONCHAR")) return;
    latestChar = c;
    latestKey = std::string(1, (char)c);
    if (!onSignal("ONCHAR^" + latestKey)) onSignal("ONCHAR");
}

// CMC_Keyboard_Runner::run 0x100043a9
Value Keyboard::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    auto* en = eng();
    if (flagCall(ctx, m, a)) return {};
    if (auto own = engine::game().btnRunner)
        if (Value r; own(*this, ctx, m, a, r)) return r;
    // cases 1 / 2, CMC_Keyboard::enable / disable 0x10004ae8 / 0x10002734: only the +0x5d flag
    if (m == "ENABLE") return enabled = true, Value{};
    if (m == "DISABLE") return enabled = false, Value{};
    // run case 7 (CMC_Keyboard_Runner::isEnabled 0x1000495d): +0x5d as a bool
    if (m == "ISENABLED") return Value::ofBool(enabled);
    if (m == "SETAUTOREPEAT") {
        // case 3 setAutoRepeat 0x100039d6 -> CKeyboard::setAutoRepeat 0x10006dbb (+0x18)
        bool on = argBool(a, 0);
        if (en) en->input().autoRepeat = on;
        return {};
    }
    // case 6 getLatestKey 0x100015af: the +0x4c string
    if (m == "GETLATESTKEY") return Value::ofStr(latestKey);
    if (m == "GETLATESTKEYS") {
        // case 8 getLatestKeys 0x10004593: pops +0x60 into the named array, but nothing ever
        // pushes to that queue, so it adds nothing and returns null
        // getParameterString 0, and with a second getParameterBool 1 (0x1006bfea)
        argStr(a, 0);
        if (a.size() > 1) (void)a[1].toBool();
        return {};
    }
    if (m == "ISKEYDOWN") {
        // CMC_Keyboard_Runner::isKeyDown 0x10002bdf: no argument asks CKeyboard::isAnyKeyPressed
        // 0x1000409d whatever the enabled flag; a name is false while the keyboard is disabled
        if (!en) return Value::ofBool(false);
        auto& in = en->input();
        if (a.empty()) return Value::ofBool(in.anyKeyDown());
        if (!enabled) return Value::ofBool(false);
        int code = engine::keyCodeByName(a[0].toStr());
        bool down = false;
        if (code == -2) down = in.keyDown(0x2a) || in.keyDown(0x36);
        else if (code == -3) down = in.keyDown(0x1d) || in.keyDown(0x9d);
        else if (code == -4) down = in.keyDown(0x38) || in.keyDown(0xb8);
        else if (code > 0) down = in.keyDown(code);
        return Value::ofBool(down);
    }
    return Object::call(ctx, m, a);
}

}
