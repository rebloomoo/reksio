#include "objects/editbox.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/canvasobserver.h"
#include "objects/container.h"
#include "objects/image.h"
#include "objects/misc.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <algorithm>
#include <map>

namespace bloomoo::objects {

// ---- CXString pieces as the edit box uses them -------------------------------------
// past the string the dll copies or compares foreign bytes (or crashes on a negative
// count); the guards clamp, strict mode stops there

static void outside(const char* fn) {
    if (strictMode()) strictCrash(fn);
}

// CXString::Left 0x100fd0f0
static std::string xLeft(const std::string& s, int n) {
    if (n < 0 || n > (int)s.size()) {
        outside("CXString::Left 0x100fd0f0 (past the string)");
        n = std::clamp(n, 0, (int)s.size());
    }
    return s.substr(0, (size_t)n);
}

// CXString::Right 0x100fd3e0: the text from index n on
static std::string xRight(const std::string& s, int n) {
    if (n < 0 || n > (int)s.size()) {
        outside("CXString::Right 0x100fd3e0 (past the string)");
        n = std::clamp(n, 0, (int)s.size());
    }
    return s.substr((size_t)n);
}

// CXString::Mid 0x100fd2f0: [from, to)
static std::string xMid(const std::string& s, int from, int to) {
    int n = (int)s.size();
    if (from < 0 || to > n || to < from) {
        outside("CXString::Mid 0x100fd2f0 (past the string)");
        from = std::clamp(from, 0, n);
        to = std::clamp(to, from, n);
    }
    return s.substr((size_t)from, (size_t)(to - from));
}

// CXString::FindLast 0x100fd580: backwards from start - 1, -1 starts at the end
static int xFindLast(const std::string& s, char ch, int start) {
    if (start == -1) start = (int)s.size();
    if (start > (int)s.size()) {
        outside("CXString::FindLast 0x100fd580 (past the string)");
        start = (int)s.size();
    }
    for (int i = start - 1; i >= 0; i--)
        if (s[(size_t)i] == ch) return i;
    return -1;
}

// CGraphicsObject+0x154 and SetPosition(int, int) (vtable 0x64) on the cursor graphic
static bool rawVisible(gfx::Drawable* g) {
    if (auto* i = dynamic_cast<Image*>(g)) return i->visible;
    if (auto* a = dynamic_cast<Animo*>(g)) return a->visible;
    if (auto* t = dynamic_cast<Text*>(g)) return t->visible;
    return g->isVisible();
}

static void setGfxPosition(gfx::Drawable* g, int x, int y) {
    if (auto* i = dynamic_cast<Image*>(g)) {
        // CGraphicsObject::SetPosition 0x100076f8: the point minus the anchor
        i->x = x - i->anchorX;
        i->y = y - i->anchorY;
    } else if (auto* a = dynamic_cast<Animo*>(g)) {
        // CAnimo::SetPosition 0x10003eb3: every frame image at (x, y)
        a->setFramePositions(x, y);
    } else if (auto* t = dynamic_cast<Text*>(g)) {
        t->posX = x;
        t->posY = y;
    }
}

// ---- CUnit6 edit box list ------------------------------------------------------------

static std::map<engine::Engine*, std::weak_ptr<EditBoxUnit>>& units() {
    static std::map<engine::Engine*, std::weak_ptr<EditBoxUnit>> m;
    return m;
}

EditBoxUnit::EditBoxUnit(engine::Engine& eng) : eng_(eng) { eng_.input().addKeyListener(this); }

EditBoxUnit::~EditBoxUnit() {
    eng_.input().removeKeyListener(this);
    units().erase(&eng_);
    for (EditBox6* b : freed) ::operator delete(static_cast<void*>(b));
}

void EditBoxUnit::addFreed(EditBox6* b) {
    std::destroy_at(b);
    freed.push_back(b);
}

bool EditBoxUnit::touchFreed(EditBox6* b, const char* fn) {
    if (freed.empty() || std::find(freed.begin(), freed.end(), b) == freed.end()) return false;
    if (strictMode()) strictCrash(fn);
    if (b == current) current = nullptr;
    boxes.erase(std::remove(boxes.begin(), boxes.end(), b), boxes.end());
    return true;
}

std::shared_ptr<EditBoxUnit> EditBoxUnit::of(engine::Engine& eng) {
    auto& w = units()[&eng];
    if (auto u = w.lock()) return u;
    auto u = std::make_shared<EditBoxUnit>(eng);
    w = u;
    return u;
}

void EditBoxUnit::add(EditBox6* b) { boxes.push_back(b); }

void EditBoxUnit::remove(EditBox6* b) {
    if (b == current) current = nullptr;
    boxes.erase(std::remove(boxes.begin(), boxes.end(), b), boxes.end());
}

void EditBoxUnit::activate(EditBox6* b) {
    if (current && !touchFreed(current, "CUnit6::activateEditBox (the active box risp's ~CMC_EditBox 0x10030100 freed)"))
        current->activate(false);
    if (b && touchFreed(b, "CUnit6::activateEditBox (a box risp's ~CMC_EditBox 0x10030100 freed)")) b = nullptr;
    current = b;
    if (b) b->activate(true);
}

// every CEditBox6 deleted (only the unit's destructor 0x10028fc0 calls it)
void EditBoxUnit::flush() {
    auto self = shared_from_this();
    current = nullptr;
    auto list = boxes;
    boxes.clear();
    for (EditBox6* b : list) {
        // a box risp's ~CMC_EditBox deleted: deleted again
        if (touchFreed(b, "CUnit6::flushEditBoxes (a box risp's ~CMC_EditBox 0x10030100 freed, deleted again)")) continue;
        if (b->owner) b->owner->releaseBox(b);
        // a box riwc's ~CMC_EditBox left in the list
        else std::erase_if(kept, [&](const std::unique_ptr<EditBox6>& p) { return p.get() == b; });
    }
}

int EditBoxUnit::currentIndex() const {
    if (boxes.empty() || !current) return -1;
    for (size_t i = 0; i < boxes.size(); i++)
        if (boxes[i] == current) return (int)i;
    return -1;
}

// the first enabled box after the active one, wrapping; the active one itself does nothing
void EditBoxUnit::next() {
    int cur = currentIndex();
    if (cur <= -1) return;
    // riwc nextEditBox 0x100e7f70 (unreachable in riwc: no EDITBOX in its scripts): the next one, or
    // the first after the last, enabled or not, the current one again when it is alone
    if (engine::game().editBoxOneLine) {
        activate(boxes[cur == (int)boxes.size() - 1 ? 0 : (size_t)cur + 1]);
        return;
    }
    int n = (int)boxes.size(), i = cur;
    do {
        i = i == n - 1 ? 0 : i + 1;
        if (touchFreed(boxes[(size_t)i], "CUnit6::nextEditBox (a box risp's ~CMC_EditBox 0x10030100 freed)")) return;
        if (boxes[(size_t)i]->boxEnabled) {
            if (i != cur) activate(boxes[(size_t)i]);
            return;
        }
    } while (i != cur);
}

void EditBoxUnit::prev() {
    int cur = currentIndex();
    if (cur <= -1) return;
    // riwc prevEditBox 0x100e7fc0 (unreachable in riwc): the one before, or the last after the first
    if (engine::game().editBoxOneLine) {
        activate(boxes[cur == 0 ? boxes.size() - 1 : (size_t)cur - 1]);
        return;
    }
    int i = cur;
    do {
        if (i == 0) i = (int)boxes.size();
        EditBox6* b = boxes[(size_t)i - 1];
        if (touchFreed(b, "CUnit6::prevEditBox (a box risp's ~CMC_EditBox 0x10030100 freed)")) return;
        i--;
        if (b->boxEnabled) {
            if (i != cur) activate(b);
            return;
        }
    } while (i != cur);
}

void EditBoxUnit::onKeyDown(int code) {
    // riu 0x100a4950: a bare return
    if (engine::game().unitKeyDownNothing) return;
    if (code != 0x0f) return;
    auto& in = eng_.input();
    if (in.keyDown(0x2a) || in.keyDown(0x36)) prev();
    else next();
}

// ---- CEditBox6 -------------------------------------------------------------------------

EditBox6::EditBox6(engine::Engine& eng, Container* c, std::shared_ptr<EditBoxUnit> unit,
                   std::shared_ptr<FontCollection> font, gfx::Rect r, int priority, const std::string& t)
    : button(this), eng_(eng), unit_(std::move(unit)), unitRaw_(unit_.get()), font_(std::move(font)) {
    rect = r;
    text = t;
    button.rect = r;
    // a CMultilineText6: setFont 0x10004872, setJustify(rect, LEFT, TOP) 0x100066c2, setText
    // 0x10003fee, Visible(true), SetClippingRect(0, 0, w, h), then the canvas
    label_ = std::make_unique<Text>(c, nullptr);
    // riwc 0x1001dd10: new 0x17c CText6(window, unit) 0x100e0c50, one line
    label_->singleLine = engine::game().editBoxOneLine;
    label_->setFont(font_);
    // riwc 0x1001dd10 (unreachable in riwc): a CText6 (0x100e0c50), setFont, setJustify(rect, LEFT,
    // CENTER) 0x100e1640 (push 0, push 2), setText: one line, centred in the rect's height. the
    // port's label stands in for it with the same justification
    label_->setJustify(r, JLeft, engine::game().editBoxOneLine ? JCenter : JTop);
    label_->setText(text);
    label_->visible = true;
    label_->clip = {0, 0, r.x1 - r.x0, r.y1 - r.y0};
    label_->priority = priority;
    eng_.canvas().put(label_.get(), priority);
    eng_.input().addHotSpot(&button);
    eng_.input().addKeyListener(this);
    // registerMouseListener 0x10007545 at 0x186a1 (0x100a4eb4)
    eng_.input().addMouseListener(this, 0x186a1);
}

// ~CEditBox6 N 0x100a61e0 = W 0x100a69a0: the listeners and the timer go, +0x28 is cleared, then
// every notifier still in +0x78 gets vt 4 onFocusOff(this) (CMC_EditBox's: ONFOCUSOFF), whether
// the box had the focus or not; then the label off the screen and deleted, the button, the array.
// ~CMC_EditBox removes itself first, so only a box deleted under it (the unit's flush) raises it
EditBox6::~EditBox6() {
    eng_.input().removeKeyListener(this);
    eng_.input().removeMouseListener(this);
    active = false;
    eng_.timers().remove(this);
    for (size_t i = 0; i < notifiers.size(); i++) notifiers[i]->onFocusOff(this);
    eng_.input().removeHotSpot(&button);
    label_.reset();
}

// CFontCollection::Height 0x100b4070: the base font's, 0 without one
int EditBox6::fontHeight() const {
    if (!font_) {
        // the dll calls through the null font pointer
        outside("CFontCollection::Height 0x100b4070 (no font)");
        return 0;
    }
    return font_->height();
}

// +0x30, the pointer setCursor 0x10003797 stored; no lookup again. a graphic destroyed since
// (Input::forget reaches the button) is a dangling pointer in the dll
gfx::Drawable* EditBox6::cursor() const {
    if (cursorGone_) {
        if (strictMode()) strictCrash("CEditBox6 +0x30 (cursor graphic destroyed)");
        return nullptr;
    }
    return cursor_;
}

void EditBox6::forgetGraphic(const gfx::Drawable* d) {
    if (cursor_ && cursor_ == d) cursorGone_ = true;
}

std::string EditBox6::verify(unsigned char ch) {
    if (ch == '<') return "@";
    if (ch == '>') return "$";
    return std::string(1, (char)ch);
}

// CFontCollection::getLetterWidth 0x10006d1b asks the base font (0 without one), so a
// collection with no base still counts 2 per letter
int EditBox6::textLength(const std::string& s) const {
    if (!font_) {
        // the dll calls through the null font pointer
        outside("CText6::getLength 0x100d0c50 (no font)");
        return 0;
    }
    if (!font_->base) return 2 * (int)s.size();
    return TextLine::lengthOf(font_->base, s);
}

void EditBox6::setText(const std::string& s) {
    text = s;
    label_->setText(text);
}

// the active flag and the blink timer; no check of the old state
void EditBox6::activate(bool on) {
    active = on;
    if (on) {
        cursorPos = (int)text.size();
        eng_.timers().add(this, 400, [this] { onTimer(); });
        updateCursor();
        for (size_t i = 0; i < notifiers.size(); i++) notifiers[i]->onFocusOn(this);
    } else {
        eng_.timers().remove(this);
        // riu 0x100194a0: the cursor graphic (+0x2c) hidden (vt 0x40 Visible(0)) before notify 2
        if (engine::game().editBoxOffHidesCursor)
            if (gfx::Drawable* c = cursor()) c->setVisible(false);
        for (size_t i = 0; i < notifiers.size(); i++) notifiers[i]->onFocusOff(this);
    }
}

// +0x7e, CButton::Enable on the button, and an active box loses the focus either way
void EditBox6::enable(bool on) {
    boxEnabled = on;
    // CButton::Enable 0x1000393b (vtable 0x30 of +0x6c, no graphics): off ends the active cursor
    // and clears +0x6d, then CHotSpot::Enable 0x10004a8e ends it again for an enabled, not
    // focused hotspot with the cursor flag (+0x31) going off
    button.btnEnabled = on;
    if (!on) eng_.input().endActiveCursor();
    if (button.enabled && !on && !button.focused && button.cursorEnabled) eng_.input().endActiveCursor();
    button.enabled = on;
    if (!active) return;
    active = false;
    eng_.timers().remove(this);
    for (size_t i = 0; i < notifiers.size(); i++) notifiers[i]->onFocusOff(this);
}

void EditBox6::setVisibility(bool on) {
    // riu 0x100a4950: a bare return
    if (engine::game().editBoxVisibilityNothing) return;
    label_->visible = on;
}

// CText6::setColor 0x1000245f + Invalidate
void EditBox6::setColor(int c) {
    if (engine::game().editBoxColorAsCode) {
        // riu 0x10019e50: CText6::setText (0x10099680) of the box's text (+0x48), or of sprintf("<COLOR%d>", c)
        // (0x100f2344) + it + "<COLOR0>" (0x100f2338)
        if (c == 0) label_->setText(text);
        else label_->setText("<COLOR" + std::to_string(c) + ">" + text + "<COLOR0>");
        return;
    }
    color = c;
    label_->setColor(c);
    label_->color = (uint16_t)label_->colorRaw;
}

// setCursor 0x10003797: +0x30 = the graphic, nothing else
void EditBox6::setCursor(gfx::Drawable* g, const std::string& name) {
    cursor_ = g;
    cursorName_ = name;
    cursorGone_ = false;
}

void EditBox6::setCursorPos(int p) {
    cursorPos = p;
    updateCursor();
}

// CRefreshScreen::SetPriority on the text
void EditBox6::setPriority(int p) { eng_.canvas().setPriority(label_.get(), p); }

void EditBox6::layoutLabel() {
    // riwc setPosition 0x1001ed90: CText6::setJustify(rect, LEFT, CENTER)
    label_->setJustify(rect, JLeft, engine::game().editBoxOneLine ? JCenter : JTop);
    label_->clip = {0, 0, rect.x1 - rect.x0, rect.y1 - rect.y0};
}

// setJustify(rect, LEFT, TOP), SetClippingRect(0, 0, w, h), CButton::SetActiveRect, updateCursor
void EditBox6::setRect(gfx::Rect r) {
    rect = r;
    layoutLabel();
    button.rect = rect;
    updateCursor();
}

// the size is kept
void EditBox6::setPosition(int x, int y) { setRect({x, y, rect.x1 - rect.x0 + x, rect.y1 - rect.y0 + y}); }

void EditBox6::move(int dx, int dy) { setPosition(rect.x0 + dx, rect.y0 + dy); }

void EditBox6::addNotifier(EditBoxNotifier* n) {
    if (std::find(notifiers.begin(), notifiers.end(), n) == notifiers.end()) notifiers.push_back(n);
}

// notify N 0x100a52b0 / W 0x100a5a70: the count re-read each pass; 1..5 vt 0 .. 0x10 with the box
void EditBox6::notify(int event) {
    for (size_t i = 0; i < notifiers.size(); i++) {
        EditBoxNotifier* n = notifiers[i];
        switch (event) {
        case 1: n->onFocusOn(this); break;
        case 2: n->onFocusOff(this); break;
        case 3: n->onChanged(this); break;
        case 4: n->onEnter(this); break;
        case 5: n->onEsc(this); break;
        default: break;
        }
    }
}

void EditBox6::removeNotifier(EditBoxNotifier* n) {
    notifiers.erase(std::remove(notifiers.begin(), notifiers.end(), n), notifiers.end());
}

// the cursor sits after the text of its line ('|' breaks), lines (font height - 4) apart;
// past the right edge it stays where it was
void EditBox6::updateCursor() {
    gfx::Drawable* c = cursor();
    if (!c) return;
    if (engine::game().editBoxOneLine) {
        // riwc 0x1001dbc0 (unreachable in riwc: no EDITBOX in its scripts): one line, no '|' breaks.
        // the cursor's Height (vt 0xc8) sets y = rect bottom (+0x44) - height - 5; x the rect left
        // (+0x38) for a cursor at 0, else plus CText6::getLength 0x100e15c0 of Left(cursor) while that
        // stays left of the rect right (+0x40). invalidated (vt 0x104) before and after
        const int y = rect.y1 - c->gfxHeight() - 5;
        if (cursorPos <= 0) {
            setGfxPosition(c, rect.x0, y);
        } else {
            int w = textLength(xLeft(text, cursorPos));
            if (w + rect.x0 < rect.x1) setGfxPosition(c, rect.x0 + w, y);
        }
        return;
    }
    if (cursorPos > 0) {
        int bar = xFindLast(text, '|', cursorPos);
        int w = textLength(xMid(text, bar + 1, cursorPos));
        int lines = (int)std::count(text.begin(), text.end(), '|');
        if (rect.x0 + w < rect.x1) setGfxPosition(c, rect.x0 + w, (fontHeight() - 4) * lines + rect.y0 + 1);
    } else {
        setGfxPosition(c, rect.x0, rect.y0 + 1);
    }
}

void EditBox6::onTimer() {
    if (gfx::Drawable* c = cursor()) c->setVisible(!rawVisible(c));
}

void EditBox6::onKeyDown(int code) {
    // riwc 0x1001e370 (unreachable in riwc): enabled (+0x29) and active (+0x28), no read only flag
    const bool riwc = engine::game().editBoxOneLine;
    if (!boxEnabled || !active || (readOnly && !riwc)) return;
    int len = (int)text.size();
    switch (code) {
    case 0xcb:  // LEFT
        if (cursorPos > 0) {
            cursorPos--;
            updateCursor();
        }
        break;
    case 0xcd:  // RIGHT
        if (cursorPos < len) {
            cursorPos++;
            updateCursor();
        }
        break;
    case 0xc7:  // HOME
        if (cursorPos > 0) {
            cursorPos = 0;
            updateCursor();
        }
        break;
    case 0xcf:  // END
        if (cursorPos < len) {
            cursorPos = len;
            updateCursor();
        }
        break;
    case 0xd3: {  // DELETE
        if (cursorPos >= len) break;
        std::string t;
        if (cursorPos > 0) t = xLeft(text, cursorPos);
        if (cursorPos < len - 1) t += xRight(text, cursorPos + 1);
        text = t;
        label_->setText(text);
        updateCursor();
        break;
    }
    case 0x0e: {  // BACKSPACE
        if (cursorPos <= 0) break;
        std::string t = xLeft(text, cursorPos - 1);
        t += xRight(text, cursorPos);
        cursorPos--;
        text = t;
        label_->setText(text);
        updateCursor();
        break;
    }
    case 0x1c:  // ENTER: a line break at the end (not at the cursor), then ONENTER
        // riwc: notify(4) only
        if (!noNewLine && !riwc) {
            text += "|";
            cursorPos++;
            label_->setText(text);
            updateCursor();
        }
        for (size_t i = 0; i < notifiers.size(); i++) notifiers[i]->onEnter(this);
        break;
    case 0x01:  // ESC
        for (size_t i = 0; i < notifiers.size(); i++) notifiers[i]->onEsc(this);
        break;
    default:
        break;
    }
}

// the letter goes in at the cursor (a cursor on the last letter appends after it); a line
// grown past the rect width breaks at its last space, or before the new letter, unless
// ENABLENL(FALSE), then the letter is dropped
void EditBox6::onChar(unsigned char ch) {
    if (engine::game().editBoxOneLine) {
        // riwc 0x1001e8c0 (unreachable in riwc): enabled and active; the letter as typed (no
        // verify) at the cursor, the same three cases; kept when getLength of the whole text is not
        // above the rect width (cursor + 1, setText, updateCursor, notify 3), else dropped
        if (!boxEnabled || !active) return;
        std::string s(1, (char)ch), t;
        int len = (int)text.size();
        if (cursorPos == 0) t = s + text;
        else if (cursorPos == len - 1) t = text + s;
        else t = xLeft(text, cursorPos) + s + xRight(text, cursorPos);
        // riu 0x10019a50: no width test, the letter is always kept
        if (!engine::game().editBoxCharNoWidth && textLength(t) > rect.x1 - rect.x0) return;
        cursorPos++;
        text = t;
        label_->setText(text);
        updateCursor();
        notify(3);
        return;
    }
    if (readOnly || !boxEnabled || !active) return;
    std::string s = verify(ch);
    std::string t;
    int len = (int)text.size();
    if (cursorPos == 0) t = s + text;
    else if (cursorPos == len - 1) t = text + s;
    else t = xLeft(text, cursorPos) + s + xRight(text, cursorPos);
    int bar = xFindLast(t, '|', -1);
    std::string line = bar > -1 ? xRight(t, bar + 1) : t;
    if (textLength(line) <= rect.x1 - rect.x0) {
        cursorPos++;
        text = t;
    } else {
        if (noNewLine) return;
        int sp = xFindLast(t, ' ', -1);
        int cut = (int)t.size() - 1;
        if (sp > bar) cut = sp + 1;
        cursorPos += 2;
        text = xLeft(t, cut) + "|" + xRight(t, cut);
    }
    label_->setText(text);
    updateCursor();
    for (size_t i = 0; i < notifiers.size(); i++) notifiers[i]->onChanged(this);
}

bool EditBox6::onClick(int button, int x, int y) {
    if (button != 0) return false;
    if (!rect.contains(x, y)) unitRaw_->activate(nullptr);
    return false;
}

void EditBox6::onControlAction() {
    if (!active) unitRaw_->activate(this);
}

// CHotSpotButton::OnLButtonDown -> CButton::OnClick (onControlClicked is a no-op for the box)
int EditButton::onLButtonDown(int, int) { return btnEnabled ? 1 : 0; }

// CHotSpotButton::OnLButtonUp: released, then the action
int EditButton::onLButtonUp(int, int) {
    if (!btnEnabled) return 0;
    owner_->onControlAction();
    return 1;
}

void EditButton::forget(const gfx::Drawable* d) {
    HotSpot::forget(d);
    owner_->forgetGraphic(d);
}

// ---- CMC_EditBox -------------------------------------------------------------------------

EditBox::EditBox(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "", TEditBox) {
    // CMC_EditBox(container) 0x10001749: a "temp" object with no box
    if (!e) return;
    std::string rectStr = e->get("RECT");
    int priority = e->getInt("PRIORITY");
    gfx::Rect r;
    if (gfx::Drawable* g = graphicsObject(c, rectStr)) r = g->boundingBox();
    // N 0x10056d59 (stub 0x100032c9): no graphics object, CMElement::getPropertyRectValue (", \n\r", elements 0..3)
    else r = propertyRect(e, "RECT");
    std::string text = e->get("TEXT");
    fontName = e->get("FONT");
    // CMC_Font::getFont 0x1005e590 on what getObject found: no FONT object is a null read
    auto* fo = c ? dynamic_cast<Font*>(c->getObject(fontName)) : nullptr;
    if (!fo && strictMode()) strictCrash("CMC_Font::getFont 0x1005e590 (FONT not found)");
    cursorName = e->get("CURSOR");
    gfx::Drawable* cur = graphicsObject(c, cursorName);
    if (auto* en = eng()) {
        auto unit = EditBoxUnit::of(*en);
        box_ = std::make_unique<EditBox6>(*en, c, unit, fo ? fo->fonts : nullptr, r, priority, text);
        box_->owner = this;
        unit->add(box_.get());
        box_->addNotifier(this);
        if (cur) box_->setCursor(cur, cursorName);
    }
    initHandlers(c, e);
}

EditBox::~EditBox() {
    // risp ~CMC_EditBox 0x10030100 (editbox_risp.cpp)
    if (auto d = engine::game().editBoxDtor) d(*this);
    // riwc ~CMC_EditBox 0x1006bb80 (unreachable in riwc: no EDITBOX in its scripts): removeNotifier 0x1001ece0
    // only. no removeEditBox from the default unit and no delete of +0x50 (rikn / rikwa 0x10057030 do both): the
    // box stays in the unit's list, drawn and fed keys, with no notifier, until the unit's flush deletes it
    if (engine::game().editBoxDtorKeepsBox && box_) {
        box_->removeNotifier(this);
        box_->owner = nullptr;
        if (auto u = box_->takeUnit()) u->kept.push_back(std::move(box_));
    }
    leaked_.push_back(std::move(box_));
    for (auto& b : leaked_) {
        if (!b) continue;
        b->removeNotifier(this);
        auto unit = b->unit();
        if (unit) unit->remove(b.get());
        b.reset();
    }
}

void EditBox::releaseBox(EditBox6* b) {
    if (box_.get() == b) box_.reset();
    std::erase_if(leaked_, [&](const std::unique_ptr<EditBox6>& p) { return p.get() == b; });
}

// CMC_EditBox::serialize 0x100573e0. storing: FONT name, the box's rect (getBoundingRect
// 0x1000562d), its text (getText 0x100012c6), CURSOR name. loading reads nothing: it writes the
// FONT name, a zero rect, "" and the CURSOR name to the archive, then asks the default unit
// (vtable 0x8c, addEditBox 0x10003a76) for a new box with the FONT's collection, a zero rect,
// priority 0 and no text; the old box is not freed, the object becomes its notifier and the
// CURSOR graphic is set when it exists
void EditBox::serialize(XArchive& ar) {
    if (ar.storing) {
        ar.putString(fontName);
        if (!box_) {
            // getEditBox after flushEditBoxes: a freed CEditBox6
            if (strictMode()) strictCrash("CMC_EditBox::serialize 0x100573e0 (no edit box)");
            ar.putRect({});
            ar.putString("");
        } else {
            ar.putRect(box_->boundingRect());
            ar.putString(box_->getText());
        }
        ar.putString(cursorName);
        return;
    }
    ar.putString(fontName);
    ar.putRect({});
    ar.putString("");
    ar.putString(cursorName);
    auto* fo = container_ ? dynamic_cast<Font*>(container_->getObject(fontName)) : nullptr;
    if (!fo && strictMode()) strictCrash("CMC_Font::getFont 0x1005e590 (FONT not found)");
    auto* en = eng();
    if (!en) return;
    auto unit = EditBoxUnit::of(*en);
    if (box_) leaked_.push_back(std::move(box_));
    box_ = std::make_unique<EditBox6>(*en, container_, unit, fo ? fo->fonts : nullptr, gfx::Rect{}, 0, "");
    box_->owner = this;
    unit->add(box_.get());
    box_->addNotifier(this);
    if (gfx::Drawable* cur = graphicsObject(container_, cursorName)) box_->setCursor(cur, cursorName);
}

engine::Engine* EditBox::eng() const { return container_ ? container_->engine() : nullptr; }

std::vector<std::string> EditBox::signalNames() const {
    return {"ONINIT", "ONDONE", "ONSIGNAL", "ONFOCUSON", "ONFOCUSOFF", "ONCHANGED", "ONENTER", "ONESC"};
}

// the +0x34 flag of that list name (onFocusOn 0x100044e9 and the others test it)
bool EditBox::hasSignal(const std::string& sig) const { return signalFlag(sig); }

void EditBox::onFocusOn(EditBox6*) {
    if (hasSignal("ONFOCUSON")) onSignal("ONFOCUSON");
}

void EditBox::onFocusOff(EditBox6*) {
    if (hasSignal("ONFOCUSOFF")) onSignal("ONFOCUSOFF");
}

void EditBox::onChanged(EditBox6*) {
    if (hasSignal("ONCHANGED")) onSignal("ONCHANGED");
}

void EditBox::onEnter(EditBox6*) {
    if (hasSignal("ONENTER")) onSignal("ONENTER");
}

void EditBox::onEsc(EditBox6*) {
    if (hasSignal("ONESC")) onSignal("ONESC");
}

// CMC_EditBox_Runner::run 0x10004426
Value EditBox::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    static const char* const kMethods[] = {"SETTEXT", "GETTEXT",     "ACTIVE",    "DEACTIVE", "ENABLE",
                                           "DISABLE", "ADDTEXT",     "MOVE",      "SETPOSITION", "SETPRIORITY",
                                           "SETCURSORPOS", "SETRECT", "SETCOLOR", "SETREADONLY", "ENABLENL"};
    bool mine = false;
    for (const char* k : kMethods) mine = mine || m == k;
    if (!mine) return Object::call(ctx, m, a);
    EditBox6* b = box_.get();
    if (!b) {
        // the dll goes on with the freed CEditBox6
        if (strictMode()) strictCrash("CMC_EditBox::getEditBox 0x10057120 (box flushed)");
        return m == "GETTEXT" ? Value::ofStr("") : Value{};
    }
    // CMC_Runner::getParameter 0x1007e540 reads past the argument vector when one is missing
    auto need = [&](size_t i) {
        if (i >= a.size() && strictMode()) strictCrash("CMC_Runner::getParameter 0x1007e540 (missing argument)");
    };
    auto argInt = [&](size_t i) { return need(i), i < a.size() ? a[i].toInt() : 0; };
    auto argStr = [&](size_t i) { return need(i), i < a.size() ? a[i].toStr() : std::string(); };
    auto argBool = [&](size_t i) { return need(i), i < a.size() && a[i].toBool(); };

