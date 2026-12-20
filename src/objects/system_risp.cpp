// risp's CMC_System string getters (RiSP-piklib61/PIKLib61.dll, read with rea ghidra, decompile and listing) as
// CMC_System_Runner::run 0x1003e310 gives them: a new CMC_String("") set to the text. getDayOfWeekString 0x1003de10 and
// getMonthString 0x1003dfb0 index their seven / twelve CXStrings with getDayOfWeek / getMonth (wday + 1, mon + 1:
// Saturday and December read past the table), as the shared dayName / monthName; GETDATESTRING, GETDAYOFWEEK and
// GETTIMESTRING are 6.1's own
#include "engine/game_coll_risp.h"
#include "objects/system.h"
#include "script/value.h"

#include <string>

namespace bloomoo::engine {

using script::Value;

bool systemCallRisp(objects::Object&, script::Ctx&, const std::string& m, script::Args&, Value& out) {
    out = {};
    if (m == "GETDATESTRING") {
        // getDateString 0x1003dd40: getMonthString (a CXString), getYear - 100 pushed, the month CXString's 0x20 bytes
        // copied onto the stack (MOVSD x 8), getDay + 1 pushed: sprintf(buf, "%d/%s/%d" 0x100a2168, mday + 2, ...).
        // %s reads the CXString's first dword, its vtable 0x100734d4, whose bytes are 90 70 00 ("\x90p"); %d its
        // second, the CXObject name copy's heap pointer (unknowable, 0 here); the year is never read
        const std::tm mon = objects::SystemObj::curTime();
        objects::SystemObj::monthString(mon);
        (void)objects::SystemObj::curTime();  // getYear 0x1003e220
        const std::tm day = objects::SystemObj::curTime();  // getDay 0x1003ddf0: mday + 1
        out = Value::ofStr(std::to_string(day.tm_mday + 2) + "/\x90p/0");
        return true;
    }
    if (m == "GETDAYOFWEEK") {
        // the runner calls getDayOfWeek 0x1003de00 (tm_wday + 1), where N's / W's runner reads tm_mday
        out = Value::ofInt(objects::SystemObj::getDayOfWeek());
        return true;
    }
    if (m == "GETTIMESTRING") {
        // getTimeString 0x1003e230: getMinutes, getHour, sprintf("%d:%d" 0x100a2234, hour, minutes), a CXString of
        // it, operator int (atoi): the hour. the runner makes CXString(char) 0x100535c0 of its low byte: a one byte
        // text, hour 0 a nul (""), and sets the new CMC_String to it
        (void)objects::SystemObj::curTime();
        const std::tm t = objects::SystemObj::curTime();
        const char c = (char)t.tm_hour;
        out = Value::ofStr(c ? std::string(1, c) : std::string());
        return true;
    }
    return false;
}

}  // namespace bloomoo::engine
