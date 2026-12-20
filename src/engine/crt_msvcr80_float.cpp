// msvcr80.dll's conversions between doubles and decimal text, the ones bloomoo.dll calls: _fcvt (CXString::toString
// of a double) and atof (CXString::toDouble). they go through the crt's 12 byte numbers (_LDBL12): five 16 bit words of mantissa from the bottom,
// the top bit explicit, then a word of sign and 15 bit exponent (bias 0x3fff), multiplied by tables of powers of ten
// that are themselves rounded to 80 bits. read from the listings of RiKN-Patched's msvcr80.dll (sha256 120cd25f...),
// RiKwA ships the same file
#include "engine/crt_msvcr80.h"
#include "engine/int128.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace bloomoo::engine::msvcr80 {

namespace {

struct Ld12 {
    uint8_t b[12] = {};
    uint16_t w(int i) const { return (uint16_t)(b[2 * i] | b[2 * i + 1] << 8); }
    void setW(int i, uint16_t v) {
        b[2 * i] = (uint8_t)v;
        b[2 * i + 1] = (uint8_t)(v >> 8);
    }
    // the dword at byte offset off
    uint32_t d(int off) const {
        uint32_t v;
        std::memcpy(&v, b + off, 4);
        return v;
    }
    void setD(int off, uint32_t v) { std::memcpy(b + off, &v, 4); }
};

// the 96 bits as one number
u128 wide(const Ld12& x) {
    return u128(x.d(0)) | u128(x.d(4)) << 32 | u128(x.d(8)) << 64;
}
void setWide(Ld12& x, u128 v) {
    x.setD(0, (uint32_t)(uint64_t)v);
    x.setD(4, (uint32_t)(uint64_t)(v >> 32));
    x.setD(8, (uint32_t)(uint64_t)(v >> 64));
}

// 0x781c1fd0 on, 29 entries of 12 bytes: 10^1 .. 10^7, 10^8 .. 10^56, 10^64 .. 10^448, 10^512 .. 10^3584, 10^4096
const uint8_t kPow10Pos[29][12] = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xa0, 0x02, 0x40},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xc8, 0x05, 0x40},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xfa, 0x08, 0x40},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x9c, 0x0c, 0x40},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x50, 0xc3, 0x0f, 0x40},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x24, 0xf4, 0x12, 0x40},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x96, 0x98, 0x16, 0x40},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0xbc, 0xbe, 0x19, 0x40},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0xbf, 0xc9, 0x1b, 0x8e, 0x34, 0x40},
    {0x00, 0x00, 0x00, 0xa1, 0xed, 0xcc, 0xce, 0x1b, 0xc2, 0xd3, 0x4e, 0x40},
    {0x20, 0xf0, 0x9e, 0xb5, 0x70, 0x2b, 0xa8, 0xad, 0xc5, 0x9d, 0x69, 0x40},
    {0xd0, 0x5d, 0xfd, 0x25, 0xe5, 0x1a, 0x8e, 0x4f, 0x19, 0xeb, 0x83, 0x40},
    {0x71, 0x96, 0xd7, 0x95, 0x43, 0x0e, 0x05, 0x8d, 0x29, 0xaf, 0x9e, 0x40},
    {0xf9, 0xbf, 0xa0, 0x44, 0xed, 0x81, 0x12, 0x8f, 0x81, 0x82, 0xb9, 0x40},
    {0xbf, 0x3c, 0xd5, 0xa6, 0xcf, 0xff, 0x49, 0x1f, 0x78, 0xc2, 0xd3, 0x40},
    {0x6f, 0xc6, 0xe0, 0x8c, 0xe9, 0x80, 0xc9, 0x47, 0xba, 0x93, 0xa8, 0x41},
    {0xbc, 0x85, 0x6b, 0x55, 0x27, 0x39, 0x8d, 0xf7, 0x70, 0xe0, 0x7c, 0x42},
    {0xbc, 0xdd, 0x8e, 0xde, 0xf9, 0x9d, 0xfb, 0xeb, 0x7e, 0xaa, 0x51, 0x43},
    {0xa1, 0xe6, 0x76, 0xe3, 0xcc, 0xf2, 0x29, 0x2f, 0x84, 0x81, 0x26, 0x44},
    {0x28, 0x10, 0x17, 0xaa, 0xf8, 0xae, 0x10, 0xe3, 0xc5, 0xc4, 0xfa, 0x44},
    {0xeb, 0xa7, 0xd4, 0xf3, 0xf7, 0xeb, 0xe1, 0x4a, 0x7a, 0x95, 0xcf, 0x45},
    {0x65, 0xcc, 0xc7, 0x91, 0x0e, 0xa6, 0xae, 0xa0, 0x19, 0xe3, 0xa3, 0x46},
    {0x0d, 0x65, 0x17, 0x0c, 0x75, 0x81, 0x86, 0x75, 0x76, 0xc9, 0x48, 0x4d},
    {0x58, 0x42, 0xe4, 0xa7, 0x93, 0x39, 0x3b, 0x35, 0xb8, 0xb2, 0xed, 0x53},
    {0x4d, 0xa7, 0xe5, 0x5d, 0x3d, 0xc5, 0x5d, 0x3b, 0x8b, 0x9e, 0x92, 0x5a},
    {0xff, 0x5d, 0xa6, 0xf0, 0xa1, 0x20, 0xc0, 0x54, 0xa5, 0x8c, 0x37, 0x61},
    {0xd1, 0xfd, 0x8b, 0x5a, 0x8b, 0xd8, 0x25, 0x5d, 0x89, 0xf9, 0xdb, 0x67},
    {0xaa, 0x95, 0xf8, 0xf3, 0x27, 0xbf, 0xa2, 0xc8, 0x5d, 0xdd, 0x80, 0x6e},
    {0x4c, 0xc9, 0x9b, 0x97, 0x20, 0x8a, 0x02, 0x52, 0x60, 0xc4, 0x25, 0x75},
};
// 0x781c2130 on, the same for 10^-1 on
const uint8_t kPow10Neg[29][12] = {
    {0xcd, 0xcc, 0xcd, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xfb, 0x3f},
    {0x71, 0x3d, 0x0a, 0xd7, 0xa3, 0x70, 0x3d, 0x0a, 0xd7, 0xa3, 0xf8, 0x3f},
    {0x5a, 0x64, 0x3b, 0xdf, 0x4f, 0x8d, 0x97, 0x6e, 0x12, 0x83, 0xf5, 0x3f},
    {0xc3, 0xd3, 0x2c, 0x65, 0x19, 0xe2, 0x58, 0x17, 0xb7, 0xd1, 0xf1, 0x3f},
    {0xd0, 0x0f, 0x23, 0x84, 0x47, 0x1b, 0x47, 0xac, 0xc5, 0xa7, 0xee, 0x3f},
    {0x40, 0xa6, 0xb6, 0x69, 0x6c, 0xaf, 0x05, 0xbd, 0x37, 0x86, 0xeb, 0x3f},
    {0x33, 0x3d, 0xbc, 0x42, 0x7a, 0xe5, 0xd5, 0x94, 0xbf, 0xd6, 0xe7, 0x3f},
    {0xc2, 0xfd, 0xfd, 0xce, 0x61, 0x84, 0x11, 0x77, 0xcc, 0xab, 0xe4, 0x3f},
    {0x2f, 0x4c, 0x5b, 0xe1, 0x4d, 0xc4, 0xbe, 0x94, 0x95, 0xe6, 0xc9, 0x3f},
    {0x92, 0xc4, 0x53, 0x3b, 0x75, 0x44, 0xcd, 0x14, 0xbe, 0x9a, 0xaf, 0x3f},
    {0xde, 0x67, 0xba, 0x94, 0x39, 0x45, 0xad, 0x1e, 0xb1, 0xcf, 0x94, 0x3f},
    {0x24, 0x23, 0xc6, 0xe2, 0xbc, 0xba, 0x3b, 0x31, 0x61, 0x8b, 0x7a, 0x3f},
    {0x61, 0x55, 0x59, 0xc1, 0x7e, 0xb1, 0x53, 0x7c, 0x12, 0xbb, 0x5f, 0x3f},
    {0xd7, 0xee, 0x2f, 0x8d, 0x06, 0xbe, 0x92, 0x85, 0x15, 0xfb, 0x44, 0x3f},
    {0x24, 0x3f, 0xa5, 0xe9, 0x39, 0xa5, 0x27, 0xea, 0x7f, 0xa8, 0x2a, 0x3f},
    {0x7d, 0xac, 0xa1, 0xe4, 0xbc, 0x64, 0x7c, 0x46, 0xd0, 0xdd, 0x55, 0x3e},
    {0x63, 0x7b, 0x06, 0xcc, 0x23, 0x54, 0x77, 0x83, 0xff, 0x91, 0x81, 0x3d},
    {0x91, 0xfa, 0x3a, 0x19, 0x7a, 0x63, 0x25, 0x43, 0x31, 0xc0, 0xac, 0x3c},
    {0x21, 0x89, 0xd1, 0x38, 0x82, 0x47, 0x97, 0xb8, 0x00, 0xfd, 0xd7, 0x3b},
    {0xdc, 0x88, 0x58, 0x08, 0x1b, 0xb1, 0xe8, 0xe3, 0x86, 0xa6, 0x03, 0x3b},
    {0xc6, 0x84, 0x45, 0x42, 0x07, 0xb6, 0x99, 0x75, 0x37, 0xdb, 0x2e, 0x3a},
    {0x33, 0x71, 0x1c, 0xd2, 0x23, 0xdb, 0x32, 0xee, 0x49, 0x90, 0x5a, 0x39},
    {0xa6, 0x87, 0xbe, 0xc0, 0x57, 0xda, 0xa5, 0x82, 0xa6, 0xa2, 0xb5, 0x32},
    {0xe2, 0x68, 0xb2, 0x11, 0xa7, 0x52, 0x9f, 0x44, 0x59, 0xb7, 0x10, 0x2c},
    {0x25, 0x49, 0xe4, 0x2d, 0x36, 0x34, 0x4f, 0x53, 0xae, 0xce, 0x6b, 0x25},
    {0x8f, 0x59, 0x04, 0xa4, 0xc0, 0xde, 0xc2, 0x7d, 0xfb, 0xe8, 0xc6, 0x1e},
    {0x9e, 0xe7, 0x88, 0x5a, 0x57, 0x91, 0x3c, 0xbf, 0x50, 0x83, 0x22, 0x18},
    {0x4e, 0x4b, 0x65, 0x62, 0xfd, 0x83, 0x8f, 0xaf, 0x06, 0x94, 0x7d, 0x11},
    {0xe4, 0x2d, 0xde, 0x9f, 0xce, 0xd2, 0xc8, 0x04, 0xdd, 0xa6, 0xd8, 0x0a},
};

