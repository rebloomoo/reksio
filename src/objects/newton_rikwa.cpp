#include "objects/newton_rikwa.h"

#include "objects/msvcr80_asin.h"
#include "objects/newton_crt_pow.h"
#include "objects/x87_math.h"

#include <cmath>
#include <cstdio>
#include <algorithm>
#include <cstring>
#include <limits>
#include <string>
#include <utility>

// Newton.dll 2005-03-17 for what RTYPE reaches. addresses are Newton's. everything is float: the step runs
// with the x87 at 24 bits (__controlfp 0x10006900) next to single precision sse, so even the doubles in the
// conjugate gradient hold floats. the sums are in the dll's own order, which is not the same from one
// element to the next, and a sum's order changes the bits: do not tidy them. the decompiler's flat a + b + c
// hides right nested sums and moves constants in products, so where more than two terms can be nonzero the
// brackets here come from the listing.
//
// not here: the x87 solver 0x10038620. 0x10006900 takes it when +0xf958 != 2, written only at 0x10009273 with 0x1000d170's
// 1 or 2, which is 2 unless the movaps and addss in 0x1000d090's seh frame fault, so only on a cpu or os without sse.
// the tree's builder 0x10023640 is replaced by what it makes of WORLD.INE's polyline: one quad a segment, its vertices and faces as probed under wine at 0x10024d30.

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::objects::newton {
namespace {

float bitsf(uint32_t u) {
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}
uint32_t fbits(float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}

// a value in an x87 register at 24 bits: a float's mantissa with the register's exponent range, which a double
// holds for everything this solver makes (two floats' product, sums of them). rounding the double's result is
// the same as rounding directly, 53 >= 2 * 24 + 2
static inline double round24(double v) {
    int e = 0;
    const double m = std::frexp(v, &e);
    if (m == 0.0 || !std::isfinite(m)) return v;
    return std::ldexp((double)(float)m, e);
}
// fsub keeps a nan operand's sign, which a negated operand would not
static inline double sub24(double a, double b) {
    return round24(a - b);
}
static inline double add24(double a, double b) {
    return round24(a + b);
}
static inline double mul24(double a, double b) {
    return round24(a * b);
}
static inline double div24(double a, double b) {
    return round24(a / b);
}
static inline float mulf(double a, double b) {
    return (float)mul24(a, b);
}
static inline float divf(double a, double b) {
    return (float)div24(a, b);
}
// three products summed in the register, in the listing's order
static inline double sp3(double a, double b, double c, double d, double e, double f) {
    return add24(add24(mul24(a, b), mul24(c, d)), mul24(e, f));
}
// a difference of two products in the register
static inline double cr(double a, double b, double c, double d) {
    return sub24(mul24(a, b), mul24(c, d));
}

}

// 0x1000d030 leaves its result in the register, and every value on the way is one, so the bit tricks reach inputs a
// float's range would spoil: past 8.5e37, a nan with a clear sign or +inf make f * f smaller than a float's normals.
// a nan with the sign set, the x87's own, makes c * d * d about 1e691 and the result about 1e1017, past a double but not
// the register. every caller stores what it multiplies by this to a float, where only its sign and whether the
// other factor is 0 are left of that, so the largest double stands in for it. all the callers run in a step, at 24 bits
double invSqrtRegister(float v) {
    const uint32_t i = x87::x86Nan(fbits(v));
    const double f = bitsf((0xbe6eb508u - i) >> 1);
    const float scaled = bitsf(i - 0x800000u);
    const double a = mul24(mul24(f, f), scaled);
    const double b = sub24(1.5, a);
    const double c = mul24(mul24(a, b), b);
    const double d = sub24(1.5, c);
    // the order of the listing, not of the decompiled print
    const double r = mul24(mul24(mul24(f, b), d), sub24(1.5, mul24(mul24(c, d), d)));
    if (std::isinf(r) && std::isfinite(scaled)) return std::copysign(std::numeric_limits<double>::max(), r);
    return r;
}

namespace {

// the fstp to a float right after 0x1000d030 at 0x1003a55f, 0x1003ad25, 0x1003aef2, 0x1003b4d4, 0x1003bfd2, 0x1003cb99,
// 0x1003f14e and in 0x1003f670 before 0x10001d10's scale
float invSqrt(float v) {
    return (float)invSqrtRegister(v);
}

// 0x10002db0
void mul(float* out, const float* A, const float* B) {
    // each sum stays in the register until its fstp, 0x10002dd5 to 0x10002fe6
    float r[16];
    r[12] = (float)add24(add24(add24(mul24(A[15], B[12]), mul24(A[13], B[4])), mul24(A[14], B[8])), mul24(B[0], A[12]));
    r[13] = (float)add24(add24(add24(mul24(A[14], B[9]), mul24(A[13], B[5])), mul24(B[13], A[15])), mul24(A[12], B[1]));
    r[14] = (float)add24(add24(add24(mul24(A[15], B[14]), mul24(A[13], B[6])), mul24(B[2], A[12])), mul24(A[14], B[10]));
    r[15] = (float)add24(add24(add24(mul24(A[14], B[11]), mul24(B[3], A[12])), mul24(A[15], B[15])), mul24(A[13], B[7]));
    r[8] = (float)add24(add24(add24(mul24(A[9], B[4]), mul24(A[10], B[8])), mul24(B[0], A[8])), mul24(A[11], B[12]));
    r[9] = (float)add24(add24(add24(mul24(A[11], B[13]), mul24(A[10], B[9])), mul24(A[9], B[5])), mul24(A[8], B[1]));
    r[10] = (float)add24(add24(add24(mul24(A[9], B[6]), mul24(B[2], A[8])), mul24(A[11], B[14])), mul24(A[10], B[10]));
    r[11] = (float)add24(add24(add24(mul24(A[11], B[15]), mul24(A[10], B[11])), mul24(B[3], A[8])), mul24(A[9], B[7]));
    r[4] = (float)add24(add24(add24(mul24(A[5], B[4]), mul24(A[6], B[8])), mul24(B[0], A[4])), mul24(A[7], B[12]));
    r[5] = (float)add24(add24(add24(mul24(A[7], B[13]), mul24(A[6], B[9])), mul24(A[5], B[5])), mul24(A[4], B[1]));
    r[6] = (float)add24(add24(add24(mul24(A[5], B[6]), mul24(B[2], A[4])), mul24(A[7], B[14])), mul24(A[6], B[10]));
    r[7] = (float)add24(add24(add24(mul24(A[7], B[15]), mul24(A[6], B[11])), mul24(B[3], A[4])), mul24(A[5], B[7]));
    r[0] = (float)add24(add24(add24(mul24(A[1], B[4]), mul24(B[0], A[0])), mul24(A[2], B[8])), mul24(A[3], B[12]));
    r[1] = (float)add24(add24(add24(mul24(A[3], B[13]), mul24(A[2], B[9])), mul24(A[1], B[5])), mul24(A[0], B[1]));
    r[2] = (float)add24(add24(add24(mul24(A[1], B[6]), mul24(A[3], B[14])), mul24(A[2], B[10])), mul24(B[2], A[0]));
    r[3] = (float)add24(add24(add24(mul24(B[3], A[0]), mul24(A[3], B[15])), mul24(A[2], B[11])), mul24(A[1], B[7]));
    std::memcpy(out, r, sizeof r);
}

// 0x100103d0
void untransform(const float* m, const float* p, float* out) {
    const float x = (float)sub24(p[0], m[12]);
    const float y = (float)sub24(p[1], m[13]);
    const float z = (float)sub24(p[2], m[14]);
    out[3] = 1.0f;
    // the sums stay in the register until the fstps at 0x1001046c
    out[0] = (float)add24(add24(mul24(z, m[2]), mul24(y, m[1])), mul24(x, m[0]));
    out[1] = (float)add24(add24(mul24(z, m[6]), mul24(y, m[5])), mul24(x, m[4]));
    out[2] = (float)add24(add24(mul24(z, m[10]), mul24(y, m[9])), mul24(x, m[8]));
}

// 0x10004ee0
void transform(const float* m, const float* p, float* out) {
    // two sums stay in the register, the third goes through a float at 0x10004f30
    float a = (float)add24(add24(add24(mul24(m[8], p[2]), mul24(m[4], p[1])), mul24(p[0], m[0])), m[12]);
    float b = (float)add24(add24(add24(mul24(m[9], p[2]), mul24(m[5], p[1])), mul24(m[1], p[0])), m[13]);
    const float zs = (float)add24(add24(mul24(m[10], p[2]), mul24(m[6], p[1])), mul24(m[2], p[0]));
    float c = zs + m[14];
    out[0] = a;
    out[1] = b;
    out[2] = c;
    out[3] = m[15];
}

// 0x1001b4c0. T is float inside a step, where the x87 is at 24 bits, double from a script between steps
template <class T>
void quatOf(const float* m, float* q) {
    // every step is the x87's: the register's range at 24 bits inside a step, 53 bits between steps
    const bool step = sizeof(T) == sizeof(float);
    auto add = [step](double a, double b) { return step ? add24(a, b) : a + b; };
    auto sub = [step](double a, double b) { return step ? sub24(a, b) : a - b; };
    auto prod = [step](double a, double b) { return step ? mul24(a, b) : a * b; };
    auto quot = [step](double a, double b) { return step ? div24(a, b) : a / b; };
    auto root = [step](double a) { return step ? round24(std::sqrt(a)) : std::sqrt(a); };
    const double t = add(add(m[5], m[0]), m[10]);
    // test ah, 0x41 at 0x1001b4d4: unordered goes here too
    if (!(t > 0.0)) {
        static const int nextAxis[3] = {1, 2, 0};  // 0x1005d0dc
        int u = m[0] < m[5] ? 1 : 0;
        if (m[u * 5] < m[10]) u = 2;
        int a = nextAxis[u], b = nextAxis[a];
        double s = root(sub(sub(add(m[u * 5], 1.0), m[a * 5]), m[b * 5]));
        q[u] = (float)prod(s, 0.5);
        s = quot(0.5, s);
        q[3] = (float)prod(sub(m[a + b * 4], m[b + a * 4]), s);
        q[a] = (float)prod(add(m[u + a * 4], m[a + u * 4]), s);
        q[b] = (float)prod(add(m[u + b * 4], m[b + u * 4]), s);
    } else {
        double s = root(add(t, 1.0));
        q[3] = (float)prod(s, 0.5);
        s = quot(0.5, s);
        q[0] = (float)prod(sub(m[9], m[6]), s);
        q[1] = (float)prod(sub(m[2], m[8]), s);
        q[2] = (float)prod(sub(m[4], m[1]), s);
    }
    q[0] = q[0] * -1.0f;
    q[1] = q[1] * -1.0f;
    q[2] = q[2] * -1.0f;
}

// 0x1000ccc0
void matrixOf(const float* q, const float* p, float* m) {
    // w, x2, y2, xy and zw stay in the register until they are used, the others go through a float at 0x1000ccec to 0x1000cd22
    const double w3 = mul24(q[3], q[3]);
    const double w = add24(w3, w3);
    const double y1 = mul24(q[1], q[1]);
    const double y2 = add24(y1, y1);
    const double z1 = mul24(q[2], q[2]);
    const float z2 = (float)add24(z1, z1);
    const double xy1 = mul24(q[0], q[1]);
    const double xy = add24(xy1, xy1);
    const double xz1 = mul24(q[2], q[0]);
    const float xz = (float)add24(xz1, xz1);
    const double xw1 = mul24(q[0], q[3]);
    const float xw = (float)add24(xw1, xw1);
    const double yz1 = mul24(q[2], q[1]);
    const float yz = (float)add24(yz1, yz1);
    const double yw1 = mul24(q[1], q[3]);
    const float yw = (float)add24(yw1, yw1);
    const double zw1 = mul24(q[2], q[3]);
    const double zw = add24(zw1, zw1);
    const double x1 = mul24(q[0], q[0]);
    const double x2 = add24(x1, x1);
    m[0] = (float)sub24(add24(x2, w), 1.0f);
    m[1] = (float)add24(zw, xy);
    m[2] = (float)sub24(xz, yw);
    m[3] = 0;
    m[4] = (float)sub24(xy, zw);
    m[5] = (float)sub24(add24(y2, w), 1.0f);
    m[6] = (float)add24(yz, xw);
    m[7] = 0;
    m[8] = (float)add24(yw, xz);
    m[9] = (float)sub24(yz, xw);
    m[10] = (float)sub24(add24(z2, w), 1.0f);
    m[11] = 0;
    m[12] = p[0];
    m[13] = p[1];
    m[14] = p[2];
    m[15] = 1.0f;
}

// 0x100048b0, 0x10003db0. T is float inside a step, double in a script between steps. jp and test ah, 0x41: a nan
// is under neither limit and stays
template <class T>
float dampOf(float d) {
    if (d < 0.0f) d = 0.0f;
    else if (1.0f < d) d = 1.0f;
    return (float)((T)1 - ((T)d * (T)bitsf(0x3ca30553) + (T)bitsf(0x38d1b717)));
}

// 0x10023970 with the 0.9 of 0x100238e5
template <class T>
float jointStiffness(float v) {
    if (v < 0.0f) v = 0.0f;
    else if (1.0f < v) v = 1.0f;
    return (float)((T)100 - (T)v * (T)99);
}

const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

// 0x10024d30 with its fixed count of 4 vertices. returns the closest point on a face
bool closestOnFace(const float* c, const float* verts, const int* idx, float radius, float* out) {
    const int count = 4;
    const float* p0 = verts + idx[0] * 3;
    const float* p1 = verts + idx[1] * 3;
    float x0 = p0[0], y0 = p0[1], z0 = p0[2];
    float ax = p1[0], ay = p1[1], az = p1[2];
    float ex = ax - x0, ey = ay - y0, ez = az - z0;
    const float* p2 = verts + idx[2] * 3;
    float tz = p2[2];
    float fx = p2[0] - ax;
    float fy = p2[1] - ay;
    float nx = (float)cr(tz - az, ey, ez, fy);
    float ny = (float)cr(ez, fx, tz - az, ex);
    float nz = (float)cr(fy, ex, ey, fx);
    // 0x10024ee7: the fmuls read the register
    const double inv = invSqrtRegister((float)sp3(nx, nx, nz, nz, ny, ny));
    nx = (float)mul24(nx, inv);
    ny = (float)mul24(ny, inv);
    nz = (float)mul24(nz, inv);
    float cx = c[0], cy = c[1], cz = c[2];
    float dx = cx - x0, dy = cy - y0, dz = cz - z0;
    // 0x10025004 stores it and 0x10025008 compares the register
    const double dr = sp3(dx, nx, dz, nz, dy, ny);
    float d = (float)dr;
    if (dr <= 0.0 || d > radius) return false;
    float r2 = mulf(radius, radius);
    float tzd = mulf(nz, d);
    float px = (float)sub24(cx, mul24(nx, d));
    float py = (float)sub24(cy, mul24(ny, d));
    float pz = cz - tzd;
    float s0 = px - x0, s1 = py - y0, s2 = pz - z0;
    float qx = px - ax, qy = py - ay, qz = pz - az;
    float t0 = (float)sp3(s0, ex, s2, ez, s1, ey);
    // 0x1002520b compares the register, 0x100251ef stored it
    const double t1r = -sp3(qx, ex, qz, ez, qy, ey);
    float t1 = (float)t1r;
    float saveX = dx, saveY = dy, saveZ = dz;
    if (0.0f <= t0 && 0.0 <= t1r) {
        // 0x10001dd0: the normal across the first edge
        float kx = (float)cr(ny, ez, ey, nz);
        float ky = (float)cr(ex, nz, nx, ez);
        float kz = (float)cr(ey, nx, ny, ex);
        if (sp3(kx, s0, kz, s2, ky, s1) < 0.0) {
            float t = (float)div24(t0, sp3(ex, ex, ez, ez, ey, ey));
            float hx = mulf(t, ex), hy = mulf(t, ey), hz = mulf(t, ez);
            float rx = x0 + hx, ry = hy + y0, rz = hz + z0;
            float ux = cx - rx, uy = cy - ry, uz = cz - rz;
            if (sp3(ux, ux, uz, uz, uy, uy) > r2) return false;
            out[0] = rx;
            out[1] = ry;
            out[2] = rz;
            return true;
        }
    }
    // 0x100255b8's fcomp reads what is on the stack: t1's register, or the float 0x1002534f loads after the edge test
    double prev = t1r;
    if (0.0f <= t0 && 0.0 <= t1r) prev = t1;
    for (int i = 2; i <= count; i++) {
        int j = i == count ? 0 : i;
        const float* v = verts + idx[j] * 3;
        float bx = v[0], by = v[1], bz = v[2];
        float gx = bx - ax, gy = by - ay, gz = bz - az;
        // 0x100254b7 stores it, 0x100254ec compares the register
        const double ar = sp3(gx, qx, gz, qz, gy, qy);
        float a = (float)ar;
        float wx = px - bx, wy = py - by, wz = pz - bz;
        float cur = (float)-sp3(wx, gx, wz, gz, wy, gy);
        if (0.0 <= ar && 0.0f <= cur) {
            const float kx = (float)cr(gz, ny, gy, nz), kz = (float)cr(gy, nx, ny, gx), ky = (float)cr(nz, gx, gz, nx);
            if (sp3(kx, qx, kz, qz, ky, qy) < 0.0) {
                // the quotient and the first product stay in the register, 0x100256e0 to 0x10025741
                const double t = div24(a, sp3(gx, gx, gz, gz, gy, gy));
                const float ty = (float)mul24(gy, t), tz2 = (float)mul24(gz, t);
                ax = (float)add24(mul24(gx, t), ax);
                ay = ty + ay;
                az = tz2 + az;
                float ux = cx - ax, uy = cy - ay, uz = cz - az;
                if (sp3(ux, ux, uz, uz, uy, uy) > r2) return false;
                out[0] = ax;
                out[1] = ay;
                out[2] = az;
                return true;
            }
        }
        if (prev <= 0.0 && a <= 0.0f) {
            // 0x10025865: x, then z, then y
            float ux = cx - ax, uy = cy - ay, uz = cz - az;
            if (sp3(ux, ux, uz, uz, uy, uy) > r2) return false;
            out[0] = ax;
            out[1] = ay;
            out[2] = az;
            return true;
        }
        t1 = cur;
        prev = cur;
        ax = bx;
        ay = by;
        az = bz;
        qx = px - bx;
        qy = py - by;
        qz = pz - bz;
    }
    if (t1 <= 0.0f && t0 <= 0.0f) {
        if (sp3(saveX, saveX, saveZ, saveZ, saveY, saveY) > r2) return false;
        out[0] = x0;
        out[1] = y0;
        out[2] = z0;
        return true;
    }
    out[0] = px;
    out[1] = py;
    out[2] = pz;
    return true;
}

void boxBounds(const float* m, const float* h, float* mn, float* mx);

// 0x1003abd0: points closer than 0.005 become one with the normals added
int mergeContacts(int n, float* buf) {
    for (int i = 0; i < n; i++) {
        float* a = buf + i * 16;
        float sx = a[4], sy = a[5], sz = a[6], w = a[7];
        for (int j = i + 1; j < n; j++) {
            float* b = buf + j * 16;
            const float dz = a[2] - b[2], dy = a[1] - b[1], dx = a[0] - b[0];
            if ((float)sp3(dz, dz, dy, dy, dx, dx) < 0.005f) {
                sx = sx + b[4];
                n--;
                sy = sy + b[5];
                sz = sz + b[6];
                std::memcpy(b, buf + n * 16, 64);
                j--;
            }
        }
        float inv = invSqrt((float)sp3(sz, sz, sy, sy, sx, sx));
        a[4] = mulf(inv, sx);
        a[5] = mulf(sy, inv);
        a[6] = mulf(sz, inv);
        a[7] = w;
    }
    return n;
}

}

// what the dll's plumbing became here:
// 0x10005530, 0x1001ada0, 0x1001adc0, 0x1001adf0, 0x1001afb0, 0x1001b290: its ordered tree of active bodies is active_
// 0x10007710: its tree of all bodies is slots_
// 0x100068a0: a ring's next is Node::next through twin
// 0x100076b0, 0x10007cd0, 0x10007e10, 0x1001cd30, 0x1001cdb0, 0x10020e30, 0x10020e60, 0x10023f60, 0x10024260, 0x10039380, 0x100393f0:
// its pools and allocator are new and delete, the order they hand out is the free list in newBody
// 0x10009db0: shapes live in the body, no reference count to drop
// 0x1000a260: Point's member defaults
// 0x10038db0, 0x10038e00: the dead contacts are dead_
// 0x1001efb0: broadphase, 0x100058e0: doomed_ in update, 0x10001770: a matrix filled by assignment
// 0x1001b840: the plane's scale in Epa::makeFace
// 0x10005350: the deferred joints, what NewtonDestroyJoint queues during a step, from Inertia's 0x10006440 and 0x10010bf0 when a
// script deletes a body from a signal. the same joints go in destroyNow, after the step, with the body's turn in doomed_
// 0x100064e0: empty over every step of a probe, and nothing stands in for it
// 0x1001a7d0: fed only at 0x1000c6bf and 0x1000c6f0 for a shape with +0x54's bit 1, which no code sets: its loop never runs
// 0x10010480: a local box read only with a world-leave callback, which Inertia never sets
// 0x1000c910: at scene start only, under the tree's build
// the island's rows, the big buffer's arrays
struct Solver {
    struct Row {
        float J[16];    // 0x48970
        float JM[16];   // 0x148970
        float low, high;  // 0x248970
        int idx;
        float* force;
        int b0, b1;     // 0x8970
        int perm;       // 0x388970
        float soft;     // 0x298970
        float invD;     // 0x288970
        float tol;      // 0x2b8970
        float rhs;      // 0x2a8970
        float r;        // 0x2c8970
        float x;        // 0x2d8970
        float q;        // 0x2e8970
        float p;        // 0x2f8970
    };
    std::vector<Row> row;
    std::vector<Body*> bodies;
    std::vector<float> invI;  // 16 a body
    std::vector<float> acc;   // 8 a body, 0x308970
    int n = 0;
    bool trace = false;
    int solverModel = 1;    // +0x399a58, world +0xf8e4
    int frictionModel = 1;  // +0x399a5c, world +0xf8e8
    std::vector<int> scratch;

    void swap(int a, int b);
    void mulA(int m, float Row::*in, float Row::*out);
    float residual(int m);
    double removeRow(int m, float pm);
    int cg(int firstFree, int m);
    void solve();
    void solveFriction(int bilateral, int fixed, int left);
};

// the step sets MXCSR's flush to zero (0x10035540) and restores it after, without denormals are zero. only the
// sse instructions of the solver feel it, the x87 ones between them do not. done by hand on every platform
static inline float fz(float v) {
    const uint32_t i = fbits(v);
    return (i & 0x7f800000u) == 0 && (i & 0x007fffffu) != 0 ? bitsf(i & 0x80000000u) : v;
}

// 0x100330b0
void Solver::swap(int a, int b) {
    if (a != b) std::swap(row[a], row[b]);
}

// maxps and maxss: the source operand unless the destination is greater, so a nan in either gives the source
static inline float sseMax(float dst, float src) {
    return dst > src ? dst : src;
}

// the four lanes of 0x10032fe0's and 0x10033720's maxps, reduced by the movhlps, maxps, shufps and maxss after it
struct MaxLanes {
    float l[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float reduce() const { return sseMax(sseMax(l[0], l[2]), sseMax(l[1], l[3])); }
};

// 0x10032df0
void Solver::mulA(int m, float Row::*in, float Row::*out) {
    std::fill(acc.begin(), acc.end(), 0.0f);
    for (int i = 0; i < m; i++) {
        Row& w = row[i];
        float x = w.*in;
        float* a0 = &acc[(size_t)w.b0 * 8];
        for (int k = 0; k < 8; k++) a0[k] = fz(a0[k] + fz(w.J[k] * x));
        float* a1 = &acc[(size_t)w.b1 * 8];
        for (int k = 0; k < 8; k++) a1[k] = fz(a1[k] + fz(w.J[8 + k] * x));
    }
    for (int i = 0; i < m; i++) {
        Row& w = row[i];
        const float* a0 = &acc[(size_t)w.b0 * 8];
        const float* a1 = &acc[(size_t)w.b1 * 8];
        // per component (far body) + (near body), then 0 + 2, 1 + 3, as the addps and movhlps go
        float v[4];
        for (int k = 0; k < 4; k++) {
            v[k] = fz(fz(fz(w.JM[8 + k] * a1[k]) + fz(w.JM[12 + k] * a1[4 + k])) + fz(fz(w.JM[k] * a0[k]) + fz(w.JM[4 + k] * a0[4 + k])));
        }
        w.*out = fz(fz(fz(v[0] + v[2]) + fz(v[1] + v[3])) + fz((w.*in) * w.soft));
    }
}

// 0x10032fe0
float Solver::residual(int m) {
    mulA(m, &Row::x, &Row::r);
    const int batches = m >> 2;
    MaxLanes lanes;
    for (int k = 0; k < batches * 4; k += 4) {
        for (int c = 0; c < 4; c++) {
            Row& w = row[k + c];
            w.r = fz(w.rhs - w.r);
            lanes.l[c] = sseMax(lanes.l[c], std::fabs(w.r));
        }
    }
    float best = lanes.reduce();
    for (int i = batches * 4; i < m; i++) {
        Row& w = row[i];
        w.r = fz(w.rhs - w.r);
        best = sseMax(best, std::fabs(w.r));
    }
    return best;
}

// 0x100333c0
double Solver::removeRow(int m, float pm) {
    const Row& d = row[m];
    int id0 = d.b0, id1 = d.b1;
    // each product has its fstp, 0x100333e2 to 0x10033528
    const float v0x = mulf(pm, d.J[0]), v0y = mulf(pm, d.J[1]), v0z = mulf(pm, d.J[2]);
    const float w0x = mulf(pm, d.J[4]), w0y = mulf(pm, d.J[5]), w0z = mulf(pm, d.J[6]);
    const float v1x = mulf(pm, d.J[8]), v1y = mulf(pm, d.J[9]), v1z = mulf(pm, d.J[10]);
    const float w1x = mulf(pm, d.J[12]), w1y = mulf(pm, d.J[13]), w1z = mulf(pm, d.J[14]);
    // 0x100335e3 and 0x100336ca: all in the register until the fstp to q
    auto taken = [](float q, double a, double b, double c) { return (float)sub24(q, add24(add24(b, c), a)); };
    float best = 0.0f;
    if (m <= 0) return (double)1.0000000200408773e+20f;
    for (int i = 0; i < m; i++) {
        Row& w = row[i];
        if (w.b0 == id0) {
            w.q = taken(w.q, add24(add24(mul24(w.JM[2], v0z), mul24(w.JM[1], v0y)), mul24(w.JM[0], v0x)), add24(mul24(w.JM[6], w0z), mul24(w0y, w.JM[5])), mul24(w.JM[4], w0x));
        } else if (w.b1 == id0) {
            w.q = taken(w.q, add24(add24(mul24(w.JM[14], w0z), mul24(w.JM[13], w0y)), mul24(w.JM[12], w0x)), add24(mul24(w.JM[10], v0z), mul24(w.JM[9], v0y)), mul24(w.JM[8], v0x));
        }
        float a = std::fabs(w.r);
        best = a < best ? best : a;
    }
    if (best < 0.1f) return (double)1.0000000200408773e+20f;
    // fld, fmul, faddp and the fst double at 0x100336e9: the register's range, not a float's
    double sum = 0.0;
    for (int i = 0; i < m; i++) {
        Row& w = row[i];
        if (w.b1 == id1) {
            w.q = taken(w.q, add24(add24(mul24(w.JM[10], v1z), mul24(w.JM[9], v1y)), mul24(w.JM[8], v1x)), add24(mul24(w.JM[14], w1z), mul24(w1y, w.JM[13])), mul24(w.JM[12], w1x));
        } else if (w.b0 == id1) {
            w.q = taken(w.q, add24(add24(mul24(w.JM[6], w1z), mul24(w.JM[5], w1y)), mul24(w.JM[4], w1x)), add24(mul24(w.JM[2], v1z), mul24(w.JM[1], v1y)), mul24(w.JM[0], v1x));
        }
        sum = add24(mul24(w.p, w.q), sum);
    }
    // the fcomp at 0x100336f3 keeps sum on unordered
    const double floor16 = (double)1.0000000168623835e-16f;
    return floor16 > sum ? floor16 : sum;
}

// 0x10033720, what it returns (0x100340e2) is the rows left in the set
int Solver::cg(int firstFree, int m) {
    // the fst double at 0x1003379d: rho holds 24 bits with a double's range, and so do den and rr
    double rho = 0.0;
    int batches = m >> 2;
    int done = batches * 4;
    int four = batches;
    {
        int i = 0;
        for (; four != 0; four--) {
            for (int k = 0; k < 4; k++, i++) {
                Row& w = row[i];
                float a = fz(w.r * w.invD);
                w.p = a;
                rho = add24(rho, fz(w.r * a));
            }
        }
        for (i = done; i < m; i++) {
            Row& w = row[i];
            float a = fz(w.invD * w.r);
            w.p = a;
            rho = add24(rho, fz(w.r * a));
        }
    }
    // 0x100337f9, NewtonSetSolverModel: 0 all the rows, 1 at most 16 + the root of the rows - 16, else at most that many
    int limit = m;
    if (solverModel == 1) {
        int t = m - 16;
        if (t < 0) t = 0;
        int l = (int)std::sqrt((float)t) + 16;
        limit = l < m ? l : m;
    } else if (solverModel != 0) {
        limit = solverModel < m ? solverModel : m;
    }
    float maxR = 0.2f;
    int iter = 0;
    int local = done;
    float pinned = 0.0f;
    if (limit > 0) {
        do {
            // test ah, 0x41 at 0x1003387c: nan leaves too
            if (!(0.1f < maxR)) break;
            if (trace) {
                std::fprintf(stderr, "cgi %08x %08x", (uint32_t)m, fbits((float)rho));
                for (auto get : {&Row::r, &Row::x, &Row::p})
                    for (int i = 0; i < 6; i++) std::fprintf(stderr, " %08x", i < m ? fbits(row[(size_t)i].*get) : 0u);
                std::fprintf(stderr, "\n");
            }
            mulA(m, &Row::p, &Row::q);
            double den = 0.0;
            int i = 0;
            for (; i + 4 <= batches * 4; i += 4) {
                // the mulps flushes, the fadds do not
                den = add24(den, fz(row[i].q * row[i].p));
                den = add24(den, fz(row[i + 1].q * row[i + 1].p));
                den = add24(den, fz(row[i + 2].q * row[i + 2].p));
                den = add24(den, fz(row[i + 3].q * row[i + 3].p));
            }
            batches = 0;
            if (3 < m - local) {
                int cnt = ((m - local) - 4) / 4 + 1;
                int j = local;
                local = local + cnt * 4;
                for (; cnt != 0; cnt--, j += 4) {
                    den = add24(den, mul24(row[j].p, row[j].q));
                    den = add24(den, mul24(row[j + 1].p, row[j + 1].q));
                    den = add24(den, mul24(row[j + 2].p, row[j + 2].q));
                    den = add24(den, mul24(row[j + 3].p, row[j + 3].q));
                }
            }
            for (int j = local; j < m; j++) den = add24(mul24(row[j].p, row[j].q), den);
            // the fcomp at 0x1003395e: den stays when unordered
            const double floor16 = (double)1.0000000168623835e-16f;
            double dd = floor16 > den ? floor16 : den;
            int hit = -1;
            float alpha = (float)div24(rho, dd);
            if (firstFree < m) {
                int k = firstFree;
                do {
                    Row& w = row[k];
                    // the fmul and fadd stay in the register for the two fcoms
                    double nx = add24(mul24(alpha, w.p), w.x);
                    bool clamped = false;
                    // jp at 0x100339d5 and test ah, 0x41 at 0x10033b0b: a nan is under neither limit
                    if (nx < (double)w.low) {
                        pinned = w.low;
                        clamped = true;
                    } else if ((double)w.high < nx) {
                        pinned = w.high;
                        clamped = true;
                    }
                    if (clamped) {
                        alpha = (float)div24(sub24(pinned, w.x), w.p);
                        hit = k;
                        if (iter == 0 && alpha < 1e-07f) {
                            // the row is at its limit from the start: out of the set, and start over
                            w.x = pinned;
                            int lastRow = m - 1;
                            swap(k, lastRow);
                            double rr = sub24(rho, mul24(row[lastRow].r, row[lastRow].p));
                            if (rr < 1.0) {
                                k = 0;
                                rr = 0.0;
                                if (3 < lastRow) {
                                    int cnt = (m - 5) / 4 + 1;
                                    k = cnt * 4;
                                    for (int j = 0; cnt != 0; cnt--, j += 4) {
                                        rr = add24(rr, mul24(row[j].p, row[j].r));
                                        rr = add24(rr, mul24(row[j + 1].p, row[j + 1].r));
                                        rr = add24(rr, mul24(row[j + 2].p, row[j + 2].r));
                                        rr = add24(rr, mul24(row[j + 3].p, row[j + 3].r));
                                    }
                                }
                                for (int j = k; j < lastRow; j++) rr = add24(mul24(row[j].p, row[j].r), rr);
                            }
                            m = m - 1;
                            if (rr < 0.0) rr = 0.0;
                            rho = rr;
                            float pm = row[m].p;
                            double den2 = removeRow(m, pm);
                            alpha = (float)div24(rr, den2);
                            hit = -1;
                            k = firstFree - 1;
                        }
                    }
                    k++;
                } while (k < m);
            }
            if (hit != -1) {
                m = m - 1;
                row[hit].x = pinned;
                batches = m >> 2;
                swap(hit, m);
                double r2 = 0.0;
                MaxLanes lanes;
                for (int k = 0; k < batches * 4; k += 4) {
                    float g[4];
                    for (int c = 0; c < 4; c++) {
                        Row& w = row[k + c];
                        w.x = fz(w.x + fz(w.p * alpha));
                        w.r = fz(w.r - fz(w.q * alpha));
                        lanes.l[c] = sseMax(lanes.l[c], std::fabs(w.r));
                        w.p = fz(w.r * w.invD);
                        g[c] = fz(w.r * w.p);
                    }
                    r2 = add24(add24(add24(add24(r2, g[0]), g[1]), g[2]), g[3]);
                }
                float mx = lanes.reduce();
                local = batches * 4;
                for (int k = local; k < m; k++) {
                    Row& w = row[k];
                    float a = fz(w.r - fz(w.q * alpha));
                    w.x = fz(w.x + fz(w.p * alpha));
                    w.r = a;
                    mx = sseMax(mx, std::fabs(a));
                    w.p = fz(a * w.invD);
                    r2 = add24(r2, fz(a * w.p));
                }
                rho = r2;
                maxR = mx;
                iter = -1;
            } else {
                double old = rho;
                batches = m >> 2;
                MaxLanes lanes;
                for (int k = 0; k < batches * 4; k++) {
                    Row& w = row[k];
                    w.x = fz(w.x + fz(w.p * alpha));
                    w.r = fz(w.r - fz(w.q * alpha));
                    lanes.l[k & 3] = sseMax(lanes.l[k & 3], std::fabs(w.r));
                }
                float mx = lanes.reduce();
                local = batches * 4;
                for (int k = local; k < m; k++) {
                    Row& w = row[k];
                    float a = fz(w.r - fz(w.q * alpha));
                    w.x = fz(w.x + fz(w.p * alpha));
                    w.r = a;
                    mx = sseMax(mx, std::fabs(a));
                }
                maxR = mx;
                if (0.1f < maxR) {
                    double nr = 0.0;
                    for (int k = 0; k < batches * 4; k += 4) {
                        float g[4];
                        for (int c = 0; c < 4; c++) {
                            Row& w = row[k + c];
                            float a = fz(w.r * w.invD);
                            w.q = a;
                            g[c] = fz(w.r * a);
                        }
                        nr = add24(add24(add24(add24(nr, g[0]), g[1]), g[2]), g[3]);
                    }
                    for (int k = local; k < m; k++) {
                        Row& w = row[k];
                        float a = fz(w.invD * w.r);
                        w.q = a;
                        nr = add24(nr, fz(w.r * a));
                    }
                    rho = nr;
                    // the fcomp at 0x1003403f keeps old when unordered
                    const double floor17 = (double)9.99999983775159e-18f;
                    double dd2 = floor17 > old ? floor17 : old;
                    float beta = (float)div24(nr, dd2);
                    for (int k = 0; k < m; k++) row[k].p = fz(row[k].q + fz(row[k].p * beta));
                }
            }
            iter = iter + 1;
        } while (iter < limit);
    }
    return m;
}

// 0x100340f0
void Solver::solve() {
    if (trace) {
        std::fprintf(stderr, "slvi %08x", (uint32_t)n);
        for (auto get : {&Row::rhs, &Row::soft, &Row::invD, &Row::tol})
            for (int i = 0; i < 6; i++) std::fprintf(stderr, " %08x", i < n ? fbits(row[(size_t)i].*get) : 0u);
        std::fprintf(stderr, "\n");
        if (n > 4) {
            std::fprintf(stderr, "slvj");
            for (int r = 3; r < 5; r++) {
                for (int i = 0; i < 16; i++) std::fprintf(stderr, " %08x", fbits(row[(size_t)r].J[i]));
                for (int i = 0; i < 16; i++) std::fprintf(stderr, " %08x", fbits(row[(size_t)r].JM[i]));
            }
            std::fprintf(stderr, "\n");
        }
    }
    int bilateral = 0;
    for (int i = 0; i < n; i++) {
        Row& w = row[i];
        w.x = *w.force;
        w.perm = i;
        if (w.idx == -1) {
            swap(bilateral, i);
            bilateral++;
        }
    }
    int fixed = bilateral;
    for (int i = bilateral; i < n; i++) {
        Row& w = row[i];
        float v;
        if (w.idx == -3) {
            // jnp at 0x100341b0 and test ah, 0x41 at 0x100341be: a nan x stays
            v = w.x;
            if (w.x < w.low) v = w.low;
            else if (w.high < w.x) v = w.high;
        } else if (w.idx == -2) {
            v = w.x;
            if (0.0f > v) v = 0.0f;
        } else {
            continue;
        }
        w.x = v;
        swap(fixed, i);
        fixed++;
    }
    // 0x100341f2: friction model 0 solves the rows without friction first and keeps what the solve left in the set
    int left = fixed;
    if (frictionModel == 0) {
        if (bitsf(0x38d1b718) < residual(fixed)) left = cg(bilateral, fixed);
        for (int i = 0; i < fixed; i++) *row[i].force = row[i].x;
    }
    const bool finished = frictionModel == 0 && n <= fixed;
    if (!finished) solveFriction(bilateral, fixed, left);
    if (trace) {
        std::fprintf(stderr, "slvo %08x", (uint32_t)n);
        for (int i = 0; i < 6; i++) std::fprintf(stderr, " %08x", i < n ? fbits(row[(size_t)i].x) : 0u);
        std::fprintf(stderr, "\n");
    }
    for (int i = 0; i < n; i++) {
        Row& w = row[i];
        Body* a = bodies[(size_t)w.b0];
        float x = w.x;
        for (int k = 0; k < 4; k++) a->f[k] = fz(a->f[k] + fz(w.J[k] * x));
        for (int k = 0; k < 4; k++) a->t[k] = fz(a->t[k] + fz(w.J[4 + k] * x));
        Body* b = bodies[(size_t)w.b1];
        for (int k = 0; k < 4; k++) b->f[k] = fz(b->f[k] + fz(w.J[8 + k] * x));
        for (int k = 0; k < 4; k++) b->t[k] = fz(b->t[k] + fz(w.J[12 + k] * x));
    }
}

// 0x100342bb to 0x10034507
void Solver::solveFriction(int bilateral, int fixed, int left) {
    scratch.resize((size_t)n + 1);
    for (int i = 0; i < n; i++) scratch[(size_t)row[i].perm] = i;
    for (int i = fixed; i < n; i++) row[i].idx = scratch[(size_t)row[i].idx];
    for (int i = fixed; i < n; i++) {
        Row& w = row[i];
        float nf = row[(size_t)w.idx].x;
        if (nf < 0.0f) nf = 0.0f;
        // 0x10034396 and 0x1003439c: rounded in the register and again by the fstp
        float lo = mulf(nf, w.low);
        float hi = mulf(nf, w.high);
        float m = -lo;
        if (hi < -lo) m = hi;
        // test ah, 0x41 at 0x100343c3: a nan m goes as well
        if (!(m > w.tol)) {
            n = n - 1;
            swap(i, n);
            i--;
        } else {
            w.low = lo;
            w.high = hi;
            // jp at 0x100343df and test ah, 0x41 at 0x100343f1: a nan x stays
            if (w.x < lo) w.x = lo;
            else if (hi < w.x) w.x = hi;
        }
    }
    // what the first solve took out of the set goes behind the rows solved now
    int count = n;
    for (; left < fixed; left++) {
        count--;
        swap(left, count);
    }
    float res = residual(count);
    if (bitsf(0x38d1b718) < res) cg(bilateral, count);
    // 0x100344cf: model 0 wrote the first rows already
    for (int i = frictionModel != 0 ? 0 : fixed; i < n; i++) *row[i].force = row[i].x;
}

namespace {
Solver solver;
}

namespace {

// 0x1005d0e8
const uint32_t kLicenceTable[256] = {
    0x00000001, 0x2c11f801, 0xdfd8f60e, 0x6c8fa2b7, 0xb573754c, 0x1522dcdd,
    0x21615d3a, 0xe1b307f3, 0x12afa158, 0x53d18179, 0x70950126, 0x941702ef,
    0x756fe824, 0x694801d5, 0x36df4dd2, 0x63d80fab, 0xb8ae95b0, 0x902439f1,
    0x090c6f3e, 0x2b7c6a27, 0x8344b5fc, 0x67d3c5cd, 0x22f5516a, 0x2fb00e63,
    0xfc761508, 0x87b00169, 0x27eba056, 0x8cc0b85f, 0xe33d3ed4, 0x95da08c5,
    0x13e5c802, 0x9dd9e41b, 0xd4577f60, 0x3dd6b7e1, 0x096af46e, 0x1a00cd97,
    0x4b10e2ac, 0x22eaaabd, 0x683f119a, 0x62d070d3, 0xa8d034b8, 0xaa363d59,
    0x58cecb86, 0x40f589cf, 0x4f630184, 0x38918bb5, 0xb85b8e32, 0x0a6a948b,
    0x9a099510, 0x402871d1, 0x11e7859e, 0xee73cd07, 0x4142fb5c, 0x39d68bad,
    0x0fe19dca, 0xe35b2f43, 0x75590068, 0x66433549, 0x929182b6, 0x71ec773f,
    0xbbac3034, 0xf2bd8aa5, 0x5743a062, 0x5ab120fb, 0x5abfd6c0, 0xddd867c1,
    0xdc3522ce, 0xd0ec6877, 0xe106000c, 0xb7c6689d, 0xed3ff5fa, 0xc75749b3,
    0x126b7818, 0x1a75e939, 0x0546c5e6, 0x8a9c80af, 0x48a3cae4, 0x756d0595,
    0x7060fe92, 0xa594896b, 0x12354470, 0x896599b1, 0xdac6cbfe, 0xcb419fe7,
    0x9c44f0bc, 0xafa9418d, 0xb87d1a2a, 0x428bc023, 0x33229bc8, 0xc92d5929,
    0xb1c19516, 0x0fbca61f, 0xe594d194, 0x716efc85, 0x0036a8c2, 0xd7bbcddb,
    0x16e4de20, 0xd10f07a1, 0x68cf812e, 0x390a7357, 0x8baacd6c, 0x2c2e167d,
    0x3e7c0a5a, 0x167f9293, 0x3d596b78, 0x08888519, 0x9994f046, 0x0fc3e78f,
    0x008a4444, 0x87526f75, 0xb0079ef2, 0x238dee4b, 0xca09a3d0, 0x4ed3b191,
    0xfa42425e, 0x379de2c7, 0x1ea2961c, 0x1fc3e76d, 0x90dfc68a, 0x0279c103,
    0xf9aae728, 0xf2666d09, 0xef13d776, 0x92e944ff, 0x364f22f4, 0x37665e65,
    0x05d6e122, 0x7131eabb, 0x479e9580, 0x98729781, 0x4bd20f8e, 0x1612ee37,
    0xcb574acc, 0x5499b45d, 0x360b4eba, 0x33814b73, 0x43720ed8, 0x146610f9,
    0x45514aa6, 0x0b23be6f, 0x026e6da4, 0xd1b9c955, 0x94676f52, 0xce8ec32b,
    0x165eb330, 0x2f6ab971, 0x92f1e8be, 0xc54095a7, 0xbeb3eb7c, 0x5c9e7d4d,
    0x5921a2ea, 0xb45d31e3, 0xb8c9e288, 0x5fe670e9, 0xc02049d6, 0xc42a53df,
    0x6f332454, 0x661bb045, 0x2b3c4982, 0xdf4b779b, 0xd7c4fce0, 0x70fb1761,
    0xadd4cdee, 0x47bdd917, 0x8c63782c, 0x8181423d, 0xfa05c31a, 0xdd947453,
    0x6a8d6238, 0x1a068cd9, 0x4413d506, 0x5374054f, 0xc5a84704, 0xb41b1335,
    0x06986fb2, 0x4ccf080b, 0xf80c7290, 0x8622b151, 0x536dbf1e, 0x21e1b887,
    0xded0f0dc, 0xb4b1032d, 0x1d5aaf4a, 0xc56e12c3, 0x8c578de8, 0xcba564c9,
    0xa67eec36, 0x0837d2bf, 0x3d98d5b4, 0x1b06f225, 0xff7ee1e2, 0x3640747b,
    0x5e301440, 0x53a08741, 0x436fbc4e, 0xc9c333f7, 0x2727558c, 0x7f5cc01d,
    0xfc83677a, 0xaff10d33, 0x24836598, 0x3161f8b9, 0xdd748f66, 0x5b6cbc2f,
    0xad8fd064, 0x89ee4d15, 0xbbb2a012, 0xa086bceb, 0x1beae1f0, 0x69f39931,
    0x764dc57e, 0x17394b67, 0x4d51a63c, 0xf273790d, 0x35a2ebaa, 0x7ee463a3,
    0xbc2be948, 0x2b9b48a9, 0x2fc7be96, 0x5fc9c19f, 0x3ad83714, 0x6fa02405,
    0xddb6aa42, 0xe648e15b, 0x1db7dba0, 0xf55ae721, 0x4d3adaae, 0xb3dafed7,
    0x5ffae2ec, 0x96a42dfd, 0xfb9c3bda, 0x21cf1613, 0x0f2c18f8, 0xae705499,
    0x650b79c6, 0x31c5e30f, 0x097d09c4, 0xaaab76f5, 0x34ce0072, 0x27ede1cb,
    0xdad20150, 0xadd57111, 0xc229fbde, 0x8aff4e47, 0x448e0b9c, 0x5c5ddeed,
    0x4612580a, 0x05f82483, 0xbc1ef4a8, 0xb1c01c89, 0xf592c0f6, 0x6798207f,
    0xec494874, 0x795f45e5, 0xecfba2a2, 0xbb9cbe3b};

// 0x100530f0
const char kLicence[] =
    "Newton Game Dynamics is the property of Julio Jerez. You need explicit permission from Julio Jerez for "
    "distribution of this product";

// 0x1001d020, 0x1001cf60: every string hashed goes in a map by its hash, nothing ever reads it back
std::map<uint32_t, std::string>& licenceStrings() {
    static std::map<uint32_t, std::string> m;
    return m;
}

}

// 0x1001d080 (table 0x1005d0e8, 0x1001cf60 and 0x1001d020 the map, 0x1001cd30 its pool)
uint32_t licenceHash(const char* s) {
    uint32_t h = 0;
    if (s) {
        for (const unsigned char* p = (const unsigned char*)s; *p; p++) h = h << 8 ^ kLicenceTable[h >> 24 ^ *p];
        licenceStrings().emplace(h, s);
    }
    return h;
}

uint32_t licenceHashOfText() { return licenceHash(kLicence); }

namespace {
void rec(World& w, bool stepping, const char* op, int id, std::initializer_list<float> v) {
    if (!w.record) return;
    std::fprintf(w.record, "%s %d %d", op, stepping ? w.callbacks : -1, id);
    for (float f : v) std::fprintf(w.record, " %08x", fbits(f));
    std::fprintf(w.record, "\n");
}
}

void World::addForce(Body* b, float x, float y) {
    rec(*this, stepping_, "F", b->rid, {x, y});
    unfreeze(b);
    b->userForce[0] += x;
    b->userForce[1] += y;
}

void World::setVelocity(Body* b, float x, float y) {
    rec(*this, stepping_, "V", b->rid, {x, y});
    b->v[0] = x;
    b->v[1] = y;
    b->v[2] = 0.0f;
    b->v[3] = 1.0f;
}

void World::setGroup(Body* b, int group) {
    rec(*this, stepping_, "G", b->rid, {(float)group});
    b->group = group;
}

void World::forget(Body* b) {
    rec(*this, stepping_, "N", b->rid, {});
    b->user = nullptr;
}

void World::setGravity(float x, float y) {
    rec(*this, stepping_, "E", -1, {x, y});
    gravity_[0] = x;
    gravity_[1] = y;
}

void World::setClearForces(bool on) {
    if (on != clearForces_) rec(*this, stepping_, "C", -1, {on ? 1.0f : 0.0f});
    clearForces_ = on;
}

// 0x10001fe0. fabs of both, and 0x10009d60 finding nothing returns. test ah, 1 at 0x1000201d: static friction under
// 0.01 or nan clears the two friction rows and stores nothing. test ah, 0x41 and 5: a nan kinetic stays, and is not
// above the static at 0x10002087, so the static friction stays too
void materialSetDefaultFriction(Material* m, float staticFriction, float kineticFriction) {
    float st = std::fabs(staticFriction);
    float kin = std::fabs(kineticFriction);
    if (!m) return;
    if (st < bitsf(0x3c23d70a) || st != st) {
        m->flags &= 0xfffffff9u;
        return;
    }
    if (2.0f < st) st = 2.0f;
    if (kin < bitsf(0x3c23d70a)) kin = bitsf(0x3c23d70a);
    else if (2.0f < kin) kin = 2.0f;
    if (st < kin) st = kin;
    m->staticFriction = st;
    m->kineticFriction = kin;
}

// 0x100020b0, test ah, 5 and 0x41: a nan is under neither limit and stays
void materialSetDefaultElasticity(Material* m, float v) {
    m->elasticity = v < bitsf(0x3c23d70a) ? bitsf(0x3c23d70a) : 2.0f < v ? 2.0f : v;
}

// 0x10002100, the same with 1 on top
void materialSetDefaultSoftness(Material* m, float v) {
    m->softness = v < bitsf(0x3c23d70a) ? bitsf(0x3c23d70a) : 1.0f < v ? 1.0f : v;
}

World::World() {
    // 0x1001f2a0 for the cells
    const size_t cellsOf[4] = {1, 8, 64, 512};
    for (int level = 0; level < 4; level++) {
        cells_[level].resize(cellsOf[level]);
        for (GridCell& c : cells_[level])
            for (int i = 0; i < 3; i++) c.lists[i].axis = i;
    }
    // 0x10020530's box through 0x10020920, then FUN_10012040 of Inertia.dll with the same
    const float worldMin[3] = {bitsf(0xc47a0000), bitsf(0xc47a0000), bitsf(0xc47a0000)};
    const float worldMax[3] = {bitsf(0x447a0000), bitsf(0x447a0000), bitsf(0x447a0000)};
    setWorldSize(worldMin, worldMax);
    setWorldSize(worldMin, worldMax);
    std::memset(zero_.m, 0, sizeof zero_.m);
    std::memset(zero_.f, 0, sizeof zero_.f);
    std::memset(zero_.t, 0, sizeof zero_.t);
    std::memset(zero_.v, 0, sizeof zero_.v);
    std::memset(zero_.w, 0, sizeof zero_.w);
    std::memset(zero_.inv, 0, sizeof zero_.inv);
    // FUN_10012170 of Inertia.dll, softness, elasticity, collidable and friction in that order
    enum { D = 0, B = 1, S = 2, X = 3, N = 4, T = 5 };
    auto set = [&](int a, int b, float soft, float el, bool coll, int cb) {
        Material& m = materials_[(uint32_t)(a < b ? b : a) * 0x10000u + (uint32_t)(a < b ? a : b)];
        materialSetDefaultSoftness(&m, soft);
        materialSetDefaultElasticity(&m, el);
        m.flags = 6u | (coll ? 1u : 0u);
        materialSetDefaultFriction(&m, 1.0f, 0.5f);
        m.callback = cb;
    };
    const float s05 = bitsf(0x3d4ccccd), s001 = bitsf(0x3a83126f);
    set(D, D, s05, bitsf(0x3e4ccccd), true, 1);
    set(S, S, s001, 0, true, 1);
    set(S, D, s001, 0, true, 1);
    set(B, B, s05, bitsf(0x3f4ccccd), true, 1);
    set(B, D, s05, bitsf(0x3f19999a), true, 1);
    set(B, S, s05, bitsf(0x3c23d70a), true, 1);
    set(X, X, s05, bitsf(0x3ecccccd), false, 0);
    set(X, D, s05, bitsf(0x3ecccccd), true, 1);
    set(X, S, s001, 0, true, 1);
    set(X, B, s05, bitsf(0x3f4ccccd), true, 1);
    set(N, N, s05, bitsf(0x3ecccccd), false, 0);
    set(N, D, s05, bitsf(0x3ecccccd), false, 0);
    set(N, S, s05, 0, false, 0);
    set(N, B, s05, bitsf(0x3f4ccccd), false, 0);
    set(N, X, s05, bitsf(0x3f4ccccd), false, 0);
    set(T, T, s05, 0, false, 0);
    set(T, D, s05, 0, true, 2);
    set(T, S, s05, 0, true, 2);
    set(T, B, s05, 0, true, 2);
    set(T, X, s05, 0, false, 0);
    set(T, N, s05, 0, false, 0);
    // FUN_10012040 of Inertia.dll, like the table above
    setSolverModel(1);
    setFrictionModel(1);
}

// 0x10020670. the cells' own boxes (0x1001f7b0, 0x1001f9c0, 0x1001fcb0, 0x10020070) are only read for level 0's first min,
// grid +0x30, by 0x1001f520
void World::setWorldSize(const float* mn, const float* mx) {
    const float ext[3] = {(float)x87::fsub(mx[0], mn[0]), (float)x87::fsub(mx[1], mn[1]), (float)x87::fsub(mx[2], mn[2])};
    // test ah, 0x41 at 0x10020707 and 0x10020722: only a strictly larger one replaces it, a nan never does
    float largest = ext[0];
    if (ext[1] > largest) largest = ext[1];
    if (ext[2] > largest) largest = ext[2];
    double unit = largest;
    for (int i = 0; i < 4; i++) unit = x87::fmul(unit, 0.5);
    float size = (float)unit;
    // 0x10020749: under 16 it is 16. the fcomp reads the register, and unordered keeps it
    if (16.0f > unit) size = 16.0f;
    const double whole = (double)size * 16.0;
    // 0x1002077d to 0x100207e2: z's sum goes through a float, and the half read by x's fsub stays in the register
    const float cen[3] = {(float)x87::fmul(x87::fadd(mx[0], mn[0]), 0.5), (float)x87::fmul(x87::fadd(mx[1], mn[1]), 0.5),
                          (float)x87::fmul((float)x87::fadd(mx[2], mn[2]), 0.5)};
    const double half = x87::fmul(whole, 0.5);
    const float org[3] = {(float)x87::fsub(cen[0], half), (float)x87::fsub(cen[1], (float)half), (float)x87::fsub(cen[2], (float)half)};
    // the vtables' +8: 16, 8, 4 and 2 of the size, 0x1001f7d3, 0x1001f9f2, 0x1001fccb, 0x10020080, and 1 over the register
    double width = whole;
    for (int level = 0; level < 4; level++) {
        gridScale_[level] = (float)x87::fdiv(1.0, width);
        width = width * 0.5;
    }
    // 0x1001f7e1: 0 times the width and the corner
    const double lo = x87::fmul(0.0, whole);
    for (int i = 0; i < 3; i++) gridOrigin_[i] = (float)x87::fadd(lo, org[i]);
    // 0x10020866: the bodies of the tree at world +0xf764 back to level 0's cell, each with its quaternion and bounds
    for (Body* b : slots_) {
        if (!b) continue;
        gridRemove(b);
        gridInsert(gridCell(0, 0, 0, 0), b);
        if (x87::inStep) quatOf<float>(b->m, b->q);
        else quatOf<double>(b->m, b->q);
        updateAABB(b);
    }
}

// 0x10006b00
void World::setSolverModel(int model) {
    solverModel_ = 0 < model ? model : 0;
}

// 0x100068d0
void World::setFrictionModel(int model) {
    frictionModel_ = model;
}

World::~World() {
    if (record) std::fclose(record);
    for (GridChunk* c : chunkAll_) delete c;
    for (Body* b : slots_) {
        if (!b) continue;
        while (b->ring) {
            Joint* j = b->ring->joint;
            detach(j);
            Point* p = j->head;
            while (p) {
                Point* nx = p->next;
                delete p;
                p = nx;
            }
            delete j;
        }
        delete b;
    }
}

[[noreturn]] void notPorted(const char* what) {
    std::fprintf(stderr, "newton: %s is not ported, no script of the game reaches it\n", what);
    std::abort();
}

// 0x10009d60: the larger unsigned id in the high half. no such pair returns null, which its callers then read from
Material& World::material(int a, int b) {
    const uint32_t ua = (uint32_t)a, ub = (uint32_t)b;
    auto it = materials_.find((ub < ua ? ua : ub) * 0x10000u + (ub < ua ? ub : ua));
    if (it == materials_.end()) notPorted("a material pair of a group no one created, 0x10009d60's null");
    return it->second;
}

// 0x10008040
Body* World::newBody(Shape s) {
    Body* b = new Body();
    int slot;
    // the free list hands out the oldest given back (0x10007e80, 0x10013820); fresh ones go up
    if (freeHead_ < free_.size()) slot = free_[freeHead_++];
    else {
        slot = (int)slots_.size();
        if (slot >= kBodiesPerPage) notPorted("a second page of bodies, past 256 live: its order against the first is the heap's");
        slots_.push_back(nullptr);
    }
    slots_[(size_t)slot] = b;
    b->slot = slot;
    b->addr = bodyAddress(slot);
    b->rid = nextRid_++;
    b->user = b;
    b->shape = s;
    b->flags = 1u | 2u | 8u;
    std::memcpy(b->m, kIdentity, sizeof kIdentity);
    std::memcpy(b->cm, kIdentity, sizeof kIdentity);
    // 0x1001b4c0 of the identity: 0 - 0, times -1, so -0.0
    quatOf<float>(b->m, b->q);
    b->freeze[0] = bitsf(0x3c23d70b);
    b->freeze[1] = bitsf(0x3c23d70b);
    b->freeze[2] = bitsf(0x3a83126f);
    b->freeze[3] = bitsf(0x3a83126f);
    b->linDamp = bitsf(0x3f7f7708);
    // FUN_10003db0 with 0.1
    const float d = x87::inStep ? dampOf<float>(0.1f) : dampOf<double>(0.1f);
    b->angDamp[0] = d;
    b->angDamp[1] = d;
    b->angDamp[2] = d;
    b->mass[0] = b->mass[1] = b->mass[2] = b->mass[3] = bitsf(0x58635fa9);
    b->inv[0] = b->inv[1] = b->inv[2] = b->inv[3] = 0;
    activate(b);
    // 0x1001f4b0
    gridInsert(gridCell(0, 0, 0, 0), b);
    return b;
}

Body* World::createSphere(float r) {
    rec(*this, stepping_, "S", -1, {r});
    Body* b = newBody(Shape::Sphere);
    b->size[0] = r;
    // 0x1000a690: a shape per radius, the first body's precision stays until the last body with it is gone
    SphereShape& shape = sphereShapes_[fbits(r)];
    if (shape.refs++ == 0) {
        // 0x100264a0, 0x1002a3d0: the fdiv at the x87's precision, fsin and fcos at 64 bits
        const float c = (float)std::floor((double)(r * 256.0f));
        const float k = bitsf(0x40c90fd0);
        const float div = c < 128.0f ? 128.0f : 1024.0f < c ? 1024.0f : c;
        if (x87::inStep) {
            const float st = k / div;
            shape.step = st;
            shape.inv = 1.0f / st;
            shape.cs = x87::toFloat(x87::fcos(st));
            shape.sn = x87::toFloat(x87::fsin(st));
        } else {
            const double st = (double)k / (double)div;
            shape.step = (float)st;
            shape.inv = (float)(1.0 / st);
            // 0x1002a461, 0x1002a469: fcos and fsin of the register at 53 bits, 64 bits out, an fstp to a float
            shape.cs = x87::toFloat(x87::fcos(st));
            shape.sn = x87::toFloat(x87::fsin(st));
        }
    }
    updateAABB(b);
    return b;
}

Body* World::createBox(float x, float y, float z) {
    rec(*this, stepping_, "B", -1, {x, y, z});
    Body* b = newBody(Shape::Box);
    // 0x1000a4e0 takes the absolute sizes, 0x10028520 halves them
    b->size[0] = std::fabs(x) * 0.5f;
    b->size[1] = std::fabs(y) * 0.5f;
    b->size[2] = std::fabs(z) * 0.5f;
    updateAABB(b);
    return b;
}

Body* World::createTree(const std::vector<float>& xy) {
    if (record) {
        std::fprintf(record, "T %d -1", stepping_ ? callbacks : -1);
        for (float f : xy) std::fprintf(record, " %08x", fbits(f));
        std::fprintf(record, "\n");
    }
    Body* b = newBody(Shape::Tree);
    const int n = (int)xy.size() / 2;
    // the faces below are WORLD.INE's five points: fewer would index past treeVerts_, more would be a wrong wall
    if (n != 5) notPorted("a wall of other than five points");
    // 0x10013590 makes two triangles a segment, the builder 0x10023640 one quad; the vertices go in the
    // order wine's probe shows: the first point down and up, then from the last point back, up and down
    treeVerts_.clear();
    auto push = [&](int i, float z) {
        treeVerts_.push_back(xy[(size_t)i * 2]);
        treeVerts_.push_back(xy[(size_t)i * 2 + 1]);
        treeVerts_.push_back(z);
    };
    push(0, -1.0f);
    push(0, 1.0f);
    for (int i = n - 1; i >= 1; i--) {
        push(i, 1.0f);
        push(i, -1.0f);
    }
    int count = (int)treeVerts_.size() / 3;
    // what 0x10023640 builds from them, dumped under wine at 0x10022a90: the left wall, then the bottom one
    // from the first point, the top, the right. a leaf in the node table is its place in the index list, where
    // each face comes after one word of attribute: 1 for the bottom, 6 left, 11 top, 16 right
    treeFaces_ = {2, 3, 5, 4, 0, 1, 8, 9, 4, 5, 7, 6, 6, 7, 9, 8};
    {
        auto bounds = [&](std::initializer_list<int> faces, TreeNode& n) {
            for (int k = 0; k < 3; k++) {
                n.min[k] = 1e15f;
                n.max[k] = -1e15f;
            }
            for (int f : faces)
                for (int i = 0; i < 4; i++)
                    for (int k = 0; k < 3; k++) {
                        float v = treeVerts_[(size_t)treeFaces_[(size_t)f * 4 + (size_t)i] * 3 + (size_t)k];
                        if (v < n.min[k]) n.min[k] = v;
                        if (v > n.max[k]) n.max[k] = v;
                    }
            for (int k = 0; k < 3; k++) {
                n.min[k] = n.min[k] - 0.125f;
                n.max[k] = n.max[k] + 0.125f;
            }
        };
        treeNodes_.assign(3, TreeNode{});
        bounds({0, 1, 2, 3}, treeNodes_[0]);
        bounds({1, 2, 3}, treeNodes_[1]);
        bounds({2, 3}, treeNodes_[2]);
        treeNodes_[0].leaf[0] = 0;
        treeNodes_[0].leaf[1] = -1;
        treeNodes_[0].child[0] = -1;
        treeNodes_[0].child[1] = 1;
        treeNodes_[1].leaf[0] = 1;
        treeNodes_[1].leaf[1] = -1;
        treeNodes_[1].child[0] = -1;
        treeNodes_[1].child[1] = 2;
        treeNodes_[2].leaf[0] = 2;
        treeNodes_[2].leaf[1] = 3;
        treeNodes_[2].child[0] = -1;
        treeNodes_[2].child[1] = -1;
    }
    b->group = 3;
    // 0x1001ca20: its support along the axes, a little out
    float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};  // the shape's +0x58 and +0x68
    for (int i = 0; i < count; i++) {
        for (int k = 0; k < 3; k++) {
            float v = treeVerts_[(size_t)i * 3 + (size_t)k];
            if (v < mn[k]) mn[k] = v;
            if (v > mx[k]) mx[k] = v;
        }
    }
    for (int k = 0; k < 3; k++) {
        b->size[k] = mn[k] - 0.125f;
        b->treeMax[k] = mx[k] + 0.125f;
    }
    updateAABB(b);
    return b;
}

// 0x100026d0, 0x1000ff00
void World::setMass(Body* b, float mass, float ix, float iy, float iz) {
    rec(*this, stepping_, "M", b->rid, {mass, ix, iy, iz});
    mass = std::fabs(mass);
    float a = std::fabs(ix), c = std::fabs(iy), d = std::fabs(iz);
    float hi = mass * 100.0f;
    float lo = mass * bitsf(0x3c23d70a);
    // jp and test ah, 0x41: a nan inertia is under neither limit and stays
    auto limit = [&](float v) {
        if (v < lo) return lo;
        if (hi < v) return hi;
        return v;
    };
    float e = limit(a), f = limit(c), g = limit(d);
    if (mass < bitsf(0x3c23d70a)) mass = 1.5e+15f;
    // 0x1000ff00: the mesh type, world +0xf91c, 0x1001b780 says yes for the tree and only it. test ah, 1 takes the
    // finite arm when the mass is under 1e15 or a nan
    if (b->shape != Shape::Tree && !(mass >= bitsf(0x58635fa9))) {
        b->mass[0] = e;
        b->mass[1] = f;
        b->mass[2] = g;
        b->mass[3] = mass;
        b->inv[0] = 1.0f / e;
        b->inv[1] = 1.0f / f;
        b->inv[2] = 1.0f / g;
        b->inv[3] = 1.0f / mass;
    } else {
        b->mass[0] = b->mass[1] = b->mass[2] = b->mass[3] = bitsf(0x58635fa9);
        b->inv[0] = b->inv[1] = b->inv[2] = b->inv[3] = 0;
    }
}

// 0x10007f70
void World::attach(Joint* j, Body* b0, Body* b1) {
    Node* a = new Node();
    Node* c = new Node();
    a->twin = c;
    a->next = c;
    a->prev = c;
    c->twin = a;
    c->next = a;
    c->prev = a;
    a->other = b0;
    c->other = b1;
    a->joint = j;
    c->joint = j;
    j->node = a;
    j->b0 = b0;
    j->b1 = b1;
    if (!b0->ring) b0->ring = a;
    else {
        Node* r = b0->ring;
        r->prev->next = a;
        a->prev = r->prev;
        r->prev = c;
        c->next = r;
    }
    if (b1) {
        if (!b1->ring) b1->ring = c;
        else {
            Node* r = b1->ring;
            r->prev->next = c;
            c->prev = r->prev;
            r->prev = a;
            a->next = r;
        }
    }
}

// 0x10008250's rings and 0x10007ef0
void World::detach(Joint* j) {
    Node* a = j->node;
    Node* c = a->twin;
    auto fix = [&](Body* b) {
        if (!b) return;
        if (a == b->ring) b->ring = a == c->next ? nullptr : c->next;
        else if (c == b->ring) b->ring = c == a->next ? nullptr : a->next;
    };
    fix(j->b0);
    fix(j->b1);
    a->next->prev = c->prev;
    a->prev->next = c->next;
    c->next->prev = a->prev;
    c->prev->next = a->next;
    delete a;
    delete c;
    j->node = nullptr;
}

// 0x10008250: the bodies at its ends wake
void World::removeJoint(Joint* j) {
    if (j->b0 && (j->b0->flags & 2) && !j->b0->inActive) {
        activate(j->b0);
    }
    if (j->b1 && (j->b1->flags & 2) && !j->b1->inActive) {
        activate(j->b1);
    }
    detach(j);
    Point* p = j->head;
    while (p) {
        Point* nx = p->next;
        delete p;
        p = nx;
    }
    delete j;
}

void World::activate(Body* b) {
    // 0x100083c0, 0x10008250: 0x10005530 finding the key already there leaves +0x150 at 0
    b->inActive = active_.emplace(b->addr, b).second;
    b->flags |= 1u;
}

void World::deactivate(Body* b) {
    active_.erase(b->addr);
    b->inActive = false;
}

// Inertia's 0x10011000: rows of a times columns of b. the products and sums run at the x87's precision, 53 bits from a
// script between steps and 24 inside one, each sum through a double on the stack, and each cell ends in a float
static void inertiaMul(const float* a, const float* b, float* out) {
    const bool step = x87::inStep;
    auto add = [step](double x, double y) { return step ? add24(x, y) : x + y; };
    auto prod = [step](double x, double y) { return step ? mul24(x, y) : x * y; };
    float r[16];
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < 4; k++)
            r[i * 4 + k] = (float)add(add(add(prod(a[i * 4], b[k]), prod(a[i * 4 + 1], b[4 + k])), prod(a[i * 4 + 2], b[8 + k])), prod(a[i * 4 + 3], b[12 + k]));
    std::memcpy(out, r, sizeof r);
}

