// the runner handlers and value conversions riwc's and ric's dlls share and rikn / rikwa's do not
// (RiWC-Patched/BlooMooDLL.dll, read with rea ghidra, decompile and instruction listing; the addresses below are
// riwc's): MOUSE move, BUTTON setStd, CMC_Database::select, CMC_Double::convert to an INTEGER and
// CMC_Variable::resolve's number test. ric's PIKLIB8.dll: CMC_Mouse_Runner::move 0x1007d530 (the two sums in the
// other order, both of getPosX), setStd 0x100540f0, select 0x1005f6a0 (next 0x1005f6d0 and prev 0x1005f700 inline
// it), convert 0x100622e0, the same. the rikn / rikwa ones are in button.cpp, database.cpp and script/value.cpp
#include "engine/runners_riwc_ric.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/canvasobserver.h"
#include "objects/database.h"
#include "crt/msvcrt_xp.h"
#include "objects/structure.h"
#include "script/interp.h"

namespace bloomoo::engine {

using script::Value;

// CMC_Runner::getParameter reads past the argument vector when one is missing (button.cpp's hasArg)
static bool hasArg(const script::Args& a, size_t i, const char* fn) {
    if (i < a.size()) return true;
    if (objects::strictMode()) objects::strictCrash(fn);
    return false;
}

bool mouseCallRiwcRic(objects::Mouse& mo, const std::string& m, script::Args& a, Value& out) {
    // move 0x10083050: getParameterInteger(0) and (1), then both sums take getPosX 0x10076ec0 (mov eax, [ecx+0x54]),
    // called at 0x1008307f and again at 0x10083092: setPosition 0x10081ff0 (posX + dx, posX + dy). rikn / rikwa add
    // dy to getPosY (+0x58)
    if (m == "MOVE") {
        const int dx = a.size() > 0 ? a[0].toInt() : 0;
        const int dy = a.size() > 1 ? a[1].toInt() : 0;
        mo.setPosition(mo.x + dx, mo.x + dy);
        out = {};
        return true;
    }
    return false;
}

bool buttonCallRiwcRic(objects::Button& b, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    // setStd 0x10059560: getParameterString(0); the byte [esp+0x10] = 1 (0x1005956b) and, only with more than one
    // argument, getParameterBool(1) into it (0x10059596); getGraphicsObject of the name, then CButton::Set
    // 0x10014e80 (gfx, 0, drop): no third argument. Set's empty-rect branch calls Accent 0x10015490 (accent +0x88,
    // drag +0x8c, then CHotSpot::Set 0x10033640 (gfx, +0x3c, +0x20): +0x1c = gfx, the rect emptied). riwc's hotspot
    // Set takes no alpha flag, so the hotspot's own one stays as it was; rikn / rikwa pass the third argument
    // (FALSE by default) to it
    if (m == "SETSTD") {
        objects::Container* cont = ctx.cont ? ctx.cont : b.container();
        const std::string name =
            hasArg(a, 0, "CMC_Runner::getParameter (CMC_Button_Runner::setStd 0x10059560)") ? a[0].toStr() : "";
        const bool drop = a.size() > 1 ? a[1].toBool() : true;
        b.setStd(objects::graphicsObject(cont, name), drop, b.ignoreAlpha);
        out = {};
        return true;
    }
    return false;
}

// CMC_Database::select 0x10064840: +0x5c = i, then the cursor structure's (+0x60) vt 0xe4, map, with rows[i] (+0x64's
// data at +0x14): no bounds and no null test. next 0x10064870, prev 0x100648a0, load 0x10064550 and the runner's
// select 0x10064f40 call it. rikn / rikwa ignore an index outside the rows. an index outside reads a pointer past
// (or before) the row vector's data and calls through it: strict stops; else the cursor index stays set and nothing
// is mapped
void databaseSelectRiwcRic(objects::Database& db, int i) {
    db.cursor = i;
    if (i < 0 || i >= (int)db.rows.size()) {
        if (objects::strictMode()) objects::strictCrash("CMC_Database::select 0x10064840 (a row outside the vector)");
        return;
    }
    // a null row is passed to map as it is, which reads through it (rikn / rikwa skip it). the port's rows are
    // never null (load adds only made rows), kept for the 1:1
    if (!db.rows[i]) {
        if (objects::strictMode()) objects::strictCrash("CMC_Database::select 0x10064840 (a null row to map)");
        return;
    }
    if (!db.cursorStruct) {
        if (objects::strictMode()) objects::strictCrash("CMC_Database::select 0x10064840 (+0x60 null)");
        return;
    }
    db.cursorStruct->map(*db.rows[i]);
}

// CMC_Double::convert 0x100674c0, case 1: flush, allocInteger, _ftol 0x1006753d (the import thunk 0x10100f1a, xp
// msvcrt's _ftol: truncation, the low dword) of +0x50. riwc's dll has no CMC_Double::round; rikn / rikwa round half
// away from zero
int doubleToIntRiwcRic(double d) { return bloomoo::riwc::crt::ftol(d); }

// CMC_Variable::resolve 0x100b5f50: a non empty text whose GetAt(0) is not '"' makes a number when that first
// character is '-' or '0'..'9' (0x30 to 0x39): Find('.') == -1 an INTEGER of toNumber, else a DOUBLE of toDouble.
// nothing past the first character is looked at, so "1abc" and "-x" are numbers; rikn / rikwa test the whole text
// with isNumber first
bool literalIsNumberRiwcRic(const std::string& text) {
    if (text.empty()) return false;
    const char c = text[0];
    return c == '-' || (c > '/' && c < ':');
}

}
