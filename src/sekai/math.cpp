// Sekai.dll's vector helpers. the sums keep the listings' order; every fadd/fmul/fdiv/fsqrt rounds to the
// precision control (fpu.h), every fstp m32 to a float
#include "sekai/num.h"
#include "sekai/fpu.h"
#include "sekai/sekai.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::riwc::sekai {
BLOOMOO_NUM_BEGIN

using namespace fpu;

// 0x10001000 Vec3::operator=: copy unless self
void fn_10001000(fR* dst, const fR* src) {
    if (src != dst) {
        dst[0] = src[0];
        dst[1] = src[1];
        dst[2] = src[2];
    }
}

// 0x10001020 Vec3::div (thiscall on v): out = v / s, each a float
void fn_10001020(const fR* v, fR* out, fR s) {
    const dR z = div(v[2], s);
    const dR y = div(v[1], s);
    const dR x = div(v[0], s);
    out[0] = (fR)x;
    out[1] = (fR)y;
    out[2] = (fR)z;
}

// 0x10001050: |a - b|^2 as (dx*dx + dy*dy) + dz*dz, negated when below zero (fcom 0.0, test ah,1)
dR fn_10001050(const fR* a, const fR* b) {
    const dR dz = sub(a[2], b[2]);
    const dR dy = sub(a[1], b[1]);
    const dR dx = sub(a[0], b[0]);
    dR s = add(add(mul(dx, dx), mul(dy, dy)), mul(dz, dz));
    if (c0(s, 0.0)) s = chs(s);
    return s;
}

// 0x10001090: sqrt of the same sum, left on st0
dR fn_10001090(const fR* a, const fR* b) {
    const dR dz = sub(a[2], b[2]);
    const dR dy = sub(a[1], b[1]);
    const dR dx = sub(a[0], b[0]);
    return fpu::sqrt(add(add(mul(dx, dx), mul(dy, dy)), mul(dz, dz)));
}

// 0x100010d0: out = normalize(v) * s. a zero v (each component tested "== 0.0 or unordered") is copied as is.
// the normalised components are floats before the multiply. the branch for v being this function's own
// local cannot be taken by a caller
void fn_100010d0(fR* out, const fR* v, fR s) {
    fR l0, l1, l2;
    if (c3(v[0], 0.0) && c3(v[1], 0.0) && c3(v[2], 0.0)) {
        l0 = v[0];
        l1 = v[1];
        l2 = v[2];
    } else {
        const dR x = v[0], y = v[1], z = v[2];
        const dR r = fpu::sqrt(add(add(mul(z, z), mul(y, y)), mul(x, x)));
        l0 = (fR)div(v[0], r);
        l1 = (fR)div(v[1], r);
        l2 = (fR)div(v[2], r);
    }
    const fR o0 = (fR)mul(l0, s);
    const fR o1 = (fR)mul(l1, s);
    const fR o2 = (fR)mul(l2, s);
    out[2] = o2;
    out[0] = o0;
    out[1] = o1;
}

// 0x100011c0: x > hi ? hi : (x < lo or unordered ? lo : x), on st0
dR fn_100011c0(fR x, fR lo, fR hi) {
    if (!c0c3(x, hi)) return hi;
    if (c0(x, lo)) return lo;
    return x;
}

// 0x100011f0: plane = (n/|n|, -(n/|n|).p), a zero n kept as is. unreachable in riwc: its only caller is
// 0x10007a40 (SetLimits impl), reached only from ISekai::SetLimits, which World.dll does not import
void fn_100011f0(fR* plane, const fR* p, const fR* n) {
    fR l0, l1, l2;
    if (c3(n[0], 0.0) && c3(n[1], 0.0) && c3(n[2], 0.0)) {
        l0 = n[0];
        l1 = n[1];
        l2 = n[2];
    } else {
        const dR x = n[0], y = n[1], z = n[2];
        const dR r = fpu::sqrt(add(add(mul(z, z), mul(y, y)), mul(x, x)));
        l0 = (fR)div(n[0], r);
        l1 = (fR)div(n[1], r);
        l2 = (fR)div(n[2], r);
    }
    plane[0] = l0;
    plane[2] = l2;
    const dR d = add(add(mul(l2, p[2]), mul(l1, p[1])), mul(l0, p[0]));
    plane[1] = l1;
    plane[3] = (fR)chs(d);
}

// 0x100012d0 Vec3::set
void fn_100012d0(fR* v, fR x, fR y, fR z) {
    v[0] = x;
    v[1] = y;
    v[2] = z;
}

// 0x100019a0 Vec3::sub (thiscall on v): out = v - b
void fn_100019a0(const fR* v, fR* out, const fR* b) {
    const dR z = sub(v[2], b[2]);
    const dR y = sub(v[1], b[1]);
    const dR x = sub(v[0], b[0]);
    out[0] = (fR)x;
    out[1] = (fR)y;
    out[2] = (fR)z;
}

// 0x100019d0: out = v / |v|; a zero v is copied unless it is out
void fn_100019d0(fR* out, const fR* v) {
    if (c3(v[0], 0.0) && c3(v[1], 0.0) && c3(v[2], 0.0)) {
        if (v != out) {
            out[0] = v[0];
            out[1] = v[1];
            out[2] = v[2];
        }
        return;
    }
    const dR x = v[0], y = v[1], z = v[2];
    const dR r = fpu::sqrt(add(add(mul(z, z), mul(y, y)), mul(x, x)));
    const fR l0 = (fR)div(v[0], r);
    const fR l1 = (fR)div(v[1], r);
    const dR l2 = div(v[2], r);
    out[2] = (fR)l2;
    out[0] = l0;
    out[1] = l1;
}

// 0x100054f0 Vec3::operator==: each component "== or unordered"
uint8_t fn_100054f0(const fR* a, const fR* b) {
    if (c3(a[0], b[0]) && c3(a[1], b[1]) && c3(a[2], b[2])) return 1;
    return 0;
}

// 0x10008f10 Vec3::add (thiscall on v): out = b + v
void fn_10008f10(const fR* v, fR* out, const fR* b) {
    const dR z = add(b[2], v[2]);
    const dR y = add(b[1], v[1]);
    const dR x = add(b[0], v[0]);
    out[0] = (fR)x;
    out[1] = (fR)y;
    out[2] = (fR)z;
}

// 0x10008f40: out = s * v
void fn_10008f40(fR* out, fR s, const fR* v) {
    const dR z = mul(s, v[2]);
    const dR y = mul(s, v[1]);
    const dR x = mul(s, v[0]);
    out[0] = (fR)x;
    out[1] = (fR)y;
    out[2] = (fR)z;
}

BLOOMOO_NUM_END
}
