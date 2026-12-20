// EDITBOX in a save state (engine/state/registry.h).
//
// version 1: whether the CEditBox6 (+0x50) is there, then the box: +0x4c the text, +0x38 the rect, +0x28 active,
// +0x2c the caret, +0x7c read only, +0x7d no new line, +0x7e enabled, the colour, "the cursor graphic was
// destroyed", the cursor graphic (+0x30, a name), its CButton (+0x6c: the hot spot's enabled, focused, rect, alpha
// flag and priority, the control's enabled), whether it is the unit's active box (CUnit6 +0x94), and its label
// (+0x74): a TEXT's block (text_state.h), the label has no script name. last a text of what the element gives.
// the 400 ms blink is a timer entry of the active box (TIMR has its phase): the load adds or removes the entry
// where the start's box is not as the state's, so the list is the saved one's. the box's places among the hot
// spots and the listeners are the input's (INPT)
#include "engine/runtime.h"
#include "objects/editbox.h"
#include "objects/gfx_state.h"
#include "objects/misc.h"
#include "objects/object_state.h"
#include "objects/text_state.h"

namespace bloomoo::engine::state {

using objects::EditBox;
using objects::EditBox6;

template <>
struct StateIo<EditBox> {
    static std::string made(const EditBox& o) {
        std::string t = o.fontName + "|" + o.cursorName + "|";
        const EditBox6* b = o.box_.get();
        if (!b) return t + "no box";
        t += b->cursorName_ + "|" + std::to_string(b->notifiers.size()) + (b->owner == &o ? " own" : " other") + (b->font_ ? " font" : " no font");
        // its place in the unit's list (+0x90), creation order
        const auto& boxes = b->unitRaw_->boxes;
        t += " " + std::to_string(std::find(boxes.begin(), boxes.end(), b) - boxes.begin()) + "/" + std::to_string(boxes.size());
        return t + " " + std::to_string(b->unitRaw_->kept.size()) + " " + std::to_string(b->unitRaw_->freed.size());
    }

    static void save(SaveCtx& c, Writer& w, const EditBox& o) {
        const std::string path = c.pathOf(&o);
        if (!o.leaked_.empty()) c.notSerialized("edit boxes a serialize load replaced (" + path + ")");
        const EditBox6* b = o.box_.get();
        w.flag(b != nullptr);
        if (b) {
            if (!b->unitRaw_->kept.empty() || !b->unitRaw_->freed.empty())
                c.notSerialized("edit boxes of the unit with no EDITBOX object (riwc's kept, risp's freed ones)");
            w.str(b->text);
            putRect(w, b->rect);
            w.flag(b->active);
            w.i32(b->cursorPos);
            w.flag(b->readOnly), w.flag(b->noNewLine), w.flag(b->boxEnabled);
            w.i32(b->color);
            w.flag(b->cursorGone_);
            putGfx(c, w, b->cursor_, "the cursor of " + path);
            const objects::EditButton& h = b->button;
            w.flag(h.enabled), w.flag(h.focused);
            putRect(w, h.rect);
            w.flag(h.ignoreAlpha);
            w.i32(h.prio);
            w.flag(h.btnEnabled);
            w.flag(b->unitRaw_->current == b);
            saveText(c, w, *b->label_, "the label of " + path);
        }
        w.str(made(o));
    }

    static void load(LoadCtx& c, Reader& r, EditBox& o) {
        const std::string path = c.pathOf(&o);
        bool has = r.flag();
        EditBox6* b = o.box_.get();
        if (has != (b != nullptr)) {
            c.notSerialized("an edit box the unit flushed (" + path + ")");
            return;
        }
        if (b) {
            b->text = r.str();
            b->rect = getRect(r);
            bool active = r.flag();
            b->cursorPos = r.i32();
            b->readOnly = r.flag(), b->noNewLine = r.flag(), b->boxEnabled = r.flag();
            b->color = r.i32();
            b->cursorGone_ = r.flag();
            b->cursor_ = getGfx(c, r);
            objects::EditButton& h = b->button;
            h.enabled = r.flag(), h.focused = r.flag();
            h.rect = getRect(r);
            h.ignoreAlpha = r.flag();
            h.prio = r.i32();
            h.btnEnabled = r.flag();
            bool current = r.flag();
            loadText(c, r, *b->label_, "the label of " + path);
            if (r.bad) return;
            if (current) b->unitRaw_->current = b;
            else if (b->unitRaw_->current == b) b->unitRaw_->current = nullptr;
            // activate's timer part alone (0x1000211c): no notifier, no cursor move
            if (active && !b->active) b->eng_.timers().add(b, 400, [b] { b->onTimer(); });
            if (!active && b->active) b->eng_.timers().remove(b);
            b->active = active;
        }
        std::string was = r.str();
        if (r.bad) return;
        c.sameAsStart("the edit box " + path + " as serialize or a deleted box left it", was, made(o));
    }
};

void registerEditBoxState(Registry& reg) { reg.type<EditBox>("EDITBOX", 1, kObjs); }

}