// ___ld12mul as $I10_OUTPUT 0x78149d98 has it inline (0x78149f97 to 0x7814a1ea, and again for 0.1 at 0x7814a20d to
// 0x7814a454): x = x * y, the 160 bit product's top 80 bits rounded
void ld12mul(Ld12& x, const Ld12& y) {
    const uint16_t sign = (uint16_t)((y.w(5) ^ x.w(5)) & 0x8000);  // 0x78149fa7, 0x78149fb9
    const uint16_t ex = x.w(5) & 0x7fff, ey = y.w(5) & 0x7fff;
    uint16_t e = (uint16_t)(ex + ey);  // 0x78149fc2
    Ld12 r;
    uint16_t spill = 0;  // the word past r: the stack cookie in the dll, which a carry there would change
    const auto overflow = [&] {
        // 0x7814a1d1: an infinity of the product's sign
        x.setD(4, 0);
        x.setD(0, 0);
        x.setD(8, sign ? 0xffff8000u : 0x7fff8000u);
    };
    if (ex >= 0x7fff || ey >= 0x7fff || e > 0xbffd) return overflow();
    if (e <= 0x3fbf) {
        // 0x78149fe7: too small, +0
        x.setD(8, 0);
        x.setD(4, 0);
        x.setD(0, 0);
        return;
    }
    if (ex == 0) {
        e++;  // 0x78149ffe
        if ((x.d(8) & 0x7fffffff) == 0 && x.d(4) == 0 && x.d(0) == 0) {
            x.setW(5, 0);  // 0x7814a012
            return;
        }
    }
    if (ey == 0) {
        e++;  // 0x7814a023
        if ((y.d(8) & 0x7fffffff) == 0 && y.d(4) == 0 && y.d(0) == 0) {
            x.setD(8, 0);
            x.setD(4, 0);
            x.setD(0, 0);
            return;
        }
    }
    // 0x7814a044 to 0x7814a0ca: x's word i + j times y's word 4 - j into r's dword at word i; a carry out of that
    // dword adds 1 to word i + 2 alone, which does not carry on
    for (int i = 0; i < 5; i++) {
        for (int j = 0; j < 5 - i; j++) {
            const uint32_t p = (uint32_t)x.w(i + j) * y.w(4 - j);
            const uint32_t old = r.d(2 * i), s = old + p;
            r.setD(2 * i, s);
            if (s < old || s < p) {
                if (i + 2 < 6) r.setW(i + 2, (uint16_t)(r.w(i + 2) + 1));
                else spill++;
            }
        }
    }
    (void)spill;
    e = (uint16_t)(e + 0xc002);  // 0x7814a0cc
    bool toRound = false;
    if ((int16_t)e > 0) {
        // 0x7814a0d6: left until the top bit is set or the exponent reaches 0
        while ((r.d(8) & 0x80000000u) == 0) {
            setWide(r, wide(r) << 1);
            e = (uint16_t)(e + 0xffff);
            if ((int16_t)e <= 0) break;
        }
        toRound = (int16_t)e > 0;  // 0x7814a10c
    }
    if (!toRound) {
        // 0x7814a111: one less, and right by what is below 0 with a sticky bit
        e = (uint16_t)(e + 0xffff);
        if ((int16_t)e < 0) {
            uint16_t n = (uint16_t)(0 - e);
            e = (uint16_t)(e + n);
            int sticky = 0;
            do {
                if (r.b[0] & 1) sticky++;
                setWide(r, wide(r) >> 1);
            } while (--n);
            if (sticky) r.setW(0, (uint16_t)(r.w(0) | 1));
        }
    }
    // 0x7814a163: up when the low word is past half, or at half with word 1 odd
    if (r.w(0) > 0x8000 || (r.d(0) & 0x1ffff) == 0x18000) {
        if (r.d(2) == 0xffffffffu) {
            r.setD(2, 0);
            if (r.d(6) == 0xffffffffu) {
                r.setD(6, 0);
                if (r.w(5) == 0xffff) {
                    r.setW(5, 0x8000);
                    e++;
                } else {
                    r.setW(5, (uint16_t)(r.w(5) + 1));
                }
            } else {
                r.setD(6, r.d(6) + 1);
            }
        } else {
            r.setD(2, r.d(2) + 1);
        }
    }
    if (e >= 0x7fff) return overflow();  // 0x7814a1af
    x.setW(0, r.w(1));  // 0x7814a1b5 to 0x7814a1cb
    x.setD(2, r.d(4));
    x.setD(6, r.d(8));
    x.setW(5, (uint16_t)(e | sign));
}

