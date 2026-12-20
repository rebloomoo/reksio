// INPT of a save state (state/registry.h): the mouse, the keys, the cursor, the queues of this pass and the default
// unit; and what points at objects, as names: the scene's dragged name and a drag in progress
// (CUnit6 +0x34, the target +0x4c as its BUTTON's path, the dragged graphic +0x50), the hot spots in the list's
// order (CHotSpot's static list: findAt keeps the first of equal priority), the mouse listeners (CWindow +0xa0)
// with their priorities and the key listeners, in order, and for every ANIMO, IMAGE, CANVAS and PATTERN its mouse
// part: listening (in the list), the focus byte (the dll keeps it over a click, only a move outside clears it),
// ASBUTTON and its cursor flag. the lists' order is history (ADDBEHAVIOUR registers a listener when it comes), so
// it is put back, not compared. a name is the object's path; "@unit" the default unit, "@editunit" its edit box
// part, "@editbox PATH" an EDITBOX's CEditBox6, "@edit PATH" that box's button. a listener or hot spot of no
// script object (a switch button's, risp's unit buttons) refuses the save.
// last the unit's +0x8c cursor object, as a graphics object's id.
// a game's keyboard model is its own GAME block (keyboard_state_<game>.cpp).
// LoadCtx::releaseHeld (a real load): every key and button the state holds is let go as the device tells it, an
// up through Input::key / mouseButton, so each game's own path makes its signals in the next pass
#include "engine/input.h"
#include "engine/runtime.h"
#include "engine/state/registry.h"
#include "objects/animo.h"
#include "objects/button.h"
#include "objects/editbox.h"
#include "objects/gfx_state.h"
#include "objects/gfxref.h"
#include "objects/image.h"

namespace bloomoo::engine::state {

template <>
struct StateIo<Input> {
    static void rect(Writer& w, const gfx::Rect& r) {
        for (int v : {r.x0, r.y0, r.x1, r.y1}) w.i32(v);
    }
    static gfx::Rect rect(Reader& r) {
        gfx::Rect x;
        x.x0 = r.i32(), x.y0 = r.i32(), x.x1 = r.i32(), x.y1 = r.i32();
        return x;
    }
    static void ints(Writer& w, const std::vector<int>& v) {
        w.u32((uint32_t)v.size());
        for (int x : v) w.i32(x);
    }
    static std::vector<int> ints(Reader& r) {
        std::vector<int> v;
        uint32_t n = r.u32();
        for (uint32_t i = 0; i < n && !r.bad; i++) v.push_back(r.i32());
        return v;
    }
    // what the start makes and no field here holds, as a text to tell a change by
    // every hot spot and listener an object of the tree answers for, under its name
    struct Names {
        std::vector<std::pair<std::string, HotSpot*>> hot;
        std::vector<std::pair<std::string, MouseListener*>> mouse;
        std::vector<std::pair<std::string, KeyListener*>> key;
        template <class T>
        static std::string of(const std::vector<std::pair<std::string, T*>>& v, const T* p) {
            for (auto& [name, x] : v)
                if (x == p) return name;
            return {};
        }
        template <class T>
        static T* at(const std::vector<std::pair<std::string, T*>>& v, const std::string& name) {
            for (auto& [n, x] : v)
                if (n == name) return x;
            return nullptr;
        }
    };
    static Names names(Ctx& c, Input& in) {
        Names n;
        n.mouse.push_back({"@unit", &in.unit_});
        for (auto& [path, o] : c.index.list) {
            if (auto* h = dynamic_cast<HotSpot*>(o)) n.hot.push_back({path, h});
            if (auto* m = dynamic_cast<MouseListener*>(o)) n.mouse.push_back({path, m});
            if (auto* k = dynamic_cast<KeyListener*>(o)) n.key.push_back({path, k});
            auto* e = dynamic_cast<objects::EditBox*>(o);
            if (objects::EditBox6* b = e ? e->box() : nullptr) {
                n.hot.push_back({"@edit " + path, &b->button});
                n.mouse.push_back({"@editbox " + path, b});
                n.key.push_back({"@editbox " + path, b});
                if (Names::of<KeyListener>(n.key, b->unit()).empty()) n.key.push_back({"@editunit", b->unit()});
            }
        }
        return n;
    }

