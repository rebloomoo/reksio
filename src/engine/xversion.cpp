#include "engine/xversion.h"

#include "engine/game.h"
#include "objects/behaviour.h"
#include "script/xstring.h"

namespace bloomoo::engine {

XVersion::XVersion(const std::string& text) {
    if (text.empty()) return;
    std::vector<std::string> t = script::tokenize(text, ".");
    size_t i = 0;
    if ((signed char)text[0] > '@' && i < t.size()) {
        const std::string& n = t[i++];
        type = n == "B" ? 2 : n == "BW" ? 3 : n == "BM" ? 4 : 1;
    }
    if (i < t.size()) major = script::toNumber(t[i++]);
    if (i < t.size()) minor = script::toNumber(t[i++]);
    if (i < t.size()) build = script::toNumber(t[i++]);
}

// CXVersion::toString N 0x10103610 / W 0x10103eb0: a local CXString, "BlooMoo" for type 2, "BlooMoo
// WEB" for 3, "BlooMoo MC" for 4 (operator=), else empty; type 1 a CXString("X") instead. the
// sprintf("%s.%d.%d.%d") gets that CXString by value (its four dwords at 0x101036e3..0x101036f9)
// and then +4, +8, +0xc: %s reads the vtable pointer as the text (the vtable's bytes up to a nul),
// the three %d its length, capacity and buffer address; the numbers are never printed. the
// buffer is the heap's: strict stops there, the guard prints 0
std::string XVersion::toString() const {
    script::XStr s;
    if (type == 2) script::xAssign(s, script::xOf("BlooMoo"));
    else if (type == 3) script::xAssign(s, script::xOf("BlooMoo WEB"));
    else if (type == 4) script::xAssign(s, script::xOf("BlooMoo MC"));
    if (type == 1) s = script::xOf("X");
    if (objects::strictMode()) objects::strictCrash("CXVersion::toString 0x10103610 (%d of a CXString's buffer address)");
    return std::string(game().cxStringVtableText) + "." + std::to_string(s.len) + "." + std::to_string(s.cap) + ".0";
}

bool XVersion::verify(const XVersion& o) const {
    if (o.type == 0) return true;
    if (type != 1 && type != o.type) return false;
    if (major > o.major) return true;
    if (major != o.major) return false;
    return minor >= o.minor;
}

}