// the ___multtenpow12 loop: x times 10^n, n's octal digits from the bottom, each a table entry. an entry whose low word
// is 0x8000 or more is taken one less in the dword above it (0x78149f7a to 0x78149f8f, 0x78151005 to 0x78151017)
void multTenPow(Ld12& x, int n) {
    const uint8_t(*table)[12] = kPow10Pos;
    if (n < 0) {
        n = -n;
        table = kPow10Neg;
    }
    for (int group = 0; n != 0; group++) {
        const int k = n & 7;
        n >>= 3;
        if (k == 0) continue;
        Ld12 y;
        std::memcpy(y.b, table[7 * group + k - 1], 12);
        if (y.w(0) >= 0x8000) y.setD(2, y.d(2) - 1);
        ld12mul(x, y);
    }
}

// the FOS of $I10_OUTPUT: the decimal exponent, the sign character, the digit count, the digits
struct Fos {
    int16_t exp = 0;
    char sign = ' ';
    uint8_t ndig = 0;
    char man[22] = {};
};

void fosZero(Fos& f, bool minus) {
    f.exp = 0;
    f.sign = minus ? '-' : ' ';
    f.ndig = 1;
    f.man[0] = '0';
    f.man[1] = 0;
}

// $I10_OUTPUT 0x78149d98 of an 80 bit value (low and high mantissa dwords, sign and exponent word) with ndigits
// digits and the flag 0, as _fltout2 calls it: 0 for an infinity or a nan, else 1. zeroSign false is xp msvcrt's
// $I10_OUTPUT 0x77c4b319, the same code but for its zero exits (0x77c4b49b, 0x77c4b59e), which write ' ' as the sign
int i10Output(uint32_t lo, uint32_t hi, uint16_t se, int ndigits, Fos& f, bool zeroSign) {
    const uint16_t sign = se & 0x8000, ex = se & 0x7fff;
    f.sign = sign ? '-' : ' ';  // 0x78149e0a
    if (ex == 0 && hi == 0 && lo == 0) {
        fosZero(f, zeroSign && sign == 0x8000);  // 0x78149e29
        return 1;
    }
    if (ex == 0x7fff) {
        // 0x78149e4f: the text with the point after its first character
        f.exp = 1;
        const char* t;
        if (!(hi == 0x80000000u && lo == 0) && !(hi & 0x40000000u)) t = "1#SNAN";
        else if (sign && hi == 0xc0000000u) t = lo != 0 ? "1#QNAN" : "1#IND";
        else if (hi == 0x80000000u && lo == 0) t = "1#INF";
        else t = "1#QNAN";
        std::strcpy(f.man, t);
        f.ndig = (uint8_t)std::strlen(t);
        return 0;
    }
    // 0x78149ef8: the estimate of the decimal exponent, in 32 bits, its low word signed
    uint32_t est = ((uint32_t)(ex >> 8) + (hi >> 24) * 2) * 0x4d + (uint32_t)ex * 0x4d10 + 0xecbced0cu;
    int16_t dexp = (int16_t)(uint16_t)((int32_t)est >> 16);
    Ld12 x;
    x.setW(0, 0);
    x.setD(2, lo);
    x.setD(6, hi);
    x.setW(5, ex);
    if (dexp != 0) multTenPow(x, -dexp);  // 0x78149f2b to 0x7814a1ef
    if (x.w(5) >= 0x3fff) {
        // 0x7814a1fd: 1 or more, once more by the 0.1 of 0x78149dd0 (0xcccc... at 0x3ffb, not taken one less)
        dexp++;
        Ld12 tenth;
        for (int i = 0; i < 10; i++) tenth.b[i] = 0xcc;
        tenth.b[10] = 0xfb;
        tenth.b[11] = 0x3f;
        ld12mul(x, tenth);
    }
    f.exp = dexp;  // 0x7814a461
    if (ndigits > 0x15) ndigits = 0x15;  // 0x7814a498
    // 0x7814a4a3: the exponent word cleared, the 96 bits left by 8, then right by what the exponent is under 0x3ffe
    const int shift = (int)x.w(5) - 0x3ffe;
    x.setW(5, 0);
    u128 m = wide(x) << 8;
    const u128 mask96 = (u128(1) << 96) - u128(1);
    m &= mask96;
    if (shift < 0) {
        int s = (-shift) & 0xff;
        while (s > 0) m >>= 1, s--;
    }
    // 0x7814a527: ndigits + 1 digits, each the top byte of the 96 bits times 10
    int p = 0;
    for (int c = ndigits + 1; c > 0; c--) {
        m = (m * u128(10)) & mask96;
        f.man[p++] = (char)('0' + (int)(uint64_t)(m >> 88));
        m &= (u128(1) << 88) - u128(1);
    }
    // 0x7814a5dc: the last digit rounds the rest
    const char last = f.man[p - 1];
    int q = p - 2;
    if (last < '5') {
        while (q >= 0 && f.man[q] == '0') q--;  // 0x7814a627
        if (q < 0) {
            fosZero(f, zeroSign && sign == 0x8000);  // 0x7814a638
            return 1;
        }
    } else {
        while (q >= 0 && f.man[q] == '9') f.man[q--] = '0';  // 0x7814a5e9
        if (q < 0) {
            q++;
            f.exp++;  // 0x7814a600
        }
        f.man[q]++;
    }
    f.ndig = (uint8_t)(q + 1);  // 0x7814a605
    f.man[q + 1] = 0;
    return 1;
}

