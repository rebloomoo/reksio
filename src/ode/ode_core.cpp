// riwc Sekai.dll, ode: allocation, matrix.cpp's cholesky part, odemath.cpp, rotation.cpp, mass.cpp,
// ode.cpp (bodies, joints, groups, the world, the island walk) and the joint group's obstack.
// every function is the dll's at the address in its name, from the rea ghidra decompile and, where a
// compare or a return is involved, its rea listing.
#include "sekai/num.h"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

#include "ode/ode.h"
#include "ode/x87.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::riwc::ode {
BLOOMOO_NUM_BEGIN

// ------------------------------------------------------------------------------------------------
// allocation

AllocHook g_allocHook = nullptr;
ReallocHook g_reallocHook = nullptr;
FreeHook g_freeHook = nullptr;

// 0x1001b980
void* fn_1001b980(size_t size) {
    if (g_allocHook) return g_allocHook(size);
    return std::malloc(size);
}

// 0x1001b9b0
void* fn_1001b9b0(void* p, size_t oldsize, size_t newsize) {
    if (g_reallocHook) return g_reallocHook(p, oldsize, newsize);
    return std::realloc(p, newsize);
}

// 0x1001b9f0
void fn_1001b9f0(void* p, size_t size) {
    if (p) {
        if (g_freeHook) {
            g_freeHook(p, size);
            return;
        }
        std::free(p);
    }
}

// ------------------------------------------------------------------------------------------------
// matrix.cpp

namespace {
// the row stride the matrix functions pad to: n, or n rounded up to 4 from 2 on
inline int padRows(int n) { return n < 2 ? n : (int)(((unsigned)(n - 1) | 3u) + 1); }
}  // namespace

// 0x1001ac80
void fn_1001ac80(dR* a, int n) {
    if (a == nullptr || n < 0) fn_1001ac70();
    for (int i = 0; i < n; i++) a[i] = 0.0;
}

// 0x1001acc0: the value goes to a[0], then a dword copy forward fills the rest
void fn_1001acc0(dR* a, int n, dR value) {
    if (a == nullptr || n < 0) fn_1001ac70();
    for (int i = 0; i < n; i++) a[i] = value;
}

// 0x1001ad10: cholesky factorisation in place, 0 when not positive definite
int fn_1001ad10(dR* A, int n) {
    if (n < 1 || A == nullptr) fn_1001ac70();
    const int nskip = padRows(n);
    std::vector<dR> recip((size_t)(n > 0 ? n : 1));
    dR* aa = A;
    dR* cc = A;
    for (int i = 0; i < n; i++) {
        dR* bb = A;
        dR* ci = cc;
        for (int j = 0; j < i; j++) {
            dR sum = ci[j];
            for (int k = 0; k < j; k++) sum = sum - bb[k] * aa[k];
            ci[j] = sum * recip[j];
            bb += nskip;
        }
        dR sum = ci[i];
        for (int k = 0; k < i; k++) sum = sum - aa[k] * aa[k];
        if (x87::le(sum, 0.0)) return 0;
        ci[i] = num::sqrt(sum);
        recip[i] = 1.0 / num::sqrt(sum);
        aa += nskip;
        cc += nskip;
    }
    return 1;
}

// 0x1001ae60: solves L L^T x = b in place
void fn_1001ae60(dR* L, dR* b, int n) {
    if (n < 1 || L == nullptr || b == nullptr) fn_1001ac70();
    const int nskip = padRows(n);
    std::vector<dR> y((size_t)(n > 0 ? n : 1));
    for (int i = 0; i < n; i++) {
        dR sum = 0.0;
        for (int k = 0; k < i; k++) sum = L[i * nskip + k] * y[k] + sum;
        y[i] = (b[i] - sum) / L[i * nskip + i];
    }
    for (int i = n - 1; i >= 0; i--) {
        dR sum = 0.0;
        for (int k = i + 1; k < n; k++) sum = L[k * nskip + i] * b[k] + sum;
        b[i] = (y[i] - sum) / L[i * nskip + i];
    }
}

// 0x1001afe0: inverse of a positive definite matrix, 0 (Ainv untouched) when it is not
int fn_1001afe0(const dR* A, dR* Ainv, int n) {
    if (n < 1 || A == nullptr || Ainv == nullptr) fn_1001ac70();
    const int nskip = padRows(n);
    const int size = nskip * n;
    std::vector<dR> L(A, A + size);
    std::vector<dR> x((size_t)n);
    if (fn_1001ad10(L.data(), n) == 0) return 0;
    fn_1001ac80(Ainv, size);
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) x[j] = 0.0;
        x[i] = 1.0;
        fn_1001ae60(L.data(), x.data(), n);
        for (int j = 0; j < n; j++) Ainv[j * nskip + i] = x[j];
    }
    return 1;
}

// 0x1001b170
int fn_1001b170(const dR* A, int n) {
    if (n < 1 || A == nullptr) fn_1001ac70();
    const int nskip = padRows(n);
    std::vector<dR> Acopy(A, A + nskip * n);
    return fn_1001ad10(Acopy.data(), n);
}

// ------------------------------------------------------------------------------------------------
// odemath.cpp

// 0x1000e000: normalises by the largest component first; three separate returns, no fall-through
void fn_1000e000(dR* a) {
    if (a == nullptr) fn_1001ac70();
    dR a0 = a[0], a1 = a[1], a2 = a[2];
    const dR aa0 = num::fabs(a0), aa1 = num::fabs(a1), aa2 = num::fabs(a2);
    if (x87::le(aa1, aa0)) {
        if (x87::le(aa2, aa0)) {
            if (!x87::le(aa0, 0.0)) {
                a1 = a1 / aa0;
                a2 = a2 / aa0;
                const dR l = 1.0 / num::sqrt(a1 * a1 + a2 * a2 + 1.0);
                a[0] = num::copysign(l, a[0]);
                a[1] = l * a1;
                a[2] = l * a2;
                return;
            }
            a[0] = 1.0;
            a[1] = 0.0;
            a[2] = 0.0;
            return;
        }
    } else if (x87::le(aa2, aa1)) {
        const dR b0 = a[0] / aa1;
        a2 = a2 / aa1;
        const dR l = 1.0 / num::sqrt(b0 * b0 + a2 * a2 + 1.0);
        a[0] = l * b0;
        a[1] = num::copysign(l, a[1]);
        a[2] = l * a2;
        return;
    }
    const dR b0 = a[0] / aa2;
    a1 = a1 / aa2;
    const dR l = 1.0 / num::sqrt(b0 * b0 + a1 * a1 + 1.0);
    a[0] = l * b0;
    a[1] = l * a1;
    a[2] = num::copysign(l, a[2]);
}

