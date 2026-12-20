#pragma once
// EDITBOX: CMC_EditBox over a CEditBox6 (a CMultilineText6 in RECT, a CButton over the same
// rect, an optional blinking CURSOR graphic) kept in the default unit's edit box list (CUnit6)
#include "engine/input.h"
#include "gfx/surface.h"
#include "objects/archive.h"
#include "objects/object.h"

#include <memory>

namespace bloomoo::engine {
class Engine;
}

namespace bloomoo::objects {

class Text;
class FontCollection;
class EditBox6;
class EditBox;

// CEditBoxNotifier vtable 0x101950f8: focus on, focus off, changed, enter, esc
class EditBoxNotifier {
public:
    virtual ~EditBoxNotifier() = default;
    virtual void onFocusOn(EditBox6*) {}
    virtual void onFocusOff(EditBox6*) {}
    virtual void onChanged(EditBox6*) {}
    virtual void onEnter(EditBox6*) {}
    virtual void onEsc(EditBox6*) {}
};

// CUnit6 +0x90 edit box list, +0x94 the active one; one per engine like the default unit
class EditBoxUnit : public engine::KeyListener, public std::enable_shared_from_this<EditBoxUnit> {
public:
    explicit EditBoxUnit(engine::Engine& eng);
    ~EditBoxUnit() override;
    // CMC_Scene::getDefUnit: made with the first edit box, gone with the last
    static std::shared_ptr<EditBoxUnit> of(engine::Engine& eng);

    void add(EditBox6* b);       // the list part of addEditBox 0x10003a76
    void remove(EditBox6* b);    // removeEditBox 0x100020fe
    void activate(EditBox6* b);  // activateEditBox 0x10004688
    void flush();                // flushEditBoxes 0x100046a1
    int currentIndex() const;    // getCurrentEditBoxIndex 0x100061ae
    void next();                 // nextEditBox 0x100052f9
    void prev();                 // prevEditBox 0x1000699c
    // CUnit6::onKeyDown 0x10003887: TAB goes to the next box, with a shift held to the previous
    void onKeyDown(int code) override;

    std::vector<EditBox6*> boxes;
    EditBox6* current = nullptr;
    // the boxes riwc's ~CMC_EditBox 0x1006bb80 leaves in the list; flush deletes them. they do not hold the unit:
    // the port's unit goes with the last live box (the dll's CUnit6 is the scene's and stays) and takes them along
    std::vector<std::unique_ptr<EditBox6>> kept;
    // the boxes risp's ~CMC_EditBox 0x10030100 deleted while they stay in +0x90 (and +0x94 when active): destroyed,
    // their memory held until the unit goes so no new box takes the address. empty for the other games
    std::vector<EditBox6*> freed;
    // b destroyed and kept in freed (editbox_risp.cpp)
    void addFreed(EditBox6* b);
    // the unit reads a freed box (its memory, or a call through its vtable): a strict stop; otherwise it leaves the
    // list (and +0x94). true when b was one
    bool touchFreed(EditBox6* b, const char* fn);

private:
    engine::Engine& eng_;
};

// the CButton at +0x6c (CHotSpotButton enabled from the start, no graphics), action on release
class EditButton : public engine::HotSpot {
public:
    explicit EditButton(EditBox6* owner) : owner_(owner) { enabled = true; }
    bool btnEnabled = true;  // CControl+0x1c
    int onLButtonDown(int x, int y) override;
    int onLButtonUp(int x, int y) override;
    // a destroyed graphics object: the box's cursor pointer goes stale
    void forget(const gfx::Drawable* d) override;

private:
    EditBox6* owner_;
};

class EditBox6 : public engine::KeyListener, public engine::MouseListener {
public:
    // CEditBox6::CEditBox6 0x10004ac5 (window, unit, font, rect, priority, text)
    EditBox6(engine::Engine& eng, Container* c, std::shared_ptr<EditBoxUnit> unit,
             std::shared_ptr<FontCollection> font, gfx::Rect rect, int priority, const std::string& text);
    ~EditBox6() override;  // 0x10007a95

    void setText(const std::string& s);  // 0x100011c2
    const std::string& getText() const { return text; }  // 0x100012c6
    void activate(bool on);              // 0x1000211c
    void enable(bool on);                // 0x10004313
    void setVisibility(bool on);         // 0x100022d9
    void setColor(int c);                // 0x100027ed
    void setCursor(gfx::Drawable* g, const std::string& name);  // 0x10003797
    void forgetGraphic(const gfx::Drawable* d);
    void setCursorPos(int p);            // N 0x1001e450 / W 0x1001e7a0 (stub 0x10006ad7)
    void setPriority(int p);             // 0x100050ec
    void setRect(gfx::Rect r);           // 0x100073e2
    void setPosition(int x, int y);      // 0x100076d0
    void move(int dx, int dy);           // 0x100052a4
    gfx::Rect boundingRect() const { return rect; }  // getBoundingRect 0x1000562d
    void setMaxLen(int) {}               // N 0x100a5080 / W 0x100a5840 (stub 0x100073ab), an empty body
    void addNotifier(EditBoxNotifier* n);     // 0x10006401
    void removeNotifier(EditBoxNotifier* n);  // 0x1000752c
    // notify N 0x100a52b0 / W 0x100a5a70 (event): every notifier of +0x78, event 1..5 its vt 0, 4,
    // 8, 0xc, 0x10 (focus on, off, changed, enter, esc), any other nothing. unreachable in
    // RiKN/RiKwA: no reference but the export table
    void notify(int event);
    // verify 0x1000655a: '<' is stored as '@', '>' as '$' (findLetter maps them back)
    static std::string verify(unsigned char ch);
    // CText6::getLength 0x10002e7d with the collection: letter widths plus 2 each
    int textLength(const std::string& s) const;