// Inertia's 0x10010cf0 for 0x10009990: the pin's matrix at the body's position, in the body's frame as it is now. a
// position that is not finite makes the last row nan, and it stays nan however the body moves after. 0x10009d50 of
// (0, 0, 1) takes its fabs(z) > 0.577 arm and gives the rows below, the zeros' signs from its crosses. 0x10010f00's
// three dots at the precision of the moment, each fchs and fstp to a float. the far side's matrix over the identity
// keeps the first row (0, 0, 1) whatever the body is, which 0x10009b20's crosses take
static void pinLocal(const float* m, float* local) {
    const bool step = x87::inStep;
    auto add = [step](double x, double y) { return step ? add24(x, y) : x + y; };
    auto prod = [step](double x, double y) { return step ? mul24(x, y) : x * y; };
    auto dot = [&](const float* c) { return (float)-add(add(prod(m[12], c[0]), prod(m[13], c[1])), prod(m[14], c[2])); };
    const float p[16] = {0.0f, 0.0f, 1.0f, 0.0f, bitsf(0x80000000), 1.0f, 0.0f, 0.0f, -1.0f, bitsf(0x80000000), 0.0f, 0.0f, m[12], m[13], m[14], m[15]};
    const float inv[16] = {m[0], m[4], m[8], 0.0f, m[1], m[5], m[9], 0.0f, m[2], m[6], m[10], 0.0f, dot(m), dot(m + 4), dot(m + 8), 1.0f};
    inertiaMul(p, inv, local);
}