// 0x1000e210
void fn_1000e210(dR* q) {
    if (q == nullptr) fn_1001ac70();
    dR l = ((q[0] * q[0] + q[1] * q[1]) + q[2] * q[2]) + q[3] * q[3];
    if (!x87::le(l, 0.0)) {
        l = 1.0 / num::sqrt(l);
        q[0] = l * q[0];
        q[1] = l * q[1];
        q[2] = l * q[2];
        q[3] = l * q[3];
        return;
    }
    fn_1001ac70();
    q[1] = 0.0;
    q[2] = 0.0;
    q[3] = 0.0;
    q[0] = 1.0;
}

// 0x1000e2d0
void fn_1000e2d0(const dR* n, dR* p, dR* q) {
    if (n == nullptr || p == nullptr || q == nullptr) fn_1001ac70();
    if (!x87::le(num::fabs(n[2]), 0.7071067811865476)) {
        const dR a = n[2] * n[2] + n[1] * n[1];
        const dR k = 1.0 / num::sqrt(a);
        p[0] = 0.0;
        p[1] = -(k * n[2]);
        p[2] = k * n[1];
        q[0] = k * a;
        q[1] = -(p[2] * n[0]);
        q[2] = n[0] * p[1];
        return;
    }
    const dR a = n[1] * n[1] + n[0] * n[0];
    const dR k = 1.0 / num::sqrt(a);
    p[0] = -(k * n[1]);
    const dR n0 = n[0];
    p[2] = 0.0;
    p[1] = k * n0;
    q[0] = -(n[2] * p[1]);
    q[1] = n[2] * p[0];
    q[2] = k * a;
}

// ------------------------------------------------------------------------------------------------
// rotation.cpp

// 0x10018e10
void fn_10018e10(dR* R) {
    if (R == nullptr) fn_1001ac70();
    for (int i = 0; i < 12; i++) R[i] = 0.0;
    R[0] = 1.0;
    R[5] = 1.0;
    R[10] = 1.0;
}

// 0x10018e90: from axis and angle, through a quaternion (fn_10019120 inlined) and fn_100194d0
void fn_10018e90(dR* R, dR ax, dR ay, dR az, dR angle) {
    if (R == nullptr) fn_1001ac70();
    dR q[4];
    const dR l = (ax * ax + ay * ay) + az * az;
    if (x87::le(l, 0.0)) {
        q[0] = 1.0;
        q[1] = 0.0;
        q[2] = 0.0;
        q[3] = 0.0;
    } else {
        q[0] = x87::st(x87::fcos(angle * 0.5));
        const dR s = x87::mul(x87::fsin(angle * 0.5), 1.0 / num::sqrt(l));
        q[1] = s * ax;
        q[2] = s * ay;
        q[3] = s * az;
    }
    fn_100194d0(q, R);
}

// 0x10018f90: from two axes (unreachable in riwc: only the universal joint calls it, refs
// 0x100171c0 and 0x10017580, both unreachable)
void fn_10018f90(dR* R, dR ax, dR ay, dR az, dR bx, dR by, dR bz) {
    if (R == nullptr) fn_1001ac70();
    dR l = num::sqrt(ax * ax + ay * ay + az * az);
    if (x87::le(l, 0.0)) return;
    l = 1.0 / l;
    const dR a0 = l * ax, a1 = l * ay, a2 = l * az;
    const dR k = a0 * bx + a1 * by + a2 * bz;
    dR b0 = bx - k * a0, b1 = by - k * a1, b2 = bz - k * a2;
    dR m = num::sqrt(b0 * b0 + b1 * b1 + b2 * b2);
    if (x87::le(m, 0.0)) return;
    m = 1.0 / m;
    b0 = m * b0;
    b1 = m * b1;
    R[1] = b0;
    b2 = m * b2;
    R[5] = b1;
    R[0] = a0;
    R[4] = a1;
    R[8] = a2;
    R[9] = b2;
    R[2] = a1 * b2 - a2 * b1;
    R[6] = a2 * b0 - a0 * b2;
    R[10] = a0 * b1 - a1 * b0;
}

// 0x10019120: quaternion from axis and angle (unreachable in riwc: its only caller is 0x10003480,
// unreachable)
void fn_10019120(dR* q, dR ax, dR ay, dR az, dR angle) {
    if (q == nullptr) fn_1001ac70();
    const dR l = (ax * ax + ay * ay) + az * az;
    if (!x87::le(l, 0.0)) {
        q[0] = x87::st(x87::fcos(angle * 0.5));
        const dR s = x87::mul(x87::fsin(angle * 0.5), 1.0 / num::sqrt(l));
        q[1] = s * ax;
        q[2] = s * ay;
        q[3] = s * az;
        return;
    }
    q[1] = 0.0;
    q[2] = 0.0;
    q[3] = 0.0;
    q[0] = 1.0;
}

// 0x100191d0: qa = qb * qc (unreachable in riwc: its only call is on the finite rotation branch of
// 0x1001e6f0, no body has that flag)
void fn_100191d0(dR* qa, const dR* qb, const dR* qc) {
    if (qa == nullptr || qb == nullptr || qc == nullptr) fn_1001ac70();
    qa[0] = ((qb[0] * qc[0] - qc[1] * qb[1]) - qc[2] * qb[2]) - qc[3] * qb[3];
    qa[1] = qc[1] * qb[0] + qc[3] * qb[2] + qc[0] * qb[1] - qc[2] * qb[3];
    qa[2] = qc[2] * qb[0] + qc[1] * qb[3] + qc[0] * qb[2] - qc[3] * qb[1];
    qa[3] = qc[3] * qb[0] + qc[2] * qb[1] + qc[0] * qb[3] - qc[1] * qb[2];
}

