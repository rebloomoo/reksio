#include "objects/dialog.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/container.h"
#include "script/cnv.h"

#include <algorithm>

namespace bloomoo::objects {

Dialog::Dialog(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "temp", TDialog) {
    if (e) initHandlers(c, e);
}

gfx::Drawable* Dialog::drawable(const std::string& name) const {
    if (name.empty() || !container_) return nullptr;
    return dynamic_cast<gfx::Drawable*>(container_->getObject(name));
}

Button* Dialog::button(const std::string& name) const {
    return container_ ? dynamic_cast<Button*>(container_->getObject(name)) : nullptr;
}

// CXDialog::setBackground 0x10002a68: kept as +0x20, a draggable CButton made over it
// (its drag moves the dialog, onDragging 0x100067a3), the graphic goes to priority 100000.
// visibility is left alone
void Dialog::setBackground(const std::string& name) {
    gfx::Drawable* g = drawable(name);
    if (!g) return;
    background = name;
    if (auto* en = container_ ? container_->engine() : nullptr) {
        en->canvas().remove(g);
        en->canvas().put(g, 100000);
    }
}

// CXDialog::add(CButton*) 0x100031c5: once; each of its three graphics moves to its own
// priority + 100001 (a graphic not on the screen has -1 and lands at 100000)
void Dialog::addButton(const std::string& name) {
    Button* b = button(name);
    if (!b) return;
    for (auto& n : buttons)
        if (button(n) == b) return;
    if (auto* en = container_ ? container_->engine() : nullptr) {
        auto& cv = en->canvas();
        for (gfx::Drawable* g : {b->gfxStd, b->gfxOnMove, b->gfxOnClick}) {
            int p = cv.priority(g);
            if (!g) continue;
            cv.remove(g);
            cv.put(g, p + 100001);
        }
    }
    buttons.push_back(name);
}

// CXDialog::add(CGraphicsObject*) 0x1000110e: once; the dll takes the graphic's priority
// but moves the background (+0x20) to it + 100001, the graphic itself stays where it was
void Dialog::addGraphics(const std::string& name) {
    gfx::Drawable* g = drawable(name);
    if (!g) return;
    for (auto& n : graphics)
        if (drawable(n) == g) return;
    if (auto* en = container_ ? container_->engine() : nullptr) {
        auto& cv = en->canvas();
        int p = cv.priority(g);
        if (gfx::Drawable* bkg = drawable(background)) {
            cv.remove(bkg);
            cv.put(bkg, p + 100001);
        }
    }
    graphics.push_back(name);
}

// CXDialog::show 0x10001b13: graphics Visible(true), buttons Enable(true); not the background
void Dialog::show() {
    for (auto& n : graphics)
        if (auto* g = drawable(n)) g->setVisible(true);
    for (auto& n : buttons)
        if (auto* b = button(n)) b->enable(true);
}

// CXDialog::hide 0x100056c8: graphics hidden, buttons disabled, then the background hidden
void Dialog::hide() {
    for (auto& n : graphics)
        if (auto* g = drawable(n)) g->setVisible(false);
    for (auto& n : buttons)
        if (auto* b = button(n)) b->enable(false);
    if (auto* g = drawable(background)) g->setVisible(false);
}

// CMC_Dialog_Runner::run 0x10006c21
Value Dialog::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    if (m == "SHOW") {
        // riu: CMC_Dialog_Runner::run 0x10048020 case 1 is show 0x10027ff0, a "return 0" body (the same code as
        // CHotSpot::Set); its CMC_Dialog 0x10047f90 holds no CXDialog
        if (engine::game().dialogShowNothing) return {};
        show();
        return {};
    }
    if (m == "HIDE") {
        hide();
        return {};
    }
    if (m == "SETBACKGROUND" || m == "ADD") {
        // setBackground 0x1000118b / add 0x100029d2: getObject(string argument) in the
        // calling container, then by type: IMAGE or ANIMO (background), BUTTON or IMAGE,
        // ANIMO, TEXT (add); other types do nothing
        Container* c = ctx.cont ? ctx.cont : container_;
        Object* o = (!a.empty() && c) ? c->getObject(a[0].toStr()) : nullptr;
        if (!o) {
            // getType on the null object (or the argument read past the vector)
            if (strictMode()) strictCrash(m == "ADD" ? "CMC_Dialog_Runner::add 0x10052220"
                                                     : "CMC_Dialog_Runner::setBackground 0x10052370");
            return {};
        }
        int t = o->type();
        if (m == "SETBACKGROUND") {
            if (t == TImage || t == TAnimo) setBackground(o->name());
        } else if (t == TButton) {
            addButton(o->name());
        } else if (t == TImage || t == TAnimo || t == TText) {
            addGraphics(o->name());
        }
        return {};
    }
    return Object::call(ctx, m, a);
}

}