void World::addJoint2D(Body* b) {
    rec(*this, stepping_, "J", b->rid, {});
    // Inertia 0x10009990 over 0x10004c30, the stiffness of 0x10023880 by 0x10023970
    Joint* j = new Joint();
    pinLocal(b->m, j->local0);
    j->type = 10;
    j->rows = 3;
    // 0x10023880 calls it through the vtable's +8. the x87 is at 24 bits only when this runs inside a step
    j->stiffness = x87::inStep ? jointStiffness<float>(bitsf(0x3f666666)) : jointStiffness<double>(bitsf(0x3f666666));
    attach(j, b, nullptr);
}

void World::setPosition(Body* b, float x, float y, float z) {
    rec(*this, stepping_, "P", b->rid, {x, y, z});
    // NewtonBodySetMatrix 0x100028b0
    b->m[12] = x;
    b->m[13] = y;
    b->m[14] = z;
    if (x87::inStep) quatOf<float>(b->m, b->q);
    else quatOf<double>(b->m, b->q);
    updateAABB(b);
}

void World::setRotation(Body* b, float c, float s) {
    rec(*this, stepping_, "O", b->rid, {c, s});
    b->m[0] = c;
    b->m[1] = s;
    b->m[2] = 0.0f;
    b->m[4] = -s;
    b->m[5] = c;
    b->m[6] = 0.0f;
    b->m[8] = 0.0f;
    b->m[9] = 0.0f;
    b->m[10] = 1.0f;
    if (x87::inStep) quatOf<float>(b->m, b->q);
    else quatOf<double>(b->m, b->q);
    updateAABB(b);
}

void World::unfreeze(Body* b) {
    if (!b->inActive) activate(b);
}

void World::setLinearDamping(Body* b, float d) {
    rec(*this, stepping_, "L", b->rid, {d});
    b->linDamp = x87::inStep ? dampOf<float>(d) : dampOf<double>(d);
}

// 0x100104a0 and the shape's bounds: 0x1002a150, 0x10028170, 0x1001ca20. the shape's +0x54 bit 0 arm, an offset
// matrix, has no case: Inertia passes offset 0 to its creators, so 0x10041110 sees the identity and clears the bit
void World::updateAABB(Body* b) {
    std::memcpy(b->cm, b->m, sizeof b->m);
    const float* m = b->cm;
    if (b->shape == Shape::Sphere) {
        float r = b->size[0];
        b->min[0] = m[12] - r;
        b->max[0] = r + m[12];
        b->min[1] = m[13] - r;
        b->max[1] = m[13] + r;
        b->min[2] = m[14] - r;
        b->max[2] = m[14] + r;
        b->min[3] = b->max[3] = 1.0f;
    } else if (b->shape == Shape::Box) {
        boxBounds(m, b->size, b->min, b->max);
        b->min[3] = b->max[3] = 1.0f;
    } else {
        // 0x1001ca20 over the mesh's support 0x1001b7d0: the box's corner by each sign, !(d < 0) takes the max
        auto support = [&](float dx, float dy, float dz, float* o) {
            o[0] = dx < 0.0f ? b->size[0] : b->treeMax[0];
            o[1] = dy < 0.0f ? b->size[1] : b->treeMax[1];
            o[2] = dz < 0.0f ? b->size[2] : b->treeMax[2];
        };
        for (int i = 0; i < 3; i++) {
            const float dx = m[i], dy = m[4 + i], dz = m[8 + i];
            float o[3];
            support(dx * -1.0f, dy * -1.0f, dz * -1.0f, o);
            // each sum stays in the register until its fstp
            const float lo[3] = {(float)add24(add24(mul24(o[0], m[0]), mul24(m[8], o[2])), mul24(m[4], o[1])),
                                 (float)add24(add24(mul24(o[0], m[1]), mul24(m[9], o[2])), mul24(m[5], o[1])),
                                 (float)add24(add24(mul24(o[0], m[2]), mul24(o[1], m[6])), mul24(o[2], m[10]))};
            b->min[i] = lo[i] + m[12 + i];
            support(dx, dy, dz, o);
            const float hi[3] = {(float)add24(add24(mul24(o[1], m[4]), mul24(m[0], o[0])), mul24(o[2], m[8])),
                                 (float)add24(add24(mul24(o[2], m[9]), mul24(o[1], m[5])), mul24(o[0], m[1])),
                                 (float)add24(add24(mul24(m[2], o[0]), mul24(o[2], m[10])), mul24(o[1], m[6]))};
            b->max[i] = hi[i] + m[12 + i];
        }
        b->min[3] = b->max[3] = 1.0f;
    }
    gridMove(b);
}

void World::destroy(Body* b) {
    rec(*this, stepping_, "D", b->rid, {});
    if (stepping_) doomed_[b->addr] = b;
    else destroyNow(b);
}

// 0x10008e90
void World::destroyNow(Body* b) {
    gridRemove(b);
    while (b->ring) removeJoint(b->ring->joint);
    if (b->inActive) deactivate(b);
    // 0x10009db0: the shape leaves the cache with its last body
    if (b->shape == Shape::Sphere) {
        auto shape = sphereShapes_.find(fbits(b->size[0]));
        if (shape != sphereShapes_.end() && --shape->second.refs == 0) sphereShapes_.erase(shape);
    }
    slots_[(size_t)b->slot] = nullptr;
    free_.push_back(b->slot);
    delete b;
}