// 0x10019290: qa = qb * conj(qc)
void fn_10019290(dR* qa, const dR* qb, const dR* qc) {
    if (qa == nullptr || qb == nullptr || qc == nullptr) fn_1001ac70();
    qa[0] = ((qb[3] * qc[3] + qc[2] * qb[2]) + qc[1] * qb[1]) + qb[0] * qc[0];
    qa[1] = qb[3] * qc[2] + ((qc[1] * qb[0] - qb[1] * qc[0]) - qb[2] * qc[3]);
    qa[2] = qb[1] * qc[3] + ((qc[2] * qb[0] - qb[2] * qc[0]) - qb[3] * qc[1]);
    qa[3] = qc[1] * qb[2] + ((qb[0] * qc[3] - qb[3] * qc[0]) - qc[2] * qb[1]);
}

// 0x10019350: qa = conj(qb) * qc
void fn_10019350(dR* qa, const dR* qb, const dR* qc) {
    if (qa == nullptr || qb == nullptr || qc == nullptr) fn_1001ac70();
    qa[0] = ((qb[3] * qc[3] + qc[2] * qb[2]) + qc[1] * qb[1]) + qb[0] * qc[0];
    qa[1] = qb[3] * qc[2] + ((qb[1] * qc[0] - qc[1] * qb[0]) - qb[2] * qc[3]);
    qa[2] = qb[1] * qc[3] + ((qb[2] * qc[0] - qc[2] * qb[0]) - qb[3] * qc[1]);
    qa[3] = qc[1] * qb[2] + ((qb[3] * qc[0] - qb[0] * qc[3]) - qc[2] * qb[1]);
}

// 0x10019410: qa = conj(qb) * conj(qc)
void fn_10019410(dR* qa, const dR* qb, const dR* qc) {
    if (qa == nullptr || qb == nullptr || qc == nullptr) fn_1001ac70();
    qa[0] = ((qb[0] * qc[0] - qc[1] * qb[1]) - qc[2] * qb[2]) - qc[3] * qb[3];
    qa[1] = (qc[3] * qb[2] - (qc[0] * qb[1] + qc[1] * qb[0])) - qc[2] * qb[3];
    qa[2] = (qc[1] * qb[3] - (qc[0] * qb[2] + qc[2] * qb[0])) - qc[3] * qb[1];
    qa[3] = (qc[2] * qb[1] - (qc[0] * qb[3] + qc[3] * qb[0])) - qc[1] * qb[2];
}

// 0x100194d0: quaternion to matrix; R[3], R[7], R[11] are not written
void fn_100194d0(const dR* q, dR* R) {
    if (q == nullptr || R == nullptr) fn_1001ac70();
    dR qq1 = q[1] * q[1];
    dR qq2 = q[2] * q[2];
    qq2 = qq2 + qq2;
    dR qq3 = q[3] * q[3];
    qq3 = qq3 + qq3;
    R[0] = (1.0 - qq2) - qq3;
    dR t = q[2] * q[1] - q[0] * q[3];
    R[1] = t + t;
    t = q[2] * q[0] + q[1] * q[3];
    R[2] = t + t;
    t = q[0] * q[3] + q[2] * q[1];
    R[4] = t + t;
    qq1 = 1.0 - (qq1 + qq1);
    R[5] = qq1 - qq3;
    t = q[2] * q[3] - q[1] * q[0];
    R[6] = t + t;
    t = q[1] * q[3] - q[2] * q[0];
    R[8] = t + t;
    t = q[1] * q[0] + q[2] * q[3];
    R[9] = t + t;
    R[10] = qq1 - qq2;
}

// 0x100195c0: matrix to quaternion
void fn_100195c0(const dR* R, dR* q) {
    if (q == nullptr || R == nullptr) fn_1001ac70();
    dR tr = R[5] + R[10] + R[0];
    if (!x87::lt(tr, 0.0)) {
        dR s = num::sqrt(tr + 1.0);
        q[0] = s * 0.5;
        s = (1.0 / s) * 0.5;
        q[1] = (R[9] - R[6]) * s;
        q[2] = (R[2] - R[8]) * s;
        q[3] = (R[4] - R[1]) * s;
        return;
    }
    if (x87::le(R[5], R[0])) {
        if (x87::le(R[10], R[0])) {
            dR s = num::sqrt((R[0] - (R[5] + R[10])) + 1.0);
            q[1] = s * 0.5;
            s = (1.0 / s) * 0.5;
            q[2] = (R[4] + R[1]) * s;
            q[3] = (R[8] + R[2]) * s;
            q[0] = (R[9] - R[6]) * s;
            return;
        }
    } else if (x87::le(R[10], R[5])) {
        dR s = num::sqrt((R[5] - (R[10] + R[0])) + 1.0);
        q[2] = s * 0.5;
        s = (1.0 / s) * 0.5;
        q[3] = (R[9] + R[6]) * s;
        q[1] = (R[4] + R[1]) * s;
        q[0] = (R[2] - R[8]) * s;
        return;
    }
    dR s = num::sqrt((R[10] - (R[5] + R[0])) + 1.0);
    q[3] = s * 0.5;
    s = (1.0 / s) * 0.5;
    q[1] = (R[8] + R[2]) * s;
    q[2] = (R[9] + R[6]) * s;
    q[0] = (R[4] - R[1]) * s;
}

// 0x10019760: dq = (w * q) / 2
void fn_10019760(const dR* w, const dR* q, dR* dq) {
    if (w == nullptr || q == nullptr || dq == nullptr) fn_1001ac70();
    dq[0] = ((-(q[1] * w[0]) - q[2] * w[1]) - q[3] * w[2]) * 0.5;
    dq[1] = ((q[3] * w[1] + w[0] * q[0]) - q[2] * w[2]) * 0.5;
    dq[2] = (w[1] * q[0] + (q[1] * w[2] - q[3] * w[0])) * 0.5;
    dq[3] = (w[2] * q[0] + (q[2] * w[0] - q[1] * w[1])) * 0.5;
}

// ------------------------------------------------------------------------------------------------
// mass.cpp