    // the mouse part of an ANIMO (+0x60..+0x64), an IMAGE (+0x64..+0x67), a CANVAS or PATTERN (+0x54.. / +0x50..)
    struct MousePart {
        bool* listening = nullptr;
        bool* focus = nullptr;
        bool* asButton = nullptr;
        bool* cursor = nullptr;
    };
    static MousePart mousePart(objects::Object* o) {
        if (auto* a = dynamic_cast<objects::Animo*>(o)) return {&a->listening, &a->focused, &a->asButton, &a->activeCursor};
        if (auto* i = dynamic_cast<objects::Image*>(o)) return {&i->listening, &i->hover, &i->asButton, &i->activeCursor};
        if (auto* g = dynamic_cast<objects::GfxButton*>(o)) return {&g->listening, &g->focused, &g->asButton, &g->cursor};
        return {};
    }

    static void saveLinks(SaveCtx& c, Writer& w, Input& in) {
        const Unit& u = in.unit_;
        const Names n = names(c, in);
        w.str(u.draggedName);
        w.flag(u.dragging);
        std::string target;
        if (u.target)
            for (auto& [path, o] : c.index.list)
                if (dynamic_cast<DragTarget*>(o) == u.target) target = path;
        if (u.target && target.empty()) c.notSerialized("a drag whose target is no BUTTON of the tree (Unit +0x4c)");
        w.str(target);
        putGfx(c, w, u.dragged, "the dragged graphic (Unit +0x50)");
        w.u32((uint32_t)in.hotspots_.size());
        for (const HotSpot* h : in.hotspots_) {
            std::string name = Names::of<HotSpot>(n.hot, h);
            if (name.empty()) c.notSerialized("a hot spot of no script object (a switch button's, a unit button's)");
            w.str(name);
        }
        w.u32((uint32_t)in.mouseListeners_.size());
        for (auto& e : in.mouseListeners_) {
            std::string name = Names::of<MouseListener>(n.mouse, e.l);
            if (name.empty()) c.notSerialized("a mouse listener of no script object");
            w.str(name);
            w.i32(e.priority);
        }
        w.u32((uint32_t)in.keyListeners_.size());
        for (const KeyListener* k : in.keyListeners_) {
            std::string name = Names::of<KeyListener>(n.key, k);
            if (name.empty()) c.notSerialized("a key listener of no script object (a unit button's key)");
            w.str(name);
        }
        w.u32((uint32_t)in.pollers_.size());
        Writer parts;
        uint32_t count = 0;
        for (auto& [path, o] : c.index.list)
            if (MousePart p = mousePart(o); p.listening) {
                parts.str(path);
                parts.flag(*p.listening), parts.flag(*p.focus), parts.flag(*p.asButton), parts.flag(*p.cursor);
                count++;
            }
        w.u32(count);
        w.raw(parts.b.data(), parts.b.size());
    }

    static void loadLinks(LoadCtx& c, Reader& r, Input& in) {
        Unit& u = in.unit_;
        const Names n = names(c, in);
        u.draggedName = r.str();
        u.dragging = r.flag();
        std::string target = r.str();
        u.target = target.empty() ? nullptr : dynamic_cast<DragTarget*>(c.object(target));
        u.dragged = getGfx(c, r);
        if (u.dragging) u.canvas = &c.rt.canvas();
        // the hot spots: the start's, in the saved order
        std::vector<HotSpot*> hot;
        for (uint32_t i = 0, k = r.u32(); i < k && !r.bad; i++) {
            std::string name = r.str();
            if (HotSpot* h = Names::at(n.hot, name)) hot.push_back(h);
            else if (!r.bad) c.notSerialized("a hot spot the started game does not have (" + name + ")");
        }
        std::vector<Input::ListenerEntry> mouse;
        std::vector<std::string> mouseNames;
        for (uint32_t i = 0, k = r.u32(); i < k && !r.bad; i++) {
            std::string name = r.str();
            int priority = r.i32();
            if (MouseListener* l = Names::at(n.mouse, name)) mouse.push_back({l, priority}), mouseNames.push_back(name);
            else if (!r.bad) c.notSerialized("a mouse listener the started game does not have (" + name + ")");
        }
        std::vector<KeyListener*> keys;
        for (uint32_t i = 0, k = r.u32(); i < k && !r.bad; i++) {
            std::string name = r.str();
            if (KeyListener* l = Names::at(n.key, name)) keys.push_back(l);
            else if (!r.bad) c.notSerialized("a key listener the started game does not have (" + name + ")");
        }
        uint32_t pollers = r.u32();
        if (r.bad) return;
        auto same = [](auto a, auto b) {
            std::sort(a.begin(), a.end());
            std::sort(b.begin(), b.end());
            return a == b;
        };
        if (!same(hot, in.hotspots_)) c.notSerialized("hot spots made or removed at run time (" + std::to_string(in.hotspots_.size()) + " after the start)");
        else in.hotspots_ = std::move(hot);
        if (!same(keys, in.keyListeners_)) c.notSerialized("key listeners made or removed at run time (" + std::to_string(in.keyListeners_.size()) + " after the start)");
        else in.keyListeners_ = std::move(keys);
        if (pollers != in.pollers_.size()) c.notSerialized("the input's pollers (" + std::to_string(pollers) + " saved, " + std::to_string(in.pollers_.size()) + " after the start)");
        // the mouse listeners: only an object with a mouse part of its own comes and goes (its listening byte, below)
        for (auto& e : in.mouseListeners_) {
            std::string name = Names::of<MouseListener>(n.mouse, e.l);
            bool kept = std::find(mouseNames.begin(), mouseNames.end(), name) != mouseNames.end();
            if (name.empty() || (!kept && !mousePart(dynamic_cast<objects::Object*>(e.l)).listening))
                c.notSerialized("a mouse listener removed at run time (" + (name.empty() ? std::string("of no script object") : name) + ")");
        }
        for (size_t i = 0; i < mouse.size(); i++)
            if (in.mouseListenerCount(mouse[i].l) == 0 && !mousePart(dynamic_cast<objects::Object*>(mouse[i].l)).listening)
                c.notSerialized("a mouse listener added at run time (" + mouseNames[i] + ")");
        in.mouseListeners_ = std::move(mouse);
        for (uint32_t i = 0, k = r.u32(); i < k && !r.bad; i++) {
            std::string path = r.str();
            bool listening = r.flag(), focus = r.flag(), asButton = r.flag(), cursor = r.flag();
            if (r.bad) break;
            auto it = c.index.byPath.find(path);
            MousePart p = mousePart(it == c.index.byPath.end() ? nullptr : it->second);
            if (!p.listening) {
                c.notSerialized("the mouse part of an object the started game does not have (" + path + ")");
                continue;
            }
            *p.listening = listening, *p.focus = focus, *p.asButton = asButton, *p.cursor = cursor;
        }
    }

