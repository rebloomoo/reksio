#include "script/xstring.h"
#include "crt/msvcr80_printf.h"
#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/x87_math.h"
#include "platform/games.h"
#include "script/value.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace bloomoo::script {

// CXString::toNumber 0x10005dad / 0x10006343 (atoi), toDouble 0x1000245a / 0x100053da (atof),
// toString(int) 0x100066ae (_itoa base 10)
// atoi of the game's crt: msvcr80's strtoxl 0x7814cc49 holds a long at the limits, xp's atol wraps
int toNumber(const std::string& s) { return engine::game().crt->atoi(s.c_str()); }
// CXString::toDouble N 0x100fe880 / W 0x100ff100 (CMC_Double::fromString N 0x10053180 / W 0x10053600 stores it):
// atof of the game's crt. msvcr80's ___strgtold12_l 0x78150c4f takes sign, digits, point, digits, then D, E, d or e
// and the exponent, no hex, inf or nan; 25 digits at most, through 80 bit tables and __ld12tod's rounding
double toDouble(const std::string& s) { return engine::game().crt->atof(s.c_str()); }
std::string intToString(int v) { return std::to_string(v); }

// CXString::toString(double) 0x100066a4, body N 0x100fe500 / W 0x100fed80: "0" for 0, else _fcvt(v, 5, &dec, &sign)
// of the game's crt. an infinity or a nan comes out of msvcr80's _fcvt as 1#INF0, 1#QNAN, 1#IND0 with the point's
// place 1 ($I10_OUTPUT 0x78149d98, __fptostr 0x7814d32a)
std::string doubleToString(double v) {
    if (auto f = engine::game().doubleToString) return f(v);
    if (v == 0.0) return "0";
    if (std::isnan(v)) {
        // the fld at 0x100fe51c quiets a signalling nan before _fcvt
        uint64_t u;
        std::memcpy(&u, &v, 8);
        u |= 0x0008000000000000ull;
        std::memcpy(&v, &u, 8);
    }
    int dec = 0, sign = 0;
    const std::string digits = engine::game().crt->fcvt(v, 5, &dec, &sign);
    if (digits.empty()) return "0";
    std::string out;
    if (dec < 1) {
        out = "0.";
        while (dec < 0) {
            dec++;
            out += "0";
        }
        out += digits;
    } else {
        out = digits.substr(0, dec) + "." + digits.substr(dec);
    }
    // the sign test at 0x100fe6ca, false for a nan
    if (v < 0.0) out = "-" + out;
    return out;
}

// polish cp1250 letters handled like CXString::Upper / Lower
static const unsigned char kLowerPl[] = {0x9c, 0x9f, 0xb3, 0xb9, 0xbf, 0xe6, 0xea, 0xf1, 0xf3};
static const unsigned char kUpperPl[] = {0x8c, 0x8f, 0xa3, 0xa5, 0xaf, 0xc6, 0xca, 0xd1, 0xd3};

// CXString::Upper 0x100070c2 / Lower 0x10006b0e
std::string upper(const std::string& s) {
    std::string r = s;
    for (auto& c : r) {
        unsigned char u = (unsigned char)c;
        if (u >= 'a' && u <= 'z') {
            c = (char)(u - 32);
            continue;
        }
        for (int k = 0; k < 9; k++)
            if (u == kLowerPl[k]) c = (char)kUpperPl[k];
    }
    return r;
}

std::string lower(const std::string& s) {
    std::string r = s;
    for (auto& c : r) {
        unsigned char u = (unsigned char)c;
        if (u >= 'A' && u <= 'Z') {
            c = (char)(u + 32);
            continue;
        }
        for (int k = 0; k < 9; k++)
            if (u == kUpperPl[k]) c = (char)kLowerPl[k];
    }
    return r;
}

// strcmp sign, the byte loop of CMC_String::compare 0x10002f13
int compareBytes(const std::string& a, const std::string& b) {
    int r = std::strcmp(a.c_str(), b.c_str());
    return r < 0 ? -1 : (r > 0 ? 1 : 0);
}

// CXString::equalsIgnoreCase 0x10006b40: both through Upper, then compared
bool equalsIgnoreCase(const std::string& a, const std::string& b) {
    return compareBytes(upper(a), upper(b)) == 0;
}