    if (m == "SETTEXT") return b->setText(argStr(0)), Value{};  // 0x1000276b
    if (m == "GETTEXT") return Value::ofStr(b->getText());      // 0x100078b5
    // ACTIVE 0x10005f79 / DEACTIVE 0x1000201d: activate() itself, the unit is not told
    if (m == "ACTIVE") return b->activate(true), Value{};
    if (m == "DEACTIVE") return b->activate(false), Value{};
    if (m == "ENABLE") return b->enable(true), Value{};    // 0x10002dba
    if (m == "DISABLE") return b->enable(false), Value{};  // 0x10002563
    if (m == "ADDTEXT") {
        // 0x10002315: setText(getText() + arg)
        std::string s = argStr(0);
        b->setText(b->getText() + s);
        return {};
    }
    if (m == "MOVE") {
        // 0x1000658c: vtable 0x2c move
        int dx = argInt(0), dy = argInt(1);
        b->move(dx, dy);
        return {};
    }
    if (m == "SETPOSITION") {
        // 0x10004318: vtable 0x28 setPosition
        int x = argInt(0), y = argInt(1);
        b->setPosition(x, y);
        return {};
    }
    if (m == "SETPRIORITY") return b->setPriority(argInt(0)), Value{};    // 0x10005529
    if (m == "SETCURSORPOS") return b->setCursorPos(argInt(0)), Value{};  // 0x100022cf
    if (m == "SETRECT") {
        // 0x10004e8a
        int x0 = argInt(0), y0 = argInt(1), x1 = argInt(2), y1 = argInt(3);
        b->setRect({x0, y0, x1, y1});
        return {};
    }
    if (m == "SETCOLOR") {
        // 0x100063de (N 0x10057ba0 / W 0x10058020): the window depth (+0x5c +0x70 +0x48) 15
        // packs 555 with every channel masked, else 565 with r only cut by the short
        int r = argInt(0), g = argInt(1), bl = argInt(2);
        auto* en = eng();
        b->setColor(en && en->canvas().bpp == 15 ? packColor15(r, g, bl) : packColor(r, g, bl));
        return {};
    }
    if (m == "SETREADONLY") return b->readOnly = argBool(0), Value{};  // 0x1000607d: +0x7c
    if (m == "ENABLENL") return b->noNewLine = !argBool(0), Value{};   // 0x100039f4: +0x7d = !arg
    return Object::call(ctx, m, a);
}

}