// ___dtold 0x78149c4f: the double as 80 bits, a denormal normalised
void dtold(double v, uint32_t& lo, uint32_t& hi, uint16_t& se) {
    uint64_t u;
    std::memcpy(&u, &v, 8);
    const uint32_t l = (uint32_t)u, h = (uint32_t)(u >> 32);
    const uint16_t top = (uint16_t)(h >> 16);
    uint16_t e = (top >> 4) & 0x7ff;
    const uint16_t sign = top & 0x8000;
    uint32_t implicit = 0x80000000u;
    if (e == 0) {
        if ((h & 0xfffff) == 0 && l == 0) {
            lo = hi = 0;
            se = sign;
            return;
        }
        e = (uint16_t)(e + 0x3c01);
        implicit = 0;
    } else if (e == 0x7ff) {
        e = 0x7fff;
    } else {
        e = (uint16_t)(e + 0x3c00);
    }
    hi = l >> 21 | (h & 0xfffff) << 11 | implicit;
    lo = l << 11;
    while (implicit == 0) {
        // 0x78149ce5: left until the top bit is set
        const uint32_t old = hi;
        e--;
        hi = old * 2 | lo >> 31;
        lo *= 2;
        implicit = old * 2 & 0x80000000u;
    }
    se = (uint16_t)(sign | e);
}

}  // namespace

