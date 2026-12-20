// risp's BUTTON, MOUSE and KEYBOARD runner cases that differ from the shared ones (RiSP-piklib61/PIKLib61.dll, read
// with rea ghidra through the p6 job server).
// PIKLib61's runners compare the method name (CXString::equalsIgnoreCase) in an if / else chain and give a name no
// compare takes to CMC_Runner::run 0x10037f60 (risp-scene's runMethodRisp, by script/methodnames_risp.cpp)
#include "objects/button.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/canvasobserver.h"
#include "objects/container.h"
#include "objects/image.h"
#include "script/interp.h"
#include "script/methodids.h"

#include <cctype>
#include <cstring>

namespace bloomoo::objects {

namespace {

bool ieq(const std::string& a, const char* b) {
    size_t n = std::strlen(b);
    if (a.size() != n) return false;
    for (size_t i = 0; i < n; i++)
        if (std::toupper((unsigned char)a[i]) != std::toupper((unsigned char)b[i])) return false;
    return true;
}

// CMC_Runner::getParameter past the vector: the dll reads what follows it; "" here, a stop under BLOOMOO_STRICT
std::string argStr(script::Args& a, size_t i, const char* where) {
    if (i < a.size()) return a[i].toStr();
    if (strictMode()) strictCrash(where);
    return "";
}

}  // namespace

bool btnRunnerRisp(Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                   script::Value& out) {
    engine::Engine* en = o.container() ? o.container()->engine() : nullptr;
    // CMC_Button_Runner::run 0x1002d230 looks names up in the runner's scene (+0x18), the object's own
    Container* cont = o.container();
    if (auto* b = dynamic_cast<Button*>(&o)) {
        // CMC_Button_Runner::run 0x1002d230. "accent": CButton::Accent(CGraphicsObject*) 0x100128c0, the one
        // argument (no alpha flag); "setStd": CButton::Set(gfx, 0) 0x100119d0, which always unlinks the old standard
        if (m == "ACCENT") {
            b->accent(graphicsObject(cont, argStr(a, 0, "CMC_Runner::getParameter (CMC_Button_Runner::run 0x1002d230)")),
                      false);
            return out = {}, true;
        }
        if (m == "SETSTD") {
            b->setStd(graphicsObject(cont, argStr(a, 0, "CMC_Runner::getParameter (CMC_Button_Runner::run 0x1002d230)")),
                      true, false);
            return out = {}, true;
        }
        return false;
    }
    if (auto* mo = dynamic_cast<Mouse*>(&o)) {
        // CMC_Mouse_Runner::run 0x10035f20. show 0x10035850 / hide 0x10035860: CWindow::ShowCursor 0x10063550 /
        // HideCursor 0x10063560, ::ShowCursor(1 / 0) on every call (no once per object)
        if (m == "SHOW" || m == "HIDE") {
            if (en) en->input().showCursor(m == "SHOW");
            return out = {}, true;
        }
        // enable 0x10035cf0 / disable 0x10035d00: +0x50 only (no window switch, no wait cursor)
        if (m == "ENABLE" || m == "DISABLE") {
            mo->enabled = m == "ENABLE";
            return out = {}, true;
        }
        if (m == "SET") {
            // set(CXString) 0x10035700: "arrow" 1, "wait" 2, "active" 3 by equalsIgnoreCase, else nothing; set(int)
            // 0x100356b0 = riu's 0x10058f00 (the last cursor at +0x54, 1 from the ctor)
            const std::string s = argStr(a, 0, "CMC_Runner::getParameter (CMC_Mouse_Runner::run 0x10035f20)");
            const int id = ieq(s, "arrow") ? 1 : ieq(s, "wait") ? 2 : ieq(s, "active") ? 3 : 0;
            if (id && id != mo->cursorState) {
                if (en) {
                    if (id == 1) en->input().endActiveCursor();
                    else if (id == 2) en->input().beginWaitCursor();
                    else en->input().beginActiveCursor();
                }
                mo->cursorState = id;
            }
            return out = {}, true;
        }
        return false;
    }
    if (auto* kb = dynamic_cast<Keyboard*>(&o)) {
        // CMC_Keyboard_Runner::run 0x10035450: "enable" and "disable" both call 0x10034cd0, the one body the linker
        // kept for CMC_Keyboard::enable and ::disable: +0x51 = 1
        if (m == "ENABLE" || m == "DISABLE") {
            kb->enabled = true;
            return out = {}, true;
        }
        return false;
    }
    return false;
}


}

namespace bloomoo::objects {

// the btn group's one entry for risp's runner slot (GameProfile::runnerRisp[6] after the scene group's runner
// merge): BUTTON / MOUSE / KEYBOARD (btnRunnerRisp), IMAGE (imageRunnerRisp), CANVAS_OBSERVER (observerRunnerRisp);
// false leaves the call to the shared cases
bool runnerRispBtn(Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                   script::Value& out) {
    return btnRunnerRisp(o, ctx, m, a, out) || imageRunnerRisp(o, ctx, m, a, out) ||
           observerRunnerRisp(o, ctx, m, a, out);
}

}