// 0x10005970
// NewtonUpdate 0x10001f10 over 0x10005970, Inertia passing 0x3c888889 and the world's least step
// (0x1005e400, set by NewtonCreate) the same: one step. a wrong licence hash does nothing at all
void World::update() {
    rec(*this, false, "U", -1, {});
    if (licenceHashOfText() != 0x39540166u) return;
    float dt = bitsf(0x3c888889);
    // 0x10001f38: test ah, 5 and jp, a nan is not under the least. 0x10001f53: test ah, 0x41, nor over the most
    if (dt < bitsf(0x3a83126f)) dt = bitsf(0x3a83126f);
    else if (bitsf(0x3c888889) < dt) dt = bitsf(0x3c888889);
    // 0x10001f60 to 0x10001f73: the 1e-6 is a float (0x100531b4), the fadd and fdivr at 53 bits, outside the step
    const int steps = (int)std::floor((double)dt / ((double)bitsf(0x3c888889) + (double)bitsf(0x358637bd))) + 1;
    // 0x10001f89 to 0x10001f90: fild, fdivr at 53 bits, fstp to a float
    const float each = (float)((double)dt / (double)steps);
    for (int i = 0; i < steps; i++) {
        callbacks = 0;
        stepping_ = true;
        // 0x10006912 and 0x10006964: the control word found on entry comes back, so a tick run from a script inside a
        // step leaves 24 bits on while +0xf998 is cleared
        const bool wasInStep = x87::inStep;
        x87::inStep = true;
        dt_ = each;
        invDt_ = 1.0f / dt_;
        broadphase();
        step();
        x87::inStep = wasInStep;
        stepping_ = false;
        std::map<uint32_t, Body*> list;
        list.swap(doomed_);
        // 0x100058e0 asks +0xf998 again for each body
        for (auto& e : list) {
            if (stepping_) doomed_[e.first] = e.second;
            else destroyNow(e.second);
        }
    }
}

namespace {

// the vtable +8 call with world +0xf8f0: the collision's IsType asked for dgCollisionNull, 0x157df5b4 by
// 0x1001cce0's crc of the name (set at 0x10052490). box 0x10028110, sphere 0x10029d60, ellipse 0x1002ae00 and
// the tree's 0x1001b780 compare it with their own crc, their bases' and dgRef's, all different from it. only
// 0x100290f0, the null shape's, says yes, and no shape here is that one
inline bool collisionIsNull(const Body*) {
    return false;
}

// 0x100459f0 keeping eax: a float's integer value, its low 32 bits. fistp gives 0x8000000000000000 out of
// range, so 0
inline int32_t ftolLow(float f) {
    if (!(f >= -0x1p63f && f < 0x1p63f)) return 0;
    return (int32_t)(uint32_t)(uint64_t)(int64_t)f;
}

// 0x10009600, the x,z,y order of it and of 0x1001e650. fcom's unordered sets c0 and c3, so a nan passes
inline bool aabbOverlap(const Body* a, const Body* b) {
    return !(a->min[0] >= b->max[0]) && !(a->max[0] <= b->min[0]) && !(a->min[2] >= b->max[2]) && !(a->max[2] <= b->min[2]) &&
           !(a->min[1] >= b->max[1]) && !(a->max[1] <= b->min[1]);
}

// 0x1001d2b0
void sortList(GridList& list) {
    const int axis = list.axis;
    auto key = [&](Body* b) { return b->min[axis]; };
    auto sortChunk = [&](GridChunk& c) {
        for (int i = 1; i < c.n; i++) {
            Body* b = c.b[i];
            float v = key(b);
            int j = i;
            while (j > 0 && v < key(c.b[j - 1])) {
                c.b[j] = c.b[j - 1];
                j--;
            }
            c.b[j] = b;
        }
    };
    if (!list.head) return;
    sortChunk(*list.head);
    for (GridChunk* cp = list.head->next; cp; cp = cp->next) {
        GridChunk& c = *cp;
        sortChunk(c);
        float v = key(c.b[0]);
        GridChunk* start = list.head;
        for (GridChunk* p = cp->prev; p; p = p->prev) {
            if (key(p->b[31]) <= v) {
                start = p->next;
                break;
            }
        }
        for (GridChunk* p = start; p != cp; p = p->next) {
            GridChunk& o = *p;
            // 0x1001d250, 0x1001d1f0
            for (int k = 0; k < 32; k++) {
                Body* e = o.b[k];
                Body* h = c.b[0];
                if (key(h) < key(e)) {
                    o.b[k] = h;
                    float ev = key(e);
                    int i = 1;
                    if (c.n >= 2) {
                        for (; i < c.n; i++) {
                            if (ev <= key(c.b[i])) break;
                            c.b[i - 1] = c.b[i];
                        }
                    }
                    c.b[i - 1] = e;
                }
            }
        }
    }
}

}

// 0x1001f860, 0x1001f790 and the same for finer levels: no clamp, x + n * (z + n * y)
GridCell& World::gridCell(int level, int x, int y, int z) {
    if (level == 0) return cells_[0][(size_t)(x + y + z)];
    const int n = 1 << level;
    return cells_[level][(size_t)(x + (z + y * n) * n)];
}

// the vtables' +0x10: 0x1001f860, 0x1001fb10, 0x1001feb0, 0x100203e0. level 0 takes 0 for anything
GridCell& World::gridCellClamped(int level, int x, int y, int z) {
    if (level == 0) return cells_[0][0];
    const int top = (1 << level) - 1;
    auto clamp = [&](int v) { return v < 0 ? 0 : (top < v ? top : v); };
    return gridCell(level, clamp(x), clamp(y), clamp(z));
}

int World::gridLevel(const Body* b) const {
    for (int level = 0; level < 4; level++) {
        const GridCell* first = cells_[level].data();
        if (b->cell >= first && b->cell < first + cells_[level].size()) return level;
    }
    return -1;
}

int World::gridIndex(const Body* b) const {
    return (int)(b->cell - cells_[gridLevel(b)].data());
}

// 0x1001f140
GridChunk* World::chunkAlloc(GridList& list) {
    GridChunk* c;
    if (chunkFree_.empty()) {
        c = new GridChunk;
        std::memset(c->b, 0, sizeof c->b);
        chunkAll_.push_back(c);
    } else {
        c = chunkFree_.back();
        chunkFree_.pop_back();
    }
    list.count++;
    c->n = 0;
    c->next = nullptr;
    c->prev = list.tail;
    if (list.tail) list.tail->next = c;
    else list.head = c;
    list.tail = c;
    return c;
}

// 0x1001f1d0: the last of the last chunk takes the hole, a chunk left with nothing goes back to the pool with
// its links cleared and its bodies still in it
void World::chunkRemove(GridList& list, Body* b) {
    for (GridChunk* c = list.head; c; c = c->next) {
        for (int i = 0; i < c->n; i++) {
            if (c->b[i] != b) continue;
            GridChunk* t = list.tail;
            t->n--;
            c->b[i] = t->b[t->n];
            if (t->n != 0) return;
            list.count--;
            if (t == list.head) list.head = t->next;
            list.tail = t->prev;
            if (t->prev) t->prev->next = t->next;
            if (t->next) t->next->prev = t->prev;
            t->prev = nullptr;
            t->next = nullptr;
            chunkFree_.push_back(t);
            return;
        }
    }
}

// 0x1001f3f0
void World::gridInsert(GridCell& cell, Body* b) {
    cell.count++;
    cell.dirty = 1;
    for (GridList& list : cell.lists) {
        if (!list.head) chunkAlloc(list);
        GridChunk* c = list.tail;
        if (c->n > 31) c = chunkAlloc(list);
        c->b[c->n] = b;
        c->n++;
    }
    b->cell = &cell;
}

// 0x1001f4d0
void World::gridRemove(Body* b) {
    GridCell& cell = *b->cell;
    cell.count--;
    cell.dirty = cell.count != 0;
    for (GridList& list : cell.lists) chunkRemove(list, b);
    b->cell = nullptr;
}

// 0x1001f520: the finest level where the aabb stays in one cell. x, then z, then y; the floors go through a
// float on the min's side only, and fucompp's unordered counts as different
void World::gridMove(Body* b) {
    const float mnx = b->min[0] - gridOrigin_[0];
    const float mny = b->min[1] - gridOrigin_[1];
    const float mnz = b->min[2] - gridOrigin_[2];
    const float mxx = b->max[0] - gridOrigin_[0];
    const float mxy = b->max[1] - gridOrigin_[1];
    const float mxz = b->max[2] - gridOrigin_[2];
    int level = 3;
    int cx = 0, cy = 0, cz = 0;
    for (; 0 < level; level--) {
        const float s = gridScale_[level];
        // the fmul before the fstp to double: 24 bits in a step, 53 outside, where two floats' product is exact
        auto scaled = [&](float v) { return x87::inStep ? (double)(v * s) : (double)v * (double)s; };
        const float fx = (float)std::floor(scaled(mnx));
        if (!((double)fx == std::floor(scaled(mxx)))) continue;
        const float fz = (float)std::floor(scaled(mnz));
        if (!((double)fz == std::floor(scaled(mxz)))) continue;
        const float fy = (float)std::floor(scaled(mny));
        if (!((double)fy == std::floor(scaled(mxy)))) continue;
        cx = ftolLow(fx);
        cy = ftolLow(fy);
        cz = ftolLow(fz);
        break;
    }
    GridCell& target = gridCellClamped(level, cx, cy, cz);
    target.dirty = 1;
    if (&target != b->cell) {
        gridRemove(b);
        gridInsert(target, b);
    }
}

// 0x1001efb0. its tail 0x1001a7d0 is left out, see the list near the top of this file
void World::broadphase() {
    for (int level = 0; level < 4; level++) {
        const int n = 1 << level;
        for (int y = 0; y < n; y++) {
            for (int z = 0; z < n; z++) {
                for (int x = 0; x < n; x++) {
                    GridCell& cell = gridCell(level, x, y, z);
                    if (cell.count != 0) sweep(cell);
                }
            }
        }
    }
    for (int level = 3; 0 < level; level--) {
        const int n = 1 << level;
        for (int y = 0; y < n; y++) {
            for (int z = 0; z < n; z++) {
                for (int x = 0; x < n; x++) {
                    GridCell& cell = gridCell(level, x, y, z);
                    if (cell.count == 0) continue;
                    int ux = x, uy = y, uz = z;
                    for (int up = level - 1; up >= 0; up--) {
                        ux >>= 1;
                        uy >>= 1;
                        uz >>= 1;
                        GridCell& coarse = gridCell(up, ux, uy, uz);
                        if (coarse.count != 0) crossLevel(cell, coarse);
                    }
                }
            }
        }
    }
}

// 0x1001e650
void World::sweep(GridCell& cell) {
    if (cell.dirty == 0) return;
    cell.dirty = 0;
    // the x sum and the x squares live on the x87 stack across the chunks, 0x1001e662 to 0x1001e9a9. every fstp is listed by
    // the store it reads back: a four bodies' pass rounds to a float at other places than the rest of a chunk does
    double sxr = 0.0, qxr = 0.0;
    float qxs = 0, sy = 0, sz = 0, qy = 0, qz = 0;
    auto centre = [](const Body* b, int k) { return mul24(add24(b->max[k], b->min[k]), 0.5f); };
    for (GridChunk* cp = cell.lists[0].head; cp; cp = cp->next) {
        GridChunk& c = *cp;
        int i = 0;
        if (c.n > 3) {
            int cnt = (c.n - 4) / 4 + 1;
            i = cnt * 4;
            for (int k = 0; k < cnt; k++) {
                float x[4], y[4], z[4];
                for (int m = 0; m < 4; m++) {
                    x[m] = (float)centre(c.b[k * 4 + m], 0);
                    y[m] = (float)centre(c.b[k * 4 + m], 1);
                    z[m] = (float)centre(c.b[k * 4 + m], 2);
                }
                // 0x1001e710 to 0x1001e724
                sxr = add24(sxr, x[0]);
                double syr = add24(sy, y[0]);
                sz = (float)add24(sz, z[0]);
                // 0x1001e79e to 0x1001e7ae
                float sxs = (float)add24(sxr, x[1]);
                syr = add24(syr, y[1]);
                double szr = add24(sz, z[1]);
                // 0x1001e82b to 0x1001e845
                sxs = (float)add24(sxs, x[2]);
                sy = (float)add24(syr, y[2]);
                sz = (float)add24(szr, z[2]);
                // 0x1001e8bb to 0x1001e8d7
                sxr = add24(sxs, x[3]);
                sy = (float)add24(sy, y[3]);
                sz = (float)add24(sz, z[3]);
                for (int m = 0; m < 3; m++) {
                    qxs = (float)add24(mul24(x[m], x[m]), qxs);
                    qy = (float)add24(mul24(y[m], y[m]), qy);
                    qz = (float)add24(mul24(z[m], z[m]), qz);
                }
                // 0x1001e8e7: the fst leaves it in the register too
                qxr = add24(mul24(x[3], x[3]), qxs);
                qxs = (float)qxr;
                qy = (float)add24(mul24(y[3], y[3]), qy);
                qz = (float)add24(mul24(z[3], z[3]), qz);
            }
        }
        for (; i < c.n; i++) {
            // 0x1001e924 to 0x1001e99f: x and y stay in the register, only z goes through a float
            const Body* b = c.b[i];
            const double x = centre(b, 0), y = centre(b, 1);
            const float z = (float)centre(b, 2);
            sxr = add24(sxr, x);
            sy = (float)add24(y, sy);
            sz = (float)add24(sz, z);
            qxr = add24(qxr, mul24(x, x));
            qy = (float)add24(mul24(y, y), qy);
            qz = (float)add24(mul24(z, z), qz);
            // 0x1001e9a9's fst, what the next chunk's four read
            qxs = (float)qxr;
        }
    }
    // 0x1001e9c0: fild, and 2^32 on a negative count. the fst at 0x1001e9cd is what y and z read, x reads the register
    double countr = (double)cell.count;
    if (cell.count < 0) countr = add24(countr, 4294967296.0f);
    const float count = (float)countr;
    const float vx = (float)sub24(mul24(countr, qxr), mul24(sxr, sxr));
    const float vy = (float)sub24(mul24(count, qy), mul24(sy, sy));
    const float vz = (float)sub24(mul24(count, qz), mul24(sz, sz));
    sortList(cell.lists[0]);
    sortList(cell.lists[1]);
    sortList(cell.lists[2]);
    // 0x1001ea35, 0x1001ea44, 0x1001ea58 and 0x1001ea67: fcomp and test ah, 1, whose c0 is set under and on nan, so a nan
    // variance leaves list 0 and then list 2, and takes list 1
    auto under = [](float a, float b) { return !(a >= b); };
    cell.cur = &cell.lists[(under(vx, vy) || under(vx, vz)) ? ((under(vz, vx) || under(vz, vy)) ? 1 : 2) : 0];
    const int axis = cell.cur->axis;
    // the 1001e650 listing: a's top, flags and inverse mass read once for a, picking one of four loops; a
    // chunk's count once per chunk, the outer one at 0x1001eaa5 and the inner one at 0x1001eb35. on the stop
    // the walk goes to the list's tail as it is then and takes that one's next
    for (GridChunk* ci = cell.cur->head; ci; ci = ci->next) {
        const int n = ci->n;
        for (int i = 0; i < n; i++) {
            Body* a = ci->b[i];
            if (collisionIsNull(a)) continue;
            const float top = a->max[axis];
            const bool awake = (a->flags & 1) != 0;
            const bool noMass = !(a->inv[3] > 0.0f);
            int j = i + 1;
            for (GridChunk* cj = ci; cj; cj = cj->next) {
                const int m = cj->n;
                for (; j < m; j++) {
                    Body* b = cj->b[j];
                    if (top <= b->min[axis]) {
                        cj = cell.cur->tail;
                        break;
                    }
                    if (!awake && !(b->flags & 1)) continue;
                    if (collisionIsNull(b)) continue;
                    if (noMass && !(0.0f < b->inv[3])) continue;
                    if (aabbOverlap(a, b)) pair(a, b);
                }
                j = 0;
            }
        }
    }
}

// 0x1001e560: the fine cell's list on its last axis merged with the coarse cell's on the same axis. a chunk's
// count is read once per chunk. the fcomp at 0x1001e5dc goes the fine body's way only when strictly less
void World::crossLevel(GridCell& fine, GridCell& coarse) {
    const int axis = fine.cur->axis;
    GridChunk* cf = fine.cur->head;
    GridChunk* cc = coarse.lists[axis].head;
    int nf = cf->n;
    int nc = cc->n;
    int fi = 0, ci = 0;
    while (cc) {
        Body* af = cf->b[fi];
        Body* ac = cc->b[ci];
        if (af->min[axis] < ac->min[axis]) {
            crossBody(af, cc, ci, axis);
            fi++;
            if (nf <= fi) {
                cf = cf->next;
                if (!cf) return;
                nf = cf->n;
                fi = 0;
            }
        } else {
            crossBody(ac, cf, fi, axis);
            ci++;
            if (nc <= ci) {
                cc = cc->next;
                if (cc) {
                    nc = cc->n;
                    ci = 0;
                }
            }
        }
    }
}

// 0x1001e1d0: one body against a list from a place on. the four loops are 0x1001e233, 0x1001e2e4, 0x1001e3bf
// and 0x1001e483. unlike 0x1001e650's, the one for an awake massless body also wants the other awake
void World::crossBody(Body* a, GridChunk* chunk, int start, int axis) {
    if (collisionIsNull(a)) return;
    const float top = a->max[axis];
    const bool awake = (a->flags & 1) != 0;
    const bool noMass = !(a->inv[3] > 0.0f);
    int j = start;
    for (GridChunk* c = chunk; c; c = c->next) {
        const int m = c->n;
        for (; j < m; j++) {
            Body* b = c->b[j];
            if (top <= b->min[axis]) return;
            if ((!awake || noMass) && !(b->flags & 1)) continue;
            if (collisionIsNull(b)) continue;
            if (noMass && !(0.0f < b->inv[3])) continue;
            if (aabbOverlap(a, b)) pair(a, b);
        }
        j = 0;
    }
}

namespace {
// 0x10006be0, with a body and another: the first end on the ring whose twin belongs to the other
Node* ringFind(Body* b, Body* other) {
    // 0x10006be7: a null first body looks on the second's ring for the null one, and two nulls find nothing
    if (!b) {
        if (!other) return nullptr;
        b = other;
        other = nullptr;
    }
    Node* first = b->ring;
    if (!first) return nullptr;
    Node* n = first;
    do {
        if (n->twin->other == other) return n;
        n = n->twin->next;
    } while (n != first);
    return nullptr;
}

// 0x100068a0: goes on from a node, but compares the node's own owner, piVar1[3], not its twin's
Node* ringNext(Node* from, Body* other) {
    Node* n = from->twin->next;
    while (n != from) {
        if (n->other == other) return n;
        n = n->twin->next;
    }
    return nullptr;
}
}

// 0x1000c710
void World::pair(Body* a, Body* b) {
    if (onPair) onPair(a, b);
    if (((a->flags | b->flags) & 8) == 0) {
        // 0x100069d0's walk over the joints. 0x10008040 sets 8 on every body and Inertia imports no setter
        notPorted("bodies without flag 8, 0x100069d0");
    } else if (a->inv[3] == 0.0f) {
        for (Node* n = ringFind(b, a); n; n = ringNext(n, a))
            if (n->joint->type != 3 && !n->joint->collidable) return;
    } else {
        for (Node* n = ringFind(a, b); n; n = ringNext(n, b))
            if (n->joint->type != 3 && !n->joint->collidable) return;
    }
    Material& mat = material(a->group, b->group);
    if (!(mat.flags & 1)) return;
    mat.dt = dt_;
    if (mat.callback) maxNormalSpeed_ = 0.0f;
    // the convex one first, 0x1000c710's type checks
    Body* A = a;
    Body* B = b;
    if (a->shape == Shape::Tree) std::swap(A, B);
    // 0x1000bf80's stack, 0x2400 bytes
    float buf[16 * 144];
    int n = contacts(A, B, buf);
    // 0x10040d90, 0x10040e00 put the bodies and shapes in [10..13], which nothing reads. zero here
    for (int i = 0; i < n; i++) std::memset(buf + i * 16 + 10, 0, 16);
    if (n != 0) {
        // 0x1000bf80
        for (int i = 1; i <= n; i++) {
            float* p = buf + (i - 1) * 16;
            for (int j = i; j < n; j++) {
                float* q = buf + j * 16;
                // 0x1000c07f compares the sum in the register
                const float dz = p[2] - q[2], dy = p[1] - q[1], dx = p[0] - q[0];
                if (sp3(dz, dz, dy, dy, dx, dx) < (double)bitsf(0x3ba3d70a)) {
                    n--;
                    std::memcpy(q, buf + n * 16, 64);
                    j--;
                }
            }
        }
        if (n > 16) n = 16;
        contactJoint(A, B, mat, n, buf);
    }
    if (mat.callback == 1 && 0.20000000298023224 < (double)maxNormalSpeed_ ) {
        callbacks++;
        if (onCollision) onCollision(a, b);
    }
}

