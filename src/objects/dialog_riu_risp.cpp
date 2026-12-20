// CXDialog of riu (PIKLIB71), dialog_riu_risp.h
#include "objects/dialog_riu_risp.h"

#include "objects/behaviour.h"

namespace bloomoo::objects {

namespace {
// the window (+0x64) of a dialog made with a null one: every call reads through it
XDialogWindow* win(XDialogWindow* w, const char* fn) {
    if (!w && strictMode()) strictCrash(fn);
    return w;
}
}  // namespace

XDialog::XDialog(XDialogWindow* w, engine::Unit* o, bool) : window(w), owner(o) {}

bool XDialog::initialize() {
    if (!owner) {
        if (strictMode()) strictCrash("CXDialog::initialize 0x10017580 (setActivity of a null owner)");
    } else {
        owner->setActivity(false);
    }
    Activate();
    if (auto* w = win(window, "CXDialog::initialize 0x10017580 (a null window)")) {
        w->invalidate();
        w->registerKeyListener(this);
        w->registerMouseListener(this, 100000);
    }
    return true;
}

bool XDialog::done() {
    setActivity(false);
    XDialogWindow* w = win(window, "CXDialog::done 0x100175f0 (a null window)");
    if (w) w->refreshRemove(graphics.get());
    if (graphics) {
        if (graphics->deleted) {
            if (strictMode()) strictCrash("CXDialog::done 0x100175f0 (+0x9c a copy deleted, deleted again)");
        }
        graphics->deleted = true;
    }
    graphics.reset();
    if (!owner) {
        if (strictMode()) strictCrash("CXDialog::done 0x100175f0 (setActivity of a null owner)");
    } else {
        owner->setActivity(true);
    }
    if (w) {
        w->invalidate();
        w->removeKeyListener(this);
        w->removeMouseListener(this);
    }
    flag50 = 0;
    return true;
}

bool XDialog::domodal() {
    ended = 0;
    XDialogWindow* w = win(window, "CXDialog::domodal 0x10017680 (a null window)");
    int n = 0;
    do {
        if (w) w->domodal();
        if (++n >= modalLimit && ended == 0) {
            // no CXDialog function sets +0xa0: the dll runs the window's loop for good
            if (strictMode()) strictCrash("CXDialog::domodal 0x10017680 (+0xa0 never set: the loop does not end)");
            break;
        }
    } while (ended == 0);
    return true;
}

void XDialog::Activate() {
    setActivity(true);
    flag50 = 1;
}

}  // namespace bloomoo::objects
