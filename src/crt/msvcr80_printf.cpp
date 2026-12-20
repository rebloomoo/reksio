// msvcr80's sprintf and _gcvt (crt/msvcr80_printf.h), instruction for instruction from the rea listings of the game's
// msvcr80.dll. the digits are _fltout2 0x78149d0a and __fptostr 0x7814d32a of engine/crt_msvcr80_float.cpp
#include "crt/msvcr80_printf.h"

#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <cstring>

#include "engine/crt_msvcr80.h"
#include "objects/behaviour.h"

namespace bloomoo::crt::msvcr80 {

using engine::msvcr80::Strflt;

namespace {

// _invalid_parameter with no handler set (the dll sets none): _invoke_watson ends the process
void invalidParameter(const char* where) {
    if (objects::strictMode()) objects::strictCrash(where);
    std::fprintf(stderr, "msvcr80 %s: invalid parameter, the process ends\n", where);
}

// the size checks give these errnos to the caller (ERANGE 0x22) or end the process (EINVAL 0x16)
constexpr int kEinval = 0x16, kErange = 0x22;
constexpr size_t kNoSize = (size_t)-1;

// __shift 0x78149321: the string at p moved n places on, its nul with it
void shift(char* p, int n) {
    if (n != 0) std::memmove(p + n, p, std::strlen(p) + 1);
}


// __cftoe2_l 0x7814933e (buf in eax): the strflt's digits made "d.ddde+xxx". a size not above max(ndec, 0) + 9 is
// ERANGE; with g a slot shifted in first for the digit that goes before the point
int cftoe2(char* buf, size_t size, int ndec, int caps, const Strflt& s, bool g) {
    if (buf == nullptr || size == 0) {
        invalidParameter("__cftoe2_l 0x7814933e (EINVAL)");
        return kEinval;
    }
    if (!((size_t)((ndec < 1 ? 0 : ndec) + 9) < size)) {
        invalidParameter("__cftoe2_l 0x7814933e (ERANGE)");
        return kErange;
    }
    if (g) shift(buf + (s.sign == '-' ? 1 : 0), ndec > 0 ? 1 : 0);
    char* p = buf;
    if (s.sign == '-') *p++ = '-';
    if (ndec > 0) {
        p[0] = p[1];
        p++;
        *p = '.';
    }
    char* e = p + (g ? 0 : 1) + ndec;
    // strcpy_s(e, size - (e - buf), "e+000"): a failure is _invoke_watson
    if (size != kNoSize && (size_t)(buf + size - e) < 6) invalidParameter("__cftoe2_l 0x7814933e (strcpy_s)");
    std::strcpy(e, "e+000");
    if (caps) e[0] = 'E';
    if (s.mantissa[0] != '0') {
        int x = s.decpt - 1;
        if (x < 0) {
            x = -x;
            e[1] = '-';
        }
        if (x >= 100) {
            e[2] = (char)(e[2] + x / 100);
            x %= 100;
        }
        if (x >= 10) {
            e[3] = (char)(e[3] + x / 10);
            x %= 10;
        }
        e[4] = (char)(e[4] + x);
    }
    // _set_output_format's _TWO_DIGIT_EXPONENT (bit 0 of 0x781c44c4) is never set: the dll does not import it
    return 0;
}

// __cftof2_l 0x78149908 (buf in ecx, the strflt in eax)
int cftof2(char* buf, size_t size, int ndec, bool g, const Strflt& s) {
    if (buf == nullptr || size == 0) {
        invalidParameter("__cftof2_l 0x78149908 (EINVAL)");
        return kEinval;
    }
    const int decpt = s.decpt;
    if (g && decpt - 1 == ndec) {
        char* q = buf + (s.sign == '-' ? 1 : 0) + (decpt - 1);
        q[0] = '0';
        q[1] = 0;
    }
    char* p = buf;
    if (s.sign == '-') *p++ = '-';
    if (decpt <= 0) {
        shift(p, 1);
        *p++ = '0';
    } else {
        p += decpt;
    }
    if (ndec > 0) {
        shift(p, 1);
        *p++ = '.';
        if (decpt < 0) {
            const int n = -decpt;
            if (g || !(ndec < n)) ndec = n;
            shift(p, ndec);
            std::memset(p, '0', (size_t)ndec);
        }
    }
    return 0;
}

// __cftoe_l 0x781494ab
int cftoe(double v, char* buf, size_t size, int ndec, int caps) {
    Strflt s = engine::msvcr80::fltout2(v);
    if (buf == nullptr || size == 0) {
        invalidParameter("__cftoe_l 0x781494ab (EINVAL)");
        return kEinval;
    }
    const int neg = s.sign == '-' ? 1 : 0, pt = ndec > 0 ? 1 : 0;
    const size_t sz = size == kNoSize ? kNoSize : size - neg - pt;
    engine::msvcr80::fptostr(buf + pt + neg, sz, ndec + 1, s);
    return cftoe2(buf, size, ndec, caps, s, false);
}

// __cftof_l 0x781499fd
int cftof(double v, char* buf, size_t size, int ndec) {
    Strflt s = engine::msvcr80::fltout2(v);
    if (buf == nullptr || size == 0) {
        invalidParameter("__cftof_l 0x781499fd (EINVAL)");
        return kEinval;
    }
    const int neg = s.sign == '-' ? 1 : 0;
    const size_t sz = size == kNoSize ? kNoSize : size - neg;
    engine::msvcr80::fptostr(buf + neg, sz, s.decpt + ndec, s);
    return cftof2(buf, size, ndec, false, s);
}

// __cftog_l 0x78149ad1: e style below -4 or from the precision on (the point's place after the rounding), else f
// style with the precision as significant digits; a rounding that carried drops the last digit
int cftog(double v, char* buf, size_t size, int prec, int caps) {
    Strflt s = engine::msvcr80::fltout2(v);
    if (buf == nullptr || size == 0) {
        invalidParameter("__cftog_l 0x78149ad1 (EINVAL)");
        return kEinval;
    }
    const int magnitude = s.decpt - 1;
    const int neg = s.sign == '-' ? 1 : 0;
    const size_t sz = size == kNoSize ? kNoSize : size - neg;
    char* p = buf + neg;
    engine::msvcr80::fptostr(p, sz, prec, s);
    const int x = s.decpt - 1;
    if (x < -4 || x >= prec) return cftoe2(buf, size, prec, caps, s, true);
    if (magnitude < x) p[std::strlen(p) - 1] = 0;
    return cftof2(buf, size, prec, true, s);
}

// __cftoa_l 0x78149597: the hex form "0xh.hhhp+d"
int cftoa(double v, char* buf, size_t size, int prec, int caps) {
    if (prec < 0) prec = 0;
    if (buf == nullptr || size == 0) {
        invalidParameter("__cftoa_l 0x78149597 (EINVAL)");
        return kEinval;
    }
    buf[0] = 0;
    if (size <= (size_t)prec + 0xb) {
        invalidParameter("__cftoa_l 0x78149597 (ERANGE)");
        return kErange;
    }
    uint64_t u;
    std::memcpy(&u, &v, 8);
    const uint32_t hi = (uint32_t)(u >> 32);
    const char x = caps ? 'X' : 'x', pc = caps ? 'P' : 'p';
    if ((hi >> 20 & 0x7ff) == 0x7ff) {
        // an infinity or a nan: __cftoe into buf + 2, a '-' moved to the front, "0x" over the start, the 'e' a 'p'
        // and the text cut 3 on from it
        if (cftoe(v, buf + 2, size == kNoSize ? kNoSize : size - 2, prec, 0) != 0) {
            buf[0] = 0;
            return 0;
        }
        char* b = buf;
        if (b[2] == '-') *b++ = '-';
        b[0] = '0';
        b[1] = x;
        char* e = std::strrchr(b + 2, 'e');
        if (e != nullptr) {
            *e = pc;
            e[3] = 0;
        }
        return 0;
    }
    char* b = buf;
    if (hi & 0x80000000u) *b++ = '-';
    b[0] = '0';
    b[1] = x;
    const int hexadd = caps ? 7 : 0x27;
    int bias = 0x3ff;
    if ((u & 0x7ff0000000000000ull) == 0) {
        b[2] = '0';
        bias = (u & 0x000fffffffffffffull) == 0 ? 0 : 0x3fe;
    } else {
        b[2] = '1';
    }
    char* point = b + 3;
    char* p = b + 4;
    *point = prec == 0 ? 0 : '.';
    const uint64_t mant = u & 0x000fffffffffffffull;
    if (mant != 0) {
        uint64_t mask = 0x000f000000000000ull;
        int sh = 0x30;
        while (prec > 0) {
            int d = (int)((mant & mask) >> sh) + '0';
            if (d > '9') d += hexadd;
            *p++ = (char)d;
            mask >>= 4;
            sh -= 4;
            prec--;
            if ((int16_t)sh < 0) break;
        }
        if ((int16_t)sh >= 0 && ((mant & mask) >> sh) > 8) {
            // the rounding: back over the f's, the leading digit when it reaches the point
            char* q = p;
            char* r;
            for (;;) {
                r = q - 1;
                if (*r != 'f' && *r != 'F') break;
                *r = '0';
                q = r;
            }
            if (r == point) q[-2] = (char)(q[-2] + 1);
            else if (*r == '9') *r = (char)(hexadd + ':');
            else *r = (char)(*r + 1);
        }
    }
    if (prec > 0) {
        std::memset(p, '0', (size_t)prec);
        p += prec;
    }
    if (*point == 0) p = point;
    *p = pc;
    int64_t ex = (int64_t)(uint32_t)(hi >> 20 & 0x7ff) - bias;
    if (ex < 0) {
        p[1] = '-';
        ex = -ex;
    } else {
        p[1] = '+';
    }
    char* d0 = p + 2;
    *d0 = '0';
    char* d = d0;
    if (ex >= 1000) {
        *d++ = (char)(ex / 1000 + '0');
        ex %= 1000;
    }
    if (d != d0 || ex >= 100) {
        *d++ = (char)(ex / 100 + '0');
        ex %= 100;
    }
    if (d != d0 || ex >= 10) {
        *d++ = (char)(ex / 10 + '0');
        ex %= 10;
    }
    *d = (char)(ex + '0');
    d[1] = 0;
    return 0;
}

}  // namespace

int cfltcvt(double v, char* buf, size_t size, int format, int precision, int caps) {
    if (format == 'e' || format == 'E') return cftoe(v, buf, size, precision, caps);
    if (format == 'f') return cftof(v, buf, size, precision);
    if (format == 'a' || format == 'A') return cftoa(v, buf, size, precision, caps);
    return cftog(v, buf, size, precision, caps);
}

void forcdecpt(char* buf) {
    // the first character is passed over whatever it is, then the digits, up to an 'e' (either case)
    bool stop = std::tolower((unsigned char)*buf) == 'e';
    while (!stop) {
        buf++;
        stop = !(*buf >= '0' && *buf <= '9');
    }
    if (std::tolower((unsigned char)*buf) == 'x') buf += 2;
    char held = *buf;
    *buf = '.';
    do {
        buf++;
        const char c = *buf;
        *buf = held;
        held = c;
    } while (*buf != 0);
}

void cropzeros(char* buf) {
    char c = *buf;
    while (c != 0 && c != '.') c = *++buf;
    if (*buf == 0) return;
    char* q;
    do {
        buf++;
        c = *buf;
        q = buf;
    } while (c != 0 && c != 'e' && c != 'E');
    char* r;
    do {
        r = q;
        q = r - 1;
    } while (*q == '0');
    if (*q == '.') q = r - 2;
    do {
        c = *buf++;
        *++q = c;
    } while (c != 0);
}

std::string gcvt(double v, int ndigits) {
    // _gcvt_s(buf, -1, v, ndigits): ndigits as unsigned below the size; the exponent of a first _fltout2 picks
    // the form, then the zeros before an 'e' or the end dropped after the point (the point stays)
    char buf[0x800] = {};
    if (!((unsigned)ndigits < 0xffffffffu)) {
        invalidParameter("_gcvt_s 0x78151f9e (ERANGE)");
        return "";
    }
    const Strflt s = engine::msvcr80::fltout2(v);
    const int x = s.decpt - 1;
    const int err = (x < -1 || ndigits - 1 < x) ? cftoe(v, buf, kNoSize, ndigits - 1, 0)
                                                : cftof(v, buf, kNoSize, ndigits - s.decpt);
    if (err != 0) return buf;
    char* p = buf;
    while (*p != 0 && *p != '.') p++;
    if (*p != 0) {
        char* q;
        do {
            p++;
            q = p;
        } while (*p != 0 && *p != 'e');
        do q--;
        while (*q == '0');
        char c;
        do {
            c = *p++;
            *++q = c;
        } while (c != 0);
    }
    return buf;
}

namespace {

// _output_l's class and state table (0x78196140, 0x80 bytes): the low nibble of [c - 0x20] the character's class,
// the high nibble of [class * 8 + state] the next state
const uint8_t kLookup[0x80] = {
    0x06, 0x00, 0x00, 0x06, 0x00, 0x01, 0x00, 0x00, 0x10, 0x00, 0x03, 0x06, 0x00, 0x06, 0x02, 0x10, 0x04, 0x45, 0x45,
    0x45, 0x05, 0x05, 0x05, 0x05, 0x05, 0x35, 0x30, 0x00, 0x50, 0x00, 0x00, 0x00, 0x00, 0x28, 0x20, 0x38, 0x50, 0x58,
    0x07, 0x08, 0x00, 0x37, 0x30, 0x30, 0x57, 0x50, 0x07, 0x00, 0x00, 0x20, 0x20, 0x08, 0x00, 0x00, 0x00, 0x00, 0x08,
    0x60, 0x68, 0x60, 0x60, 0x60, 0x60, 0x00, 0x00, 0x78, 0x70, 0x78, 0x78, 0x78, 0x78, 0x08, 0x07, 0x08, 0x00, 0x00,
    0x07, 0x00, 0x08, 0x08, 0x08, 0x00, 0x00, 0x08, 0x00, 0x08, 0x00, 0x07, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x06, 0x80, 0x80, 0x86, 0x80, 0x81, 0x80, 0x00, 0x00, 0x10, 0x03, 0x86, 0x80, 0x86, 0x82, 0x80, 0x14, 0x05,
    0x05, 0x45, 0x45, 0x45, 0x85, 0x85, 0x85, 0x05, 0x00, 0x00, 0x30, 0x30, 0x80, 0x50};

// the flags of _output_l (local_214)
enum : uint32_t {
    kSign = 1, kSpace = 2, kLeft = 4, kLeadZero = 8, kLong = 0x10, kShort = 0x20, kSigned = 0x40, kAlternate = 0x80,
    kNegative = 0x100, kForceOctal = 0x200, kWide = 0x800, kLongLong = 0x1000, kI64 = 0x8000,
};

// the va_list over the caller's dwords
struct Args {
    const std::vector<PrintfArg>& a;
    size_t next = 0;
    void unknown(const char* what) {
        std::fprintf(stderr, "msvcr80 sprintf: %s, which the port cannot know (0 taken)\n", what);
    }
    uint32_t value() {
        if (next >= a.size()) {
            next++;
            unknown("a conversion reads past the arguments the caller pushed (its own frame)");
            return 0;
        }
        const PrintfArg& x = a[next++];
        if (x.isText) {
            unknown("a number read from a text argument (the text's heap address)");
            return 0;
        }
        return x.value;
    }
    // a pointer to chars: the text, null, or a value as an address
    const PrintfArg* pointer(bool& isNull) {
        isNull = false;
        if (next >= a.size()) {
            next++;
            unknown("a string read past the arguments the caller pushed (a pointer from its frame)");
            isNull = true;
            return nullptr;
        }
        const PrintfArg& x = a[next++];
        if (x.isText) return &x;
        if (x.value == 0) {
            isNull = true;
            return nullptr;
        }
        if (x.value < 0x10000) objects::strictCrash("sprintf: a string read through a small number (the reserved low page)");
        unknown("a string read through a number as its address");
        isNull = true;
        return nullptr;
    }
};

// the text a conversion leaves (local_220, local_224): it outlives the conversion, as the dll's locals do, so a
// conversion with a type _output_l does not know writes the previous one's again
struct Text {
    enum Kind { None, Buf, Heap, Freed, Arg, Null, WNull } kind = None;
    int off = 0;              // into buf, the malloc'd block, or the argument's text
    const PrintfArg* arg = nullptr;
};

}  // namespace

std::string sprintf(const char* fmt, const std::vector<PrintfArg>& argv) {
    if (fmt == nullptr) {
        invalidParameter("sprintf 0x781771de (a null format)");
        return "";
    }
    std::string out;
    int charsout = 0;
    Args args{argv};
    // local_210: 0x200 bytes for the digits and the float text, a malloc'd one past a precision of 0xa3
    char buf[0x200 + 0x15d + 0x200] = {};
    std::vector<char> heap;
    const char* kNullText = "(null)";
    const char16_t* kNullWide = u"(null)";
    uint32_t flags = 0;
    int width = 0, precision = -1, prefixlen = 0, textlen = 0, hexadd = 0, capexp = 0;
    bool noOutput = false, wideText = false;
    char prefix[2] = {0, 0};
    Text text;
    int state = 0;
    const unsigned char* p = (const unsigned char*)fmt;
    unsigned char c = *p;
    auto writeChar = [&](char ch) {
        out.push_back(ch);
        charsout++;
    };
    auto multi = [&](char ch, int n) {
        for (; n > 0; n--) writeChar(ch);
    };
    // the bytes of the current text (narrow)
    auto textByte = [&](int i) -> char {
        switch (text.kind) {
        case Text::Buf: return buf[text.off + i];
        case Text::Heap: return heap[(size_t)(text.off + i)];
        case Text::Freed: args.unknown("a conversion type _output_l does not know writes the freed float block"); return 0;
        case Text::Arg: {
            const std::string& t = text.arg->text;
            const int k = text.off + i;
            if (k <= (int)t.size()) return k < (int)t.size() ? t[(size_t)k] : 0;
            args.unknown("a text read past its terminating nul (the heap after it)");
            return 0;
        }
        case Text::Null: return kNullText[text.off + i];
        default: return 0;
        }
    };
    auto textWide = [&](int i) -> char16_t {
        if (text.kind == Text::WNull) return kNullWide[i];
        return (char16_t)((unsigned char)textByte(2 * i) | (unsigned char)textByte(2 * i + 1) << 8);
    };
    bool bufIsHeap = false;
    while (c != 0 && charsout >= 0) {
        const unsigned char* next = p + 1;
        const int cls = (unsigned char)(c - 0x20) < 0x59 ? kLookup[c - 0x20] & 0xf : 0;
        state = (int)(int8_t)kLookup[cls * 8 + state] >> 4;
        bool normal = state == 0;
        if (state == 6) {
            if (c == 'I') {
                if (next[0] == '6' && next[1] == '4') {
                    flags |= kI64;
                    next += 2;
                } else if (next[0] == '3' && next[1] == '2') {
                    flags &= ~kI64;
                    next += 2;
                } else if (next[0] != 'd' && next[0] != 'i' && next[0] != 'o' && next[0] != 'u' && next[0] != 'x' &&
                           next[0] != 'X') {
                    state = 0;
                    normal = true;
                }
            } else if (c == 'h') {
                flags |= kShort;
            } else if (c == 'l') {
                if (*next == 'l') {
                    flags |= kLongLong;
                    next++;
                } else {
                    flags |= kLong;
                }
            } else if (c == 'w') {
                flags |= kWide;
            }
        }
        if (normal) {
            // the c locale has no lead bytes
            wideText = false;
            writeChar((char)c);
        } else if (state == 1) {
            precision = -1;
            capexp = 0;
            noOutput = false;
            width = 0;
            prefixlen = 0;
            flags = 0;
            wideText = false;
        } else if (state == 2) {
            if (c == ' ') flags |= kSpace;
            else if (c == '#') flags |= kAlternate;
            else if (c == '+') flags |= kSign;
            else if (c == '-') flags |= kLeft;
            else if (c == '0') flags |= kLeadZero;
        } else if (state == 3) {
            if (c == '*') {
                width = (int32_t)args.value();
                if (width < 0) {
                    flags |= kLeft;
                    width = -width;
                }
            } else {
                width = width * 10 - 0x30 + (int)(signed char)c;
            }
        } else if (state == 4) {
            precision = 0;
        } else if (state == 5) {
            if (c == '*') {
                precision = (int32_t)args.value();
                if (precision < 0) precision = -1;
            } else {
                precision = precision * 10 - 0x30 + (int)(signed char)c;
            }
        } else if (state == 7) {
            bool show = true;  // the output at 0x78141bdd
            bool integer = false;
            int radix = 0;
            unsigned char t = c;
            if (t == 'd' || t == 'i') {
                flags |= kSigned;
                radix = 10;
                integer = true;
            } else if (t == 'u') {
                radix = 10;
                integer = true;
            } else if (t == 'o') {
                radix = 8;
                if (flags & kAlternate) flags |= kForceOctal;
                integer = true;
            } else if (t == 'x' || t == 'X' || t == 'p') {
                if (t == 'p') precision = 8;
                hexadd = t == 'x' ? 0x27 : 7;
                radix = 16;
                if (flags & kAlternate) {
                    prefix[0] = '0';
                    prefix[1] = (char)(hexadd + 0x51);
                    prefixlen = 2;
                }
                integer = true;
            } else if (t == 's' || t == 'S') {
                if (t == 'S' && (flags & 0x830) == 0) flags |= kWide;
                const int limit = precision == -1 ? 0x7fffffff : precision;
                bool isNull;
                const PrintfArg* a = args.pointer(isNull);
                if ((flags & 0x810) == 0) {
                    text = isNull ? Text{Text::Null, 0, nullptr} : Text{Text::Arg, 0, a};
                    int n = 0, left = limit;
                    while (left != 0 && (left--, textByte(n) != 0)) n++;
                    textlen = n;
                } else {
                    text = isNull ? Text{Text::WNull, 0, nullptr} : Text{Text::Arg, 0, a};
                    wideText = true;
                    int n = 0, left = limit;
                    while (left != 0 && (left--, textWide(n) != 0)) n++;
                    textlen = n;
                }
            } else if (t == 'c' || t == 'C') {
                if (t == 'C' && (flags & 0x830) == 0) flags |= kWide;
                const uint32_t v = args.value();
                if ((flags & 0x810) == 0) {
                    buf[0] = (char)v;
                    textlen = 1;
                } else {
                    // wctomb_s in the c locale: a wide character above 0xff is EILSEQ
                    const uint16_t w = (uint16_t)v;
                    if (w > 0xff) noOutput = true;
                    else buf[0] = (char)w, textlen = 1;
                }
                text = Text{Text::Buf, 0, nullptr};
            } else if (t == 'Z') {
                bool isNull;
                const PrintfArg* a = args.pointer(isNull);
                if (isNull) {
                    text = Text{Text::Null, 0, nullptr};
                    textlen = 6;
                } else {
                    // an ANSI_STRING / UNICODE_STRING: its Buffer is a pointer out of the text's bytes 4..7
                    (void)a;
                    args.unknown("%Z of a text (a pointer out of its bytes)");
                    text = Text{Text::Null, 0, nullptr};
                    textlen = 6;
                }
            } else if (t == 'e' || t == 'E' || t == 'f' || t == 'g' || t == 'G' || t == 'a' || t == 'A') {
                if (t == 'E' || t == 'G' || t == 'A') {
                    t = (unsigned char)(t + 0x20);
                    capexp = 1;
                }
                c = t;
                flags |= kSigned;
                size_t size = 0x200;
                char* dst = buf;
                if (precision < 0) precision = 6;
                else if (precision == 0) {
                    if (t == 'g') precision = 1;
                } else {
                    if (precision > 0x200) precision = 0x200;
                    if (precision > 0xa3) {
                        // _malloc_crt(precision + 0x15d), freed after the conversion
                        size = (size_t)precision + 0x15d;
                        heap.assign(size, 0);
                        dst = heap.data();
                        bufIsHeap = true;
                    }
                }
                const uint32_t lo = args.value(), hi = args.value();
                const uint64_t u = (uint64_t)hi << 32 | lo;
                double v;
                std::memcpy(&v, &u, 8);
                cfltcvt(v, dst, size, (int)(signed char)t, precision, capexp);
                if ((flags & kAlternate) && precision == 0) forcdecpt(dst);
                if (t == 'g' && (flags & kAlternate) == 0) cropzeros(dst);
                int off = 0;
                if (dst[0] == '-') {
                    flags |= kNegative;
                    off = 1;
                }
                text = Text{bufIsHeap ? Text::Heap : Text::Buf, off, nullptr};
                textlen = (int)std::strlen(dst + off);
            } else if (t == 'n') {
                bool isNull;
                args.pointer(isNull);
                // _get_printf_count_output() is 0: EINVAL, the invalid parameter
                invalidParameter("_output_l 0x781413f3 (%n with the printf count output off)");
                return out;
            } else {
                // a type _output_l does not know: the text and length of the conversion before
            }
            if (integer) {
                uint32_t lo, hi;
                if ((flags & kI64) || (flags & kLongLong)) {
                    lo = args.value();
                    hi = args.value();
                } else if (flags & kShort) {
                    const uint32_t v = args.value();
                    lo = (flags & kSigned) ? (uint32_t)(int32_t)(int16_t)v : (uint32_t)(uint16_t)v;
                    hi = (uint32_t)((int32_t)lo >> 31);
                } else {
                    lo = args.value();
                    hi = (flags & kSigned) ? (uint32_t)((int32_t)lo >> 31) : 0;
                }
                uint64_t n = (uint64_t)hi << 32 | lo;
                if ((flags & kSigned) && (int32_t)hi < 0) {
                    n = 0 - n;
                    flags |= kNegative;
                }
                if ((flags & 0x9000) == 0) n &= 0xffffffffu;
                if (precision < 0) {
                    precision = 1;
                } else {
                    flags &= ~kLeadZero;
                    if (precision > 0x200) precision = 0x200;
                }
                if (n == 0) prefixlen = 0;
                // the digits from the end of local_210 backwards (local_11 is its last byte)
                int end = 0x1ff;
                int q = end;
                for (;;) {
                    const int left = precision - 1;
                    if (precision < 1 && n == 0) break;
                    precision = left;
                    int d = (int)(n % (uint64_t)(uint32_t)radix) + 0x30;
                    n /= (uint64_t)(uint32_t)radix;
                    if (d > 0x39) d += hexadd;
                    buf[q--] = (char)d;
                }
                textlen = end - q;
                int start = q + 1;
                if ((flags & kForceOctal) && (textlen == 0 || buf[start] != '0')) {
                    buf[q] = '0';
                    textlen++;
                    start = q;
                }
                text = Text{Text::Buf, start, nullptr};
            }
            if (show && !noOutput) {
                if (flags & kSigned) {
                    if (flags & kNegative) prefix[0] = '-', prefixlen = 1;
                    else if (flags & kSign) prefix[0] = '+', prefixlen = 1;
                    else if (flags & kSpace) prefix[0] = ' ', prefixlen = 1;
                }
                const int pad = width - textlen - prefixlen;
                if ((flags & (kLeft | kLeadZero)) == 0) multi(' ', pad);
                for (int i = 0; i < prefixlen; i++) writeChar(prefix[i]);
                if ((flags & kLeadZero) && (flags & kLeft) == 0) multi('0', pad);
                if (!wideText || textlen < 1) {
                    for (int i = 0; i < textlen; i++) writeChar(textByte(i));
                } else {
                    for (int i = 0; i < textlen; i++) {
                        const char16_t w = textWide(i);
                        // wctomb_s in the c locale: one byte up to 0xff, else EILSEQ; a nul is no byte
                        if (w > 0xff || w == 0) {
                            charsout = -1;
                            break;
                        }
                        writeChar((char)w);
                    }
                }
                if (charsout >= 0 && (flags & kLeft)) multi(' ', pad);
            }
            if (bufIsHeap) {
                // free(local_250): the text stays pointing at the freed block
                bufIsHeap = false;
                if (text.kind == Text::Heap) text.kind = Text::Freed;
            }
        }
        c = *next;
        p = next;
    }
    return out;
}

}  // namespace bloomoo::crt::msvcr80