// 0x100188c0: the mass check; nothing reads its answer, it changes nothing
int fn_100188c0(const S_mass88* m) {
    if (x87::le(m->mass, 0.0)) {
        fn_1001ac70();
        return 0;
    }
    if (fn_1001b170(m->I, 3) == 0) {
        fn_1001ac70();
        return 0;
    }
    // chat = the cross matrix of c, from a zeroed 12 double block
    dR ch[12] = {};
    ch[1] = -m->c[2];
    ch[2] = m->c[1];
    ch[4] = m->c[2];
    ch[6] = -m->c[0];
    ch[8] = -m->c[1];
    ch[9] = m->c[0];
    const dR c2 = m->c[2], c0 = m->c[0];
    dR I2[12] = {};
    I2[0] = ch[0] * ch[0] + c2 * ch[1] + ch[2] * ch[8];
    I2[1] = c0 * ch[2] + (ch[5] + ch[0]) * ch[1];
    I2[2] = ch[6] * ch[1] + (ch[10] + ch[0]) * ch[2];
    I2[4] = ch[8] * ch[6] + (ch[5] + ch[0]) * c2;
    const dR t = c0 * ch[6];
    I2[5] = ch[5] * ch[5] + t + c2 * ch[1];
    I2[6] = c2 * ch[2] + (ch[10] + ch[5]) * ch[6];
    I2[8] = c0 * c2 + (ch[10] + ch[0]) * ch[8];
    I2[9] = ch[8] * ch[1] + (ch[10] + ch[5]) * c0;
    I2[10] = ch[10] * ch[10] + t + ch[2] * ch[8];
    for (int r = 0; r < 3; r++)
        for (int k = 0; k < 3; k++) I2[r * 4 + k] = I2[r * 4 + k] * m->mass + m->I[r * 4 + k];
    if (fn_1001b170(I2, 3) == 0) {
        fn_1001ac70();
        return 0;
    }
    return 1;
}

// 0x10018760: set zero
void fn_10018760(S_mass88* m) {
    if (m == nullptr) fn_1001ac70();
    m->mass = 0.0;
    fn_1001ac80(m->c, 4);
    fn_1001ac80(m->I, 12);
}

// 0x100187b0: set parameters
void fn_100187b0(S_mass88* m, dR themass, dR cgx, dR cgy, dR cgz, dR I11, dR I22,
                 dR I33, dR I12, dR I13, dR I23) {
    if (m == nullptr) {
        fn_1001ac70();
        fn_1001ac70();
    }
    m->mass = 0.0;
    fn_1001ac80(m->c, 4);
    fn_1001ac80(m->I, 12);
    m->mass = themass;
    m->c[0] = cgx;
    m->c[1] = cgy;
    m->c[2] = cgz;
    m->I[0] = I11;
    m->I[5] = I22;
    m->I[10] = I33;
    m->I[2] = I13;
    m->I[6] = I23;
    m->I[8] = I13;
    m->I[9] = I23;
    m->I[1] = I12;
    m->I[4] = I12;
    fn_100188c0(m);
}

// 0x10018b10: sphere of a density
void fn_10018b10(S_mass88* m, dR density, dR radius) {
    if (m == nullptr) {
        fn_1001ac70();
        fn_1001ac70();
    }
    m->mass = 0.0;
    fn_1001ac80(m->c, 4);
    fn_1001ac80(m->I, 12);
    m->mass = density;
    const dR II = density * radius * radius * 0.4;
    m->I[0] = II;
    m->I[5] = II;
    m->I[10] = II;
    fn_100188c0(m);
}

// 0x10018ba0: capped cylinder (unreachable in riwc: only 0x10018cc0 calls it, and that only on the
// ccylinder branch of 0x10008440, which riwc's data never takes)
void fn_10018ba0(S_mass88* m, dR density, int direction, dR a, dR b) {
    if (m == nullptr) fn_1001ac70();
    if (direction < 1 || 3 < direction) fn_1001ac70();
    if (m == nullptr) fn_1001ac70();
    m->mass = 0.0;
    fn_1001ac80(m->c, 4);
    fn_1001ac80(m->I, 12);
    dR M1 = density * a * a;
    const dR Mc = M1 * b * 3.141592653589793;
    const dR Ms = M1 * a * 4.1887902047863905;
    m->mass = Ms + Mc;
    M1 = (a * a * 0.25 + b * b * 0.08333333333333333) * Mc + (b * b * 0.5 + a * a * 0.4) * Ms;
    m->I[0] = M1;
    m->I[5] = M1;
    m->I[10] = M1;
    m->I[direction * 5 - 5] = (Mc * 0.5 + Ms * 0.4) * a * a;
    fn_100188c0(m);
}

// 0x10018cc0: capped cylinder of a total mass (unreachable in riwc: its only call is the ccylinder
// branch of 0x10008440)
void fn_10018cc0(S_mass88* m, dR total_mass, int direction, dR a, dR b) {
    fn_10018ba0(m, 1.0, direction, a, b);
    if (m == nullptr) fn_1001ac70();
    const dR old = m->mass;
    m->mass = total_mass;
    for (int r = 0; r < 3; r++)
        for (int k = 0; k < 3; k++) m->I[r * 4 + k] = (total_mass / old) * m->I[r * 4 + k];
    fn_100188c0(m);
}

// 0x10018d50: box of a density
void fn_10018d50(S_mass88* m, dR density, dR lx, dR ly, dR lz) {
    if (m == nullptr) {
        fn_1001ac70();
        fn_1001ac70();
    }
    m->mass = 0.0;
    fn_1001ac80(m->c, 4);
    fn_1001ac80(m->I, 12);
    m->mass = density;
    m->I[0] = (lz * lz + ly * ly) * density * 0.08333333333333333;
    m->I[5] = (lx * lx + lz * lz) * density * 0.08333333333333333;
    m->I[10] = (lx * lx + ly * ly) * density * 0.08333333333333333;
    fn_100188c0(m);
}

// ------------------------------------------------------------------------------------------------
// ode.cpp: bodies

namespace {
template <class T>
inline S_objhdr14** headOf(T** field) {
    return reinterpret_cast<S_objhdr14**>(field);
}
}  // namespace

