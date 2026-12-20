#pragma once
// msvcr80.dll's sprintf and _gcvt as rikn's and rikwa's bloomoo.dll call them (the dll imports both from the game's
// own msvcr80.dll, sha256 120cd25f5d6002ff...), read with rea through the crt job server: sprintf 0x781771de, its
// _output_l 0x781413f3 (the state table at 0x78196140), write_char 0x78142447, write_multi_char 0x7814247a,
// write_string 0x781413a9, __cfltcvt_l 0x78149bc9, __cftoe_l 0x781494ab, __cftoe2_l 0x7814933e, __cftof_l 0x781499fd,
// __cftof2_l 0x78149908, __cftog_l 0x78149ad1, __cftoa_l 0x78149597, __forcdecpt_l 0x781491f0, __cropzeros_l
// 0x78149261, _gcvt 0x781520bc and _gcvt_s 0x78151f9e. the digits come from _fltout2 and __fptostr
// (engine/crt_msvcr80.h). the c locale throughout: nothing in the dll calls setlocale, the point is '.'
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::crt::msvcr80 {

// one dword the caller pushed after the format: a value, or a text the dll passes as its pointer (a CXString's +0xc)
struct PrintfArg {
    bool isText = false;
    uint32_t value = 0;
    std::string text;
};
inline PrintfArg argInt(int32_t v) { return {false, (uint32_t)v, {}}; }
inline PrintfArg argText(const std::string& t) { return {true, 0, t}; }

// sprintf(buf, fmt, args...): what it writes into buf before the terminating nul. a null format is the invalid
// parameter (the process ends: a strict stop, else ""); %n with the printf count output off (it is: the dll never
// calls _set_printf_count_output) is the same. a conversion that reads past the dwords the caller pushed reads the
// caller's frame, and %d of a text reads its heap address: the port cannot know either, so they read 0 and say so
// on stderr. %s (or %S, %Z) of a value under 0x10000 reads the reserved low page: the dll crashes there
std::string sprintf(const char* fmt, const std::vector<PrintfArg>& args);

// _gcvt(v, ndigits, buf) into a buffer it does not bound (_gcvt_s with the size -1)
std::string gcvt(double v, int ndigits);

// __cfltcvt_l(&v, buf, size, format, precision, caps) for e / E, f, a / A, and anything else as g; buf holds at
// least size bytes. 0, or the errno the helper gives (the size checks)
int cfltcvt(double v, char* buf, size_t size, int format, int precision, int caps);
// __forcdecpt_l: a point put in after the leading digits (before an 'e', past "0x")
void forcdecpt(char* buf);
// __cropzeros_l: the zeros at the end of the fraction dropped, the point too when nothing is left after it
void cropzeros(char* buf);

}  // namespace bloomoo::crt::msvcr80