// the penetration search, 0x1003f3c0 over 0x1003dc90 and 0x1003e740, for a box and a sphere: the Minkowski
// difference grown from a tetrahedron until the nearest face is on its surface
namespace {

struct Edge {
    uint32_t flags;  // +0: 1 in use, 2 in the near heap, 4 seen, 8 taken out
    int plane;       // +4
    int vert;        // +8
    Edge* twin;      // +0xc
    Edge* next;      // +0x10
    Edge* prev;      // +0x14
};

struct EpaHeap {  // 0x10039450, 0x100394e0
    int count = 0;
    std::vector<std::pair<float, Edge*>> a;
    void push(Edge* e, float key) {
        if ((int)a.size() < count + 2) a.resize((size_t)count + 64);
        int i = ++count;
        // test ah, 0x41 at 0x10039505: only a greater parent stops it, a nan does not
        for (int up = i >> 1; up != 0 && !(a[(size_t)up - 1].first > key); up = i >> 1) {
            a[(size_t)i - 1] = a[(size_t)up - 1];
            i = up;
        }
        a[(size_t)i - 1] = {key, e};
    }
    void pop() {
        int n = --count;
        float last = a[(size_t)n].first;
        int i = 1;
        if (1 < (n & ~1)) {
            int j;
            do {
                j = i * 2;
                if (j < count && a[(size_t)j - 1].first < a[(size_t)j].first) j++;
                if (a[(size_t)j - 1].first <= last) break;
                a[(size_t)i - 1] = a[(size_t)j - 1];
                i = j;
            } while (j <= count >> 1);
        }
        a[(size_t)i - 1].first = last;
        a[(size_t)i - 1].second = a[(size_t)count].second;
    }
};

// 0x1003a630's fourteen directions: -v over its length
struct EpaDirs {
    float d[14][4];
    EpaDirs() {
        static const float v[14][3] = {{1, -1, 1}, {-1, -1, -1}, {1, -1, -1}, {-1, 1, 1}, {1, 1, -1}, {-1, 1, -1}, {-1, -1, 1},
                                       {1, 1, 1},  {0, -1, 0},   {0, 1, 0},   {1, 0, 0},  {-1, 0, 0}, {0, 0, 1},   {0, 0, -1}};
        for (int i = 0; i < 14; i++) {
            float l = v[i][2] * v[i][2] + v[i][1] * v[i][1] + v[i][0] * v[i][0];
            float k = -1.0f / (float)std::sqrt((double)l);
            d[i][0] = k * v[i][0];
            d[i][1] = v[i][1] * k;
            d[i][2] = v[i][2] * k;
            d[i][3] = 0.0f;
        }
    }
};

// the box's half edges at 0x10076988, built once by 0x10028520 from its six faces. dgPolyhedra's map holds them
// by (vertex << 32) + previous vertex, and they are numbered in that key's order
struct BoxEdge {
    int vert;   // +4
    int twin;   // +8
    int next;   // +0xc
    // +0 is a walk's stamp and +0x10 the previous edge, read only by 0x10027350 at creation and 0x10027530 (buoyancy)
};
struct BoxEdges {
    BoxEdge e[24];
    BoxEdges() {
        static const int faces[6][4] = {{0, 4, 5, 1}, {0, 1, 3, 2}, {1, 5, 7, 3}, {5, 4, 6, 7}, {4, 0, 2, 6}, {6, 2, 3, 7}};
        std::map<std::pair<int, int>, int> order;
        for (const auto& f : faces)
            for (int i = 0; i < 4; i++) order[{f[i], f[(i + 3) & 3]}] = 0;
        int n = 0;
        for (auto& o : order) o.second = n++;
        for (const auto& f : faces) {
            for (int i = 0; i < 4; i++) {
                const int cur = f[i], prev = f[(i + 3) & 3], after = f[(i + 1) & 3];
                BoxEdge& b = e[order[{cur, prev}]];
                b.vert = prev;
                b.twin = order[{prev, cur}];
                b.next = order[{after, cur}];
            }
        }
    }
};

BoxEdgeRow boxEdgeRowOf(int i) {
    static const BoxEdges edges;
    return {edges.e[i].vert, edges.e[i].twin, edges.e[i].next};
}

// 0x10028a20 over 0x10028240: the polygon the plane cuts from the box, the count, and its points, four floats
// each, in out. the crossing is searched in the first 12 half edges only, those of vertices 0 to 3. the vertices'
// w at +0x94 and on is 1 from 0x10028520 and is carried to the points
int boxSection(const float* h, const float* n, float d, float* out) {
    static const BoxEdges edges;
    float v[8][3];  // +0x88
    float side[8];
    for (int i = 0; i < 8; i++) {
        v[i][0] = (i & 1) ? -h[0] : h[0];
        v[i][1] = (i & 2) ? -h[1] : h[1];
        v[i][2] = (i & 4) ? -h[2] : h[2];
        side[i] = (float)add24(sp3(v[i][2], n[2], v[i][1], n[1], n[0], v[i][0]), d);
    }
    int start = -1;
    for (int i = 0; i < 12; i++) {
        const BoxEdge& b = edges.e[i];
        const int other = edges.e[b.twin].vert;
        // 0x1002838d: the product is in the register, two small sides do not underflow to 0
        if (mul24(side[b.vert], side[other]) < 0.0) {
            start = 0.0f < side[other] ? b.twin : i;
            break;
        }
    }
    if (start < 0) return 0;
    int count = 0;
    int cur = start;
    do {
        const BoxEdge& b = edges.e[cur];
        const float* p = v[b.vert];
        const float* q = v[edges.e[b.twin].vert];
        const float dx = q[0] - p[0], dy = q[1] - p[1], dz = q[2] - p[2];
        // the quotient and the first product stay in the register, the other two go through a float, 0x10028462 to 0x10028487
        const double t = div24(side[b.vert], sp3(dz, n[2], dy, n[1], dx, n[0]));
        out[(size_t)count * 4] = (float)sub24(p[0], mul24(dx, t));
        out[(size_t)count * 4 + 1] = p[1] - (float)mul24(dy, t);
        out[(size_t)count * 4 + 2] = p[2] - (float)mul24(dz, t);
        out[(size_t)count * 4 + 3] = 1.0f;
        count++;
        int it = b.next;
        while (it != cur && !(0.0f < side[edges.e[edges.e[it].twin].vert])) it = edges.e[it].next;
        cur = edges.e[it].twin;
    } while (cur != start);
    return count;
}

// 0x10005a80
void invertRigid(const float* t, float* out) {
    // the sums in the register at 24 bits, each stored once, so a product past a float's range still adds up
    const float x = (float)-add24(add24(mul24(t[13], t[1]), mul24(t[14], t[2])), mul24(t[12], t[0]));
    const float y = (float)-add24(add24(mul24(t[6], t[14]), mul24(t[5], t[13])), mul24(t[4], t[12]));
    const float z = (float)-add24(add24(mul24(t[10], t[14]), mul24(t[9], t[13])), mul24(t[12], t[8]));
    const float r[16] = {t[0], t[4], t[8], 0, t[1], t[5], t[9], 0, t[2], t[6], t[10], 0, x, y, z, 1.0f};
    std::memcpy(out, r, sizeof r);
}

// 0x10027260, the world's plane in the matrix's frame
void planeToLocal(const float* m, const float* p, float* out) {
    float r[4];
    r[0] = (float)sp3(m[2], p[2], m[1], p[1], p[0], m[0]);
    r[1] = (float)sp3(m[6], p[2], m[5], p[1], m[4], p[0]);
    r[2] = (float)sp3(m[10], p[2], m[9], p[1], p[0], m[8]);
    r[3] = (float)add24(sp3(m[14], p[2], m[13], p[1], m[12], p[0]), p[3]);
    std::memcpy(out, r, sizeof r);
}

// 0x10039590, the frame's plane in the world. the three row sums stay in the register for the fourth, 0x1003962c to 0x1003965a
void planeToWorld(const float* m, const float* p, float* out) {
    float r[4];
    r[0] = (float)sp3(p[0], m[0], m[4], p[1], p[2], m[8]);
    r[1] = (float)sp3(m[9], p[2], m[5], p[1], m[1], p[0]);
    r[2] = (float)sp3(m[10], p[2], m[6], p[1], p[0], m[2]);
    const double row0 = sp3(m[14], m[2], m[1], m[13], m[12], m[0]);
    const double row1 = sp3(m[6], m[14], m[5], m[13], m[12], m[4]);
    const double row2 = sp3(m[10], m[14], m[9], m[13], m[12], m[8]);
    r[3] = (float)sub24(p[3], add24(add24(mul24(row2, p[2]), mul24(row0, p[0])), mul24(row1, p[1])));
    std::memcpy(out, r, sizeof r);
}

// 0x1000c910 in place with both strides 0x10, as these callers have it. w stays
void transformPoints(const float* m, float* v, int n) {
    for (int i = 0; i < n; i++, v += 4) {
        const float x = v[0], y = v[1], z = v[2];
        v[0] = (float)add24(sp3(z, m[8], y, m[4], x, m[0]), m[12]);
        v[1] = (float)add24(sp3(x, m[1], z, m[9], y, m[5]), m[13]);
        v[2] = (float)add24(sp3(x, m[2], z, m[10], y, m[6]), m[14]);
    }
}

// 0x10028170, the box's bounds under a matrix. hx and hy stay in the register, hz goes through a float at 0x100281e6.
// it runs at the x87's 53 bits from a script between steps and at 24 inside one
void boxBounds(const float* m, const float* h, float* mn, float* mx) {
    const bool step = x87::inStep;
    auto add = [step](double a, double b) { return step ? add24(a, b) : a + b; };
    auto sub = [step](double a, double b) { return step ? sub24(a, b) : a - b; };
    auto prod = [step](double a, double b) { return step ? mul24(a, b) : a * b; };
    auto ext = [&](float a, float b, float c) { return add(add(prod(std::fabs(a), h[2]), prod(std::fabs(b), h[1])), prod(std::fabs(c), h[0])); };
    const double hx = ext(m[8], m[4], m[0]);
    const double hy = ext(m[9], m[5], m[1]);
    const float hz = (float)ext(m[10], m[6], m[2]);
    const float m12 = m[12], m13 = m[13], m14 = m[14];
    mn[0] = (float)sub(m12, hx);
    mx[0] = (float)add(hx, m12);
    mn[1] = (float)sub(m13, hy);
    mx[1] = (float)add(hy, m13);
    mn[2] = (float)sub(m14, hz);
    mx[2] = (float)add(hz, m14);
}

// 0x1001b8a0: where the plane crosses the polygon's edges. the two arms of 0x1001b98c: a previous side under 0
// wants the next at or above it, nan going under; any other previous side, nan too, wants the next at or under 0.
// the new side's fcom at 0x1001b981 reads the register, the fstp to the previous side comes at 0x1001bbfa
int polygonCut(const float* verts, const int* idx, int n, const float* pl, float* out) {
    const float* v = verts + (size_t)idx[n - 1] * 3;
    float px = v[0], py = v[1], pz = v[2];
    float pd = (float)add24(sp3(px, pl[0], pz, pl[2], py, pl[1]), pl[3]);
    int count = 0;
    for (int i = 0; i < n; i++) {
        v = verts + (size_t)idx[i] * 3;
        const float x = v[0], y = v[1], z = v[2];
        const double d = add24(sp3(x, pl[0], z, pl[2], y, pl[1]), pl[3]);
        const bool cross = pd < 0.0f ? !(d < 0.0 || d != d) : (d < 0.0 || d == 0.0);
        if (cross) {
            const float dx = x - px, dy = y - py, dz = z - pz;
            double den = sp3(dx, pl[0], dy, pl[1], dz, pl[2]);
            if (std::fabs(den) < (double)bitsf(0x322bcc77)) den = mul24(den < 0.0 ? -1.0f : 1.0f, bitsf(0x322bcc77));
            // the quotient and the first product stay in the register, the other two go through a float, 0x1001ba4f to 0x1001bab2
            const double t = div24(pd, den);
            out[0] = (float)sub24(px, mul24(dx, t));
            out[1] = py - (float)mul24(dy, t);
            out[2] = pz - (float)mul24(dz, t);
            out[3] = 1.0f;
            out += 4;
            count++;
        }
        px = x;
        py = y;
        pz = z;
        pd = (float)d;
    }
    return count;
}

// the scratch of 0x1007a264, 0x1007a260 and 0x1007a270, 4096 points each
float polyScratchA[4096 * 4], polyScratchB[4096 * 4], clipScratch[4096 * 4];

// fcomp and test ah, 1 at 0x10039827: c0 is set under 0 and on nan
inline bool under(float d) {
    return !(d >= 0.0f);
}

// 0x10039670: clips the second polygon by the first's sides around the plane's normal, or a segment against the
// polygon, then writes contacts with the plane, the attribute and the penetration, closer points than 0.002 once
int clipContacts(const float* plane, float attr, float pen, int na, const float* a, int nb, const float* b, float* out) {
    float* free = clipScratch;
    const float* poly;
    int polyCount;
    const float* seg;
    int segCount;
    if (na < 3) {
        if (nb < 3) return 0;
        poly = b;
        polyCount = nb;
        seg = a;
        segCount = na;
    } else {
        poly = a;
        polyCount = na;
        seg = b;
        segCount = nb;
    }
    const float* res;
    int count;
    if (na >= 3 && nb >= 3) {
        // 0x100396e3
        const float* cur = b;
        int curCount = nb;
        for (int e = 0; e < polyCount; e++) {
            const float* q = poly + (size_t)e * 4;
            const float* o = poly + (size_t)(e == 0 ? polyCount - 1 : e - 1) * 4;
            const float ez = q[2] - o[2], ey = q[1] - o[1], ex = q[0] - o[0];
            const float nz = (float)cr(ey, plane[0], ex, plane[1]);
            const float ny = (float)cr(ex, plane[2], ez, plane[0]);
            const float nx = (float)cr(ez, plane[1], ey, plane[2]);
            const float w = (float)-sp3(ny, o[1], nz, o[2], nx, o[0]);
            int made = 0;
            float* to = free;
            if (curCount > 0) {
                const float* prev = cur + (size_t)(curCount - 1) * 4;
                float dp = (float)add24(sp3(ny, prev[1], nz, prev[2], nx, prev[0]), w);
                for (int i = 0; i < curCount; i++) {
                    const float* v = cur + (size_t)i * 4;
                    const float dv = (float)add24(sp3(nz, v[2], ny, v[1], nx, v[0]), w);
                    const bool pu = under(dp), vu = under(dv);
                    if (!(pu && vu)) {
                        if (pu != vu) {
                            const float dz = v[2] - prev[2], dy = v[1] - prev[1], dx = v[0] - prev[0];
                            float den = (float)sp3(dx, nx, dy, ny, dz, nz);
                            if (std::fabs(den) < bitsf(0x2edbe6ff)) den = bitsf(0x2edbe6ff);
                            const float t = divf(dp, den);
                            to[0] = prev[0] - mulf(dx, t);
                            to[1] = prev[1] - mulf(dy, t);
                            to[2] = prev[2] - mulf(dz, t);
                            to[3] = prev[3];
                            to += 4;
                            made++;
                        }
                        if (!vu) {
                            std::memcpy(to, v, 16);
                            to += 4;
                            made++;
                        }
                    }
                    prev = v;
                    dp = dv;
                }
            }
            cur = free;
            curCount = made;
            free = to;
        }
        if (curCount == 0) return 0;
        res = cur;
        count = curCount;
    } else {
        if (segCount != 2) return 0;
        // 0x10039c10, the second scratch point is always first + 4
        const float* cur = seg;
        for (int e = 0; e < polyCount; e++) {
            const float* q = poly + (size_t)e * 4;
            const float* o = poly + (size_t)(e == 0 ? polyCount - 1 : e - 1) * 4;
            const float ez = q[2] - o[2], ey = q[1] - o[1], ex = q[0] - o[0];
            const float nz = (float)cr(ey, plane[0], ex, plane[1]);
            const float ny = (float)cr(ex, plane[2], ez, plane[0]);
            const float nx = (float)cr(ez, plane[1], ey, plane[2]);
            const float w = (float)-sp3(ny, o[1], nz, o[2], nx, o[0]);
            const float* p0 = cur;
            const float* p1 = cur + 4;
            const float d0 = (float)add24(sp3(ny, p0[1], nz, p0[2], nx, p0[0]), w);
            const float d1 = (float)add24(sp3(ny, p1[1], nz, p1[2], nx, p1[0]), w);
            const bool u0 = under(d0), u1 = under(d1);
            if (u0 && u1) return 0;
            float* t0 = free;
            float* t1 = free + 4;
            if (u0 == u1) {
                std::memcpy(t0, p0, 16);
                std::memcpy(t1, p1, 16);
            } else {
                const float dz = p1[2] - p0[2], dy = p1[1] - p0[1], dx = p1[0] - p0[0];
                float den = (float)sp3(dx, nx, dy, ny, dz, nz);
                if (std::fabs(den) < bitsf(0x2edbe6ff)) den = bitsf(0x2edbe6ff);
                const float t = divf(d0, den);
                const float cx = p0[0] - mulf(dx, t), cy = p0[1] - mulf(dy, t), cz = p0[2] - mulf(dz, t), cw = p0[3];
                if (u1) {
                    std::memcpy(t0, p0, 16);
                    t1[0] = cx;
                    t1[1] = cy;
                    t1[2] = cz;
                    t1[3] = cw;
                } else {
                    t0[0] = cx;
                    t0[1] = cy;
                    t0[2] = cz;
                    t0[3] = cw;
                    std::memcpy(t1, p1, 16);
                }
            }
            cur = free;
            free += 8;
        }
        res = cur;
        count = 2;
    }
    // 0x10039b34
    auto put = [&](int at, const float* p) {
        float* c = out + (size_t)at * 16;
        std::memcpy(c, p, 16);
        std::memcpy(c + 4, plane, 16);
        c[8] = pen;
        c[9] = attr;
    };
    put(0, res);
    int made = 1;
    for (int i = 1; i < count; i++) {
        const float* p = res + (size_t)i * 4;
        int j = 0;
        for (; j < made; j++) {
            const float* c = out + (size_t)j * 16;
            const float dz = p[2] - c[2], dy = p[1] - c[1], dx = p[0] - c[0];
            if (sp3(dz, dz, dy, dy, dx, dx) < bitsf(0x3b03126f)) break;
        }
        if (j == made) put(made++, p);
    }
    return made;
}

struct Epa {
    const float* m;       // +0x54, the sphere's matrix in the box's frame
    const float* h;       // the box's half sizes
    float r;
    float step, inv, cs, sn;  // the sphere's +0x80..
    std::vector<float> A, B, P;  // 0x1007a264, 0x1007a260, 0x1007a270
    std::vector<Edge> edges;     // 0x1007a138
    std::vector<Edge*> stack, list;
    int verts = 0, planes = 0, nedges = 0;
    float pen = 0;   // [5]
    Edge* face = nullptr;  // [10]
    EpaHeap near_, far_;

    // 0x1002a7f0
    void sphereSupport(const float* d, float* o) const {
        o[3] = 0.0f;
        o[1] = 0.0f;
        o[2] = 0.0f;
        if (bitsf(0x3f7ff2e5) < d[0]) {
            o[0] = r;
            return;
        }
        if (d[0] < bitsf(0xbf7ff2e5)) {
            o[0] = -r;
            return;
        }
        // fpatan, fsin and fcos keep 64 bits whatever the precision control: the fmul after them rounds
        float a = (float)std::floor((double)x87::fmul24(x87::fpatan(d[1], d[2]), inv)) * step;
        // 0x10046530, 0x1004a3a5 keep the precision control at 24 bits: 1+x, 1-x, their product and the root
        // are floats before the fpatan
        const float asinRoot = std::sqrt((1.0f + d[0]) * (1.0f - d[0]));
        float b = (float)std::floor((double)x87::fmul24(x87::fpatan(d[0], asinRoot), inv)) * step;
        const x87::DD dsa = x87::fsin(a), dca = x87::fcos(a);
        float rs = x87::fmul24(x87::fsin(b), r);
        float rc = x87::fmul24(x87::fcos(b), r);
        float v0y = x87::fmul24(dsa, rc), v0z = x87::fmul24(dca, rc);
        // 0x1002a8d9 to 0x1002aa69: products and sums in the register to the listing's fsts, and the fcomps read the register
        float r1x = (float)add24(mul24(rc, sn), mul24(rs, cs));
        float rc1 = (float)sub24(mul24(rc, cs), mul24(rs, sn));
        float v1y = x87::fmul24(dsa, rc1), v1z = x87::fmul24(dca, rc1);
        const double mix = add24(x87::fmul24(dca, sn), x87::fmul24(dsa, cs));
        float v2y = (float)mul24(mix, rc);
        float v2z = (float)sub24(mul24(x87::fmul24(dca, rc), cs), mul24(x87::fmul24(dsa, rc), sn));
        float v3y = (float)mul24(mix, rc1);
        float v3z = (float)sub24(mul24(x87::fmul24(dca, rc1), cs), mul24(x87::fmul24(dsa, rc1), sn));
        float x0 = mulf(rs, d[0]), x1 = mulf(r1x, d[0]);
        double best = add24(add24(mul24(v0z, d[2]), mul24(v0y, d[1])), x0);
        float ox = rs, oy = v0y, oz = v0z;
        double t = add24(add24(mul24(v1z, d[2]), mul24(v1y, d[1])), x1);
        if (best < t) {
            best = (float)t;
            ox = r1x;
            oy = v1y;
            oz = v1z;
        }
        t = add24(add24(mul24(v2z, d[2]), mul24(v2y, d[1])), x0);
        if (best < t) {
            best = (float)t;
            ox = rs;
            oy = v2y;
            oz = v2z;
        }
        t = add24(add24(mul24(v3z, d[2]), mul24(v3y, d[1])), x1);
        if (best < t) {
            ox = r1x;
            oy = v3y;
            oz = v3z;
        }
        o[0] = ox;
        o[1] = oy;
        o[2] = oz;
        o[3] = 1.0f;
    }

    // 0x1003a340
    void support(const float* dir) {
        // 0x100289c0
        float s0[4] = {dir[0] < 0.0f ? -h[0] : h[0], dir[1] < 0.0f ? -h[1] : h[1], dir[2] < 0.0f ? -h[2] : h[2], 0.0f};
        float x = dir[0] * -1.0f, y = dir[1] * -1.0f, z = dir[2] * -1.0f;
        float rd[3];
        rd[2] = (float)sp3(y, m[9], z, m[10], x, m[8]);
        rd[1] = (float)sp3(y, m[5], z, m[6], x, m[4]);
        rd[0] = (float)sp3(y, m[1], z, m[2], x, m[0]);
        float s1[4];
        sphereSupport(rd, s1);
        float w[4];
        transform(m, s1, w);
        float* a = &A[(size_t)verts * 4];
        a[0] = s0[0] - w[0];
        a[1] = s0[1] - w[1];
        a[2] = s0[2] - w[2];
        a[3] = s0[3];
        float* c = &B[(size_t)verts * 4];
        c[0] = w[0] + s0[0];
        c[1] = w[1] + s0[1];
        c[2] = w[2] + s0[2];
        c[3] = s0[3];
        verts++;
    }

    // 0x1003a4e0 over 0x100271a0
    bool makeFace(Edge* e) {
        const float* a = &A[(size_t)e->vert * 4];
        const float* b = &A[(size_t)e->next->vert * 4];
        const float* c = &A[(size_t)e->prev->vert * 4];
        // 0x100271c6, 0x100271d0: u0 and u1 go through a float. u2 and the three of c stay in the register for the products
        const float u0 = (float)sub24(b[0], a[0]), u1 = (float)sub24(b[1], a[1]);
        const double u2 = sub24(b[2], a[2]);
        const double v0 = sub24(c[0], a[0]), v1 = sub24(c[1], a[1]), v2 = sub24(c[2], a[2]);
        float nx = (float)sub24(mul24(u1, v2), mul24(u2, v1));
        float ny = (float)sub24(mul24(u2, v0), mul24(u0, v2));
        float nz = (float)sub24(mul24(u0, v1), mul24(u1, v0));
        float nw = (float)-add24(add24(mul24(nz, a[2]), mul24(ny, a[1])), mul24(a[0], nx));
        float l = (float)add24(add24(mul24(nz, nz), mul24(ny, ny)), mul24(nx, nx));
        float* p = &P[(size_t)planes * 4];
        bool good = 1e-14f < l;
        if (good) {
            float k = invSqrt(l);
            p[0] = (float)mul24(k, nx);
            p[1] = (float)mul24(k, ny);
            p[2] = (float)mul24(k, nz);
            p[3] = (float)mul24(k, nw);
        } else {
            p[0] = nx;
            p[1] = ny;
            p[2] = nz;
            p[3] = 0.0f;
        }
        e->plane = planes;
        e->next->plane = planes;
        e->prev->plane = planes;
        planes++;
        return good;
    }

    // 0x10039540
    void nearPush(Edge* e) {
        while (near_.count != 0 && !(near_.a[0].second->flags & 2)) near_.pop();
        float k = P[(size_t)e->plane * 4 + 3];
        e->flags |= 2;
        near_.push(e, k);
    }

    // 0x1003e169 for the far loop, 0x1003e475 for the near one, whose first two products are the other way round
    float dist(Edge* e, const float* v, bool nearLoop) const {
        const float* p = &P[(size_t)e->plane * 4];
        return (float)add24(nearLoop ? sp3(v[1], p[1], v[2], p[2], v[0], p[0]) : sp3(v[2], p[2], v[1], p[1], v[0], p[0]), p[3]);
    }

    // the two loops' common part: from the seen edge outward, returns the first new edge
    Edge* expand(Edge* seed, bool nearLoop) {
        const float* v = &A[((size_t)verts - 1) * 4];
        stack[0] = seed;
        int sp = 1, k = 0;
        Edge* border = seed;
        do {
            Edge* f = stack[(size_t)--sp];
            if (!(f->flags & 4)) {
                if (0.0f < dist(f, v, nearLoop)) {
                    Edge* it = f;
                    do {
                        Edge* t = it->twin;
                        it->flags |= 4;
                        if (!(t->flags & 4)) {
                            stack[(size_t)sp++] = t;
                            border = it;
                        } else if ((t->flags & 0xc) == 4) {
                            it->flags = 0xc;
                            t->flags = 0xc;
                            list[(size_t)k++] = it;
                        }
                        it = it->next;
                    } while (it != f);
                }
            }
        } while (sp != 0);
        for (int i = 0; i < k; i++) {
            Edge* x = list[(size_t)i];
            x->next->prev = x->twin->prev;
            x->prev->next = x->twin->next;
            x->twin->next->prev = x->prev;
            x->twin->prev->next = x->next;
        }
        Edge* q = border;
        do {
            q->flags &= 0xfffffff9u;
            q = q->next;
        } while (q != border);
        auto fresh = [&]() {
            Edge* a = &edges[(size_t)nedges];
            Edge* b = a + 1;
            a->flags = 1;
            a->twin = b;
            a->prev = b;
            b->next = a;
            b->twin = a;
            b->flags = 1;
            nedges += 2;
            return a;
        };
        Edge* cur = border;
        Edge* a = fresh();
        Edge* stop = cur->prev;
        a->vert = verts - 1;
        a->twin->vert = cur->vert;
        cur->prev->next = a->twin;
        a->twin->prev = cur->prev;
        cur->prev = a;
        a->next = cur;
        Edge* last = a;
        do {
            cur = cur->next;
            Edge* n = fresh();
            n->vert = verts - 1;
            n->twin->vert = cur->vert;
            cur->prev->next = n->twin;
            n->twin->prev = cur->prev;
            cur->prev = n;
            n->next = cur;
            n->prev = last->prev;
            last->prev->next = n;
            n->twin->next = last;
            last->prev = n->twin;
            last = n;
        } while (cur != stop);
        return last;
    }