    // a real load's rule: nothing is held. each key and button the state holds gets its up the way the device
    // tells one, so the game's own keyboard and mouse code ends the press in the next pass
    static void releaseHeld(Input& in) {
        for (int code = 1; code < 256; code++)
            if (in.keys_[code] || in.keysDevice_[code]) in.key(code, false);
        for (int b = 0; b < 3; b++) {
            if (in.buttons_[b]) in.mouseButton(b, false);
            in.touchDown_[b] = in.touchUpWaits_[b] = false;
        }
    }

    static void save(SaveCtx& c, Writer& w, const Input& in) {
        w.i32(in.mx_), w.i32(in.my_);
        w.flag(in.seeded_), w.flag(in.picked_);
        for (bool b : in.buttons_) w.flag(b);
        for (bool k : in.keys_) w.flag(k);
        w.i32(in.dxX_), w.i32(in.dxY_), w.i32(in.relX_), w.i32(in.relY_);
        w.flag(in.arrived_);
        for (uint8_t b : in.exeButtons_) w.u8(b);
        for (bool b : in.touchDown_) w.flag(b);
        for (bool b : in.touchUpWaits_) w.flag(b);
        w.u32((uint32_t)in.mouseQueue_.size());
        for (auto& s : in.mouseQueue_) w.i32(s.type), w.i32(s.x), w.i32(s.y);
        ints(w, in.mouseRecords_);
        w.u32((uint32_t)in.dblClks_.size());
        for (auto& [x, y] : in.dblClks_) w.i32(x), w.i32(y);
        ints(w, in.keyDowns_), ints(w, in.keyUps_), ints(w, in.keyChars_);
        w.u32(in.lastKeyFlush_);
        w.u32((uint32_t)in.winMsgs_.size());
        for (auto& m : in.winMsgs_) w.i32(m.type), w.i32(m.x), w.i32(m.y);
        w.u32((uint32_t)in.keyRecords.size());
        for (auto& [code, down] : in.keyRecords) w.i32(code), w.flag(down);
        w.flag(in.mouseEnabled);
        w.i32(in.minPriority), w.i32(in.maxPriority);
        w.flag(in.autoRepeat);
        w.i32(in.cursorCount);
        w.flag(in.cursorVisible), w.flag(in.windowActive);
        w.flag(in.cursorLocked), w.flag(in.activeCursorLocked);
        w.i32(in.cursorShape);
        w.flag(in.clipOn);
        rect(w, in.clip), rect(w, in.mouseClip);
        w.flag(in.appActive);
        w.i32(in.language);
        w.flag(in.capsLock), w.flag(in.numLock), w.flag(in.riuFrameRan);
        // the default unit (CUnit6): its flags and the last point; a drag holds a target and a graphics object
        const Unit& u = in.unit_;
        w.flag(u.active), w.flag(u.updated), w.flag(u.endOnClick);
        w.i32(u.savedPriority), w.i32(u.lastX), w.i32(u.lastY), w.i32(u.startX), w.i32(u.startY);
        w.i32(u.retCode);
        w.u32((uint32_t)u.retPath.size());
        for (auto& s : u.retPath) w.str(s);
        saveLinks(c, w, const_cast<Input&>(in));
        // (w1 types) +0x8c, the graphics object setCursor got
        putGfx(c, w, static_cast<const gfx::Drawable*>(u.cursor8c), "the unit's cursor object (Unit +0x8c)");
    }