// 0x1000cab0: create a body, prepended to the world's list
S_body250* fn_1000cab0(S_world40* w) {
    if (w == nullptr) fn_1001ac70();
    auto* b = static_cast<S_body250*>(fn_1001b980(sizeof(S_body250)));
    if (b != nullptr) fn_10018760(&b->mass);
    b->world = w;
    b->next = nullptr;
    b->tome = nullptr;
    b->userdata = nullptr;
    b->tag = 0;
    b->firstjoint = nullptr;
    b->flags = 0;
    b->geom = nullptr;
    fn_100187b0(&b->mass, 1.0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0);
    fn_1001ac80(b->invI, 12);
    b->invI[0] = 1.0;
    b->invI[5] = 1.0;
    b->invI[10] = 1.0;
    b->invMass = 1.0;
    fn_1001ac80(b->pos, 4);
    fn_1001ac80(b->q, 4);
    b->q[0] = 1.0;
    fn_10018e10(b->R);
    fn_1001ac80(b->lvel, 4);
    fn_1001ac80(b->avel, 4);
    fn_1001ac80(b->facc, 4);
    fn_1001ac80(b->tacc, 4);
    fn_1001ac80(b->finiteRotAxis, 4);
    b->next = w->firstbody;
    b->tome = headOf(&w->firstbody);
    if (w->firstbody != nullptr) w->firstbody->tome = &b->next;
    w->firstbody = b;
    w->nb = w->nb + 1;
    return b;
}

// 0x1000cc30: destroy a body: its geoms leave it, its joints are detached
void fn_1000cc30(S_body250* b) {
    if (b == nullptr) fn_1001ac70();
    S_geom68* g = b->geom;
    while (g != nullptr) {
        S_geom68* next = fn_1000c710(g);
        fn_1000c750(g, nullptr);
        g = next;
    }
    S_jnode0c* n = b->firstjoint;
    while (n != nullptr) {
        S_joint38* j = n->joint;
        // the node is node[0] or node[1] of its joint: the other node's body is this one
        if (n == &j->node[0]) j->node[1].body = nullptr;
        else j->node[0].body = nullptr;
        S_jnode0c* next = n->next;
        n->next = nullptr;
        fn_1000cce0(j);
        n = next;
    }
    if (b->next != nullptr) b->next->tome = b->tome;
    *b->tome = b->next;
    b->next = nullptr;
    b->tome = nullptr;
    b->world->nb = b->world->nb - 1;
    fn_1001b9f0(b, sizeof(S_body250));
}

// 0x1000cce0: takes a joint out of both bodies' lists
void fn_1000cce0(S_joint38* j) {
    for (int i = 0; i < 2; i++) {
        S_body250* body = j->node[i].body;
        if (body != nullptr) {
            S_jnode0c* last = nullptr;
            for (S_jnode0c* n = body->firstjoint; n != nullptr; n = n->next) {
                if (n->joint == j) {
                    if (last == nullptr) body->firstjoint = n->next;
                    else last->next = n->next;
                    break;
                }
                last = n;
            }
        }
    }
    j->node[0].body = nullptr;
    j->node[0].next = nullptr;
    j->node[1].body = nullptr;
    j->node[1].next = nullptr;
}

// 0x1000cd40: set data (a null body writes to address 0xc in the dll)
void fn_1000cd40(S_body250* b, void* data) {
    if (b == nullptr) fn_1001ac70();
    b->userdata = data;
}

// 0x1000cd80: set position
void fn_1000cd80(S_body250* b, dR x, dR y, dR z) {
    if (b == nullptr) fn_1001ac70();
    b->pos[0] = x;
    b->pos[1] = y;
    b->pos[2] = z;
    for (S_geom68* g = b->geom; g != nullptr; g = fn_1000c710(g)) fn_10019810(g);
}

// 0x1000ce00: set rotation
void fn_1000ce00(S_body250* b, const dR* R) {
    if (b == nullptr || R == nullptr) fn_1001ac70();
    dR q[4];
    fn_100195c0(R, q);
    fn_1000e210(q);
    b->q[0] = q[0];
    b->q[1] = q[1];
    b->q[2] = q[2];
    b->q[3] = q[3];
    fn_100194d0(b->q, b->R);
    for (S_geom68* g = b->geom; g != nullptr; g = fn_1000c710(g)) fn_10019810(g);
}

// 0x1000ced0: set quaternion (unreachable in riwc: its only caller is 0x10003480, unreachable)
void fn_1000ced0(S_body250* b, const dR* q) {
    if (b == nullptr || q == nullptr) fn_1001ac70();
    b->q[0] = q[0];
    b->q[1] = q[1];
    b->q[2] = q[2];
    b->q[3] = q[3];
    fn_1000e210(b->q);
    fn_100194d0(b->q, b->R);
    for (S_geom68* g = b->geom; g != nullptr; g = fn_1000c710(g)) fn_10019810(g);
}

// 0x1000cf80: set linear velocity
void fn_1000cf80(S_body250* b, dR x, dR y, dR z) {
    if (b == nullptr) fn_1001ac70();
    b->lvel[0] = x;
    b->lvel[1] = y;
    b->lvel[2] = z;
}

// 0x1000cfe0: set angular velocity
void fn_1000cfe0(S_body250* b, dR x, dR y, dR z) {
    if (b == nullptr) fn_1001ac70();
    b->avel[0] = x;
    b->avel[1] = y;
    b->avel[2] = z;
}

// 0x1000d040: the position
dR* fn_1000d040(S_body250* b) {
    if (b == nullptr) fn_1001ac70();
    return b->pos;
}

// 0x1000d070: the rotation
dR* fn_1000d070(S_body250* b) {
    if (b == nullptr) fn_1001ac70();
    return b->R;
}

// 0x1000d0a0: the linear velocity
dR* fn_1000d0a0(S_body250* b) {
    if (b == nullptr) fn_1001ac70();
    return b->lvel;
}

// 0x1000d0d0: set mass
void fn_1000d0d0(S_body250* b, const S_mass88* mass) {
    if (b == nullptr || mass == nullptr) fn_1001ac70();
    std::memcpy(&b->mass, mass, sizeof(S_mass88));
    if (fn_1001afe0(b->mass.I, b->invI, 3) == 0) {
        fn_1001ac70();
        fn_10018e10(b->invI);
    }
    b->invMass = 1.0 / b->mass.mass;
}

// 0x1000d160: add force
void fn_1000d160(S_body250* b, dR fx, dR fy, dR fz) {
    if (b == nullptr) fn_1001ac70();
    b->facc[0] = fx + b->facc[0];
    b->facc[1] = fy + b->facc[1];
    b->facc[2] = fz + b->facc[2];
}