    // 0x1003dc90
    bool run() {
        static const EpaDirs dirs;
        A.assign(4096 * 4, 0.0f);
        B.assign(4096 * 4, 0.0f);
        P.assign(4096 * 4, 0.0f);
        edges.assign(4096, Edge{});
        stack.assign(4096, nullptr);
        list.assign(4096, nullptr);
        verts = 0;
        planes = 0;
        pen = 0;
        face = nullptr;
        support(dirs.d[0]);
        int i = 1;
        float x1 = 0, y1 = 0, z1 = 0;
        for (; i < 14; i++) {
            support(dirs.d[i]);
            x1 = A[4] - A[0];
            y1 = A[5] - A[1];
            z1 = A[6] - A[2];
            if (0.0078125f < (float)sp3(x1, x1, z1, z1, y1, y1)) break;
            verts = 1;
        }
        i++;
        float nx = 0, ny = 0, nz = 0;
        for (; i < 14; i++) {
            support(dirs.d[i]);
            float x2 = A[8] - A[0], y2 = A[9] - A[1], z2 = A[10] - A[2];
            nz = (float)cr(y2, x1, y1, x2);
            ny = (float)cr(z1, x2, z2, x1);
            nx = (float)cr(z2, y1, y2, z1);
            if (0.0078125f < (float)sp3(nx, nx, nz, nz, ny, ny)) break;
            verts = 2;
        }
        i++;
        bool got = false;
        float side = 0;
        for (; i < 14; i++) {
            support(dirs.d[i]);
            float x3 = A[12] - A[0], y3 = A[13] - A[1], z3 = A[14] - A[2];
            side = (float)sp3(x3, nx, z3, nz, y3, ny);
            if (0.0078125f < std::fabs(side)) {
                got = true;
                break;
            }
            verts = 3;
        }
        if (!got) return false;
        if (0.0f < side) {
            for (int k = 0; k < 4; k++) {
                std::swap(A[(size_t)k], A[(size_t)k + 4]);
                std::swap(B[(size_t)k], B[(size_t)k + 4]);
            }
        }
        // the tetrahedron's edges, 0x1007a140
        static const int tv[12] = {0, 1, 2, 0, 2, 3, 1, 0, 3, 2, 1, 3};
        static const int tt[12] = {6, 9, 3, 2, 11, 7, 0, 5, 10, 1, 8, 4};
        static const int tn[12] = {1, 2, 0, 4, 5, 3, 7, 8, 6, 10, 11, 9};
        static const int tp[12] = {2, 0, 1, 5, 3, 4, 8, 6, 7, 11, 9, 10};
        for (int k = 0; k < 12; k++) {
            Edge& e = edges[(size_t)k];
            e.flags = 1;
            e.plane = 0;
            e.vert = tv[k];
            e.twin = &edges[(size_t)tt[k]];
            e.next = &edges[(size_t)tn[k]];
            e.prev = &edges[(size_t)tp[k]];
        }
        nedges = 12;
        auto add = [&](Edge* e) {
            if (makeFace(e)) {
                float d = P[(size_t)e->plane * 4 + 3];
                // test ah, 0x41 and jnz at 0x1003e015 and 0x1003e33b: a nan goes to the near heap
                if (!(d > 0.0f)) nearPush(e);
                else far_.push(e, -d);
            }
        };
        add(&edges[0]);
        add(&edges[3]);
        add(&edges[6]);
        add(&edges[9]);
        int budget = 0x40;
        while (far_.count != 0 && budget != 0) {
            Edge* e = far_.a[0].second;
            far_.pop();
            if (e->flags & 1) {
                budget--;
                if (budget == 0) return false;
                const float* p = &P[(size_t)e->plane * 4];
                support(p);
                const float* v = &A[((size_t)verts - 1) * 4];
                float d = (float)add24(sp3(p[2], v[2], p[1], v[1], p[0], v[0]), p[3]);
                // test ah, 5 and jp at 0x1003e0e3: a nan is not under the limit, and not above 0 at 0x1003e10d, so it goes on
                if (!(d < 0.00048828125f)) {
                    if (0.0f < d) {
                        Edge* last = expand(e, false);
                        Edge* f = last;
                        do {
                            add(f);
                            f = f->twin->next;
                        } while (f != last);
                    }
                } else if (0.0f < p[3]) {
                    return false;
                }
            }
        }
        if (near_.count == 0) return false;
        while (true) {
            Edge* e = near_.a[0].second;
            float key = near_.a[0].first;
            near_.pop();
            if (e->flags & 2) {
                budget--;
                if (budget == 0) return false;
                const float* p = &P[(size_t)e->plane * 4];
                support(p);
                const float* v = &A[((size_t)verts - 1) * 4];
                float d = (float)add24(sp3(p[1], v[1], p[2], v[2], p[0], v[0]), p[3]);
                if (d < 0.00048828125f) {
                    face = e;
                    pen = key;
                    return true;
                }
                if (0.0f < d) {
                    Edge* last = expand(e, true);
                    Edge* f = last;
                    do {
                        if (makeFace(f) && P[(size_t)f->plane * 4 + 3] <= 0.0f) nearPush(f);
                        f = f->twin->next;
                    } while (f != last);
                }
            }
            if (near_.count == 0) return false;
        }
    }
};

}

// 0x1003f3c0 with the box first
int World::boxSphereInside(Body* box, Body* sphere, float* buf) {
    Epa e;
    float inv[16];
    invertRigid(box->cm, inv);
    float rel[16];
    mul(rel, sphere->cm, inv);
    e.m = rel;
    e.h = box->size;
    e.r = sphere->size[0];
    const SphereShape& shape = sphereShapes_[fbits(e.r)];
    e.step = shape.step;
    e.inv = shape.inv;
    e.cs = shape.cs;
    e.sn = shape.sn;
    if (!e.run() || !(e.pen < bitsf(0xbb800000))) return 0;
    // 0x1003e740
    const Edge* f = e.face;
    const float* pl = &e.P[(size_t)f->plane * 4];
    float nx = pl[0] * -1.0f, ny = pl[1] * -1.0f, nz = pl[2] * -1.0f;
    auto sumv = [&](int i, int k) { return e.A[(size_t)i * 4 + (size_t)k] + e.B[(size_t)i * 4 + (size_t)k]; };
    auto difv = [&](int i, int k) { return e.B[(size_t)i * 4 + (size_t)k] - e.A[(size_t)i * 4 + (size_t)k]; };
    const int i0 = f->vert, i1 = f->next->vert, i2 = f->prev->vert;
    // 0x1003e8c5 to 0x1003e9a5: every step has its fstp, so a product is rounded to 24 bits and then again to a float
    const float s = mulf(e.pen, 0.5f);
    const float six = bitsf(0x3e2aaaab);
    float px = mulf((sumv(i1, 0) + sumv(i0, 0)) + sumv(i2, 0), six) - mulf(nx, s);
    float py = mulf((sumv(i1, 1) + sumv(i0, 1)) + sumv(i2, 1), six) - mulf(ny, s);
    float pz = mulf((sumv(i1, 2) + sumv(i0, 2)) + sumv(i2, 2), six) - mulf(nz, s);
    // 0x10028a20: the sum in the register, stored after the fchs
    const float d = (float)-add24(add24(mul24(nz, pz), mul24(ny, py)), mul24(nx, px));
    const float nv[3] = {nx, ny, nz};
    float boxPoint[4 * 64];
    const int boxCount = boxSection(box->size, nv, d, boxPoint);
    if (boxCount == 0) return 0;
    // 0x10010370
    float qx = (float)add24(add24(mul24(rel[2], nz), mul24(rel[1], ny)), mul24(nx, rel[0]));
    float qy = (float)add24(add24(mul24(rel[6], nz), mul24(rel[5], ny)), mul24(rel[4], nx));
    float qz = (float)add24(add24(mul24(rel[10], nz), mul24(rel[9], ny)), mul24(rel[8], nx));
    // 0x1003eb47 to 0x1003eb7f, 0x1003eba4 to 0x1003ebbc: each product has its fstp
    float cen[3] = {mulf((difv(i1, 0) + difv(i0, 0)) + difv(i2, 0), six), mulf((difv(i1, 1) + difv(i0, 1)) + difv(i2, 1), six),
                    mulf((difv(i1, 2) + difv(i0, 2)) + difv(i2, 2), six)};
    float back[4];
    untransform(rel, cen, back);
    float p2[3] = {mulf(qx, s) + back[0], mulf(qy, s) + back[1], mulf(qz, s) + back[2]};
    // the box's count of 1 goes first and through the box's matrix. the sphere's slot 0x10029d30 copies the point
    // and always returns 1, so the 2, 2 edge arm through 0x100248b0 and the clip through 0x10039670 are dead.
    // a plane's cut of the box has at least 3 sides, so this 1 is not met with finite numbers either
    if (boxCount == 1) transform(box->cm, boxPoint, buf);
    else transform(sphere->cm, p2, buf);
    // 0x10039590 with the box's matrix, on the plane (n, 0x1003ec80's sum in the register, stored after the fchs)
    const float wp[4] = {nx, ny, nz, (float)-add24(add24(mul24(px, nx), mul24(py, ny)), mul24(pz, nz))};
    planeToWorld(box->cm, wp, buf + 4);
    float out = -(e.pen + bitsf(0x3c000000));
    if (out < 0.0f) out = 0.0f;
    buf[8] = out;
    buf[9] = 0.0f;
    return 1;
}

// 0x10021ad0, the walk, and 0x10021660, a leaf's own box without the padding
std::vector<int> World::queryTree(const float* mn, const float* mx) const {
    std::vector<int> out;
    auto clear = [&](const float* bmin, const float* bmax) {
        for (int k = 0; k < 3; k++) {
            if (x87::signAfterSub(bmax[k], mn[k]) || x87::signAfterSub(mx[k], bmin[k])) return false;
        }
        return true;
    };
    auto leaf = [&](int f) {
        float lo[3], hi[3];
        for (int k = 0; k < 3; k++) {
            lo[k] = treeVerts_[(size_t)treeFaces_[(size_t)f * 4] * 3 + (size_t)k];
            hi[k] = lo[k];
        }
        for (int i = 1; i < 4; i++)
            for (int k = 0; k < 3; k++) {
                float v = treeVerts_[(size_t)treeFaces_[(size_t)f * 4 + (size_t)i] * 3 + (size_t)k];
                if (v < lo[k]) lo[k] = v;
                if (hi[k] < v) hi[k] = v;
            }
        if (clear(lo, hi)) out.push_back(f);
    };
    if (treeNodes_.empty()) return out;
    std::vector<int> stack{0};
    while (!stack.empty()) {
        const TreeNode& n = treeNodes_[(size_t)stack.back()];
        stack.pop_back();
        if (!clear(n.min, n.max)) continue;
        for (int side = 0; side < 2; side++) {
            if (n.leaf[side] >= 0) leaf(n.leaf[side]);
            else stack.push_back(n.child[side]);
        }
    }
    return out;
}

// 0x1003bc30, with the box. the dll's +0xe0 of each: the tree's matrix for the face's points, the box's for its cut.
// the shape's +0x7c callback hands out four indices and the attribute 1 a face (0x1003ef50's comment), with stride
// 0xc. every sum is the listing's. a vertex index of -1, from a walk where no dot beat -1e10, reads the floats next
// to the list in the dll: only a nan axis gets there with this tree's finite vertices, and nan times anything is
// the same nan, so 0 stands in for them
int World::boxTree(Body* tree, Body* box, float* buf) {
    float inv[16];
    invertRigid(tree->cm, inv);
    float rel[16];
    mul(rel, box->cm, inv);
    float qmin[3], qmax[3];
    boxBounds(rel, box->size, qmin, qmax);
    const std::vector<int> faces = queryTree(qmin, qmax);
    const float* const h = box->size;
    const float* const verts = treeVerts_.data();
    static const float none[3] = {0.0f, 0.0f, 0.0f};
    int count = 0;
    for (int f : faces) {
        const int* idx = &treeFaces_[(size_t)f * 4];
        const int n = 4;
        const float attr = bitsf(1);
        auto vert = [&](int i) { return i < 0 ? none : verts + (size_t)i * 3; };
        // 0x1003c274, 0x1003c4c3, 0x1003cc54, 0x1003ceb0: the same walk, unrolled in the dll
        int iMax, iMin;
        float dMax, dMin;
        auto walk = [&](float ax, float ay, float az) {
            iMax = -1;
            iMin = -1;
            dMax = bitsf(0xd01502f9);
            dMin = bitsf(0xd01502f9);
            for (int i = 0; i < n; i++) {
                const float* v = verts + (size_t)idx[i] * 3;
                const float d = (float)sp3(v[0], ax, az, v[2], ay, v[1]);
                if (d > dMax) {
                    iMax = idx[i];
                    dMax = d;
                }
                const float neg = -d;
                if (neg > dMin) {
                    iMin = idx[i];
                    dMin = neg;
                }
            }
        };
        const float* v0 = verts + (size_t)idx[0] * 3;
        const float* v1 = verts + (size_t)idx[1] * 3;
        const float* v2 = verts + (size_t)idx[2] * 3;
        const float e0z = v1[2] - v0[2], e0y = v1[1] - v0[1], e0x = v1[0] - v0[0];
        const float e1z = v2[2] - v1[2], e1y = v2[1] - v1[1], e1x = v2[0] - v1[0];
        float nz = (float)cr(e1y, e0x, e0y, e1x);
        float ny = (float)cr(e0z, e1x, e1z, e0x);
        float nx = (float)cr(e1z, e0y, e0z, e1y);
        const float l = (float)sp3(nx, nx, nz, nz, ny, ny);
        if (!(l > bitsf(0x358637bd))) continue;
        const float il = invSqrt(l);
        nz = mulf(nz, il);
        ny = mulf(ny, il);
        nx = mulf(il, nx);
        const float fd = (float)-sp3(nz, v0[2], ny, v0[1], nx, v0[0]);
        const float dist = (float)add24(sp3(rel[12], nx, rel[14], nz, rel[13], ny), fd);
        const float a0 = (float)sp3(rel[0], nx, rel[2], nz, rel[1], ny);
        const float a1 = std::fabs((float)sp3(rel[4], nx, rel[6], nz, rel[5], ny));
        const float a2 = std::fabs((float)sp3(rel[8], nx, rel[10], nz, rel[9], ny));
        const float rad = (float)sp3(std::fabs(a0), h[0], a2, h[2], a1, h[1]);
        const float hi = rad + dist;
        const float lo = dist - rad;
        // 0x1003c193 compares the product in the register, where two small ones do not underflow to 0
        if (mul24(lo, hi) > 0.0) continue;
        float best = lo;
        if (lo > bitsf(0xbb800000)) continue;
        float pl[4] = {nx, ny, nz, fd};
        int mode = -1;
        if (dist > 0.0f) {
            mode = 0;
            pl[3] = (float)sub24(fd, mul24(add24(lo, bitsf(0x3b800000)), 0.5f));
        }
        bool skip = false;
        for (int i = 0; i < 3 && !skip; i++) {
            float ax = rel[i * 4], ay = rel[i * 4 + 1], az = rel[i * 4 + 2];
            walk(ax, ay, az);
            const float hh = h[i];
            float tz = mulf(az, hh), ty = mulf(ay, hh), tx = mulf(ax, hh);
            const float* v = vert(iMax);
            float dz = (rel[14] - tz) - v[2], dy = (rel[13] - ty) - v[1], dx = (rel[12] - tx) - v[0];
            float s0 = (float)sp3(ay, dy, az, dz, dx, ax);
            if (s0 > bitsf(0xbb800000)) {
                skip = true;
                break;
            }
            v = vert(iMin);
            dz = v[2] - (rel[14] + tz);
            dy = v[1] - (rel[13] + ty);
            dx = v[0] - (tx + rel[12]);
            const float s1 = (float)sp3(ay, dy, az, dz, dx, ax);
            if (s1 > bitsf(0xbb800000)) {
                skip = true;
                break;
            }
            if (s1 > s0) {
                s0 = s1;
                dMax = dMin;
                az = az * -1.0f;
                ay = ay * -1.0f;
                ax = ax * -1.0f;
            }
            if (s0 > best) {
                best = s0;
                pl[0] = ax;
                pl[1] = ay;
                pl[2] = az;
                pl[3] = -dMax;
                const float dot = (float)sp3(ax, nx, az, nz, ay, ny);
                if (dot < 0.0f) {
                    pl[2] = pl[2] * -1.0f;
                    pl[1] = pl[1] * -1.0f;
                    pl[0] = pl[0] * -1.0f;
                    pl[3] = pl[3] * -1.0f;
                }
                if (std::fabs(dot) < bitsf(0x3f7eb852)) mode = 1;
                pl[3] = (float)sub24(pl[3], mul24(add24(s0, bitsf(0x3b800000)), 0.5f));
            }
        }
        if (skip) continue;
        if (best < bitsf(0x3d4ccccd)) {
            // 0x1003c9b4
            for (int i = 0; i < 3 && !skip; i++) {
                const float ax = rel[i * 4], ay = rel[i * 4 + 1], az = rel[i * 4 + 2];
                const float* last = verts + (size_t)idx[n - 1] * 3;
                float px = last[0], py = last[1], pz = last[2];
                for (int j = 0; j < n; j++) {
                    const float* c = verts + (size_t)idx[j] * 3;
                    const float ez = pz - c[2], ey = py - c[1], ex = px - c[0];
                    px = c[0];
                    py = c[1];
                    pz = c[2];
                    float cz = (float)cr(ey, ax, ex, ay);
                    float cy = (float)cr(ex, az, ez, ax);
                    float cx = (float)cr(ez, ay, ey, az);
                    const float cl = (float)sp3(cx, cx, cz, cz, cy, cy);
                    if (!(cl > bitsf(0x358637bd))) continue;
                    const float ic = invSqrt(cl);
                    cz = mulf(cz, ic);
                    cy = mulf(cy, ic);
                    cx = mulf(cx, ic);
                    if (!(std::fabs((float)sp3(cx, pl[0], cz, pl[2], cy, pl[1])) < bitsf(0x3f7fbe77))) continue;
                    walk(cx, cy, cz);
                    const float b0 = (float)sp3(cx, rel[0], cz, rel[2], cy, rel[1]);
                    const float b1 = std::fabs((float)sp3(cx, rel[4], cz, rel[6], cy, rel[5]));
                    const float b2 = std::fabs((float)sp3(cx, rel[8], cz, rel[10], cy, rel[9]));
                    const float r = (float)sp3(std::fabs(b0), h[0], b2, h[2], b1, h[1]);
                    const float tz = mulf(cz, r), ty = mulf(cy, r), tx = mulf(cx, r);
                    const float* v = vert(iMax);
                    float dz = (rel[14] - tz) - v[2], dy = (rel[13] - ty) - v[1], dx = (rel[12] - tx) - v[0];
                    float s0 = (float)sp3(cy, dy, cz, dz, dx, cx);
                    if (s0 > bitsf(0xbb800000)) {
                        skip = true;
                        break;
                    }
                    v = vert(iMin);
                    dz = v[2] - (rel[14] + tz);
                    dy = v[1] - (rel[13] + ty);
                    dx = v[0] - (tx + rel[12]);
                    const float s1 = (float)sp3(dx, cx, cy, dy, cz, dz);
                    if (s1 > bitsf(0xbb800000)) {
                        skip = true;
                        break;
                    }
                    if (s1 > s0) {
                        s0 = s1;
                        dMax = dMin;
                        cz = cz * -1.0f;
                        cy = cy * -1.0f;
                        cx = cx * -1.0f;
                    }
                    if (s0 > best) {
                        best = s0;
                        pl[0] = cx;
                        pl[1] = cy;
                        pl[2] = cz;
                        pl[3] = -dMax;
                        mode = 1;
                        // 0x1003d376 compares the sum in the register
                        if (sp3(cx, nx, cz, nz, cy, ny) < 0.0) {
                            pl[2] = pl[2] * -1.0f;
                            pl[1] = pl[1] * -1.0f;
                            pl[0] = pl[0] * -1.0f;
                            pl[3] = pl[3] * -1.0f;
                        }
                        pl[3] = (float)sub24(pl[3], mul24(add24(s0, bitsf(0x3b800000)), 0.5f));
                    }
                }
            }
            if (skip) continue;
        }
        // 0x1003d433. the face's polygon in the frame of the tree, 16 points in the dll's stack, the box's cut 8
        float poly[4 * 16];
        float cut[4 * 64];
        int polyCount = 0;
        if (mode == 0) {
            // 0x1003d5a1: the face's points moved onto the plane
            const float dd = (float)-add24(sp3(pl[2], v0[2], pl[1], v0[1], pl[0], v0[0]), pl[3]);
            const float tz = mulf(pl[2], dd), ty = mulf(pl[1], dd), tx = mulf(pl[0], dd);
            for (int i = 0; i < n; i++) {
                const float* v = verts + (size_t)idx[i] * 3;
                poly[i * 4] = tx + v[0];
                poly[i * 4 + 1] = ty + v[1];
                poly[i * 4 + 2] = tz + v[2];
                poly[i * 4 + 3] = 1.0f;
            }
            polyCount = n;
        } else if (mode == 1) {
            polyCount = polygonCut(verts, idx, n, pl, poly);
            if (polyCount == 0) {
                if (count >= 0x80) break;
                continue;
            }
        } else {
            if (count >= 0x80) break;
            continue;
        }
        float lp[4];
        planeToLocal(rel, pl, lp);
        const int cutCount = boxSection(h, lp, lp[3], cut);
        if (cutCount != 0) {
            transformPoints(tree->cm, poly, polyCount);
            transformPoints(box->cm, cut, cutCount);
            float pen = std::fabs(best) - 0.0078125f;
            if (pen < 0.0f) pen = 0.0f;
            float wp[4];
            planeToWorld(tree->cm, pl, wp);
            count += clipContacts(wp, attr, pen, polyCount, poly, cutCount, cut, buf + (size_t)count * 16);
        }
        if (count >= 0x80) break;
    }
    if (count < 2) return count;
    return mergeContacts(count, buf);
}

