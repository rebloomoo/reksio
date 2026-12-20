// riu's BUTTON, MOUSE and KEYBOARD functions that differ from the shared ones (RiU-piklib71/PIKLIB71.dll, read with
// rea ghidra through the u7 job server)
#include "objects/button.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/canvasobserver.h"
#include "objects/container.h"
#include "objects/misc.h"
#include "objects/sound.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <cctype>

namespace bloomoo::objects {

// CMC_Button::CMC_Button(CWindow*, CMC_Scene*, CMElement*) 0x10041570. the properties are locals there (CMC_Button
// is 0x40, no +0x50.. strings); in this order:
// - RECT, when given: getGraphicsObject of it, then its GetBoundingBox (vt 0x80, 0x10024850); no graphic: the
//   element's getPropertyRectValue("RECT") 0x1007dcb0 (CMProperty::getRectValue 0x100804b0, the toVector split).
//   no priority is taken from the graphic (rikn / rikwa / riwc / ric take the canvas one)
// - new CButton(0xac) 0x10011fc0 (window, the scene's canvas, rect, -1, 0, 0); addNotifier (vt 0x30) of the
//   CMC_Button and of the scene's unit; Enable(ENABLE) (vt 0x28, 0x10013080) while no graphic is set yet, so a
//   disabled button's standard stays as its IMAGE left it; +0xa5 = DRAGGABLE; the unit into the hotspot's +0x40;
//   setPriority(PRIORITY) (vt 0x64, 0x10013840)
// - DRAGGABLE: SetDragging(getGraphicsObject(DRAG)); GFXSTANDARD: Set(gfx, 0, true) 0x10012660
// - SNDONMOVE given and a SOUND of that name: SetOnMove(GFXONMOVE's graphic, its CSound4); else with a GFXONMOVE:
//   SetOnMove(gfx, 0); then SetOnClick(GFXONCLICK's, SNDONMOVE's sound or 0): SNDSTANDARD and SNDONCLICK are read
//   and not used (as rikn's createButton)
// - +0x63 = +0x64 = 0, ACCENT: Accent(gfx) 0x10012d50, initializeBehaviours
// no SYN: PIKLIB71's CMC_Button_Runner has none (prepareMthHashSet 0x10043710)
void Button::createButtonRiu(const script::CnvElement* e) {
    Container* c = container_;
    // risp 0x1002c530 reads no PRIORITY: the hotspot's stays as the CHotSpot ctor left it
    if (!engine::game().buttonCtorNoPriority) prio = props.priority;
    if (!props.rect.empty()) {
        if (gfx::Drawable* g = graphicsObject(c, props.rect)) rect = g->boundingBox();
        else rect = propertyRect(e, "RECT");
    }
    btnRect = rect;
    enable(props.enable);
    draggable = props.draggable;
    if (draggable) gfxDrag = graphicsObject(c, props.drag);
    if (!props.gfxStandard.empty()) setStd(graphicsObject(c, props.gfxStandard), true, false);
    std::string snd = props.sndOnMove;
    if (!snd.empty() && (!c || !dynamic_cast<Sound*>(c->getObject(snd)))) snd.clear();
    // 0x10041fb7: a GFXONMOVE with no SNDONMOVE (or one naming no SOUND) gets XOR EAX, EAX: no sound
    if (!snd.empty() || !props.gfxOnMove.empty()) setOnMove(graphicsObject(c, props.gfxOnMove), snd);
    setOnClick(graphicsObject(c, props.gfxOnClick), snd);
    deleteGfx = false;
    deleteSnd = false;
    if (!props.accent.empty()) accent(graphicsObject(c, props.accent), false);
}

namespace {

// the CKeyboard name lookup 0x1002a5a0 (no export) that CMC_Keyboard_Runner::isKeyDown 0x10058740 calls: "left",
// "up", "down", "right" in any case (0xcb, 0xc8, 0xd0, 0xcd), else by the first character alone, case sensitive:
// ' ' 0x39, '0'..'9', 'A'..'Z' their DirectInput scan codes. anything else is -1, and the state byte read is
// +0x1f of the CKeyboard, the one before its 256 byte state (+0x20): false here
int keyCodeRiu(const std::string& s) {
    auto ieq = [&](const char* w) {
        size_t n = 0;
        for (; w[n]; n++)
            if (n >= s.size() || std::toupper((unsigned char)s[n]) != std::toupper((unsigned char)w[n])) return false;
        return n == s.size();
    };
    if (ieq("left")) return 0xcb;
    if (ieq("up")) return 0xc8;
    if (ieq("down")) return 0xd0;
    if (ieq("right")) return 0xcd;
    static const int digits[10] = {0x0b, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a};
    static const int letters[26] = {0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                                    0x31, 0x18, 0x19, 0x10, 0x13, 0x1f, 0x14, 0x16, 0x2f, 0x11, 0x2d, 0x15, 0x2c};
    const char ch = s.empty() ? '\0' : s[0];
    if (ch == ' ') return 0x39;
    if (ch >= '0' && ch <= '9') return digits[ch - '0'];
    if (ch >= 'A' && ch <= 'Z') return letters[ch - 'A'];
    return -1;
}

std::string argString(script::Args& a, size_t i, const char* where) {
    if (i < a.size()) return a[i].toStr();
    if (strictMode()) strictCrash(where);
    return "";
}

}  // namespace

int keyCodeRiuForTest(const std::string& s) { return keyCodeRiu(s); }

bool btnRunnerRiu(Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                  script::Value& out) {
    (void)ctx;
    engine::Engine* en = o.container() ? o.container()->engine() : nullptr;
    if (auto* mo = dynamic_cast<Mouse*>(&o)) {
        // run 0x10059c20 cases 1 / 2: CMC_Mouse::show 0x100591e0 / hide 0x100591f0 call CWindow::ShowCursor
        // 0x100a5450 / HideCursor 0x100a5460: ::ShowCursor(1) / ::ShowCursor(0) on every call, no once per object
        // as the rikn dll has (no riu script calls either)
        if (m == "SHOW" || m == "HIDE") {
            if (en) en->input().showCursor(m == "SHOW");
            return out = {}, true;
        }
        if (m == "SET") {
            // case 9 set 0x10059e40: getParameterString(0), CMC_Mouse::set(CXString) 0x10058f50: "ARROW" 1, "WAIT"
            // 2, "ACTIVE" 3 (case sensitive), any other name does nothing; set(int) 0x10058f00 does nothing for the
            // cursor it keeps (+0x44); 1 CWindow::EndActiveCursor, 2 BeginWaitCursor, 3 BeginActiveCursor
            const std::string s = argString(a, 0, "CMC_Runner::getParameter (CMC_Mouse_Runner::set 0x10059e40)");
            const int id = s == "ARROW" ? 1 : s == "WAIT" ? 2 : s == "ACTIVE" ? 3 : 0;
            if (id && id != mo->cursorState) {
                if (en) {
                    if (id == 1) en->input().endActiveCursor();
                    else if (id == 2) en->input().beginWaitCursor();
                    else en->input().beginActiveCursor();
                }
                mo->cursorState = id;
            }
            out = {};
            return true;
        }
        return false;
    }
    if (dynamic_cast<Keyboard*>(&o)) {
        if (m == "ISKEYDOWN") {
            // case 4 isKeyDown 0x10058740: getParameterString(0) (vt 0x38) whatever the count, the name lookup
            // 0x1002a5a0, bit 7 of the state byte; no enabled test and no "any key" form
            const std::string s =
                argString(a, 0, "CMC_Runner::getParameter (CMC_Keyboard_Runner::isKeyDown 0x10058740)");
            const int code = keyCodeRiu(s);
            out = script::Value::ofBool(en && code >= 0 && en->input().keyDown(code));
            return true;
        }
        return false;
    }
    return false;
}

// 0x10012cd0 (listing): CMP [button + 0x18], 1 / JNZ; PUSH 1, CALL CButton::Force 0x100127c0; XOR EAX, EAX
int buttonHotspotSlot3cRiu(Button& b) {
    if (b.btnEnabled) b.force(true);
    return 0;
}

}
