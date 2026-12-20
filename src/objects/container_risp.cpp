// risp's CStringHashCode (RiSP-piklib61/PIKLib61.dll, read with rea ghidra on the p6 server). GameProfile::stringHashCode
#include <string>

namespace bloomoo::objects {

// CStringHashCode(CXString) 0x10055590: +0x18 = the sum of (i + 1) * GetAt(i) over the text, the chars signed (riu's
// 0x10095ca0 sums the chars alone); the text kept at +0x1c, equals 0x10055650 its operator==. the sum wraps as an
// int
int stringHashCodeRisp(const std::string& key) {
    unsigned h = 0;
    for (size_t i = 0; i < key.size(); i++) h += (unsigned)(i + 1) * (unsigned)(int)(signed char)key[i];
    return (int)h;
}

}