// CXString::AllTrim 0x100057c2 = LTrim 0x1000648d + RTrim 0x10004c9b
std::string allTrim(const std::string& s, char c) {
    size_t a = 0, b = s.size();
    while (a < b && s[a] == c) a++;
    while (b > a && s[b - 1] == c) b--;
    return s.substr(a, b - a);
}

// CXString::startsWith 0x100047f0, endsWith 0x1000665e
bool startsWith(const std::string& s, const std::string& p) { return s.compare(0, p.size(), p) == 0; }
bool endsWith(const std::string& s, const std::string& p) {
    return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0;
}

// CXString::Right 0x100fd3e0 (no bounds check in the dll; clamped here)
std::string fromIndex(const std::string& s, int i) {
    if (i < 0) i = 0;
    if ((size_t)i >= s.size()) return "";
    return s.substr(i);
}

// CXString::mid 0x10002554 / Mid 0x10005bcd: a negative length copies ~4GB in the dll, "" here
std::string midRange(const std::string& s, int a, int b) {
    if (a < 0) a = 0;
    if (b > (int)s.size()) b = (int)s.size();
    if (b <= a) return "";
    return s.substr(a, b - a);
}

// CXString::Left 0x100fd0f0 (sets the length to n even past the end; clamped here)
std::string leftN(const std::string& s, int n) {
    if (n <= 0) return "";
    return s.substr(0, std::min((size_t)n, s.size()));
}

