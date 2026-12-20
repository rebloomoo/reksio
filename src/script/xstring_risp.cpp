// risp's CXString functions where PIKLib61 differs (RiSP-piklib61/PIKLib61.dll, read with rea ghidra on the p6
// server). PIKLib61's CXString is a CXObject (0x20 bytes, the text at +0x18); the port keeps its own string, these
// are the behaviours
#include "engine/game.h"
#include "objects/behaviour.h"
#include "script/xstring.h"

#include <algorithm>
#include <cstdio>

namespace bloomoo::script {

// CXString::toString(double) 0x10055140 (CMC_Double::toString 0x1002fd40, convert(2) 0x1002f820): CXString(char*)
// of msvcrt's _fcvt(v, 2, &dec, &sign) as it comes: the digits alone, no sign and no decimal point (1.5 is "150",
// -2.25 "225", 0.001 "")
std::string doubleToStringRisp(double v) {
    int dec = 0, sign = 0;
    return engine::game().crt->fcvt(v, 2, &dec, &sign);
}

int indexOfRisp(const std::string& s, const std::string& sub, int start) {
    const std::string t = s.c_str(), u = sub.c_str();
    int i = start < 0 ? 0 : start;
    const int len = (int)t.size(), sl = (int)u.size();
    while (i < len - sl) {
        // the first char (operator[](0) of sub: its nul when empty, never in the text), then Mid(i, i + sl) equals
        if (t[(size_t)i] == (u.empty() ? '\0' : u[0]) && t.compare((size_t)i, (size_t)sl, u) == 0) return i;
        i++;
    }
    return -1;
}

TokenPlaceRisp& tokenPlaceRisp() {
    static TokenPlaceRisp place;
    return place;
}

std::string getTokenRisp(const std::string& text, const std::string& delims, bool first) {
    // strtok's saved place (msvcrt keeps one per thread; the scripts run on one)
    std::string& buf = tokenPlaceRisp().buf;
    size_t& pos = tokenPlaceRisp().pos;
    if (first) {
        // operator delete of +0x1c, a new Length + 1 block, the text copied in
        buf = text.c_str();
        pos = 0;
    }
    const std::string d = delims.c_str();
    if (pos == std::string::npos) return "";
    while (pos < buf.size() && d.find(buf[pos]) != std::string::npos) pos++;
    if (pos >= buf.size()) {
        pos = std::string::npos;
        return "";
    }
    size_t e = pos;
    while (e < buf.size() && d.find(buf[e]) == std::string::npos) e++;
    std::string tok = buf.substr(pos, e - pos);
    // the delimiter becomes a nul and the place moves past it; at the end the place is the end
    pos = e < buf.size() ? e + 1 : buf.size();
    return tok;
}

namespace {
template <class... A>
std::string format256(const char* fmt, A... a) {
    char b[1024];
    const int n = std::snprintf(b, sizeof b, fmt, a...);
    // past 255 chars sprintf runs over the frame and its return address: a crash
    if (n > 255 && objects::strictMode()) objects::strictCrash("CXString::Format 0x100548b0 (past the 256 byte buffer)");
    return std::string(b, (size_t)(n < 0 ? 0 : std::min(n, 255)));
}
}

std::string formatRisp(const char* fmt, const std::string& a) { return format256(fmt, a.c_str()); }
std::string formatRisp(const char* fmt, const std::string& a, int b) { return format256(fmt, a.c_str(), b); }
std::string formatRisp(const char* fmt, const std::string& a, int b, const std::string& c) {
    return format256(fmt, a.c_str(), b, c.c_str());
}
std::string formatRisp(const char* fmt, const std::string& a, int b, int c) { return format256(fmt, a.c_str(), b, c); }

}