// _fltout2 0x78149d0a: ___dtold, $I10_OUTPUT with 17 digits and the flag 0, the digits copied
Strflt fltout2(double v, bool zeroSign) {
    uint32_t lo, hi;
    uint16_t se;
    dtold(v, lo, hi, se);
    Fos f;
    Strflt s;
    s.flag = i10Output(lo, hi, se, 0x11, f, zeroSign);
    s.sign = f.sign;
    s.decpt = f.exp;
    std::strcpy(s.mantissa, f.man);
    return s;
}

namespace {

[[noreturn]] void invalidParameter(const char* where) {
    // _invalid_parameter with no handler set ends the process through _invoke_watson
    std::fprintf(stderr, "msvcr80 %s: invalid parameter, the process ends\n", where);
    std::abort();
}

}  // namespace

// __fptostr 0x7814d32a into a buffer of size bytes: '0', then digits characters of the mantissa padded with '0',
// rounded up when the next one is past '4', and the leading '0' dropped unless the rounding made it a '1'
void fptostr(char* buf, size_t size, int digits, Strflt& s) {
    buf[0] = 0;
    if ((size_t)(digits < 1 ? 0 : digits) + 1 >= size) invalidParameter("__fptostr 0x7814d32a (ERANGE)");
    buf[0] = '0';
    const char* m = s.mantissa;
    char* p = buf;
    for (; p++, digits > 0; digits--) {
        char c = *m;
        if (c == 0) c = '0';
        else m++;
        *p = c;
    }
    *p = 0;
    if (digits >= 0 && *m > '4') {
        while (*--p == '9') *p = '0';
        ++*p;
    }
    if (buf[0] == '1') s.decpt++;
    else std::memmove(buf, buf + 1, std::strlen(buf + 1) + 1);
}

