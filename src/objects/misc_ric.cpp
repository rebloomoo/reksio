// ric's CMC_Text_Runner handlers that are neither rikn's, rikwa's nor riwc's (RiC-Patched/PIKLIB8.dll, read with rea
// ghidra, decompile and instruction listing). the shared ones are in misc.cpp, riwc's and ric's in misc_riwc_ric.cpp
#include "engine/game_btn3_ric.h"
#include "engine/game_riwc.h"
#include "objects/behaviour.h"
#include "objects/canvasobserver.h"
#include "objects/container.h"
#include "objects/misc.h"
#include "script/interp.h"

namespace bloomoo::engine {

using objects::Text;
using script::Value;

bool textCallRic(Text& t, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    // setRect 0x100aabf0 (listing read; unreachable in ric: no TEXT^SETRECT in its scripts, the one SETRECT,
    // Kontrola.cnv's EXITPROGAM, is a BUTTON's). one argument: getParameterString(0), the container's
    // getGraphicsObject of it and its vt 0xd8 (getRect, riwc's 0xdc) called with no null test; any other count:
    // getParameterInteger 0, 1, 2, 3 (no count test, no flush). then CMultilineText6::setJustify 0x100bc5d0 with
    // that rect and LEFT (push 0), TOP (push 3), not the text's own justifies as rikn / rikwa / riwc keep them, and
    // no early return for a count other than 1 or 4
    if (m == "SETRECT") {
        gfx::Rect r;
        if (a.size() == 1) {
            objects::Container* cont = ctx.cont ? ctx.cont : t.container();
            gfx::Drawable* g = objects::graphicsObject(cont, a[0].toStr());
            if (!g) {
                if (objects::strictMode())
                    objects::strictCrash("CMC_Text_Runner::setRect 0x100aabf0 (no graphics object, its vt 0xd8 through null)");
                out = {};
                return true;
            }
            r = g->getRect();
        } else {
            if (a.size() < 4 && objects::strictMode())
                objects::strictCrash("CMC_Runner::getParameterInteger 0x10091470 (CMC_Text_Runner::setRect 0x100aabf0, "
                                     "fewer than 4 parameters)");
            auto argInt = [&](size_t i) { return i < a.size() ? a[i].toInt() : 0; };
            r = {argInt(0), argInt(1), argInt(2), argInt(3)};
        }
        t.setJustify(r, objects::JLeft, objects::JTop);
        out = {};
        return true;
    }
    // setPosition 0x100aa350 = riwc 0x100b2a50 (misc_riwc_ric.cpp)
    return textCallRiwc(t, m, a, out);
}

}