// 0x1000d1c0: add torque
void fn_1000d1c0(S_body250* b, dR fx, dR fy, dR fz) {
    if (b == nullptr) fn_1001ac70();
    b->tacc[0] = fx + b->tacc[0];
    b->tacc[1] = fy + b->tacc[1];
    b->tacc[2] = fz + b->tacc[2];
}

// 0x1000d220: add a force at a position relative to the body
void fn_1000d220(S_body250* b, dR fx, dR fy, dR fz, dR px, dR py, dR pz) {
    if (b == nullptr) fn_1001ac70();
    const dR* R = b->R;
    const dR p0 = (py * R[1] + pz * R[2]) + px * R[0];
    const dR p1 = (py * R[5] + pz * R[6]) + px * R[4];
    const dR p2 = (py * R[9] + pz * R[10]) + px * R[8];
    b->facc[0] = fx + b->facc[0];
    b->facc[1] = fy + b->facc[1];
    b->facc[2] = fz + b->facc[2];
    b->tacc[0] = (p1 * fz - p2 * fy) + b->tacc[0];
    b->tacc[1] = (p2 * fx - p0 * fz) + b->tacc[1];
    b->tacc[2] = (p0 * fy - p1 * fx) + b->tacc[2];
}

// 0x1000d330: set force
void fn_1000d330(S_body250* b, dR x, dR y, dR z) {
    if (b == nullptr) fn_1001ac70();
    b->facc[0] = x;
    b->facc[1] = y;
    b->facc[2] = z;
}

// 0x1000d390: set torque
void fn_1000d390(S_body250* b, dR x, dR y, dR z) {
    if (b == nullptr) fn_1001ac70();
    b->tacc[0] = x;
    b->tacc[1] = y;
    b->tacc[2] = z;
}

// 0x1000d3f0: enable (unreachable in riwc: its only caller is 0x10002b90, unreachable)
void fn_1000d3f0(S_body250* b) {
    if (b == nullptr) fn_1001ac70();
    b->flags = b->flags & ~kBodyDisabled;
}

// 0x1000d420: disable (unreachable in riwc: its only caller is 0x10002b80, unreachable)
void fn_1000d420(S_body250* b) {
    if (b == nullptr) fn_1001ac70();
    b->flags = b->flags | kBodyDisabled;
}

// ------------------------------------------------------------------------------------------------
// ode.cpp: joints

namespace {
// the inlined createJoint of 0x1000d450 / 0x1000d560 / 0x1000d690
S_joint38* createJoint(S_world40* w, S_jgroup14* group, const S_jointvt* vt) {
    S_joint38* j;
    if (group == nullptr) {
        j = static_cast<S_joint38*>(fn_1001b980((size_t)vt->size));
    } else {
        j = static_cast<S_joint38*>(fn_1001e560(&group->stack, vt->size));
        group->num = group->num + 1;
    }
    if (w == nullptr || j == nullptr) fn_1001ac70();
    // the dll leaves what the header and init do not write as the allocator gave it; here it is zero
    std::memset(static_cast<void*>(j), 0, (size_t)vt->size);
    j->world = w;
    j->next = nullptr;
    j->tome = nullptr;
    j->userdata = nullptr;
    j->tag = 0;
    j->vtable = nullptr;
    j->flags = 0;
    j->node[0].joint = j;
    j->node[0].body = nullptr;
    j->node[0].next = nullptr;
    j->node[1].joint = j;
    j->node[1].body = nullptr;
    j->node[1].next = nullptr;
    j->next = w->firstjoint;
    j->tome = headOf(&w->firstjoint);
    if (w->firstjoint != nullptr) w->firstjoint->tome = &j->next;
    w->firstjoint = j;
    w->nj = w->nj + 1;
    j->vtable = vt;
    if (group != nullptr) j->flags = j->flags | kJointInGroup;
    if (vt->init != nullptr) vt->init(j);
    j->feedback = nullptr;
    return j;
}
}  // namespace

// 0x1000d450: create a hinge
S_joint38* fn_1000d450(S_world40* w, S_jgroup14* group) {
    if (w == nullptr) {
        fn_1001ac70();
        fn_1001ac70();
    }
    return createJoint(w, group, &g_jointHinge);
}

// 0x1000d560: create a contact, the contact copied in (0x32 dwords)
S_joint38* fn_1000d560(S_world40* w, S_jgroup14* group, const S_contactC8* c) {
    if (w == nullptr || c == nullptr) fn_1001ac70();
    if (w == nullptr) fn_1001ac70();
    auto* j = static_cast<S_jcontact108*>(createJoint(w, group, &g_jointContact));
    j->contact = *c;
    return j;
}

// 0x1000d690: create a hinge2 (unreachable in riwc: its callers 0x10003480 and 0x10007c00 are
// unreachable)
S_joint38* fn_1000d690(S_world40* w, S_jgroup14* group) {
    if (w == nullptr) {
        fn_1001ac70();
        fn_1001ac70();
    }
    return createJoint(w, group, &g_jointHinge2);
}

// 0x1000d7a0: destroy a joint; one in a group stays until the group is emptied
void fn_1000d7a0(S_joint38* j) {
    if (j == nullptr) fn_1001ac70();
    if ((j->flags & kJointInGroup) == 0) {
        fn_1000cce0(j);
        if (j->next != nullptr) j->next->tome = j->tome;
        *j->tome = j->next;
        j->next = nullptr;
        j->tome = nullptr;
        j->world->nj = j->world->nj - 1;
        fn_1001b9f0(j, (size_t)j->vtable->size);
    }
}

// 0x1000d810: create a joint group (an allocation failure writes to address 0 in the dll)
S_jgroup14* fn_1000d810() {
    auto* g = static_cast<S_jgroup14*>(fn_1001b980(sizeof(S_jgroup14)));
    if (g != nullptr) {
        fn_1001e530(&g->stack);
        g->num = 0;
        return g;
    }
    *static_cast<volatile int*>(nullptr) = 0;
    return nullptr;
}

// 0x1000d840: destroy a joint group
void fn_1000d840(S_jgroup14* g) {
    if (g == nullptr) fn_1001ac70();
    fn_1000d890(g);
    if (g != nullptr) {
        fn_1001e540(&g->stack);
        fn_1001b9f0(g, sizeof(S_jgroup14));
    }
}