namespace {

// ___mtold12 0x7815136c: n digit values (0 to 9, the rounding of ___strgtold12_l can leave a 10) as one integer,
// normalised with the top bit at bit 79 and the exponent 0x404e less the shifts
void mtold12(const char* digits, int n, Ld12& x) {
    const u128 mask96 = (u128(1) << 96) - u128(1);
    u128 m = 0;
    // each digit: times 4, plus the old value, times 2, plus the digit, every carry kept in 96 bits
    for (; n != 0; n--) m = (m * u128(10) + u128((uint32_t)(int)*digits++)) & mask96;
    uint16_t e = 0x404e;
    setWide(x, m);
    while (x.d(8) == 0) {
        // 0x781514a1: by 16 bits while the top dword is empty
        x.setD(8, x.d(4) >> 16);
        e = (uint16_t)(e - 0x10);
        x.setD(4, x.d(4) << 16 | x.d(0) >> 16);
        x.setD(0, x.d(0) << 16);
    }
    while ((x.d(8) & 0x8000) == 0) {
        setWide(x, (wide(x) << 1) & mask96);
        e--;
    }
    x.setW(5, e);
}

// ___strgtold12_l 0x78150c4f as __fltin2 calls it (mult12, scale, decpt and implicit_E 0) in the c locale, its point
// '.': the text's value as 12 bytes, and the flags (1 underflow, 2 overflow, 4 no digits). the states of the jump
// table at 0x781512e3: 0 start, 1 after a leading 0, 2 after the sign, 3 integer digits, 4 fraction digits, 5 a point
// with no digit before it, 6 after the exponent letter, 7 after its sign, 8 its leading zeros, 9 its digits, 10 done,
// 11 a sign after the mantissa (the end, implicit_E being 0). the end pointer is not kept: atof does not read it
int strgtold12(const char* s, Ld12& out) {
    uint16_t sign = 0;   // -0x74
    int expSign = 1;     // -0x68
    int ndigits = 0;     // -0x4c
    bool gotDigit = false;  // -0x58
    bool gotPoint = false;  // -0x5c
    bool gotExp = false;    // -0x60
    int expValue = 0;       // -0x64
    int adjust = 0;         // -0x50
    int flags = 0;          // -0x6c
    char buf[0x19 + 1] = {};  // -0x20
    int put = 0;
    const char* p = s;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;  // 0x78150cbd
    int state = 0;
    const auto digit19 = [](char c) { return (unsigned char)(c - '1') <= 8; };
    for (;;) {
        char c = *p++;  // 0x78150cd4
        if (state == 0) {  // 0x78150ce7
            if (digit19(c)) state = 3, p--;
            else if (c == '.') state = 5;
            else if (c == '+') sign = 0, state = 2;
            else if (c == '-') sign = 0x8000, state = 2;
            else if (c == '0') state = 1;
            else break;  // 0x78150ead
        } else if (state == 1) {  // 0x78150d3b
            gotDigit = true;
            if (digit19(c)) state = 3, p--;
            else if (c == '.') state = 4;
            else if (c == '+' || c == '-') state = 11, p--;
            else if (c == '0') state = 1;
            else if ((c >= 'D' && c <= 'E') || (c >= 'd' && c <= 'e')) state = 6;  // 0x78150d69
            else break;
        } else if (state == 2) {  // 0x78150d91
            if (digit19(c)) state = 3, p--;
            else if (c == '.') state = 5;
            else if (c == '0') state = 1;
            else break;  // 0x78150dbc: the end back at the start
        } else if (state == 3 || state == 4) {
            if (state == 3) {
                gotDigit = true;  // 0x78150dc4
                while (c >= '0' && c <= '9') {
                    if (ndigits < 0x19) buf[put++] = (char)(c - '0'), ndigits++;
                    else adjust++;
                    c = *p++;
                }
                if (c == '.') {
                    state = 4;  // 0x78150d59
                    continue;
                }
            } else {
                gotDigit = true;  // 0x78150e09
                gotPoint = true;
                if (ndigits == 0)
                    while (c == '0') adjust--, c = *p++;
                while (c >= '0' && c <= '9') {
                    if (ndigits < 0x19) buf[put++] = (char)(c - '0'), ndigits++, adjust--;
                    c = *p++;
                }
            }
            // 0x78150dfc
            if (c == '+' || c == '-') state = 11, p--;
            else if ((c >= 'D' && c <= 'E') || (c >= 'd' && c <= 'e')) state = 6;
            else break;
        } else if (state == 5) {  // 0x78150e41
            gotPoint = true;
            if ((unsigned char)(c - '0') <= 9) state = 4, p--;
            else break;
        } else if (state == 6) {  // 0x78150e55
            if (digit19(c)) state = 9, p--;
            else if (c == '+') state = 7;
            else if (c == '-') expSign = -1, state = 7;
            else if (c == '0') state = 8;
            else break;
        } else if (state == 7) {  // 0x78150eb0
            if (digit19(c)) state = 9, p--;
            else if (c == '0') state = 8;
            else break;
        } else if (state == 8) {  // 0x78150e9b
            gotExp = true;
            while (c == '0') c = *p++;
            if (digit19(c)) state = 9, p--;
            else break;
        } else if (state == 9) {  // 0x78150f1a
            gotExp = true;
            int v = 0;
            while (c >= '0' && c <= '9') {
                v = v * 10 + c - '0';
                if (v > 0x1450) {
                    v = 0x1451;  // 0x78150f40
                    break;
                }
                c = *p++;
            }
            expValue = v;
            break;  // 0x78150f55 skips the rest of the digits, then the end
        } else {
            break;  // 10, and 11 with implicit_E 0 (0x78150f0b)
        }
    }
    (void)gotExp;  // scale is 0: the sum is the same either way
    (void)gotPoint;  // and decpt
    uint16_t w0 = 0, w5 = 0;
    uint32_t d2 = 0, d6 = 0;
    if (!gotDigit) {
        flags = 4;  // 0x7815128c
    } else {
        if (ndigits > 0x18) {
            // 0x78150eef: the 24th digit, not the 25th, is looked at and raised, and the 25th dropped
            if (buf[23] >= 5) buf[23]++;
            put--;
            adjust++;
            ndigits = 0x18;
        }
        if (ndigits > 0) {
            // 0x78150f64: the trailing zeros off
            while (buf[--put] == 0) ndigits--, adjust++;
            Ld12 x;
            mtold12(buf, ndigits, x);
            int e = expSign < 0 ? -expValue : expValue;
            e += adjust;
            if (e > 0x1450) {
                // 0x78151295: an infinity's pattern
                w0 = 0, d2 = 0, d6 = 0x80000000u, w5 = 0x7fff;
                flags = 2;
            } else if (e < -0x1450) {
                flags = 1;  // 0x781512ac: zero
            } else {
                if (e != 0) {
                    x.setW(0, 0);  // 0x78150fd9: mult12 is 0
                    multTenPow(x, e);
                }
                w0 = x.w(0), d2 = x.d(2), d6 = x.d(6), w5 = x.w(5);
            }
        }
    }
    out.setW(0, w0);  // 0x781512bb
    out.setW(5, (uint16_t)(w5 | sign));
    out.setD(2, d2);
    out.setD(6, d6);
    return flags;
}

// _RoundMan of __ld12tod at 53 bits: the bit after them up, only with a bit below it set (a tie goes down), a carry
// out of the top returned; the bits after the 54th cleared
bool roundMan53(uint32_t m[3]) {
    bool carry = false;
    if (m[1] & 1u << 10) {
        bool any = (m[1] & ((1u << 10) - 1)) != 0;
        for (int i = 2; !any && i < 3; i++) any = m[i] != 0;
        if (any) {
            uint32_t s = m[1] + (1u << 11);
            carry = s < m[1];
            m[1] = s;
            if (carry) {
                s = m[0] + 1;
                carry = s == 0;
                m[0] = s;
            }
        }
    }
    m[1] &= 0xffffffffu << 10;
    m[2] = 0;
    return carry;
}

// _ShrMan: the 96 bits right by n
void shrMan(uint32_t m[3], int n) {
    const int nl = n / 32, nb = n % 32;
    uint32_t in = 0;
    for (int i = 0; i < 3; i++) {
        const uint32_t low = m[i] & ~(0xffffffffu << nb);
        m[i] = m[i] >> nb | in;
        in = low << ((32 - nb) & 31);
    }
    for (int i = 2; i >= 0; i--) m[i] = i >= nl ? m[i - nl] : 0;
}

// __ld12tod 0x78150109 with the double's format at 0x781c22c0 (max exponent 1024, min -1023, 53 bits, 11 exponent
// bits, bias 1023): 0 ok, 1 overflow, 2 underflow
int ld12tod(const Ld12& x, uint64_t& out) {
    const bool minus = (x.w(5) & 0x8000) != 0;
    uint32_t m[3] = {x.d(6), x.d(2), (uint32_t)x.w(0) << 16};
    int e = (x.w(5) & 0x7fff) - 0x3fff;
    int status;
    if (e == -0x3fff) {
        // 0x7815014c: zero, or a denormal 80 bit number, which is 0 too
        e = 0;
        status = (m[0] | m[1] | m[2]) ? 2 : 0;
        m[0] = m[1] = m[2] = 0;
    } else {
        const uint32_t save[3] = {m[0], m[1], m[2]};
        const int e0 = e;
        if (roundMan53(m)) e++;  // 0x78150277
        if (e < -1023 - 53) {
            m[0] = m[1] = m[2] = 0;  // 0x78150289
            e = 0;
            status = 2;
        } else if (e <= -1023) {
            // 0x7815029e: a denormal from the unrounded bits, shifted, rounded and shifted past the exponent field
            m[0] = save[0], m[1] = save[1], m[2] = save[2];
            shrMan(m, -1023 - e0);
            roundMan53(m);
            shrMan(m, 12);
            e = 0;
            status = 2;
        } else if (e >= 1024) {
            // 0x781504bf: infinity
            m[0] = 0x80000000u, m[1] = 0, m[2] = 0;
            shrMan(m, 11);
            e = 1023 + 1024;
            status = 1;
        } else {
            m[0] &= 0x7fffffffu;  // 0x7815056c
            e += 1023;
            shrMan(m, 11);
            status = 0;
        }
    }
    const uint32_t hi = (uint32_t)e << 20 | (minus ? 0x80000000u : 0) | m[0];  // 0x78150608
    out = (uint64_t)hi << 32 | m[1];
    return status;
}

}  // namespace