    // CKeyListener: onKeyDown 0x10003085 (DirectInput codes), onChar 0x10004093
    void onKeyDown(int code) override;
    void onChar(unsigned char ch) override;
    // CTimerNotificator: onTimer 0x1000706d, the cursor blink every 400 ms
    void onTimer();
    // CMouseListener::onClick(CXPoint) 0x10007af4: a click outside drops the unit's active box
    bool onClick(int button, int x, int y) override;
    // CControlNotifier::onControlAction 0x10002d74: an inactive box asks the unit for the focus
    void onControlAction();

    std::string text;          // +0x4c
    gfx::Rect rect;            // +0x38
    bool active = false;       // +0x28
    int cursorPos = 0;         // +0x2c
    bool readOnly = false;     // +0x7c
    bool noNewLine = false;    // +0x7d
    bool boxEnabled = true;    // +0x7e
    int color = 0;
    EditButton button;         // +0x6c
    Text* label() { return label_.get(); }
    gfx::Drawable* cursor() const;
    std::vector<EditBoxNotifier*> notifiers;  // +0x78
    EditBox* owner = nullptr;
    EditBoxUnit* unit() const { return unitRaw_; }
    // a box riwc's ~CMC_EditBox left to its unit: the unit holds it, it no longer holds the unit
    std::shared_ptr<EditBoxUnit> takeUnit() { return std::move(unit_); }

private:
    template <class T>
    friend struct engine::state::StateIo;
    void updateCursor();  // 0x10006d3e
    void layoutLabel();   // CMultilineText6::setJustify(rect, LEFT, TOP) + clipping rect
    int fontHeight() const;
    engine::Engine& eng_;
    std::shared_ptr<EditBoxUnit> unit_;
    EditBoxUnit* unitRaw_;  // stays when takeUnit gives unit_ up: the unit then owns this box
    std::shared_ptr<FontCollection> font_;  // +0x70, CMC_Font::getFont
    std::unique_ptr<Text> label_;  // +0x74
    gfx::Drawable* cursor_ = nullptr;  // +0x30
    std::string cursorName_;
    bool cursorGone_ = false;  // the graphic at +0x30 was destroyed (dangling in the dll)
};

class EditBox : public Object, public EditBoxNotifier {
public:
    // CMC_EditBox::CMC_EditBox 0x10002b76
    EditBox(Container* c, const script::CnvElement* e);
    ~EditBox() override;  // 0x100012d5
    std::vector<std::string> signalNames() const override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    // getEditBox 0x10006a4b; null after the unit flushed its boxes
    EditBox6* box() { return box_.get(); }
    void releaseBox(EditBox6* b);
    // risp's ~CMC_EditBox 0x10030100 (editbox_risp.cpp, through game().editBoxDtor)
    friend void editBoxDtorRisp(EditBox& b);

    void onFocusOn(EditBox6*) override;   // 0x100044e9
    void onFocusOff(EditBox6*) override;  // 0x10006f6e
    void onChanged(EditBox6*) override;   // 0x1000233d
    void onEnter(EditBox6*) override;     // 0x10004c23
    void onEsc(EditBox6*) override;       // 0x10007027

    // CMC_EditBox::serialize 0x10004db8 (save games); CMC_Object::serialize 0x100016bd (name and
    // behaviour table) is not part of the rewrite and is not written
    void serialize(XArchive& ar);
    // vt 0x98: CMC_Object::serialize 0x100016bd first, then the body above
    void archive(XArchive& ar) override {
        serializeBase(ar);
        serialize(ar);
    }

    std::string fontName;    // +0x54
    std::string cursorName;  // +0x64

private:
    template <class T>
    friend struct engine::state::StateIo;
    // CMC_Object+0x34 flags: a behaviour for the signal (or a ^ variant) exists
    bool hasSignal(const std::string& sig) const;
    engine::Engine* eng() const;
    std::unique_ptr<EditBox6> box_;  // +0x50
    // boxes the loading branch of serialize replaced without freeing (they stay in the unit)
    std::vector<std::unique_ptr<EditBox6>> leaked_;
};

}