    static void load(LoadCtx& c, Reader& r, Input& in) {
        in.mx_ = r.i32(), in.my_ = r.i32();
        in.seeded_ = r.flag(), in.picked_ = r.flag();
        for (bool& b : in.buttons_) b = r.flag();
        for (bool& k : in.keys_) k = r.flag();
        // the device's table is the polled one between passes
        std::copy(std::begin(in.keys_), std::end(in.keys_), std::begin(in.keysDevice_));
        in.dxX_ = r.i32(), in.dxY_ = r.i32(), in.relX_ = r.i32(), in.relY_ = r.i32();
        in.arrived_ = r.flag();
        for (uint8_t& b : in.exeButtons_) b = r.u8();
        for (bool& b : in.touchDown_) b = r.flag();
        for (bool& b : in.touchUpWaits_) b = r.flag();
        in.mouseQueue_.clear();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            Input::Signal s;
            s.type = r.i32(), s.x = r.i32(), s.y = r.i32();
            in.mouseQueue_.push_back(s);
        }
        in.mouseRecords_ = ints(r);
        in.dblClks_.clear();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            int x = r.i32(), y = r.i32();
            in.dblClks_.push_back({x, y});
        }
        in.keyDowns_ = ints(r), in.keyUps_ = ints(r), in.keyChars_ = ints(r);
        in.lastKeyFlush_ = r.u32();
        in.winMsgs_.clear();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            Input::WinMsg m;
            m.type = r.i32(), m.x = r.i32(), m.y = r.i32();
            in.winMsgs_.push_back(m);
        }
        in.keyRecords.clear();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            int code = r.i32();
            bool down = r.flag();
            in.keyRecords.push_back({code, down});
        }
        in.mouseEnabled = r.flag();
        in.minPriority = r.i32(), in.maxPriority = r.i32();
        in.autoRepeat = r.flag();
        in.cursorCount = r.i32();
        in.cursorVisible = r.flag(), in.windowActive = r.flag();
        in.cursorLocked = r.flag(), in.activeCursorLocked = r.flag();
        in.cursorShape = r.i32();
        in.clipOn = r.flag();
        in.clip = rect(r), in.mouseClip = rect(r);
        in.appActive = r.flag();
        in.language = r.i32();
        in.capsLock = r.flag(), in.numLock = r.flag(), in.riuFrameRan = r.flag();
        Unit& u = in.unit_;
        u.active = r.flag(), u.updated = r.flag(), u.endOnClick = r.flag();
        u.savedPriority = r.i32(), u.lastX = r.i32(), u.lastY = r.i32(), u.startX = r.i32(), u.startY = r.i32();
        u.retCode = r.i32();
        u.retPath.clear();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) u.retPath.push_back(r.str());
        loadLinks(c, r, in);
        u.cursor8c = getGfx(c, r);
        if (c.releaseHeld && !r.bad) releaseHeld(in);
    }
};

void registerInputState(Registry& reg) {
    SectionIo s;
    s.tag = kInpt;
    s.save = [](SaveCtx& c, Writer& w) { StateIo<Input>::save(c, w, c.rt.input()); };
    s.load = [](LoadCtx& c, Reader& r) {
        Input& in = c.rt.input();
        StateIo<Input>::load(c, r, in);
        // the window's active byte (CWindow +0xc4, riwc +0xac, ric +0x98) is one byte in the dll: the input's copy
        // (onActivateApp), the engine's (activateApp) and the ticks' (windowActive) are that one. a state saved
        // before the engine's copy started set (the exe's OnActivateApp(TRUE) after the CWindow constructor) held
        // it at 0 with the others at 1: the input's is the one every focus change reached
        c.rt.appActive = in.windowActive = in.appActive;
    };
    reg.section(std::move(s));
}

}
