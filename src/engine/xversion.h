#pragma once
// CXVersion: a type (+0) and three numbers (+4, +8, +0xc). unreachable in RiKN/RiKwA: toString has
// no reference but the export table (Difference 8C)
#include <string>

namespace bloomoo::engine {

struct XVersion {
    int type = 0;
    int major = 0, minor = 0, build = 0;
    XVersion() = default;
    // CXVersion(a, b, c, d) N 0x101035e0 / W 0x10103e80: +0, +4, +8, +0xc the four ints (Ghidra
    // matches the body as MFC's CRect::CRect)
    XVersion(int a, int b, int c, int d) : type(a), major(b), minor(c), build(d) {}
    // getType N 0x101037d0 / W 0x10104070 (port-rikn-2): +0; unreachable: export table only
    int getType() const { return type; }
    // CXVersion(CXString) N 0x10103310 / W 0x10103bb0: all four 0; a non-empty text: a
    // CStringTokenizer on "."; a first byte above '@' (a signed char: no byte from 0x80 up) takes
    // the first token as the type, 1, "B" 2, "BW" 3, "BM" 4; then each of up to three more tokens
    // toNumber into +4, +8, +0xc. CMC_Application's ctor makes it from BLOOMOO_VERSION
    explicit XVersion(const std::string& text);
    // getMajor N 0x101037e0, getMinor 0x101037f0, getBuild 0x10103800 (W 0x10104080..0x101040a0)
    int getMajor() const { return major; }
    int getMinor() const { return minor; }
    int getBuild() const { return build; }
    // verify N 0x10103810 / W 0x101040b0: 1 when the other's type is 0; else 0 when this type is
    // neither 1 nor the other's, or this major is below the other's, or the same major with a minor
    // below the other's (signed compares, JG / JGE); else 1. the build is never read
    bool verify(const XVersion& o) const;
    // operator= N 0x10036b90 is the compiler's memberwise copy
    // CXVersion::toString N 0x10103610 / W 0x10103eb0 (masked the same)
    std::string toString() const;
};

// CXVersion::current_version (N 0x10469038), {2, 1, 0, 9} from the static initializer, and
// getCurrentVersion: N / W only (xversion_rikn_rikwa.cpp)
XVersion* currentVersion();
XVersion* getCurrentVersion();

}