// 0x1000d890: empty a joint group: its joints leave the world in reverse creation order
void fn_1000d890(S_jgroup14* g) {
    if (g == nullptr) fn_1001ac70();
    std::vector<S_joint38*> jlist((size_t)(g->num > 0 ? g->num : 0));
    auto* j = static_cast<S_joint38*>(fn_1001e660(&g->stack));
    for (int i = 0; i < g->num; i++) {
        jlist[(size_t)i] = j;
        j = static_cast<S_joint38*>(fn_1001e690(&g->stack, j->vtable->size));
    }
    for (int i = g->num - 1; i >= 0; i--) {
        S_joint38* jj = jlist[(size_t)i];
        if (jj->world != nullptr) {
            fn_1000cce0(jj);
            if (jj->next != nullptr) jj->next->tome = jj->tome;
            *jj->tome = jj->next;
            jj->next = nullptr;
            jj->tome = nullptr;
            jj->world->nj = jj->world->nj - 1;
        }
    }
    g->num = 0;
    fn_1001e630(&g->stack);
}

// 0x1000d970: attach; with no first body the second takes its place and the joint is reversed
void fn_1000d970(S_joint38* j, S_body250* b1, S_body250* b2) {
    if (j == nullptr) fn_1001ac70();
    if (b1 != nullptr && b1 == b2) fn_1001ac70();
    if ((b1 != nullptr && b1->world != j->world) || (b2 != nullptr && b2->world != j->world)) fn_1001ac70();
    if ((j->flags & 4) != 0 && ((b1 != nullptr) != (b2 != nullptr))) fn_1001ac70();
    if (j->node[0].body != nullptr || j->node[1].body != nullptr) fn_1000cce0(j);
    S_body250* first;
    S_body250* second;
    if (b1 == nullptr) {
        j->flags = j->flags | kJointReverse;
        first = b2;
        second = nullptr;
    } else {
        j->flags = j->flags & ~kJointReverse;
        first = b1;
        second = b2;
    }
    j->node[0].body = first;
    j->node[1].body = second;
    if (first == nullptr) {
        j->node[1].next = nullptr;
    } else {
        j->node[1].next = first->firstjoint;
        first->firstjoint = &j->node[1];
    }
    if (second != nullptr) {
        j->node[0].next = second->firstjoint;
        second->firstjoint = &j->node[0];
        return;
    }
    j->node[0].next = nullptr;
}

// 0x1000da90: set feedback
void fn_1000da90(S_joint38* j, S_feedback80* f) {
    if (j == nullptr) fn_1001ac70();
    j->feedback = f;
}

// 0x1000dad0: get feedback
S_feedback80* fn_1000dad0(S_joint38* j) {
    if (j == nullptr) fn_1001ac70();
    return j->feedback;
}

// 0x1000db00: are the bodies connected by a joint
int fn_1000db00(S_body250* b1, S_body250* b2) {
    if (b1 == nullptr || b2 == nullptr) fn_1001ac70();
    for (S_jnode0c* n = b1->firstjoint; n != nullptr; n = n->next) {
        if (n->body == b2) return 1;
    }
    return 0;
}

// ------------------------------------------------------------------------------------------------
// ode.cpp: the world

// 0x1000db50: create the world: gravity 0, erp 0.2, cfm 1e-10
S_world40* fn_1000db50() {
    auto* w = static_cast<S_world40*>(fn_1001b980(sizeof(S_world40)));
    w->firstbody = nullptr;
    w->firstjoint = nullptr;
    w->nb = 0;
    w->nj = 0;
    fn_1001ac80(w->gravity, 4);
    w->erp = 0.2;    // 0x3fc999999999999a
    w->cfm = 1e-10;  // 0x3ddb7cdfd9d7bdbb
    return w;
}

// 0x1000dba0: destroy the world: bodies freed, joints not in a group freed, grouped ones cut off
void fn_1000dba0(S_world40* w) {
    if (w == nullptr) fn_1001ac70();
    S_body250* b = w->firstbody;
    while (b != nullptr) {
        auto* next = static_cast<S_body250*>(b->next);
        fn_1001b9f0(b, sizeof(S_body250));
        b = next;
    }
    S_joint38* j = w->firstjoint;
    while (j != nullptr) {
        auto* next = static_cast<S_joint38*>(j->next);
        if ((j->flags & kJointInGroup) == 0) {
            fn_1001b9f0(j, (size_t)j->vtable->size);
        } else {
            j->world = nullptr;
            j->node[0].body = nullptr;
            j->node[0].next = nullptr;
            j->node[1].body = nullptr;
            j->node[1].next = nullptr;
            fn_1001ac70();
        }
        j = next;
    }
    fn_1001b9f0(w, sizeof(S_world40));
}

// 0x1000dc40: set gravity
void fn_1000dc40(S_world40* w, dR x, dR y, dR z) {
    if (w == nullptr) fn_1001ac70();
    w->gravity[0] = x;
    w->gravity[1] = y;
    w->gravity[2] = z;
}

// 0x1000dc90: set erp
void fn_1000dc90(S_world40* w, dR erp) {
    if (w == nullptr) fn_1001ac70();
    w->erp = erp;
}

// 0x1000dce0: set cfm
void fn_1000dce0(S_world40* w, dR cfm) {
    if (w == nullptr) fn_1001ac70();
    w->cfm = cfm;
}