// atof 0x78151c99, _atof_l 0x78151bf0: the c locale's spaces skipped (0x09 to 0x0d, ' '), then __fltin2 0x78182e25:
// no digits is +0, else the 12 bytes through __ld12tod
double atof(const char* s) {
    while (*s == ' ' || (*s >= 0x09 && *s <= 0x0d)) s++;
    Ld12 x;
    if (strgtold12(s, x) & 4) return 0.0;
    uint64_t u;
    ld12tod(x, u);
    double v;
    std::memcpy(&v, &u, 8);
    return v;
}

// _fcvt 0x78151df8 into the thread's _cvtbuf of 0x15d bytes: the decimals capped at 0x15b less the point's place,
// then _fcvt_s 0x78151d51, which takes _fltout2 again, the point's place plus the decimals as the digit count (past
// the int range 0x7fffffff, 0x78151dd0), and _fpcvt 0x78151cde: at most 0x15b digits through __fptostr
std::string fcvt(double v, int ndec, int* dec, int* sign) {
    const Strflt first = fltout2(v);
    if (0x15b - first.decpt <= ndec) ndec = 0x15b - first.decpt;
    char buf[0x15d];
    buf[0] = 0;
    Strflt s = fltout2(v);
    int n = (int)((unsigned)s.decpt + (unsigned)ndec);
    if (ndec > 0 && s.decpt > 0 && n < ndec) n = 0x7fffffff;
    if ((unsigned)0x15d < (unsigned)(n < 1 ? 0 : n) + 2u) invalidParameter("_fpcvt 0x78151cde (ERANGE)");
    fptostr(buf, 0x15d, n <= 0x15b ? n : 0x15b, s);
    *sign = s.sign == '-';
    *dec = s.decpt;
    return buf;
}

}