// CStringTokenizer ctor 0x100064dd / getToken 0x10003521 / nextToken 0x100015aa: separators
// skipped before a token, a token ends at the next one, so no empty tokens
std::vector<std::string> tokenize(const std::string& s, const std::string& delims) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (delims.find(c) != std::string::npos) {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

// CMC_Variable::isNumber 0x100051aa
bool isNumberLiteral(const std::string& s) {
    if (s.empty()) return false;
    char c = s[0];
    if (c != '-' && (c < '0' || c > '9')) return false;
    if (s.size() > 1 && c == '0' && s[1] != '.') return false;
    for (size_t i = 1; i < s.size(); i++) {
        char d = s[i];
        if ((d < '0' || d > '9') && d != '.') return false;
    }
    return true;
}

// ---- the runner's view of CXString ---------------------------------------------------

static void outside(const char* fn) {
    if (objects::strictMode()) objects::strictCrash(fn);
}

int xCapOf(int len) { return len > 0x1f ? len + 0x20 : 0x20; }

XStr xOf(const std::string& cstr) {
    XStr x;
    x.text = cstr.c_str();
    x.len = (int)x.text.size();
    x.cap = xCapOf(x.len);
    return x;
}

XStr xOf(const Value& v) {
    XStr x;
    x.text = v.s.c_str();
    x.len = (int)v.s.size() + v.padLen;
    x.cap = v.xcap ? v.xcap : xCapOf(x.len);
    return x;
}

// the copy has the source's capacity. strncpy pads with NULs to n and +4 becomes n. a negative n
// is a count near 4GB, the padding runs off the heap. n at the capacity or more writes past the block
XStr xLeft(const XStr& s, int n) {
    const int t = (int)s.text.size();
    if (n < 0) {
        outside("CXString::Left 0x100fd0f0 (negative count)");
        return {"", 0, s.cap};
    }
    if (n <= t) return {s.text.substr(0, (size_t)n), n, s.cap};
    if (n >= s.cap) {
        outside("CXString::Left 0x100fd0f0 (past the block)");
        return {s.text, t, s.cap};
    }
    return {s.text, n, s.cap};
}

// Right N 0x100fd3e0 / W 0x100fdc60 / WC 0x100dc650 / RC 0x100d32a0 is CXString(char*) on buffer + i, no bounds
// check in any of the four dlls. the runners hand it a copy: CMC_String::getValue (N 0x1008fb60, W 0x1008fff0,
// WC 0x10080c50, RC 0x1007b360) and the copy ctor (N 0x1000f080, W 0x1000f0c0, WC 0x10001750, RC 0x100017d0)
// malloc the source's +8 and strcpy the text alone, so past the NUL the block holds what the heap left there,
// nothing this string wrote. read inside the block (i < +8) the dll does not crash; those bytes are taken as 0,
// a chunk as the os commits it (xstring.h). before the buffer or from +8 on the read leaves the block: strict stop
XStr xRight(const XStr& s, int i) {
    const int t = (int)s.text.size();
    if (i < 0 || i >= s.cap) outside("CXString::Right 0x100fd3e0 (outside the block)");
    if (i < 0) i = 0;
    if (i > t) i = t;
    return xOf(s.text.substr((size_t)i));
}

// +4 is end - start. count 0 reads nothing, whatever the start. negative is Left's negative count
XStr xMid(const XStr& s, int a, int b) {
    const int t = (int)s.text.size();
    const int n = (int)((unsigned)b - (unsigned)a);
    if (n < 0) {
        outside("CXString::Mid 0x100fd2f0 (negative count)");
        return {"", 0, s.cap};
    }
    if (n == 0) return {"", 0, s.cap};
    if (a < 0 || a > t) {
        // strncpy from buffer + a (N 0x100fd2f0, RC 0x100d3180): inside the block past the NUL the heap's bytes,
        // taken as 0 (xRight), so nothing is copied and the count pads with NULs. before the buffer or from +8 on
        // the read leaves the block: strict stop. dest[n] = 0 in a block of +8: past it from n = +8 on
        if (a < 0 || a >= s.cap) outside("CXString::Mid 0x100fd2f0 (outside the block)");
        if (n >= s.cap) outside("CXString::Mid 0x100fd2f0 (past the block)");
        // +4 is the count all the same
        const std::string g = midRange(s.text, a, b);
        return {g, n < s.cap ? n : (int)g.size(), s.cap};
    }
    if (n <= t - a) return {s.text.substr((size_t)a, (size_t)n), n, s.cap};
    if (n >= s.cap) {
        outside("CXString::Mid 0x100fd2f0 (past the block)");
        return {s.text.substr((size_t)a), t - a, s.cap};
    }
    return {s.text.substr((size_t)a), n, s.cap};
}

// operator+= on a copy of a. in place RiKN 0x100fc8e0 copies to buffer + a.len, so after padding the
// new text sits behind a NUL and is not seen. RiKWA 0x100fd130 is strcat there: it is seen. a new
// buffer is strcpy then strcat in both: it is seen
XStr xConcat(const XStr& a, const XStr& b) {
    const int sum = a.len + b.len;
    if (sum < a.cap) {
        const bool seen = a.len == (int)a.text.size() || platform::isGame(platform::GameId::rikwa);
        return {seen ? a.text + b.text : a.text, sum, a.cap};
    }
    return {a.text + b.text, sum, sum + 0x20};
}

// operator+=(char) 0x100fcad0: the capacity doubles, behind a NUL the byte is not seen
static void xPut(XStr& x, char c) {
    if (x.len >= x.cap - 2) x.cap *= 2;
    if (c && x.len == (int)x.text.size()) x.text += c;
    x.len++;
}

// CXString::replace 0x100fe8b0: every byte up to +4, a matching first byte asks Mid to the length of from
XStr xReplace(const XStr& s, const XStr& from, const XStr& to) {
    XStr r = xOf(std::string());
    const int t = (int)s.text.size();
    const char first = from.text.empty() ? 0 : from.text[0];
    for (int i = 0; i < s.len; i++) {
        // the copy's block past its terminator is the heap's, taken as 0 (xRight); +4 stays inside the block
        if (i >= s.cap) outside("CXString::replace 0x100fe8b0 (past the block)");
        const char c = i < t ? s.text[i] : 0;
        if (c == first && xMid(s, i, (int)((unsigned)i + (unsigned)from.len)).text == from.text) {
            r = xConcat(r, to);
            // from of length 0 at a padding NUL: i does not move, it appends until new fails
            if (from.len == 0) {
                outside("CXString::replace 0x100fe8b0 (empty from on padding)");
                continue;
            }
            i += from.len - 1;
            continue;
        }
        xPut(r, c);
    }
    return r;
}

// CMC_Variable_Runner::not on a STRING (N 0x1009b050): CXString("") and operator+=(char) of each byte of the
// getValue copy from +4 - 1 down to 0. past the text the copy's bytes are the heap's, taken as 0 (xRight): a
// padded string's first byte is a NUL and the rest sits behind it (xPut)
XStr xReverse(const XStr& s) {
    XStr r = xOf(std::string());
    const int t = (int)s.text.size();
    for (int k = s.len - 1; k >= 0; k--) xPut(r, k < t ? s.text[(size_t)k] : 0);
    return r;
}

bool xInBlock(const XStr& s, int i) { return i >= 0 && i < s.cap; }

void xAssign(XStr& dst, const XStr& src) {
    dst.cap = src.cap <= dst.cap ? dst.cap : src.len + 0x20;
    dst.text = src.text;
    dst.len = src.len;
}

void xAssign(XStr& dst, const char* src) {
    if (!src) return;
    const int n = (int)std::strlen(src);
    if (n >= dst.cap) dst.cap = n + 0x20;
    dst.text = src;
    dst.len = n;
}

void xAssignDouble(XStr& dst, double v) {
    std::string t = engine::game().crt->gcvt(v, 9);
    if (t.size() > 11) {
        outside("CXString::operator=(double) 0x100fc850 (_gcvt past the 12 byte buffer: the cookie check fails)");
        t.resize(11);
    }
    dst.text = t;
    dst.len = (int)t.size();
}

static char xByteAt(const XStr& s, int i, const char* fn);

bool xFilterFits(const XStr& pattern, const XStr& arg) {
    if (arg.text == "*" || arg.text == "*.*") return true;
    int k = 0;
    for (int j = 0; j < arg.len; j++) {
        const char c = xByteAt(pattern, j + k, "CXString::FilterFits 0x100ff160 (past the pattern's block)");
        if (c == '?') continue;
        if (c == '*') {
            if (pattern.len > arg.len) k = pattern.len - arg.len;
            else if (xByteAt(pattern, j + k + 1, "CXString::FilterFits 0x100ff160 (past the pattern's block)") == 0)
                return true;
            continue;
        }
        if (c != xByteAt(arg, j, "CXString::FilterFits 0x100ff160 (past the argument's block)")) return false;
    }
    return true;
}

// CMC_Double::round 0x100054bb
int roundHalfAway(double v) {
    const int i = engine::game().crt->ftol(v);  // 0x10052a66
    const double f = std::fabs(objects::x87::fsub(v, (double)i));  // 0x10052a75, a nan keeps i
    if (f >= 0.5) return (int)((unsigned)i + (v > 0 ? 1u : 0xffffffffu));
    return i;
}

// CXString::getCount 0x10005a92
int countChar(const std::string& s, char c) {
    int n = 0;
    for (char x : s) n += (x == c);
    return n;
}

// CXString::toString(double) of riwc (RiWC-Patched/BlooMooDLL.dll 0x100de010) and ric (RiC-Patched/PIKLIB8.dll
// 0x100d4cd0, the same but for its Find('.') being the call where riwc inlines the loop), read with rea ghidra,
// decompile and instruction listing. rikn / rikwa's is doubleToString above.
// _fcvt(v, 5, &dec, &sign) of the game's crt first (the double pushed as two dwords, no fld: a signalling nan stays
// so), its text copied ("" for null). the prefix "-" when v < 0.0 (fcomp 0.0, C0: a nan too), else "". a flag:
// v != 0.0 (C3 clear, so not a nan) and v * v < 1.0. then while v > 0.0 and v * 10.0001 < 1.0 (the double
// 0x10118e38): the prefix gets "0" and v *= 10.0 (fst back to the double). an empty digit text becomes "0".
// dec > 0: prefix + Left(dec) + "." + Right(dec) (Right 0x100dc650 is the text from index dec); else prefix +
// digits. with the flag, a result with no '.' gets "0." in front, so a negative v between -1 and 0 gives "0.-..."
// where rikn gives "-0..."; 0 gives the digits _fcvt makes, not "0"
std::string doubleToStringRiwcRic(double v) {
    int dec = 0, sign = 0;
    std::string digits = engine::game().crt->fcvt(v, 5, &dec, &sign);
    std::string prefix = (v < 0.0 || v != v) ? "-" : "";
    const bool frac = !(v == 0.0 || v != v) && v * v < 1.0;
    while (v > 0.0 && v * 10.0001 < 1.0) {
        prefix += "0";
        v = v * 10.0;
    }
    if (digits.empty()) digits = "0";
    std::string out = prefix;
    if (dec > 0) {
        // Right(dec) starts dec bytes into the buffer: past its end it reads the heap
        out += digits.substr(0, (size_t)dec) + "." + (dec <= (int)digits.size() ? digits.substr((size_t)dec) : "");
    } else {
        out += digits;
    }
    if (frac && out.find('.') == std::string::npos) out = "0." + out;
    return out;
}

// CXString::FindLast(char) of riwc 0x100dc880 and ric 0x100d34d0 (RET 4: no start, rikn's FindLast(char, int)
// 0x100fd580 takes one, -1 the length): -1 for a null buffer; from the stored length - 1 down to 0, the first equal
// byte's index, else -1
int findLastNoStart(const std::string& s, char ch) {
    for (int i = (int)s.size() - 1; i >= 0; i--)
        if (s[(size_t)i] == ch) return i;
    return -1;
}

// port wave port-rikn: the CXString members no earlier wave ported (N and W the same code, masked; unreachable in
// RiKN/RiKwA unless the header says otherwise: each body's only reference is its stub, whose only one is the export
// table). the bytes of the block past the text are the heap's (taken as 0, xInBlock); outside it: a strict stop

// the byte at i of the block: the text, its NUL, the padding (0); outside the block the heap's
static char xByteAt(const XStr& s, int i, const char* fn) {
    if (!xInBlock(s, i)) {
        outside(fn);
        return 0;
    }
    return i < (int)s.text.size() ? s.text[(size_t)i] : 0;
}

XStr xSized(int n) { return {"", 1, n}; }

char xGetAt(const XStr& s, int i) {
    if (i != -1) return xByteAt(s, i, "CXString::GetAt 0x100fc790 (outside the block)");
    return xByteAt(s, s.len > 0 ? s.len - 1 : -1, "CXString::GetAt 0x100fc790 (the byte before the buffer)");
}

char xLastChar(const XStr& s) { return xGetAt(s, -1); }

bool xIsString(const XStr& s) { return s.len > 0; }

// the nine cp1250 letters of each case Upper / Lower map, compared as the dll's signed chars
static bool lowerByte(char c) {
    if (c >= 'a' && c <= 'z') return true;
    for (int v : {-0x47, -0x1a, -0x16, -0x4d, -0xd, -0xf, -100, -0x61, -0x41})
        if (c == (char)v) return true;
    return false;
}
static bool upperByte(char c) {
    if (c >= 'A' && c <= 'Z') return true;
    for (int v : {-0x5b, -0x3a, -0x36, -0x5d, -0x2d, -0x2f, -0x74, -0x51, -0x71})
        if (c == (char)v) return true;
    return false;
}

bool xIsLower(const XStr& s) {
    bool r = true;
    for (int i = 0; i < s.len; i++)
        if (!lowerByte(xByteAt(s, i, "CXString::IsLower 0x100fcce0 (past the block)"))) r = false;
    return r;
}

bool xIsUpper(const XStr& s) {
    bool r = true;
    for (int i = 0; i < s.len; i++)
        if (!upperByte(xByteAt(s, i, "CXString::IsUpper 0x100fcd50 (past the block)"))) r = false;
    return r;
}

void xFillWith(XStr& s, char c, int n) {
    // malloc(n + 1) of a negative n, then the NUL at [n]: before the block
    if (n < 0) {
        outside("CXString::FillWith 0x100fd4d0 (negative count)");
        s.text.clear();
        s.len = n;
        return;
    }
    // a NUL c: the text ends at once, the length stays n
    s.text = c ? std::string((size_t)n, c) : std::string();
    s.len = n;
}

// the five Format overloads: msvcr80's sprintf (crt/msvcr80_printf.cpp) into a 256 byte stack buffer, then
// operator=(char*); a CXString argument goes as its buffer pointer (+0xc). a text past 255 bytes runs over the buffer
// into the security cookie, and __security_check_cookie ends the process at the return (a strict stop; the guard
// keeps the first 255)
static std::string formatOf(const char* fmt, const std::vector<crt::msvcr80::PrintfArg>& args) {
    std::string out = crt::msvcr80::sprintf(fmt, args);
    if (out.size() > 255) {
        outside("CXString::Format (past the 256 byte buffer: the cookie check fails)");
        return out.substr(0, 255);
    }
    return out;
}

using crt::msvcr80::argInt;
using crt::msvcr80::argText;

void xFormat(XStr& s, const char* fmt, int a, int b) { xAssign(s, formatOf(fmt, {argInt(a), argInt(b)}).c_str()); }
void xFormat(XStr& s, const char* fmt, const XStr& a) { xAssign(s, formatOf(fmt, {argText(a.text)}).c_str()); }
void xFormat(XStr& s, const char* fmt, const XStr& a, int b) {
    xAssign(s, formatOf(fmt, {argText(a.text), argInt(b)}).c_str());
}
void xFormat(XStr& s, const char* fmt, const XStr& a, int b, const XStr& c) {
    xAssign(s, formatOf(fmt, {argText(a.text), argInt(b), argText(c.text)}).c_str());
}
void xFormat(XStr& s, const char* fmt, const XStr& a, int b, int c) {
    xAssign(s, formatOf(fmt, {argText(a.text), argInt(b), argInt(c)}).c_str());
}

void xToPoint(const XStr& s, int& x, int& y) {
    auto t = tokenize(s.text, ".|, ");
    x = t.size() > 0 ? engine::game().crt->atoi(t[0].c_str()) : 0;
    y = t.size() > 1 ? engine::game().crt->atoi(t[1].c_str()) : 0;
}

int xToLong(const XStr& s) { return engine::game().crt->atoi(s.text.c_str()); }

void xAppend(XStr& a, const XStr& b) {
    // W 0x100fd130 is strcat below the capacity (script/xstring_rikwa.cpp)
    if (auto own = engine::game().xAppendCx) return own(a, b);
    const int sum = a.len + b.len;
    if (sum < a.cap) {
        // strcpy at +4: behind a padding NUL the appended text is not seen
        if (a.len == (int)a.text.size()) a.text += b.text;
        a.len = sum;
        return;
    }
    a.cap = sum + 0x20;
    a.text += b.text;
    a.len = sum;
}

void xReplaceOnce(XStr& s, const XStr& from, const XStr& to, int start) {
    XStr r = xOf(std::string());
    const char first = from.text.empty() ? 0 : from.text[0];
    for (int i = start; i < s.len; i++) {
        const char c = xByteAt(s, i, "CXString::replaceOnce 0x100fea30 (outside the block)");
        if (c == first && xMid(s, i, (int)((unsigned)from.len + (unsigned)i)).text == from.text) {
            xAppend(r, to);
            xAppend(r, xRight(s, (int)((unsigned)from.len + (unsigned)i)));
            break;
        }
        xPut(r, c);
    }
    xAssign(s, r);
}

void xRemoveTag(XStr& s, const XStr& tag) {
    XStr r = xOf(std::string());
    for (int i = 0; i < s.len; i++) {
        const char c = xByteAt(s, i, "CXString::removeTag 0x100fee00 (outside the block)");
        if (c != '<') {
            xPut(r, c);
            continue;
        }
        const int end = std::min(tag.len + i + 1, s.len);
        if (xMid(s, i + 1, end).text != tag.text) {
            xPut(r, c);
            continue;
        }
        // the first '>' from i in the text (its NUL ends the search): the walk goes on behind it. none: -1, so
        // the walk starts again at 0 with the result kept and finds the same tag again, for ever (malloc fails
        // in the end): a strict stop, the guard ends the walk
        int j = -1;
        for (int k = i; k < (int)s.text.size(); k++)
            if (s.text[(size_t)k] == '>') {
                j = k;
                break;
            }
        if (j < 0) {
            outside("CXString::removeTag 0x100fee00 (an open tag: the walk never ends)");
            break;
        }
        i = j;
    }
    xAssign(s, r);
}

}