// 0x1000dd30: the world step: islands by a depth first walk in body list order, each stepped by
// 0x10020400; bodies reached through a joint are enabled
void fn_1000dd30(S_world40* w, dR stepsize) {
    if (w == nullptr) fn_1001ac70();
    if (x87::le(stepsize, 0.0)) fn_1001ac70();
    if (w->nb <= 0) return;
    std::vector<S_body250*> body((size_t)w->nb);
    std::vector<S_joint38*> joint((size_t)(w->nj > 0 ? w->nj : 1));
    for (S_body250* b = w->firstbody; b != nullptr; b = static_cast<S_body250*>(b->next)) b->tag = 0;
    for (S_joint38* j = w->firstjoint; j != nullptr; j = static_cast<S_joint38*>(j->next)) j->tag = 0;
    std::vector<S_body250*> stack((size_t)w->nb);
    for (S_body250* bb = w->firstbody; bb != nullptr; bb = static_cast<S_body250*>(bb->next)) {
        if (bb->tag != 0 || (bb->flags & kBodyDisabled) != 0) continue;
        int stacksize = 0;
        int jcount = 0;
        bb->tag = 1;
        int bcount = 1;
        body[0] = bb;
        S_body250* b = bb;
        S_body250** bslot = body.data();
        while (true) {
            bslot++;
            for (S_jnode0c* n = b->firstjoint; n != nullptr; n = n->next) {
                if (n->joint->tag == 0) {
                    n->joint->tag = 1;
                    joint[(size_t)jcount++] = n->joint;
                    S_body250* other = n->body;
                    if (other != nullptr && other->tag == 0) {
                        other->tag = 1;
                        stack[(size_t)stacksize++] = n->body;
                    }
                }
            }
            if (w->nb < stacksize) fn_1001ac70();
            if (w->nj < stacksize) fn_1001ac70();
            if (stacksize < 1) break;
            stacksize--;
            b = stack[(size_t)stacksize];
            *bslot = b;
            bcount++;
        }
        fn_10020400(w, body.data(), bcount, joint.data(), jcount, stepsize);
        for (int i = 0; i < bcount; i++) {
            body[(size_t)i]->tag = 1;
            body[(size_t)i]->flags = body[(size_t)i]->flags & ~kBodyDisabled;
        }
        for (int i = 0; i < jcount; i++) joint[(size_t)i]->tag = 1;
    }
    // the debug checks; their failures go to the stub
    for (S_body250* b = w->firstbody; b != nullptr; b = static_cast<S_body250*>(b->next)) {
        if ((b->flags & kBodyDisabled) == 0) {
            if (b->tag == 0) fn_1001ac70();
        } else if (b->tag != 0) {
            fn_1001ac70();
        }
    }
    for (S_joint38* j = w->firstjoint; j != nullptr; j = static_cast<S_joint38*>(j->next)) {
        const bool off = (j->node[0].body == nullptr || (j->node[0].body->flags & kBodyDisabled) != 0) &&
                         (j->node[1].body == nullptr || (j->node[1].body->flags & kBodyDisabled) != 0);
        if (off) {
            if (j->tag != 0) fn_1001ac70();
        } else if (j->tag == 0) {
            fn_1001ac70();
        }
    }
}

// ------------------------------------------------------------------------------------------------
// the joint group's obstack: 0x4000 byte arenas {next, used} with 16 byte aligned items

namespace {
constexpr int kArena = 0x4000;
struct ArenaHdr {
    uint8_t* next;  // +0
    int used;       // +4
};
inline ArenaHdr* hdr(uint8_t* a) { return reinterpret_cast<ArenaHdr*>(a); }
// ((base - 1 + ofs) | 0xf) - base + 1: the offset that puts base + ofs on 16 bytes
inline int alignOfs(uint8_t* base, int ofs) {
    const uintptr_t b = reinterpret_cast<uintptr_t>(base);
    return (int)(((b - 1 + (uintptr_t)(intptr_t)ofs) | 0xf) - b + 1);
}
// the header the dll keeps in 8 bytes is 16 here (a pointer and an int), so the first item starts
// at the aligned offset from 16
constexpr int kHdr = (int)sizeof(ArenaHdr);
}  // namespace

// 0x1001e530: an empty obstack
void fn_1001e530(S_obstack10* o) {
    o->first = nullptr;
    o->last = nullptr;
    o->currentArena = nullptr;
    o->currentOfs = 0;
}

// 0x1001e540: frees every arena
void fn_1001e540(S_obstack10* o) {
    uint8_t* a = o->first;
    while (a != nullptr) {
        uint8_t* next = hdr(a)->next;
        fn_1001b9f0(a, kArena);
        a = next;
    }
}

// 0x1001e560: 16 byte aligned bump allocation; a full arena moves on to the next (kept from before,
// or new)
void* fn_1001e560(S_obstack10* o, int numBytes) {
    if (0x3fe9 < numBytes) fn_1001ac70();
    if (o->first == nullptr) {
        auto* a = static_cast<uint8_t*>(fn_1001b980(kArena));
        o->last = a;
        o->first = a;
        hdr(a)->next = nullptr;
        hdr(o->first)->used = kHdr;
        uint8_t* cur = o->first;
        hdr(cur)->used = alignOfs(cur, hdr(cur)->used);
    } else if (hdr(o->last)->used + numBytes >= kArena + 1) {
        if (hdr(o->last)->next == nullptr) {
            auto* a = static_cast<uint8_t*>(fn_1001b980(kArena));
            hdr(o->last)->next = a;
            hdr(a)->next = nullptr;
        }
        uint8_t* cur = hdr(o->last)->next;
        o->last = cur;
        hdr(cur)->used = kHdr;
        cur = o->last;
        hdr(cur)->used = alignOfs(cur, hdr(cur)->used);
    }
    uint8_t* last = o->last;
    const int ofs = hdr(last)->used;
    hdr(last)->used = ofs + numBytes;
    uint8_t* l2 = o->last;
    hdr(l2)->used = alignOfs(l2, hdr(l2)->used);
    return last + ofs;
}

// 0x1001e630: free all: back to the first arena, which is kept
void fn_1001e630(S_obstack10* o) {
    uint8_t* a = o->first;
    o->last = a;
    if (a != nullptr) {
        hdr(a)->used = kHdr;
        a = o->first;
        hdr(a)->used = alignOfs(a, hdr(a)->used);
    }
}

// 0x1001e660: rewind, the first item
void* fn_1001e660(S_obstack10* o) {
    uint8_t* a = o->first;
    o->currentOfs = kHdr;
    o->currentArena = a;
    if (a != nullptr) {
        const int ofs = alignOfs(a, kHdr);
        o->currentOfs = ofs;
        return a + ofs;
    }
    return nullptr;
}

// 0x1001e690: the next item after one of numBytes
void* fn_1001e690(S_obstack10* o, int numBytes) {
    uint8_t* a = o->currentArena;
    if (a == nullptr) return nullptr;
    const int ofs = alignOfs(a, numBytes + o->currentOfs);
    o->currentOfs = ofs;
    if (hdr(o->currentArena)->used <= ofs) {
        a = hdr(o->currentArena)->next;
        o->currentArena = a;
        if (a == nullptr) return nullptr;
        o->currentOfs = alignOfs(a, kHdr);
    }
    return o->currentArena + o->currentOfs;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::ode