// 0x1003b050
int World::boxBox(Body* A, Body* B, float* buf) {
    const float* const am = A->cm;
    const float* const bm = B->cm;
    const float* const ha = A->size;
    const float* const hb = B->size;
    float best = bitsf(0xd01502f9);
    float pl[4] = {0.0f, 0.0f, 0.0f, 0.0f};  // what the stack holds if no sum beats -1e10: only nan gets there
    float inv[16], rel[16], irel[16];
    invertRigid(bm, inv);
    mul(rel, am, inv);
    // 0x1003b0d0: the columns of a in b's axes
    for (int i = 0; i < 3; i++) {
        const float r = (float)sp3(std::fabs(rel[i]), ha[0], std::fabs(rel[4 + i]), ha[1], std::fabs(rel[8 + i]), ha[2]);
        const float s = (float)sub24(sub24(std::fabs(rel[12 + i]), hb[i]), r);
        if (s > bitsf(0xbb800000)) return 0;
        if (s > best) {
            best = s;
            float t[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            t[3] = (float)-add24(mul24(s, 0.5f), hb[i]);
            t[i] = 1.0f;
            if ((float)add24(add24(t[3], rel[12 + i]), r) < 0.0f) t[i] = -1.0f;
            planeToWorld(bm, t, pl);
        }
    }
    // 0x1003b260
    invertRigid(rel, irel);
    for (int i = 0; i < 3; i++) {
        const float r = (float)sp3(std::fabs(irel[i]), hb[0], std::fabs(irel[4 + i]), hb[1], std::fabs(irel[8 + i]), hb[2]);
        const float s = (float)sub24(sub24(std::fabs(irel[12 + i]), ha[i]), r);
        if (s > bitsf(0xbb800000)) return 0;
        if (s > best) {
            best = s;
            float t[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            t[3] = (float)-add24(mul24(s, 0.5f), ha[i]);
            t[i] = 1.0f;
            if ((float)add24(add24(t[3], irel[12 + i]), r) < 0.0f) t[i] = -1.0f;
            float w[4];
            planeToWorld(am, t, w);
            pl[2] = w[2] * -1.0f;
            pl[1] = w[1] * -1.0f;
            pl[0] = w[0] * -1.0f;
            pl[3] = w[3] * -1.0f;
        }
    }
    // 0x1003b430: the nine crossed axes
    for (int i = 0; i < 3; i++) {
        const float* ra = am + (size_t)i * 4;
        for (int j = 0; j < 3; j++) {
            const float* rb = bm + (size_t)j * 4;
            float nz = (float)cr(rb[1], ra[0], ra[1], rb[0]);
            float ny = (float)cr(rb[0], ra[2], rb[2], ra[0]);
            float nx = (float)cr(ra[1], rb[2], rb[1], ra[2]);
            const float l = (float)sp3(nx, nx, nz, nz, ny, ny);
            if (!(l > bitsf(0x358637bd))) continue;
            const float il = invSqrt(l);
            nz = mulf(nz, il);
            ny = mulf(ny, il);
            nx = mulf(nx, il);
            auto extent = [&](const float* m, const float* h) {
                const float c0 = (float)sp3(nz, m[2], ny, m[1], nx, m[0]);
                const float c1 = (float)sp3(nz, m[6], ny, m[5], nx, m[4]);
                const float c2 = (float)sp3(nz, m[10], ny, m[9], nx, m[8]);
                return (float)sp3(std::fabs(c0), h[0], std::fabs(c1), h[1], std::fabs(c2), h[2]);
            };
            const float eb = extent(bm, hb);
            const float ea = extent(am, ha);
            const float bz = mulf(nz, eb), by = mulf(ny, eb), bx = mulf(nx, eb);
            const float az = mulf(nz, ea), ay = mulf(ny, ea), ax = mulf(nx, ea);
            // b's far corner and a's near one
            float qx = bm[12] - bx, qy = bm[13] - by, qz = bm[14] - bz;
            float px = ax + am[12], py = ay + am[13], pz = az + am[14];
            float dz = qz - pz, dy = qy - py, dx = qx - px;
            float s0 = (float)sp3(ny, dy, nz, dz, dx, nx);
            if (s0 > bitsf(0xbb800000)) return 0;
            const float qx2 = bx + bm[12], qy2 = by + bm[13], qz2 = bz + bm[14];
            const float px2 = am[12] - ax, py2 = am[13] - ay, pz2 = am[14] - az;
            dz = pz2 - qz2;
            dy = py2 - qy2;
            dx = px2 - qx2;
            const float s1 = (float)sp3(ny, dy, nz, dz, dx, nx);
            if (s1 > bitsf(0xbb800000)) return 0;
            if (s1 > s0) {
                s0 = s1;
                px = px2;
                py = py2;
                pz = pz2;
                qx = qx2;
                qy = qy2;
                qz = qz2;
            }
            if (s0 > best) {
                best = s0;
                const float sz = pz + qz, sy = py + qy, sx = px + qx;
                const float w = (float)mul24(sp3(ny, sy, nz, sz, sx, nx), bitsf(0xbf000000));
                pl[0] = nx;
                pl[1] = ny;
                pl[2] = nz;
                pl[3] = w;
                if ((float)add24(sp3(nz, am[14], ny, am[13], nx, am[12]), w) < 0.0f) {
                    pl[0] = nx * -1.0f;
                    pl[1] = ny * -1.0f;
                    pl[2] = nz * -1.0f;
                    pl[3] = w * -1.0f;
                }
            }
        }
    }
    float lp[4];
    planeToLocal(am, pl, lp);
    const int na = boxSection(ha, lp, lp[3], polyScratchA);
    if (na == 0) return 0;
    planeToLocal(bm, pl, lp);
    const int nb = boxSection(hb, lp, lp[3], polyScratchB);
    if (nb == 0) return 0;
    transformPoints(am, polyScratchA, na);
    transformPoints(bm, polyScratchB, nb);
    float pen = std::fabs(best) - 0.0078125f;
    if (pen < 0.0f) pen = 0.0f;
    return clipContacts(pl, 0.0f, pen, na, polyScratchA, nb, polyScratchB, buf);
}

// 0x10040d90, 0x10040e00 and what they call. the arms of 0x1003f460 and 0x1003f3c0 at a shape type other than box
// (0) and sphere (2) cannot be taken: 0x10041330 stores the type the constructors pass, 0x10028520 passes 0, and
// Inertia creates only these two and the tree. so 0x1003f460 and what only it calls, 0x1003dc10 and 0x1001bf80,
// stay out
int World::contacts(Body* A, Body* B, float* buf) {
    if (B->shape == Shape::Tree) {
        if (A->shape != Shape::Sphere) return boxTree(B, A, buf);
        // 0x1003ef50
        const float r = A->size[0];
        float c[4];
        untransform(B->cm, A->cm + 12, c);
        int n = 0;
        const float qmin[3] = {c[0] - r, c[1] - r, c[2] - r};
        const float qmax[3] = {c[0] + r, c[1] + r, c[2] + r};
        const std::vector<int> faces = queryTree(qmin, qmax);
        for (int f : faces) {
            float pt[3];
            if (!closestOnFace(c, treeVerts_.data(), &treeFaces_[(size_t)f * 4], r, pt)) continue;
            float dz = c[2] - pt[2], dy = c[1] - pt[1], dx = c[0] - pt[0];
            float d2 = (float)sp3(dz, dz, dy, dy, dx, dx);
            float inv = invSqrt(d2);
            float dist = (float)sub24(mul24(inv, d2), r);
            if (dist < bitsf(0xbb800000)) {
                float nz = mulf(dz, inv), ny = mulf(dy, inv), nx = mulf(dx, inv);
                float mid = (float)add24(mul24(dist, 0.5f), r);
                float p[3] = {c[0] - mulf(nx, mid), c[1] - mulf(ny, mid), c[2] - mulf(nz, mid)};
                float* o = buf + n * 16;
                transform(B->cm, p, o);
                const float* m = B->cm;
                o[4] = (float)sp3(ny, m[4], nz, m[8], nx, m[0]);
                o[5] = (float)sp3(ny, m[5], nz, m[9], nx, m[1]);
                o[6] = (float)sp3(ny, m[6], nz, m[10], nx, m[2]);
                float pen = std::fabs(dist) - bitsf(0x3c000000);
                o[7] = 1.0f;
                // the face's int attribute, Inertia 0x10013590 passes 1 to NewtonTreeCollisionAddFace
                o[9] = bitsf(1);
                if (pen < 0.0f) pen = 0.0f;
                o[8] = pen;
                n++;
                if (n > 0x7f) break;
            }
        }
        if (n < 2) return n;
        return mergeContacts(n, buf);
    }
    Body* box = nullptr;
    Body* sphere = nullptr;
    bool flip = false;
    if (A->shape == Shape::Box && B->shape == Shape::Sphere) {
        box = A;
        sphere = B;
    } else if (A->shape == Shape::Sphere && B->shape == Shape::Box) {
        box = B;
        sphere = A;
        flip = true;
    } else if (A->shape == Shape::Sphere && B->shape == Shape::Sphere) {
        // 0x1003ad90
        const float ra = A->size[0], rb = B->size[0];
        float ax = A->cm[12], ay = A->cm[13], az = A->cm[14], aw = A->cm[15];
        float dz = B->cm[14] - az, w = B->cm[15], dy = B->cm[13] - ay, dx = B->cm[12] - ax;
        float d2 = (float)sp3(dz, dz, dy, dy, dx, dx);
        float rr = ra;
        float z;
        // test ah, 5 and jp at 0x1003ae5c: a nan square goes to the far arm, not the coincident one
        if (!(d2 < bitsf(0x38d1b717))) {
            float inv = invSqrt(d2);
            float dist = (float)sub24(mulf(inv, d2), add24(rb, ra));
            if (bitsf(0xbb800000) < dist) return 0;
            float pen = std::fabs(dist) - bitsf(0x3c000000);
            if (pen < 0.0f) pen = 0.0f;
            float ninv = -inv;
            buf[4] = mulf(ninv, dx);
            buf[5] = mulf(dy, ninv);
            buf[6] = mulf(dz, ninv);
            rr = (float)sub24(ra, mul24(pen, 0.5f));
            buf[7] = w;
            z = mulf(rr, buf[6]);
            buf[0] = mulf(rr, buf[4]) + ax;
            buf[1] = ay + mulf(rr, buf[5]);
            buf[8] = pen;
        } else {
            buf[4] = 0.0f;
            buf[5] = 1.0f;
            buf[6] = 0.0f;
            buf[7] = 1.0f;
            z = mulf(rr, buf[6]);
            buf[8] = bitsf(0x3c23d70a);
            buf[0] = mulf(rr, buf[4]) + ax;
            buf[1] = ay + mulf(rr, buf[5]);
        }
        buf[2] = az + z;
        buf[3] = aw;
        buf[9] = 0.0f;
        return 1;
    } else {
        return boxBox(A, B, buf);
    }
    // 0x1003f670
    const float r = sphere->size[0];
    float h[3] = {box->size[0], box->size[1], box->size[2]};
    float p[4];
    untransform(box->cm, sphere->cm + 12, p);
    const float mhx = -h[0], mhy = -h[1], mhz = -h[2];
    int dig[3];
    dig[0] = (p[0] < mhx ? 1 : 0) + (h[0] < p[0] ? 2 : 0);
    dig[1] = (p[1] < mhy ? 1 : 0) + (h[1] < p[1] ? 2 : 0);
    dig[2] = (p[2] < mhz ? 1 : 0) + (h[2] < p[2] ? 2 : 0);
    if (dig[0] == 0 && dig[1] == 0 && dig[2] == 0) {
        int got = boxSphereInside(box, sphere, buf);
        if (got && flip) {
            buf[4] = buf[4] * -1.0f;
            buf[5] = buf[5] * -1.0f;
            buf[6] = buf[6] * -1.0f;
        }
        return got;
    }
    float n[3] = {0, 0, 0};
    float out[3] = {p[0], p[1], p[2]};
    float pen;
    int count = (dig[0] != 0) + (dig[1] != 0) + (dig[2] != 0);
    if (count == 1) {
        int a = dig[0] ? 0 : dig[1] ? 1 : 2;
        if (dig[a] == 1) {
            pen = (float)-add24(add24(p[a], r), h[a]);
            if (bitsf(0xbb800000) < pen) return 0;
            n[a] = 1.0f;
            out[a] = (float)sub24(-h[a], mul24(pen, 0.5f));
        } else {
            pen = (float)sub24(sub24(p[a], r), h[a]);
            if (bitsf(0xbb800000) < pen) return 0;
            n[a] = -1.0f;
            out[a] = (float)add24(mul24(pen, 0.5f), h[a]);
        }
    } else {
        for (int a = 0; a < 3; a++) {
            if (dig[a] == 1) h[a] = h[a] * -1.0f;
            if (dig[a] != 0) n[a] = h[a] - p[a];
        }
        float d2;
        if (count == 3) d2 = (float)sp3(n[2], n[2], n[1], n[1], n[0], n[0]);
        else if (!dig[2]) d2 = (float)add24(add24(mul24(n[1], n[1]), mul24(n[0], n[0])), 0.0f);
        else if (!dig[1]) d2 = (float)add24(add24(mul24(n[2], n[2]), mul24(n[0], n[0])), 0.0f);
        else d2 = (float)add24(add24(mul24(n[2], n[2]), mul24(n[1], n[1])), 0.0f);
        float inv = invSqrt(d2);
        n[0] = mulf(inv, n[0]);
        n[1] = mulf(inv, n[1]);
        n[2] = mulf(inv, n[2]);
        float v0 = h[0] - p[0], v1 = h[1] - p[1], v2 = h[2] - p[2];
        pen = (float)sub24(sp3(n[2], v2, n[1], v1, n[0], v0), r);
        if (bitsf(0xbb800000) < pen) return 0;
        float s = (float)add24(mul24(pen, 0.5f), r);
        out[0] = mulf(s, n[0]) + out[0];
        out[1] = mulf(s, n[1]) + out[1];
        out[2] = mulf(s, n[2]) + out[2];
    }
    float e = std::fabs(pen) - bitsf(0x3c000000);
    if (e < 0.0f) e = 0.0f;
    transform(box->cm, out, buf);
    const float* m = box->cm;
    // 0x10004e80: the sums stay in the register until the fstps at 0x10004ecd
    float n0 = (float)sp3(m[8], n[2], m[4], n[1], n[0], m[0]);
    float n1 = (float)sp3(m[9], n[2], m[1], n[0], m[5], n[1]);
    float n2 = (float)sp3(m[10], n[2], m[2], n[0], m[6], n[1]);
    buf[4] = n0;
    buf[5] = n1;
    buf[6] = n2;
    buf[7] = 1.0f;
    buf[8] = e;
    buf[9] = 0.0f;
    if (flip) {
        buf[4] = buf[4] * -1.0f;
        buf[5] = buf[5] * -1.0f;
        buf[6] = buf[6] * -1.0f;
    }
    return 1;
}

// 0x1000b430
void World::contactJoint(Body* A, Body* B, const Material& mat, int n, float* buf) {
    if (trace) {
        std::fprintf(stderr, "cj");
        for (int i = 0; i < 16; i++) std::fprintf(stderr, " %08x", i < 10 ? fbits(buf[i]) : 0u);
        std::fprintf(stderr, "\n");
        // the cj line stays the first point, as the probe at 0x1000b430 prints it. the rest of a many point contact
        for (int k = 1; k < n; k++) {
            std::fprintf(stderr, "cjp %d", k);
            for (int i = 0; i < 16; i++) std::fprintf(stderr, " %08x", i < 10 ? fbits(buf[k * 16 + i]) : 0u);
            std::fprintf(stderr, "\n");
        }
    }
    Body* b0 = A;
    Body* b1 = B;
    auto negate = [&]() {
        for (int i = 0; i < n; i++) {
            float* c = buf + i * 16;
            c[4] = c[4] * -1.0f;
            c[5] = c[5] * -1.0f;
            c[6] = c[6] * -1.0f;
        }
    };
    if (A->inv[3] == 0.0f) {
        negate();
        b0 = B;
        b1 = A;
    }
    Joint* j = nullptr;
    // 0x1000b5cf
    for (Node* e = ringFind(b0, b1); e; e = ringNext(e, b1)) {
        if (e->joint->type == 3) {
            j = e->joint;
            break;
        }
    }
    if (!j) {
        j = new Joint();
        j->type = 3;
        j->rows = 3;
        j->collidable = true;  // 0x100393f0
        attach(j, b0, b1);
    } else if (j->b0 != b0) {
        negate();
    }
    b0 = j->b0;
    b1 = j->b1;
    j->used = 0;
    j->tick = tick_;
    for (int i = 0; i < n; i++) {
        float* c = buf + i * 16;
        Point* p;
        if (j->count == j->used) {
            // 0x1000a3b0: a new one at the tail
            p = new Point();
            j->count++;
            p->prev = j->tail;
            if (j->tail) j->tail->next = p;
            j->tail = p;
            if (!j->head) j->head = p;
        } else {
            p = j->tail;
            float x = p->pos[0] - c[0], y = p->pos[1] - c[1], z = p->pos[2] - c[2];
            // 0x1000b801 to 0x1000b824 and 0x1000b880 to 0x1000b8be: the fcoms read the register, not the float it is stored to
            float best = (float)add24(add24(mul24(x, x), mul24(z, z)), mul24(y, y));
            Point* s = p;
            for (int k = j->count - 1; j->used < k; k--) {
                s = s->prev;
                float xx = s->pos[0] - c[0], yy = s->pos[1] - c[1], zz = s->pos[2] - c[2];
                const double l = add24(add24(mul24(xx, xx), mul24(zz, zz)), mul24(yy, yy));
                if (l < (double)best) {
                    best = (float)l;
                    p = s;
                    if (l < (double)bitsf(0x358637bd)) break;
                }
            }
        }
        std::memcpy(p->pos, c, 16);
        std::memcpy(p->normal, c + 4, 16);
        p->pen = c[8];
        p->unused = c[9];
        std::memcpy(p->extra, c + 10, 16);
        p->softness = mat.softness;
        p->elasticity = mat.elasticity;
        p->staticFriction[0] = mat.staticFriction;
        p->staticFriction[1] = mat.staticFriction;
        p->kineticFriction[0] = mat.kineticFriction;
        p->kineticFriction[1] = mat.kineticFriction;
        p->flags = (p->flags & 0xffffffe0u) | (mat.flags & 7u);
        // 0x1000b9d6 to 0x1000b9e2, 0x1000ba8c to 0x1000ba98: the arms are never stored
        const double ax = sub24(p->pos[0], b0->m[12]);
        const double ay = sub24(p->pos[1], b0->m[13]);
        const double az = sub24(p->pos[2], b0->m[14]);
        const double cx = sub24(p->pos[0], b1->m[12]);
        const double cy = sub24(p->pos[1], b1->m[13]);
        const double cz = sub24(p->pos[2], b1->m[14]);
        // 0x1000b9e5 to 0x1000bb08: the x87's register at 24 bits, a float's mantissa and a wider range. the third
        // cross product goes on in the register, the other two through a float
        auto speedAt = [](const Body* o, double rx, double ry, double rz, float* out) {
            const float s0 = (float)sub24(mul24(rz, o->w[1]), mul24(ry, o->w[2]));
            const float s1 = (float)sub24(mul24(rx, o->w[2]), mul24(rz, o->w[0]));
            const double s2 = sub24(mul24(ry, o->w[0]), mul24(rx, o->w[1]));
            out[0] = s0 + o->v[0];
            out[1] = s1 + o->v[1];
            out[2] = (float)add24(s2, o->v[2]);
        };
        float sp0[3], sp1[3];
        speedAt(b0, ax, ay, az, sp0);
        speedAt(b1, cx, cy, cz, sp1);
        float ux = sp1[0] - sp0[0];
        float uy = sp1[1] - sp0[1];
        float uz = sp1[2] - sp0[2];
        // 0x1000bb7b to 0x1000bbad, the first product stays in the register for its fsub at 0x1000bbcf
        const double nv = add24(add24(mul24(uy, p->normal[1]), mul24(uz, p->normal[2])), mul24(ux, p->normal[0]));
        const double n0 = mul24(nv, p->normal[0]);
        const float n1 = (float)mul24(nv, p->normal[1]);
        const float n2 = (float)mul24(nv, p->normal[2]);
        ux = (float)sub24(ux, n0);
        uy = uy - n1;
        uz = uz - n2;
        const double lr = add24(add24(mul24(ux, ux), mul24(uz, uz)), mul24(uy, uy));
        // test ah, 0x41 at 0x1000bc52 and 0x1000bcd6: a nan takes the small arm, and n0 for the helper
        if (!(lr > (double)bitsf(0x3c23d70a))) {
            float k = !(std::fabs(p->normal[2]) > bitsf(0x3f13b646)) ? p->normal[0] : p->normal[2];
            const float q = -p->normal[1];
            p->t0[0] = (float)sub24(mul24(0.0f, p->normal[1]), mul24(k, p->normal[2]));
            p->t0[1] = (float)sub24(mul24(q, p->normal[2]), mul24(0.0f, p->normal[0]));
            p->t0[2] = (float)sub24(mul24(k, p->normal[0]), mul24(q, p->normal[1]));
            p->t0[3] = p->normal[3];
            // 0x1000be04: the fmuls read the register
            const double inv = invSqrtRegister((float)add24(add24(mul24(p->t0[2], p->t0[2]), mul24(p->t0[1], p->t0[1])), mul24(p->t0[0], p->t0[0])));
            p->t0[0] = (float)mul24(inv, p->t0[0]);
            p->t0[1] = (float)mul24(inv, p->t0[1]);
            p->t0[2] = (float)mul24(inv, p->t0[2]);
        } else {
            // 0x1000bc61: the fmuls read the register
            const double inv = invSqrtRegister((float)lr);
            p->t0[0] = (float)mul24(ux, inv);
            p->t0[1] = (float)mul24(uy, inv);
            p->t0[2] = (float)mul24(uz, inv);
            p->t0[3] = b1->v[3];
        }
        p->t1[0] = (float)sub24(mul24(p->normal[1], p->t0[2]), mul24(p->t0[1], p->normal[2]));
        p->t1[1] = (float)sub24(mul24(p->normal[2], p->t0[0]), mul24(p->normal[0], p->t0[2]));
        p->t1[2] = (float)sub24(mul24(p->normal[0], p->t0[1]), mul24(p->normal[1], p->t0[0]));
        p->t1[3] = p->normal[3];
        bool keep = true;
        if (mat.callback == 1) {
            // Inertia FUN_10013920 over 0x10002190, only the normal speed matters to the signals
            // 0x10002190: the arms through a float, s0 and s1 in the register to their fadd, s2 through a float. the last sum is
            // st0 on return, 0x10013984 stores it
            const auto speed = [&](const Body* o, float* out) {
                const float rx = p->pos[0] - o->m[12], ry = p->pos[1] - o->m[13], rz = p->pos[2] - o->m[14];
                const double s0 = sub24(mul24(rz, o->w[1]), mul24(ry, o->w[2]));
                const double s1 = sub24(mul24(rx, o->w[2]), mul24(rz, o->w[0]));
                const float s2 = (float)sub24(mul24(ry, o->w[0]), mul24(rx, o->w[1]));
                out[0] = (float)add24(s0, o->v[0]);
                out[1] = (float)add24(s1, o->v[1]);
                out[2] = (float)add24(s2, o->v[2]);
            };
            float s0v[3], s1v[3];
            speed(b0, s0v);
            speed(b1, s1v);
            const float vx = s1v[0] - s0v[0], vy = s1v[1] - s0v[1], vz = s1v[2] - s0v[2];
            const float sp = (float)add24(add24(mul24(vy, p->normal[1]), mul24(vz, p->normal[2])), mul24(vx, p->normal[0]));
            if (maxNormalSpeed_ < sp) maxNormalSpeed_ = sp;
        } else if (mat.callback == 2) {
            // Inertia FUN_10013ba0: both signals, and the contact does not count
            callbacks++;
            if (onTrigger) onTrigger(A, B);
            keep = false;
        }
        if (keep && (p->flags & 1)) {
            j->used++;
            if (p != j->head && j->tail != j->head) {
                if (p == j->tail) j->tail = p->prev;
                if (p->prev) p->prev->next = p->next;
                if (p->next) p->next->prev = p->prev;
                p->next = nullptr;
                p->prev = nullptr;
                j->head->prev = p;
                p->next = j->head;
                j->head = p;
            }
        }
    }
    j->rows = j->used * 3;
}

// 0x10035540
void World::step() {
    // the zero body's first 0x5c dwords
    zero_ = Body{};
    const bool wasFlushing = x87::flushing;  // 0x10035540's uVar8
    x87::flushing = true;
    const uint32_t mark = tick_ + 2;
    auto it = active_.begin();
    while (it != active_.end()) {
        Body* b = it->second;
        if (b->inv[3] == 0.0f) {
            ++it;
            deactivate(b);
            b->flags &= ~1u;
        } else if (b->stamp < mark) {
            island(b);
            it = active_.upper_bound(b->addr);
            // island() ends by taking its bodies off the list when they froze
        } else {
            ++it;
        }
    }
    x87::flushing = wasFlushing;
    // 0x10038e10
    std::vector<Joint*> list;
    list.swap(dead_);
    for (Joint* j : list) removeJoint(j);
    tick_ += 2;
}

// 0x10034520 and the rest of 0x10035540's loop
void World::island(Body* first) {
    const uint32_t stamp = tick_ + 1;
    const uint32_t mark = tick_ + 2;
    Solver& s = solver;
    s.trace = trace;
    // 0x10035540 copies them for the step
    s.solverModel = solverModel_;
    s.frictionModel = frictionModel_;
    s.bodies.clear();
    s.bodies.push_back(&zero_);
    std::vector<Joint*> joints;
    if (!first->ring) {
        first->stamp = stamp;
        first->index = 1;
        s.bodies.push_back(first);
    } else {
        std::vector<Node*> stack;
        std::vector<Node*> around;
        stack.push_back(first->ring);
        while (!stack.empty()) {
            Node* start = stack.back();
            stack.pop_back();
            around.clear();
            Node* e = start;
            do {
                around.push_back(e);
                e = e->twin->next;
            } while (e != start);
            for (Node* a : around) {
                Body* o = a->twin->other;
                if (o && o->inv[3] != 0.0f && o->stamp < stamp) stack.push_back(a->twin);
                Body* own = a->other;
                if (own->stamp < stamp) {
                    own->stamp = stamp;
                    own->index = (int)s.bodies.size();
                    s.bodies.push_back(own);
                }
                if (o && o->inv[3] != 0.0f && o->stamp < stamp) {
                    o->stamp = stamp;
                    o->index = (int)s.bodies.size();
                    s.bodies.push_back(o);
                }
                Joint* j = a->joint;
                if (j->type == 3 && j->tick != tick_) {
                    j->stamp = stamp;
                    j->tick = tick_;
                    dead_.push_back(j);
                }
                if (j->stamp < stamp) {
                    j->stamp = stamp;
                    joints.push_back(j);
                }
            }
        }
    }
    const int count = (int)s.bodies.size();
    s.invI.assign((size_t)count * 16, 0.0f);
    s.acc.assign(((size_t)count + 1) * 8, 0.0f);
    for (int i = 1; i < count; i++) {
        Body* b = s.bodies[(size_t)i];
        std::memset(b->f, 0, sizeof b->f);
        std::memset(b->t, 0, sizeof b->t);
        // Inertia FUN_10006620 with 0x100027d0's mass, 0 above 5e14. Newton's null check of the callback at +0x16c
        // has no case: Inertia sets it on every body but the tree, and the tree has no mass, so no island holds it
        if (b->user) {
            float mass = b->mass[3];
            if (5e+14f < mass) mass = 0.0f;
            b->f[0] = gravity_[0] * mass + b->userForce[0];
            b->f[1] = gravity_[1] * mass + b->userForce[1];
            b->f[2] = 0.0f * mass;
            b->f[3] = 1.0f;
            if (clearForces_) {
                b->userForce[0] = 0;
                b->userForce[1] = 0;
            }
        }
        // 0x1003478d to 0x100348fa: every product and sum in the register, the fstps where they are here
        const float d = b->linDamp;
        const float dv0 = mulf(d, b->v[0]), dv1 = mulf(d, b->v[1]), dv2 = mulf(d, b->v[2]);
        b->v[0] = dv0;
        b->v[1] = dv1;
        b->v[2] = dv2;
        const float* m = b->m;
        const double as = add24(add24(mul24(b->w[1], m[1]), mul24(m[0], b->w[0])), mul24(b->w[2], m[2]));
        const double es = add24(add24(mul24(m[5], b->w[1]), mul24(m[6], b->w[2])), mul24(m[4], b->w[0]));
        const float cs = (float)add24(add24(mul24(m[9], b->w[1]), mul24(m[10], b->w[2])), mul24(m[8], b->w[0]));
        const float a = mulf(as, b->angDamp[0]);
        const float e = mulf(es, b->angDamp[1]);
        const float c = mulf(cs, b->angDamp[2]);
        b->w[0] = (float)add24(add24(mul24(c, m[8]), mul24(e, m[4])), mul24(a, m[0]));
        b->w[1] = (float)add24(add24(mul24(e, m[5]), mul24(a, m[1])), mul24(c, m[9]));
        b->w[2] = (float)add24(add24(mul24(a, m[2]), mul24(e, m[6])), mul24(c, m[10]));
        b->w[3] = 1.0f;
        // 0x1003490e. flag 4 is cleared by 0x10008040 and Inertia does not import its setter
        if (b->flags & 4) {
            const double l0 = add24(add24(mul24(b->w[0], m[0]), mul24(b->w[2], m[2])), mul24(b->w[1], m[1]));
            const double l1 = add24(add24(mul24(m[6], b->w[2]), mul24(m[5], b->w[1])), mul24(b->w[0], m[4]));
            const double l2 = add24(add24(mul24(m[10], b->w[2]), mul24(m[9], b->w[1])), mul24(b->w[0], m[8]));
            const float t0 = (float)mul24(mul24(sub24(b->mass[1], b->mass[2]), l2), l1);
            const float t1 = (float)mul24(mul24(sub24(b->mass[2], b->mass[0]), l2), l0);
            const double t2 = mul24(l0, mul24(sub24(b->mass[0], b->mass[1]), l1));
            const double tx = add24(add24(mul24(t2, m[8]), mul24(t1, m[4])), mul24(t0, m[0]));
            const float ty = (float)add24(add24(mul24(t1, m[5]), mul24(t0, m[1])), mul24(t2, m[9]));
            const float tz = (float)add24(add24(mul24(t0, m[2]), mul24(t1, m[6])), mul24(t2, m[10]));
            b->t[0] = (float)add24(tx, b->t[0]);
            b->t[1] = (float)add24(ty, b->t[1]);
            b->t[2] = (float)add24(tz, b->t[2]);
        }
        // 0x100105e0
        // each product rounded to 24 bits and then again by its fstp, which a denormal feels
        auto scaled = [](float a, float k) { return (float)mul24(a, k); };
        float l[16] = {scaled(m[0], b->inv[0]), scaled(m[4], b->inv[1]), scaled(m[8], b->inv[2]), 0,
                       scaled(m[1], b->inv[0]), scaled(m[5], b->inv[1]), scaled(m[9], b->inv[2]), 0,
                       scaled(m[2], b->inv[0]), scaled(m[6], b->inv[1]), scaled(m[10], b->inv[2]), 0, 0, 0, 0, 1.0f};
        mul(&s.invI[(size_t)i * 16], l, m);
    }
    s.row.clear();
    for (Joint* j : joints) {
        const size_t base = s.row.size();
        const int i0 = j->b0->inv[3] == 0.0f ? 0 : j->b0->index;
        const int i1 = (!j->b1 || j->b1->inv[3] == 0.0f) ? 0 : j->b1->index;
        // 0x10034b11 to 0x10034b2e
        const float tol = (float)div24(0.25f, add24(s.bodies[(size_t)i1]->inv[3], s.bodies[(size_t)i0]->inv[3]));
        auto addRow = [&]() -> Solver::Row& {
            s.row.emplace_back();
            Solver::Row& w = s.row.back();
            std::memset(&w, 0, sizeof w);
            w.low = bitsf(0xd8635fa9);
            w.high = bitsf(0x58635fa9);
            w.idx = -1;
            w.tol = tol;
            w.b0 = i0;
            w.b1 = i1;
            return w;
        };
        if (j->type == 3) {
            // 0x10039300, 0x10038f40, 0x10038c60
            for (int r = 0; r < j->rows; r++) addRow();
            int counter = j->used;
            int i = 0;
            Body* a = j->b0;
            Body* c = j->b1;
            for (Point* p = j->head; i < j->used; p = p->next, i++) {
                // 0x10014ee0
                float r0[3] = {p->pos[0] - a->m[12], p->pos[1] - a->m[13], p->pos[2] - a->m[14]};
                // the fmuls and fsubp in the register, stored once, 0x10014f54 to 0x10014f9b and 0x100150ca to 0x10015114
                float v0[3] = {(float)sub24(mul24(r0[2], a->w[1]), mul24(a->w[2], r0[1])), (float)sub24(mul24(a->w[2], r0[0]), mul24(r0[2], a->w[0])),
                               (float)sub24(mul24(a->w[0], r0[1]), mul24(r0[0], a->w[1]))};
                v0[0] = v0[0] + a->v[0];
                v0[1] = a->v[1] + v0[1];
                v0[2] = a->v[2] + v0[2];
                float r1[3] = {p->pos[0] - c->m[12], p->pos[1] - c->m[13], p->pos[2] - c->m[14]};
                float v1[3] = {(float)sub24(mul24(r1[2], c->w[1]), mul24(c->w[2], r1[1])), (float)sub24(mul24(c->w[2], r1[0]), mul24(r1[2], c->w[0])),
                               (float)sub24(mul24(r1[1], c->w[0]), mul24(r1[0], c->w[1]))};
                v1[0] = v1[0] + c->v[0];
                v1[1] = c->v[1] + v1[1];
                v1[2] = c->v[2] + v1[2];
                auto fill = [&](int r, const float* n) {
                    float* J = s.row[base + (size_t)r].J;
                    J[0] = n[0];
                    J[1] = n[1];
                    J[2] = n[2];
                    // 0x10038c87 to 0x10038cbb, 0x10038d20 to 0x10038d52: the products in the register, stored once
                    J[4] = (float)cr(r0[1], n[2], r0[2], n[1]);
                    J[5] = (float)cr(n[0], r0[2], r0[0], n[2]);
                    J[6] = (float)cr(r0[0], n[1], r0[1], n[0]);
                    J[8] = -n[0];
                    J[9] = -n[1];
                    J[10] = -n[2];
                    J[12] = (float)cr(r1[2], n[1], n[2], r1[1]);
                    J[13] = (float)cr(r1[0], n[2], r1[2], n[0]);
                    J[14] = (float)cr(n[0], r1[1], n[1], r1[0]);
                };
                fill(i, p->normal);
                float dx = v1[0] - v0[0], dy = v1[1] - v0[1], dz = v1[2] - v0[2];
                // 0x10038ff0 to 0x10039077: no store between the speed and the row's rhs
                double rel = sp3(dy, p->normal[1], dz, p->normal[2], dx, p->normal[0]);
                float pen = p->pen;
                if (0.5f < pen) pen = 0.5f;
                const double push = mul24(mul24(pen, p->softness), 10.0f);
                if ((double)bitsf(0x3a83126f) < rel) rel = mul24(add24(p->elasticity, 1.0f), rel);
                Solver::Row& n = s.row[base + (size_t)i];
                n.low = 0.0f;
                n.idx = -2;
                n.force = &p->force[0];
                n.soft = 1.0f;
                n.rhs = (float)mul24(add24(push, rel), invDt_);
                if (p->flags & 2) {
                    int k = counter++;
                    fill(k, p->t0);
                    Solver::Row& w = s.row[base + (size_t)k];
                    w.idx = i;
                    w.soft = 1.0f;
                    const double sp = sp3(dy, p->t0[1], dz, p->t0[2], dx, p->t0[0]);
                    // 0x100390ef: bit 8 takes the rhs from the force slot, which a contact's user sets through +0x7c
                    if (p->flags & 8) w.rhs = p->force[1];
                    else w.rhs = (float)mul24(sp, invDt_);
                    // test ah, 0x41 at 0x10039120: a nan speed takes the static friction
                    if (!(std::fabs(sp) > (double)bitsf(0x3e99999a))) {
                        w.low = -p->staticFriction[0];
                        w.high = p->staticFriction[0];
                    } else {
                        w.low = -p->kineticFriction[0];
                        w.high = p->kineticFriction[0];
                    }
                    w.force = &p->force[1];
                }
                if (p->flags & 4) {
                    int k = counter++;
                    fill(k, p->t1);
                    Solver::Row& w = s.row[base + (size_t)k];
                    w.idx = i;
                    w.soft = 1.0f;
                    const double sp = sp3(dy, p->t1[1], dz, p->t1[2], dx, p->t1[0]);
                    // 0x100391be: bit 0x10 the same through +0x80
                    if (p->flags & 0x10) w.rhs = p->force[2];
                    else w.rhs = (float)mul24(sp, invDt_);
                    if (!(std::fabs(sp) > (double)bitsf(0x3e99999a))) {
                        w.low = -p->staticFriction[1];
                        w.high = p->staticFriction[1];
                    } else {
                        w.low = -p->kineticFriction[1];
                        w.high = p->kineticFriction[1];
                    }
                    w.force = &p->force[2];
                }
            }
            s.row.resize(base + (size_t)counter);
            // friction rows name their normal row by the joint's own index
            for (int r = 0; r < counter; r++) {
                Solver::Row& w = s.row[base + (size_t)r];
                if (w.idx >= 0) w.idx = w.idx + (int)base;
            }
        } else {
            // Inertia 0x10009b20 over 0x10010e00: the local matrix of 0x10010cf0 times the body's as it is now
            Body* a = j->b0;
            float g[16];
            inertiaMul(j->local0, a->m, g);
            // 0x100054c0, 0x10014ee0, 0x100151b0 with the direction (0,0,1) and the far pivot at the origin
            {
                Solver::Row& w = addRow();
                // the b1 != 0 arms have no case: Inertia 0x10009990 passes parent 0
                const float* m = a->m;
                const float n[3] = {0.0f, 0.0f, 1.0f};
                const float pv[3] = {g[12], g[13], g[14]};
                const float r[3] = {pv[0] - m[12], pv[1] - m[13], pv[2] - m[14]};
                w.J[2] = 1.0f;
                // 0x100151e4 to 0x10015218: the arm across the direction
                w.J[4] = (float)sub24(mul24(n[2], r[1]), mul24(r[2], n[1]));
                w.J[5] = (float)sub24(mul24(r[2], n[0]), mul24(n[2], r[0]));
                w.J[6] = (float)sub24(mul24(n[1], r[0]), mul24(n[0], r[1]));
                // 0x10014ee0: the speed at the pivot and the acceleration of the turn, the products in the register
                const float t0 = (float)sub24(mul24(r[2], a->w[1]), mul24(a->w[2], r[1]));
                const float t1 = (float)sub24(mul24(a->w[2], r[0]), mul24(r[2], a->w[0]));
                const float t2 = (float)sub24(mul24(a->w[0], r[1]), mul24(r[0], a->w[1]));
                const float ac0 = (float)sub24(mul24(t2, a->w[1]), mul24(t1, a->w[2]));
                const float ac1 = (float)sub24(mul24(t0, a->w[2]), mul24(t2, a->w[0]));
                const float ac2 = (float)sub24(mul24(a->w[0], t1), mul24(a->w[1], t0));
                const float sp0 = t0 + a->v[0], sp1 = a->v[1] + t1, sp2 = a->v[2] + t2;
                auto dot = [&](float x, float y, float z) { return sp3(y, n[1], x, n[0], z, n[2]); };
                // 0x10015402: the x87's order, all in the register to the fstp at 0x10015472; jp and test ah, 0x41 leave a nan alone
                const double pos = dot(0.0f - pv[0], 0.0f - pv[1], 0.0f - pv[2]);
                const double vel = dot(0.0f - sp0, 0.0f - sp1, 0.0f - sp2);
                double acc = dot(0.0f - ac0, 0.0f - ac1, 0.0f - ac2);
                if (acc < -10000.0) acc = -10000.0;
                else if (10000.0 < acc) acc = 10000.0;
                w.rhs = (float)add24(add24(mul24(vel, 100.0f), mul24(pos, 1200.0f)), acc);
                w.soft = 1.0f;
                w.force = &j->forces[0];
            }
            // 0x10004d60, 0x10015490: rows 1 and 2 of the moved matrix
            float up[3] = {g[4], g[5], g[6]};
            float right[3] = {g[8], g[9], g[10]};
            float angle = 0.0f;
            // 0x10009ba9: the tilt of the body's pin from (0,0,1), its cross product with it, through 0x10007d00 with the zeros
            // of (0,0,1) in the sums. past 1e-6 (the double at 0x100184a0) the rows turn to that axis and the one square
            // to it, with the angle's asin on the first. test ah, 0x41: a nan keeps the two rows
            const float lx = (float)cr(g[1], 1.0f, g[2], 0.0f);
            const float ly = (float)cr(g[2], 0.0f, g[0], 1.0f);
            const float lz = (float)cr(g[0], 0.0f, g[1], 0.0f);
            const float mag2 = (float)sp3(lx, lx, ly, ly, lz, lz);
            if ((double)mag2 > 1e-06) {
                const float mag = (float)std::sqrt((double)mag2);
                const float inv = divf(1.0f, mag);
                up[0] = mulf(lx, inv);
                up[1] = mulf(ly, inv);
                up[2] = mulf(lz, inv);
                // Inertia 0x10009ff0 imports msvcr80's asin. in a step its entry 0x781837f0 takes the sse2 path 0x7818bc48,
                // whose double goes through fld to the float here
                angle = x87::toFloat(msvcr80::asinEntry((double)mag, x87::kStepMxcsr, x87::kStepCw));
                // 0x10009c8d, the same cross with the new axis
                right[0] = (float)cr(up[1], 1.0f, up[2], 0.0f);
                right[1] = (float)cr(up[2], 0.0f, up[0], 1.0f);
                right[2] = (float)cr(up[0], 0.0f, up[1], 0.0f);
            }
            const float* axes[2] = {up, right};
            for (int r = 0; r < 2; r++) {
                Solver::Row& w = addRow();
                const float* n = axes[r];
                w.J[4] = n[0];
                w.J[5] = n[1];
                w.J[6] = n[2];
                // 0x1001558f to 0x100155cd: all in the register to the fstp
                w.rhs = (float)add24(mul24(sp3(0.0f - a->w[0], n[0], 0.0f - a->w[2], n[2], 0.0f - a->w[1], n[1]), 100.0f), mul24(r == 0 ? angle : 0.0f, 1000.0f));
                w.soft = j->stiffness;
                w.force = &j->forces[r + 1];
            }
        }
    }
    s.n = (int)s.row.size();
    if (s.n > 0) {
        for (int i = 0; i < s.n; i++) {
            Solver::Row& w = s.row[(size_t)i];
            Body* a = s.bodies[(size_t)w.b0];
            const float* I0 = &s.invI[(size_t)w.b0 * 16];
            // 0x1003504e to 0x100354f4: the x87's, each store and each sum left in the register as the listing has them
            const double i0 = a->inv[3];
            w.JM[0] = mulf(i0, w.J[0]);
            w.JM[1] = mulf(i0, w.J[1]);
            w.JM[2] = mulf(i0, w.J[2]);
            w.JM[3] = w.J[3];
            w.JM[4] = (float)add24(add24(mul24(I0[2], w.J[6]), mul24(I0[1], w.J[5])), mul24(I0[0], w.J[4]));
            w.JM[5] = (float)add24(add24(mul24(I0[6], w.J[6]), mul24(I0[5], w.J[5])), mul24(I0[4], w.J[4]));
            w.JM[6] = (float)add24(add24(mul24(I0[10], w.J[6]), mul24(I0[9], w.J[5])), mul24(I0[8], w.J[4]));
            w.JM[7] = 1.0f;
            // 0x1003515d to 0x100351fa
            float rx = mulf(a->f[0], w.JM[0]);
            const float ry0 = mulf(a->f[1], w.JM[1]), rz0 = mulf(a->f[2], w.JM[2]);
            rx = (float)add24(mul24(a->t[0], w.JM[4]), rx);
            const double ry1 = add24(mul24(a->t[1], w.JM[5]), ry0);
            const double rz1 = add24((float)mul24(a->t[2], w.JM[6]), rz0);
            // 0x100351fe to 0x100352ae
            float dx = mulf(w.J[0], w.JM[0]);
            float dy = mulf(w.J[1], w.JM[1]);
            float dz = mulf(w.J[2], w.JM[2]);
            dx = (float)add24(mul24(w.JM[4], w.J[4]), dx);
            dy = (float)add24(mul24(w.J[5], w.JM[5]), dy);
            dz = (float)add24((float)mul24(w.J[6], w.JM[6]), dz);
            Body* c = s.bodies[(size_t)w.b1];
            const float* I1 = &s.invI[(size_t)w.b1 * 16];
            const double i1 = c->inv[3];
            w.JM[8] = mulf(i1, w.J[8]);
            w.JM[9] = mulf(i1, w.J[9]);
            w.JM[10] = mulf(i1, w.J[10]);
            w.JM[11] = w.J[11];
            w.JM[12] = (float)add24(add24(mul24(I1[2], w.J[14]), mul24(I1[1], w.J[13])), mul24(I1[0], w.J[12]));
            w.JM[13] = (float)add24(add24(mul24(I1[6], w.J[14]), mul24(I1[5], w.J[13])), mul24(I1[4], w.J[12]));
            w.JM[14] = (float)add24(add24(mul24(I1[10], w.J[14]), mul24(I1[9], w.J[13])), mul24(I1[8], w.J[12]));
            w.JM[15] = 1.0f;
            // 0x100353a7 to 0x100353d9
            rx = (float)add24(mul24(c->f[0], w.JM[8]), rx);
            const float ry2 = (float)add24(mul24(c->f[1], w.JM[9]), ry1);
            const double rz2 = add24((float)mul24(c->f[2], w.JM[10]), rz1);
            // 0x100353dd to 0x10035413
            rx = (float)add24(mul24(c->t[0], w.JM[12]), rx);
            const double ry3 = add24(mul24(c->t[1], w.JM[13]), ry2);
            const double rz3 = add24((float)mul24(c->t[2], w.JM[14]), rz2);
            // 0x10035415 to 0x10035490
            dx = (float)add24(mul24(w.J[8], w.JM[8]), dx);
            const double dy1 = add24(mul24(w.J[9], w.JM[9]), dy);
            const double dz1 = add24((float)mul24(w.J[10], w.JM[10]), dz);
            dx = (float)add24(mul24(w.J[12], w.JM[12]), dx);
            dy = (float)add24(mul24(w.JM[13], w.J[13]), dy1);
            dz = (float)add24((float)mul24(w.J[14], w.JM[14]), dz1);
            // 0x100354ac to 0x100354b8
            w.rhs = (float)sub24(w.rhs, add24(add24(rz3, ry3), rx));
            // 0x100354c2 to 0x100354ee
            const double sc = mul24(w.soft, bitsf(0x3a83126f));
            const double diag = add24(add24(dz, dy), dx);
            w.soft = (float)mul24(diag, sc);
            w.invD = (float)div24(1.0f, mul24(add24(sc, 1.0f), diag));
        }
        s.solve();
    }

    // 0x10035540
    int iVar = count;
    // 0x100357c3 to 0x100357d8: count - 1 from an fild, the double 1.1f at 0x10053fc0, the crt's pow, an fstp to a float
    float pw = x87::toFloat(newton_crt::pow(iVar - 1, x87::kStepMxcsr, x87::kStepCw));
    if (5.0f < pw) pw = 5.0f;
    float pw6 = pw * 6.0f;
    Body* head = s.bodies[1];
    integrate(head, dt_);
    auto calm = [&](Body* b) {
        if (!(b->flags & 2)) return false;
        // test ah, 0x41 at 0x10035854 and the rest: a nan is not calm
        if (!(pw6 * b->freeze[0] > (b->f[2] * b->f[2] + b->f[1] * b->f[1]) + b->f[0] * b->f[0])) return false;
        if (!(pw6 * b->freeze[1] > (b->t[2] * b->t[2] + b->t[1] * b->t[1]) + b->t[0] * b->t[0])) return false;
        if (!(pw * b->freeze[2] > (b->v[2] * b->v[2] + b->v[1] * b->v[1]) + b->v[0] * b->v[0])) return false;
        if (!(pw * b->freeze[3] > (b->w[2] * b->w[2] + b->w[1] * b->w[1]) + b->w[0] * b->w[0])) return false;
        return true;
    };
    bool frozen = calm(head);
    head->stamp = mark;
    head->flags |= 1u;
    for (int i = 2; i < iVar; i++) {
        // the transform callback may run scripts that create bodies: this list is the island's own
        Body* b = s.bodies[(size_t)i];
        integrate(b, dt_);
        if (!frozen || !calm(b)) frozen = false;
        b->stamp = mark;
        uint32_t f = b->flags;
        b->flags = f | 1u;
        if (b->inActive) {
            if (!(f & 2)) frozen = false;
            else deactivate(b);
        }
    }
    if (frozen) {
        for (int i = 1; i < iVar; i++) s.bodies[(size_t)i]->flags &= ~1u;
        if ((head->flags & 2) && head->inActive) deactivate(head);
    }
}

// 0x10010ae0
void World::integrate(Body* b, float dt) {
    {
        const float d[15] = {b->m[12], b->m[13], b->v[0], b->v[1], b->f[0], b->f[1], b->q[0], b->q[1], b->q[2], b->q[3], b->w[0], b->w[1], b->w[2], b->t[2], b->m[0]};
        for (float f : d) {
            uint32_t u = x87::x86Nan(fbits(f));
            if (u == 0x80000000u) u = 0;  // the sign of a zero, which nothing reads
            digest = (digest ^ u) * 0x100000001b3ull;
        }
        digestCount++;
    }
    if (trace) {
        std::fprintf(stderr, "phy %d %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x\n", b->slot, fbits(b->m[12]), fbits(b->m[13]),
                     fbits(b->v[0]), fbits(b->v[1]), fbits(b->f[0]), fbits(b->f[1]), fbits(b->q[0]), fbits(b->q[1]), fbits(b->q[2]), fbits(b->q[3]), fbits(b->w[0]),
                     fbits(b->w[1]), fbits(b->w[2]), fbits(b->t[2]), fbits(b->m[0]));
    }
    float im = b->inv[3];
    b->f[0] = (float)mul24(im, b->f[0]);
    b->f[1] = (float)mul24(im, b->f[1]);
    b->f[2] = (float)mul24(im, b->f[2]);
    // 0x10010b39 to 0x10010ba6: two products stay in the register for their fadd, the third goes through a float
    b->v[0] = (float)add24(mul24(dt, b->f[0]), b->v[0]);
    b->v[1] = (float)add24(mul24(dt, b->f[1]), b->v[1]);
    b->v[2] = (float)mul24(dt, b->f[2]) + b->v[2];
    b->m[12] = (float)add24(mul24(dt, b->v[0]), b->m[12]);
    b->m[13] = (float)add24(mul24(dt, b->v[1]), b->m[13]);
    b->m[14] = (float)mul24(dt, b->v[2]) + b->m[14];
    const float* m = b->m;
    // 0x10010ba9 to 0x10010c35: the same for the three sums before the inverse inertia
    const double ta = add24(add24(mul24(b->t[1], m[1]), mul24(m[2], b->t[2])), mul24(b->t[0], m[0]));
    const double te = add24(add24(mul24(m[5], b->t[1]), mul24(m[6], b->t[2])), mul24(m[4], b->t[0]));
    const float tc = (float)add24(add24(mul24(m[9], b->t[1]), mul24(m[10], b->t[2])), mul24(b->t[0], m[8]));
    float a = (float)mul24(ta, b->inv[0]);
    float e = (float)mul24(te, b->inv[1]);
    float c = (float)mul24(tc, b->inv[2]);
    b->t[0] = (float)add24(add24(mul24(a, m[0]), mul24(e, m[4])), mul24(c, m[8]));
    b->t[1] = (float)add24(add24(mul24(e, m[5]), mul24(c, m[9])), mul24(a, m[1]));
    b->t[2] = (float)add24(add24(mul24(e, m[6]), mul24(c, m[10])), mul24(a, m[2]));
    b->t[3] = 1.0f;
    float last = (float)mul24(dt, b->t[2]);
    b->w[0] = (float)add24(mul24(dt, b->t[0]), b->w[0]);
    b->w[1] = (float)add24(mul24(dt, b->t[1]), b->w[1]);
    b->w[2] = last + b->w[2];
    const float deg = bitsf(0x3c8efa2e);
    // 0x10010cfa: the square of the register goes through a float. 0x10010d26: the fcomp reads the sum in the register
    const double lim = mul24(deg, 45.0f);
    const float lim2 = (float)mul24(lim, lim);
    auto spin = [&]() {
        const double l = add24(add24(mul24(b->w[2], b->w[2]), mul24(b->w[1], b->w[1])), mul24(b->w[0], b->w[0]));
        return mul24(mul24(l, dt), dt);
    };
    while ((double)lim2 < spin()) {
        b->w[0] = (float)mul24(b->w[0], bitsf(0x3f4ccccd));
        b->w[1] = (float)mul24(b->w[1], bitsf(0x3f4ccccd));
        b->w[2] = (float)mul24(b->w[2], bitsf(0x3f4ccccd));
    }
    const float k = bitsf(0x3f866666);
    // 0x10010da8 to 0x10010e2a, the third sum through a float again
    const double wxs = add24(add24(mul24(m[2], b->w[2]), mul24(b->w[1], m[1])), mul24(b->w[0], m[0]));
    const double wys = add24(add24(mul24(m[6], b->w[2]), mul24(m[5], b->w[1])), mul24(b->w[0], m[4]));
    const float wzs = (float)add24(add24(mul24(m[10], b->w[2]), mul24(m[9], b->w[1])), mul24(m[8], b->w[0]));
    float wx = (float)mul24(wxs, k);
    float wy = (float)mul24(wys, k);
    float wz = (float)mul24(wzs, k);
    // 0x10010e52 to 0x10010e6a: the fcompp reads the sum and the square in the register, the root takes the sum's float
    const double s2r = add24(add24(mul24(wz, wz), mul24(wy, wy)), mul24(wx, wx));
    const float s2 = (float)s2r;
    const double small = mul24(deg, bitsf(0x3c4ccccd));
    if (mul24(small, small) < s2r) {
        // 0x10010e84 to 0x10010ed7: the register goes on from the axis to the angle
        const double inv = invSqrtRegister(s2);
        float ax = (float)mul24(wx, inv), ay = (float)mul24(wy, inv), az = (float)mul24(wz, inv);
        // 0x1001b490: the x87's fsin and fcos of half the angle, at 24 bits
        float ang = (float)mul24(mul24(inv, s2), dt);
        float half = ang * 0.5f;
        // precision control does not touch fsin and fcos: only the fmul after rounds to 24 bits
        float co = x87::toFloat(x87::fcos(half));
        const x87::DD si = x87::fsin(half);
        float dq[4] = {x87::fmul24(si, ax), x87::fmul24(si, ay), x87::fmul24(si, az), co};
        // 0x1000fff0 with the rotation on the left of the body's
        float* q = b->q;
        // all four sums in the register until the fstps at 0x10010068
        float n3 = (float)sub24(sub24(sub24(mul24(q[3], dq[3]), mul24(q[0], dq[0])), mul24(q[1], dq[1])), mul24(dq[2], q[2]));
        float n0 = (float)add24(mul24(q[1], dq[2]), sub24(add24(mul24(q[3], dq[0]), mul24(dq[3], q[0])), mul24(dq[1], q[2])));
        float n1 = (float)sub24(add24(add24(mul24(q[3], dq[1]), mul24(q[1], dq[3])), mul24(dq[0], q[2])), mul24(dq[2], q[0]));
        float n2 = (float)add24(add24(sub24(mul24(dq[3], q[2]), mul24(q[1], dq[0])), mul24(dq[2], q[3])), mul24(dq[1], q[0]));
        q[0] = n0;
        q[1] = n1;
        q[2] = n2;
        q[3] = n3;
        // 0x10010f2d: the fstp ends the sum
        float sum = (float)add24(add24(add24(mul24(q[3], q[3]), mul24(q[2], q[2])), mul24(q[1], q[1])), mul24(q[0], q[0]));
        // 0x10010f3b to 0x10010f57: the fmuls read the register
        const double qi = invSqrtRegister(sum);
        q[3] = (float)mul24(qi, q[3]);
        q[0] = (float)mul24(qi, q[0]);
        q[1] = (float)mul24(qi, q[1]);
        q[2] = (float)mul24(qi, q[2]);
        float pos[3] = {b->m[12], b->m[13], b->m[14]};
        matrixOf(q, pos, b->m);
    }
    // 0x10002670: the tree has no callback at +0x168. it has no mass, so it never gets here either
    if (b->shape != Shape::Tree) {
        callbacks++;
        if (onTransform) onTransform(b);
    }
    updateAABB(b);
}

BoxEdgeRow boxEdgeRow(int i) { return boxEdgeRowOf(i); }

}
