// riwc Sekai.dll, ode: the colliders no riwc script reaches, ported 1:1 all the same (box-plane, the
// ccylinder, ray and transform colliders, trimesh-ray). each is only stored into the colliders table
// by fn_1000c2f0 0x1000c2f0: no plane, ccylinder, ray or transform is ever created in riwc (the only
// geoms are spheres, boxes and trimeshes). the expressions follow
// the rea listings' x87 order; the compares keep the listings' flag tests (a nan sets c0, c2 and c3).
#include "sekai/num.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

#include "ode/ode.h"
#include "ode/opcode_seam.h"
#include "ode/x87.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::riwc::ode {
BLOOMOO_NUM_BEGIN

namespace {
// the contact i of a contact array with the byte stride skip
S_cgeom50* contactAt(S_cgeom50* c, int skip, int i) {
    return reinterpret_cast<S_cgeom50*>(reinterpret_cast<uint8_t*>(c) + (ptrdiff_t)skip * i);
}
// an opcode seam member trimesh-ray needs; unset fails loudly
template <class T>
T seam(T v, const char* what) {
    if (!v) {
        std::fprintf(stderr, "riwc ode: the OPCODE seam has no %s\n", what);
        std::abort();
    }
    return v;
}
}  // namespace

// 0x10011200: box-plane (unreachable in riwc: only stored into colliders[1][4] and [4][1] by
// fn_1000c2f0 0x1000c2f0, and no plane is created). from its rea listing 0x10011200..0x10011941:
// the deepest corner first, then up to two more along the box axes of the smallest |A|
int fn_10011200(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    if (skip < 0x50) fn_1001ac70();
    if (o1->type != 1) fn_1001ac70();
    if (o2->type != 4) fn_1001ac70();
    contact->g1 = o1;
    contact->g2 = o2;
    const dR* R = o1->R;
    const dR* p = o1->pos;
    const dR* side = static_cast<S_box88*>(o1)->side;
    const dR* n = static_cast<S_plane88*>(o2)->p;
    const dR A1 = ((R[8] * n[2] + n[0] * R[0]) + R[4] * n[1]) * side[0];
    const dR A2 = ((R[5] * n[1] + R[9] * n[2]) + R[1] * n[0]) * side[1];
    const dR A3 = ((R[6] * n[1] + R[10] * n[2]) + R[2] * n[0]) * side[2];
    const dR B1 = num::fabs(A1);
    const dR B2 = num::fabs(A2);
    const dR B3 = num::fabs(A3);
    dR depth = (((B3 + B2) + B1) * 0.5 + n[3]) - ((p[1] * n[1] + p[2] * n[2]) + p[0] * n[0]);
    if (x87::lt(depth, 0.0)) return 0;
    // the low 16 bits of flags, clamped to 1..3
    int maxc = flags & 0xffff;
    if (maxc < 1) {
        maxc = 1;
    } else if (maxc > 3) {
        maxc = 3;
    }
    // the deepest corner: cx stays on the x87 stack, cy and cz in [esp+0x58], [esp+0x60]
    dR cx = p[0];
    dR cy = p[1];
    dR cz = p[2];
    if (!x87::le(A1, 0.0)) {
        cx = cx - (side[0] * R[0]) * 0.5;
        cy = cy - (side[0] * R[4]) * 0.5;
        cz = cz - (R[8] * side[0]) * 0.5;
    } else {
        cx = cx + (side[0] * R[0]) * 0.5;
        cy = cy + (side[0] * R[4]) * 0.5;
        cz = cz + (R[8] * side[0]) * 0.5;
    }
    if (!x87::le(A2, 0.0)) {
        cx = cx - (side[1] * R[1]) * 0.5;
        cy = cy - (side[1] * R[5]) * 0.5;
        cz = cz - (R[9] * side[1]) * 0.5;
    } else {
        cx = cx + (side[1] * R[1]) * 0.5;
        cy = cy + (side[1] * R[5]) * 0.5;
        cz = cz + (R[9] * side[1]) * 0.5;
    }
    if (!x87::le(A3, 0.0)) {
        cx = cx - (side[2] * R[2]) * 0.5;
        cy = cy - (side[2] * R[6]) * 0.5;
        cz = cz - (R[10] * side[2]) * 0.5;
    } else {
        cx = cx + (side[2] * R[2]) * 0.5;
        cy = cy + (side[2] * R[6]) * 0.5;
        cz = cz + (R[10] * side[2]) * 0.5;
    }
    contact->pos[0] = cx;
    contact->pos[1] = cy;
    contact->pos[2] = cz;
    contact->normal[0] = n[0];
    contact->normal[1] = n[1];
    contact->normal[2] = n[2];
    contact->depth = depth;
    int ret = 1;
    S_cgeom50* c2 = contactAt(contact, skip, 1);
    S_cgeom50* c3 = contactAt(contact, skip, 2);
    // a further contact along box axis k: the corner moved by side[k] times column k of R, towards
    // the plane when A[k] > 0
    auto along = [&](S_cgeom50* c, int k, dR A) {
        const dR tx = side[k] * R[k];
        if (!x87::le(A, 0.0)) {
            c->pos[0] = tx + cx;
            c->pos[1] = side[k] * R[4 + k] + cy;
            c->pos[2] = R[8 + k] * side[k] + cz;
        } else {
            c->pos[0] = cx - tx;
            c->pos[1] = cy - side[k] * R[4 + k];
            c->pos[2] = cz - R[8 + k] * side[k];
        }
    };
    dR d = 0.0;
    if (maxc == 1) goto done;
    c2->normal[0] = n[0];
    c2->normal[1] = n[1];
    c2->normal[2] = n[2];
    if (maxc == 3) {
        c3->normal[0] = n[0];
        c3->normal[1] = n[1];
        c3->normal[2] = n[2];
    }
    // 0x100115b7: the second contact along the axis of the smallest |A|
    if (!x87::lt(B1, B2)) goto L116cc;
    if (x87::lt(B3, B1)) goto L116db;
    // 0x100115dd: axis 1
    d = depth - B1;
    if (x87::lt(d, 0.0)) goto done;
    along(c2, 0, A1);
    c2->depth = d;
    ret = 2;
    if (maxc == 2) goto done;
    if (x87::lt(B2, B3)) goto L11773;
    goto L11674;
L116cc:
    if (!x87::lt(B3, B2)) goto L117e7;
L116db:
    // axis 3
    d = depth - B3;
    if (x87::lt(d, 0.0)) goto done;
    along(c2, 2, A3);
    c2->depth = d;
    ret = 2;
    if (maxc == 2) goto done;
    if (x87::lt(B1, B2)) goto L1187f;
    goto L11773;
L117e7:
    // axis 2
    d = depth - B2;
    if (x87::lt(d, 0.0)) goto done;
    along(c2, 1, A2);
    c2->depth = d;
    ret = 2;
    if (maxc == 2) goto done;
    if (!x87::lt(B1, B3)) goto L11674;
    goto L1187f;
L11674:
    // the third contact, axis 3
    d = d - B3;
    depth = d;
    if (x87::lt(d, 0.0)) goto done;
    along(c3, 2, A3);
    goto third;
L11773:
    // axis 2
    d = d - B2;
    depth = d;
    if (x87::lt(d, 0.0)) goto done;
    along(c3, 1, A2);
    goto third;
L1187f:
    // axis 1
    d = d - B1;
    depth = d;
    if (x87::lt(d, 0.0)) goto done;
    along(c3, 0, A1);
third:
    c3->depth = depth;
    ret = 3;
done:
    // 0x10011922: g1 and g2 of every contact returned
    for (int i = 0; i < ret; i++) {
        S_cgeom50* c = contactAt(contact, skip, i);
        c->g1 = o1;
        c->g2 = o2;
    }
    return ret;
}

// 0x10011950: ccylinder-sphere (unreachable in riwc: only stored into colliders[2][0] and [0][2] by
// fn_1000c2f0 0x1000c2f0, and no ccylinder is created). the point of the axis segment nearest the
// sphere, then the two spheres of 0x10020430, whose eax it returns (rea listing 0x10011950..0x10011a73)
int fn_10011950(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    if (skip < 0x50) fn_1001ac70();
    if (o1->type != 2) fn_1001ac70();
    if (o2->type != 0) fn_1001ac70();
    contact->g1 = o1;
    contact->g2 = o2;
    const dR* sp = o2->pos;
    const dR* cp = o1->pos;
    const dR* R = o1->R;
    dR alpha = ((sp[1] - cp[1]) * R[6] + (sp[2] - cp[2]) * R[10]) + (sp[0] - cp[0]) * R[2];
    const dR lz2 = static_cast<S_ccyl78*>(o1)->lz * 0.5;
    if (!x87::le(alpha, lz2)) alpha = lz2;
    if (x87::lt(alpha, -lz2)) alpha = -lz2;
    dR a[3];
    a[0] = alpha * R[2] + cp[0];
    a[1] = alpha * R[6] + cp[1];
    a[2] = alpha * R[10] + cp[2];
    return fn_10020430(a, static_cast<S_ccyl78*>(o1)->radius, sp, static_cast<S_sphere70*>(o2)->radius, contact);
}

// 0x10020e60: the points of a segment p1..p2 and a box nearest each other, into lret and bret
// (unreachable in riwc: its only caller is 0x10011a80, unreachable). from its rea listing
// 0x10020e60..0x10021320
void fn_10020e60(const dR* p1, const dR* p2, const dR* c, const dR* R, const dR* side,
                 dR* lret, dR* bret) {
    dR s[3], v[3], sign[3], v2[3], h[3], tanchor[3], vw[3];
    int region[3];
    {
        const dR dx = p1[0] - c[0];
        const dR dy = p1[1] - c[1];
        const dR dz = p1[2] - c[2];
        s[0] = (dz * R[8] + dy * R[4]) + dx * R[0];
        s[1] = (dz * R[9] + dy * R[5]) + dx * R[1];
        s[2] = (dz * R[10] + dy * R[6]) + dx * R[2];
    }
    vw[0] = p2[0] - p1[0];
    vw[1] = p2[1] - p1[1];
    vw[2] = p2[2] - p1[2];
    v[0] = (vw[2] * R[8] + vw[1] * R[4]) + vw[0] * R[0];
    v[1] = (vw[2] * R[9] + vw[1] * R[5]) + vw[0] * R[1];
    v[2] = (vw[2] * R[10] + vw[1] * R[6]) + vw[0] * R[2];
    // 0x10020f47: flip the line so every v[i] is >= 0 (a nan is flipped too)
    for (int i = 0; i < 3; i++) {
        if (x87::lt(v[i], 0.0)) {
            s[i] = -s[i];
            v[i] = -v[i];
            sign[i] = -1.0;
        } else {
            sign[i] = 1.0;
        }
    }
    v2[0] = v[0] * v[0];
    v2[1] = v[1] * v[1];
    v2[2] = v[2] * v[2];
    h[0] = side[0] * 0.5;
    h[1] = side[1] * 0.5;
    h[2] = side[2] * 0.5;
    // 0x10021007: the region of each axis and the t where it changes
    for (int i = 0; i < 3; i++) {
        if (!x87::le(v[i], 0.0)) {
            const dR mh = -h[i];
            dR b;
            if (!x87::le(mh, s[i])) {
                region[i] = -1;
                b = mh;
            } else if (!x87::le(s[i], h[i])) {
                region[i] = 1;
                b = h[i];
            } else {
                region[i] = 0;
                b = h[i];
            }
            tanchor[i] = (b - s[i]) / v[i];
        } else {
            region[i] = 0;
            tanchor[i] = 2.0;
        }
    }
    // 0x1002109b: the derivative at t = 0
    dR t = 0.0;
    dR dd2dt = 0.0;
    for (int i = 0; i < 3; i++) dd2dt = dd2dt - (region[i] != 0 ? v2[i] : 0.0) * tanchor[i];
    if (x87::lt(dd2dt, 0.0)) {
        for (;;) {
            // 0x100210f7: the next t
            dR nextt = 1.0;
            for (int i = 0; i < 3; i++) {
                if (!x87::le(tanchor[i], t) && x87::lt(tanchor[i], 1.0) && !x87::le(nextt, tanchor[i]))
                    nextt = tanchor[i];
            }
            dR nextdd2dt = 0.0;
            for (int i = 0; i < 3; i++) {
                const dR k = region[i] != 0 ? v2[i] : 0.0;
                nextdd2dt = nextdd2dt + (nextt - tanchor[i]) * k;
            }
            if (!x87::lt(nextdd2dt, 0.0)) {
                // 0x100211dd: the zero between t and nextt
                t = t - dd2dt / ((nextdd2dt - dd2dt) / (nextt - t));
                break;
            }
            // 0x10021182: the axes that change region at nextt (c3, so also when unordered)
            for (int i = 0; i < 3; i++) {
                if (x87::eq(tanchor[i], nextt)) {
                    tanchor[i] = (h[i] - s[i]) / v[i];
                    region[i]++;
                }
            }
            t = nextt;
            dd2dt = nextdd2dt;
            if (!x87::lt(nextt, 1.0)) {
                t = 1.0;
                break;
            }
        }
    }
    // 0x10021207
    for (int i = 0; i < 3; i++) lret[i] = t * vw[i] + p1[i];
    dR b[3];
    for (int i = 0; i < 3; i++) {
        dR tmp = (t * v[i] + s[i]) * sign[i];
        const dR mh = -h[i];
        if (x87::lt(tmp, mh)) {
            tmp = mh;
        } else if (!x87::le(tmp, h[i])) {
            tmp = h[i];
        }
        b[i] = tmp;
    }
    dR sw[3];
    sw[0] = (b[0] * R[0] + b[1] * R[1]) + b[2] * R[2];
    sw[1] = (b[2] * R[6] + b[1] * R[5]) + b[0] * R[4];
    sw[2] = (b[2] * R[10] + b[1] * R[9]) + b[0] * R[8];
    for (int i = 0; i < 3; i++) bret[i] = c[i] + sw[i];
}

// 0x10011a80: ccylinder-box (unreachable in riwc: only stored into colliders[2][1] and [1][2] by
// fn_1000c5a0 0x1000c5a0 from fn_1000c2f0 0x1000c2f0). the nearest points of the axis segment and
// the box, then 0x10020430 with a zero radius for the box point; returns its eax (rea listing
// 0x10011a80..0x10011bad)
int fn_10011a80(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    if (skip < 0x50) fn_1001ac70();
    if (o1->type != 2) fn_1001ac70();
    if (o2->type != 1) fn_1001ac70();
    contact->g1 = o1;
    contact->g2 = o2;
    const dR clen = static_cast<S_ccyl78*>(o1)->lz * 0.5;
    const dR* R = o1->R;
    const dR* cp = o1->pos;
    dR p1[3], p2[3];
    p1[0] = clen * R[2] + cp[0];
    p1[1] = clen * R[6] + cp[1];
    p1[2] = clen * R[10] + cp[2];
    p2[0] = cp[0] - clen * R[2];
    p2[1] = cp[1] - clen * R[6];
    p2[2] = cp[2] - clen * R[10];
    const dR radius = static_cast<S_ccyl78*>(o1)->radius;
    dR pl[4], pb[4];
    fn_10020e60(p1, p2, o2->pos, o2->R, static_cast<S_box88*>(o2)->side, pl, pb);
    return fn_10020430(pl, radius, pb, 0.0, contact);
}

// 0x10020640: the points of two segments a1..a2 and b1..b2 nearest each other, into cp1 and cp2
// (unreachable in riwc: its only caller is 0x10011bb0, unreachable). from its rea listing
// 0x10020640..0x10020e52; every test is the listing's flag test
void fn_10020640(const dR* a1, const dR* a2, const dR* b1, const dR* b2, dR* cp1,
                 dR* cp2) {
    auto copy3 = [](dR* d, const dR* s) {
        d[0] = s[0];
        d[1] = s[1];
        d[2] = s[2];
    };
    dR la[3], lb[3];
    la[0] = a2[0] - a1[0];
    la[1] = a2[1] - a1[1];
    la[2] = a2[2] - a1[2];
    lb[0] = b2[0] - b1[0];
    lb[1] = b2[1] - b1[1];
    lb[2] = b2[2] - b1[2];
    // the four end point pairs
    dR q1[3], q2[3], q3[3], q4[3];
    q1[0] = b1[0] - a1[0];
    q1[1] = b1[1] - a1[1];
    q1[2] = b1[2] - a1[2];
    const dR da1 = (q1[2] * la[2] + q1[1] * la[1]) + q1[0] * la[0];
    const dR db1 = (q1[2] * lb[2] + q1[1] * lb[1]) + q1[0] * lb[0];
    if (!(!x87::le(da1, 0.0) || x87::lt(db1, 0.0))) {
        copy3(cp1, a1);
        copy3(cp2, b1);
        return;
    }
    q2[0] = b2[0] - a1[0];
    q2[1] = b2[1] - a1[1];
    q2[2] = b2[2] - a1[2];
    const dR da2 = (q2[2] * la[2] + q2[1] * la[1]) + q2[0] * la[0];
    const dR db2 = (q2[2] * lb[2] + q2[1] * lb[1]) + q2[0] * lb[0];
    if (x87::le(da2, 0.0) && x87::le(db2, 0.0)) {
        copy3(cp1, a1);
        copy3(cp2, b2);
        return;
    }
    q3[0] = b1[0] - a2[0];
    q3[1] = b1[1] - a2[1];
    q3[2] = b1[2] - a2[2];
    const dR da3 = (q3[2] * la[2] + q3[1] * la[1]) + q3[0] * la[0];
    const dR db3 = (q3[2] * lb[2] + q3[1] * lb[1]) + q3[0] * lb[0];
    if (!x87::lt(da3, 0.0) && !x87::lt(db3, 0.0)) {
        copy3(cp1, a2);
        copy3(cp2, b1);
        return;
    }
    q4[0] = b2[0] - a2[0];
    q4[1] = b2[1] - a2[1];
    q4[2] = b2[2] - a2[2];
    const dR da4 = (q4[2] * la[2] + q4[1] * la[1]) + q4[0] * la[0];
    const dR db4 = (q4[2] * lb[2] + q4[1] * lb[1]) + q4[0] * lb[0];
    if (!x87::lt(da4, 0.0) && x87::le(db4, 0.0)) {
        copy3(cp1, a2);
        copy3(cp2, b2);
        return;
    }
    // 0x10020974: the edges against the end points
    const dR la2 = (la[2] * la[2] + la[1] * la[1]) + la[0] * la[0];
    if (!x87::lt(da1, 0.0) && x87::le(da3, 0.0)) {
        const dR k = da1 / la2;
        dR t[3], r[3];
        t[0] = k * la[0];
        r[0] = q1[0] - t[0];
        t[1] = k * la[1];
        r[1] = q1[1] - t[1];
        t[2] = k * la[2];
        r[2] = q1[2] - t[2];
        if (!x87::lt((r[2] * lb[2] + r[1] * lb[1]) + r[0] * lb[0], 0.0)) {
            cp1[0] = t[0] + a1[0];
            cp1[1] = t[1] + a1[1];
            cp1[2] = t[2] + a1[2];
            copy3(cp2, b1);
            return;
        }
    }
    if (!x87::lt(da2, 0.0) && x87::le(da4, 0.0)) {
        const dR k = da2 / la2;
        dR t[3], r[3];
        t[0] = k * la[0];
        r[0] = q2[0] - t[0];
        t[1] = k * la[1];
        r[1] = q2[1] - t[1];
        t[2] = k * la[2];
        r[2] = q2[2] - t[2];
        if (x87::le((r[2] * lb[2] + r[1] * lb[1]) + r[0] * lb[0], 0.0)) {
            cp1[0] = t[0] + a1[0];
            cp1[1] = t[1] + a1[1];
            cp1[2] = t[2] + a1[2];
            copy3(cp2, b2);
            return;
        }
    }
    const dR lb2 = (lb[2] * lb[2] + lb[1] * lb[1]) + lb[0] * lb[0];
    if (x87::le(db1, 0.0) && !x87::lt(db2, 0.0)) {
        const dR k = -(db1 / lb2);
        dR t[3], r[3];
        t[0] = k * lb[0];
        r[0] = -q1[0] - t[0];
        t[1] = k * lb[1];
        r[1] = -q1[1] - t[1];
        t[2] = k * lb[2];
        r[2] = -q1[2] - t[2];
        if (!x87::lt((r[2] * la[2] + r[1] * la[1]) + r[0] * la[0], 0.0)) {
            copy3(cp1, a1);
            cp2[0] = t[0] + b1[0];
            cp2[1] = t[1] + b1[1];
            cp2[2] = t[2] + b1[2];
            return;
        }
    }
    if (x87::le(db3, 0.0) && !x87::lt(db4, 0.0)) {
        const dR k = -(db3 / lb2);
        dR t[3], r[3];
        t[0] = k * lb[0];
        r[0] = -q3[0] - t[0];
        t[1] = k * lb[1];
        r[1] = -q3[1] - t[1];
        t[2] = k * lb[2];
        r[2] = -q3[2] - t[2];
        if (x87::le((r[2] * la[2] + r[1] * la[1]) + r[0] * la[0], 0.0)) {
            copy3(cp1, a2);
            cp2[0] = t[0] + b1[0];
            cp2[1] = t[1] + b1[1];
            cp2[2] = t[2] + b1[2];
            return;
        }
    }
    // 0x10020d3f: the inner points
    const dR lab = (lb[2] * la[2] + lb[1] * la[1]) + lb[0] * la[0];
    dR det = lb2 * la2 - lab * lab;
    if (x87::le(det, 0.0)) {
        // parallel
        copy3(cp1, a1);
        copy3(cp2, b1);
        return;
    }
    det = 1.0 / det;
    const dR alpha = (lb2 * da1 - lab * db1) * det;
    const dR beta = (lab * da1 - la2 * db1) * det;
    cp1[0] = alpha * la[0] + a1[0];
    cp1[1] = alpha * la[1] + a1[1];
    cp1[2] = alpha * la[2] + a1[2];
    cp2[0] = beta * lb[0] + b1[0];
    cp2[1] = beta * lb[1] + b1[1];
    cp2[2] = beta * lb[2] + b1[2];
}

// 0x10011bb0: ccylinder-ccylinder (unreachable in riwc: only stored into colliders[2][2] by
// fn_1000c5a0 0x1000c5a0 from fn_1000c2f0 0x1000c2f0). near parallel axes (1 - k*k < 1e-5) give
// one or two contacts on the overlap of the axes, else the nearest points of the two axis segments;
// the spheres of 0x10020430 at those points (rea listing 0x10011bb0..0x10012104)
int fn_10011bb0(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    if (skip < 0x50) fn_1001ac70();
    if (o1->type != 2) fn_1001ac70();
    if (o2->type != 2) fn_1001ac70();
    contact->g1 = o1;
    contact->g2 = o2;
    const dR* pos1 = o1->pos;
    const dR* pos2 = o2->pos;
    const dR lz1 = static_cast<S_ccyl78*>(o1)->lz * 0.5;
    const dR lz2 = static_cast<S_ccyl78*>(o2)->lz * 0.5;
    const dR r1 = static_cast<S_ccyl78*>(o1)->radius;
    const dR r2 = static_cast<S_ccyl78*>(o2)->radius;
    const dR axis1[3] = {o1->R[2], o1->R[6], o1->R[10]};
    dR axis2[3] = {o2->R[2], o2->R[6], o2->R[10]};
    dR k = (axis2[2] * axis1[2] + axis2[1] * axis1[1]) + axis2[0] * axis1[0];
    dR c1[4], c2[4];
    if (x87::lt(1.0 - k * k, 1e-5)) {
        // 0x10011ce0: the axes are parallel
        if (x87::lt(k, 0.0)) {
            axis2[0] = -axis2[0];
            axis2[1] = -axis2[1];
            axis2[2] = -axis2[2];
        }
        dR q[3];
        q[0] = pos1[0] - pos2[0];
        q[1] = pos1[1] - pos2[1];
        q[2] = pos1[2] - pos2[2];
        k = (q[2] * axis1[2] + q[1] * axis1[1]) + q[0] * axis1[0];
        dR a1 = -lz2 - k;
        dR a2 = lz2 - k;
        if (!x87::le(-lz1, a1)) a1 = -lz1;
        if (x87::lt(lz1, a2)) a2 = lz1;
        if (x87::le(a1, a2)) {
            // 0x10011dcc: two contacts on the overlap when asked for and it has a length
            if ((flags & 0xffff) >= 2 && x87::lt(a1, a2)) {
                for (int i = 0; i < 3; i++) c1[i] = a1 * axis1[i] + pos1[i];
                const dR m1 = a1 + k;
                for (int i = 0; i < 3; i++) c2[i] = m1 * axis2[i] + pos2[i];
                if (fn_10020430(c1, r1, c2, r2, contact) != 0) {
                    for (int i = 0; i < 3; i++) c1[i] = a2 * axis1[i] + pos1[i];
                    const dR m2 = a2 + k;
                    for (int i = 0; i < 3; i++) c2[i] = m2 * axis2[i] + pos2[i];
                    S_cgeom50* second = contactAt(contact, skip, 1);
                    if (fn_10020430(c1, r1, c2, r2, second) != 0) {
                        second->g2 = o2;
                        second->g1 = o1;
                        return 2;
                    }
                }
            }
            // 0x10011f2b: one contact at the middle of the overlap
            const dR mid = (a2 + a1) * 0.5;
            const dR m = mid + k;
            for (int i = 0; i < 3; i++) c1[i] = mid * axis1[i] + pos1[i];
            for (int i = 0; i < 3; i++) c2[i] = m * axis2[i] + pos2[i];
            return fn_10020430(c1, r1, c2, r2, contact);
        }
    }
    // 0x10011fd1: the nearest points of the two axis segments (axis2 as flipped above)
    dR s1a[3], s1b[3], s2a[3], s2b[3], t[3];
    for (int i = 0; i < 3; i++) {
        t[i] = axis1[i] * lz1;
        s1a[i] = t[i] + pos1[i];
    }
    for (int i = 0; i < 3; i++) s1b[i] = pos1[i] - t[i];
    for (int i = 0; i < 3; i++) {
        t[i] = axis2[i] * lz2;
        s2a[i] = t[i] + pos2[i];
    }
    for (int i = 0; i < 3; i++) s2b[i] = pos2[i] - t[i];
    fn_10020640(s1a, s1b, s2a, s2b, c1, c2);
    return fn_10020430(c1, r1, c2, r2, contact);
}

// 0x10012110: ccylinder-plane (unreachable in riwc: only stored into colliders[2][4] and [4][2] by
// fn_1000c5a0 0x1000c5a0 from fn_1000c2f0 0x1000c2f0, and neither class is created). the cap
// centre deeper under the plane, then the other one when two contacts are asked for (rea listing
// 0x10012110..0x10012388). g1 and g2 are set only on the contacts returned
int fn_10012110(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    if (skip < 0x50) fn_1001ac70();
    if (o1->type != 2) fn_1001ac70();
    if (o2->type != 4) fn_1001ac70();
    const dR* R = o1->R;
    const dR* n = static_cast<S_plane88*>(o2)->p;
    const dR lz = static_cast<S_ccyl78*>(o1)->lz;
    const dR radius = static_cast<S_ccyl78*>(o1)->radius;
    const dR sign = x87::le((R[10] * n[2] + R[6] * n[1]) + n[0] * R[2], 0.0) ? 1.0 : -1.0;
    const dR* pos = o1->pos;
    dR p[3];
    p[0] = ((sign * R[2]) * lz) * 0.5 + pos[0];
    p[1] = ((sign * R[6]) * lz) * 0.5 + pos[1];
    p[2] = ((sign * R[10]) * lz) * 0.5 + pos[2];
    const dR depth = (n[3] - ((p[2] * n[2] + p[1] * n[1]) + p[0] * n[0])) + radius;
    if (x87::lt(depth, 0.0)) return 0;
    contact->normal[0] = n[0];
    contact->normal[1] = n[1];
    contact->normal[2] = n[2];
    contact->pos[0] = p[0] - n[0] * radius;
    contact->pos[1] = p[1] - n[1] * radius;
    contact->pos[2] = p[2] - n[2] * radius;
    contact->depth = depth;
    int ret = 1;
    if ((flags & 0xffff) >= 2) {
        p[0] = pos[0] - ((sign * R[2]) * lz) * 0.5;
        p[1] = pos[1] - ((sign * R[6]) * lz) * 0.5;
        p[2] = pos[2] - ((sign * R[10]) * lz) * 0.5;
        const dR depth2 = (n[3] - ((p[2] * n[2] + p[1] * n[1]) + p[0] * n[0])) + radius;
        if (!x87::lt(depth2, 0.0)) {
            S_cgeom50* c = contactAt(contact, skip, 1);
            c->normal[0] = n[0];
            c->normal[1] = n[1];
            c->normal[2] = n[2];
            c->pos[0] = p[0] - n[0] * radius;
            c->pos[1] = p[1] - n[1] * radius;
            c->pos[2] = p[2] - n[2] * radius;
            c->depth = depth2;
            ret = 2;
        }
    }
    // 0x1001236d
    for (int i = 0; i < ret; i++) {
        S_cgeom50* c = contactAt(contact, skip, i);
        c->g1 = o1;
        c->g2 = o2;
    }
    return ret;
}

// 0x10012420: a ray against a sphere at centre with radius (unreachable in riwc: its callers
// 0x10012390 and 0x100129c0 are unreachable). mode 0 takes the near hit, else the far one when the
// start is outside; the normal points out of the sphere, or in when the start is inside or mode is
// set (rea listing 0x10012420..0x100125e7)
static int fn_10012420(S_geom68* ray, const dR* centre, dR radius, S_cgeom50* contact, int mode) {
    const dR* pos = ray->pos;
    const dR* R = ray->R;
    const dR q0 = pos[0] - centre[0];
    const dR q1 = pos[1] - centre[1];
    const dR q2 = pos[2] - centre[2];
    const dR B = (q2 * R[10] + q1 * R[6]) + q0 * R[2];
    const dR C = ((q2 * q2 + q1 * q1) + q0 * q0) - radius * radius;
    dR k = B * B - C;
    if (x87::lt(k, 0.0)) return 0;
    k = num::sqrt(k);
    dR alpha;
    if (mode != 0 && !x87::lt(C, 0.0)) {
        alpha = k - B;
        if (x87::lt(alpha, 0.0)) return 0;
    } else {
        alpha = -B - k;
        if (x87::lt(alpha, 0.0)) {
            alpha = k - B;
            if (x87::lt(alpha, 0.0)) return 0;
        }
    }
    if (!x87::le(alpha, static_cast<S_ray70*>(ray)->length)) return 0;
    contact->pos[0] = alpha * R[2] + pos[0];
    contact->pos[1] = alpha * ray->R[6] + ray->pos[1];
    contact->pos[2] = alpha * ray->R[10] + ray->pos[2];
    int nsign;
    if (x87::lt(C, 0.0) || mode != 0) {
        nsign = -1;
    } else {
        nsign = 1;
    }
    const dR s = (dR)nsign;
    contact->normal[0] = (contact->pos[0] - centre[0]) * s;
    contact->normal[1] = (contact->pos[1] - centre[1]) * s;
    contact->normal[2] = (contact->pos[2] - centre[2]) * s;
    fn_1000e000(contact->normal);
    contact->depth = alpha;
    return 1;
}

// 0x10012390: ray-sphere (unreachable in riwc: only stored into colliders[5][0] by fn_1000c5a0
// 0x1000c5a0 from fn_1000c2f0 0x1000c2f0, and the dll has no ray create function). returns the eax
// of 0x10012420 (rea listing 0x10012390..0x1001241d)
int fn_10012390(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    if (skip < 0x50) fn_1001ac70();
    if (o1->type != 5) fn_1001ac70();
    if (o2->type != 0) fn_1001ac70();
    contact->g1 = o1;
    contact->g2 = o2;
    return fn_10012420(o1, o2->pos, static_cast<S_sphere70*>(o2)->radius, contact, 0);
}

// 0x100125f0: ray-box (unreachable in riwc: only stored into colliders[5][1] by fn_1000c5a0
// 0x1000c5a0 from fn_1000c2f0 0x1000c2f0, and no ray is created). the slab test in the box frame
// (rea listing 0x100125f0..0x100129bb)
int fn_100125f0(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    if (skip < 0x50) fn_1001ac70();
    if (o1->type != 5) fn_1001ac70();
    if (o2->type != 1) fn_1001ac70();
    contact->g1 = o1;
    contact->g2 = o2;
    const dR* rp = o1->pos;
    const dR* bp = o2->pos;
    const dR* bR = o2->R;
    const dR* rR = o1->R;
    dR s[3], v[3], sign[3], h[3];
    {
        const dR dx = rp[0] - bp[0];
        const dR dy = rp[1] - bp[1];
        const dR dz = rp[2] - bp[2];
        s[0] = (dz * bR[8] + dy * bR[4]) + dx * bR[0];
        s[1] = (dz * bR[9] + dy * bR[5]) + dx * bR[1];
        s[2] = (dz * bR[10] + dy * bR[6]) + dx * bR[2];
        const dR x = rR[2];
        const dR y = rR[6];
        const dR z = rR[10];
        v[0] = (z * bR[8] + y * bR[4]) + x * bR[0];
        v[1] = (z * bR[9] + y * bR[5]) + x * bR[1];
        v[2] = (z * bR[10] + y * bR[6]) + x * bR[2];
    }
    // 0x1001271a: flip so every v[i] is >= 0; sign is the box face normal's sign along i
    for (int i = 0; i < 3; i++) {
        if (x87::lt(v[i], 0.0)) {
            s[i] = -s[i];
            v[i] = -v[i];
            sign[i] = 1.0;
        } else {
            sign[i] = -1.0;
        }
    }
    const dR* side = static_cast<S_box88*>(o2)->side;
    h[0] = side[0] * 0.5;
    h[1] = side[1] * 0.5;
    h[2] = side[2] * 0.5;
    // 0x10012794: a start outside a slab, going away from it, misses
    for (int i = 0; i < 3; i++) {
        if (!x87::le(-h[i], s[i]) && x87::le(v[i], 0.0)) return 0;
        if (!x87::le(s[i], h[i])) return 0;
    }
    if (x87::eq(v[0], 0.0) && x87::eq(v[1], 0.0) && x87::eq(v[2], 0.0)) return 0;
    // 0x10012876
    dR lo = -std::numeric_limits<dR>::infinity();
    dR hi = std::numeric_limits<dR>::infinity();
    int lotype = 0;
    int hitype = 0;
    for (int i = 0; i < 3; i++) {
        if (x87::eq(v[i], 0.0)) continue;
        dR k = (-h[i] - s[i]) / v[i];
        if (!x87::le(k, lo)) {
            lo = k;
            lotype = i;
        }
        k = (h[i] - s[i]) / v[i];
        if (x87::lt(k, hi)) {
            hi = k;
            hitype = i;
        }
    }
    if (!x87::le(lo, hi)) return 0;
    dR alpha;
    int type;
    if (x87::lt(lo, 0.0)) {
        alpha = hi;
        type = hitype;
    } else {
        alpha = lo;
        type = lotype;
    }
    if (x87::lt(alpha, 0.0)) return 0;
    if (!x87::le(alpha, static_cast<S_ray70*>(o1)->length)) return 0;
    contact->pos[0] = alpha * rR[2] + rp[0];
    contact->pos[1] = alpha * o1->R[6] + o1->pos[1];
    contact->pos[2] = alpha * o1->R[10] + o1->pos[2];
    contact->normal[0] = o2->R[type] * sign[type];
    contact->normal[1] = o2->R[4 + type] * sign[type];
    contact->normal[2] = o2->R[8 + type] * sign[type];
    contact->depth = alpha;
    return 1;
}

// 0x100129c0: ray-ccylinder (unreachable in riwc: only stored into colliders[5][2] by fn_1000c5a0
// 0x1000c5a0 from fn_1000c2f0 0x1000c2f0, and neither class is created). the infinite cylinder
// first, then the cap spheres through 0x10012420 (rea listing 0x100129c0..0x10012e20)
int fn_100129c0(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    if (skip < 0x50) fn_1001ac70();
    if (o1->type != 5) fn_1001ac70();
    if (o2->type != 2) fn_1001ac70();
    int inside = 0;
    contact->g1 = o1;
    contact->g2 = o2;
    const dR lz2 = static_cast<S_ccyl78*>(o2)->lz * 0.5;
    const dR radius = static_cast<S_ccyl78*>(o2)->radius;
    const dR* rp = o1->pos;
    const dR* cp = o2->pos;
    const dR* cR = o2->R;
    dR cs[3];
    cs[0] = rp[0] - cp[0];
    cs[1] = rp[1] - cp[1];
    cs[2] = rp[2] - cp[2];
    const dR k = (cs[2] * cR[10] + cs[1] * cR[6]) + cs[0] * cR[2];
    dR r[3];
    r[0] = k * cR[2] - cs[0];
    r[1] = k * cR[6] - cs[1];
    r[2] = k * cR[10] - cs[2];
    const dR rr = radius * radius;
    const dR C = ((r[2] * r[2] + r[1] * r[1]) + r[0] * r[0]) - rr;
    dR capz;
    if (x87::lt(C, 0.0)) {
        // 0x10012af0: the start is inside the infinite cylinder: the nearest point of the axis segment
        const dR mlz2 = -lz2;
        dR kk;
        if (x87::lt(k, mlz2)) {
            kk = mlz2;
        } else if (x87::le(k, lz2)) {
            kk = k;
        } else {
            kk = lz2;
        }
        dR q[3];
        q[0] = kk * cR[2] + cp[0];
        q[1] = kk * cR[6] + cp[1];
        const dR d2 = o1->pos[2] - (kk * cR[10] + cp[2]);
        const dR d1 = o1->pos[1] - q[1];
        const dR d0 = o1->pos[0] - q[0];
        if (!x87::lt((d0 * d0 + d1 * d1) + d2 * d2, rr)) {
            // outside the capsule: the nearer cap
            capz = x87::lt(kk, 0.0) ? mlz2 : lz2;
            goto cap;
        }
        inside = 1;
    }
    {
        // 0x10012b95: the ray against the infinite cylinder
        const dR* rR = o1->R;
        const dR uv = (cR[10] * rR[10] + cR[6] * rR[6]) + cR[2] * rR[2];
        const dR s0 = uv * cR[2] - rR[2];
        const dR s1 = uv * cR[6] - rR[6];
        const dR s2 = uv * cR[10] - rR[10];
        const dR A = (s2 * s2 + s1 * s1) + s0 * s0;
        dR B = (s2 * r[2] + s1 * r[1]) + s0 * r[0];
        B = B + B;
        const dR disc = B * B - (A * C) * 4.0;
        if (x87::lt(disc, 0.0)) {
            // the ray misses the infinite cylinder: a start inside the capsule still hits a cap
            if (inside == 0) return 0;
            capz = x87::lt(uv, 0.0) ? -lz2 : lz2;
            goto cap;
        }
        const dR sq = num::sqrt(disc);
        const dR inv = 1.0 / (A + A);
        dR alpha = (-B - sq) * inv;
        if (x87::lt(alpha, 0.0)) {
            alpha = (sq - B) * inv;
            if (x87::lt(alpha, 0.0)) return 0;
        }
        if (!x87::le(alpha, static_cast<S_ray70*>(o1)->length)) return 0;
        contact->pos[0] = alpha * o1->R[2] + o1->pos[0];
        contact->pos[1] = alpha * o1->R[6] + o1->pos[1];
        contact->pos[2] = alpha * o1->R[10] + o1->pos[2];
        const dR nsign = inside != 0 ? -1.0 : 1.0;
        const dR* cp2 = o2->pos;
        const dR* cR2 = o2->R;
        dR q[3];
        q[0] = contact->pos[0] - cp2[0];
        q[1] = contact->pos[1] - cp2[1];
        q[2] = contact->pos[2] - cp2[2];
        const dR kk = (q[2] * cR2[10] + q[1] * cR2[6]) + q[0] * cR2[2];
        if (!x87::lt(kk, -lz2) && x87::le(kk, lz2)) {
            // the hit is on the side
            contact->normal[0] = (contact->pos[0] - (kk * cR2[2] + cp2[0])) * nsign;
            contact->normal[1] = (contact->pos[1] - (kk * o2->R[6] + o2->pos[1])) * nsign;
            contact->normal[2] = (contact->pos[2] - (kk * o2->R[10] + o2->pos[2])) * nsign;
            fn_1000e000(contact->normal);
            contact->depth = alpha;
            return 1;
        }
        capz = x87::lt(kk, 0.0) ? -lz2 : lz2;
    }
cap:
    // 0x10012ddd: the cap sphere
    {
        dR c[3];
        c[0] = capz * cR[2] + cp[0];
        c[1] = capz * cR[6] + cp[1];
        c[2] = capz * cR[10] + cp[2];
        return fn_10012420(o1, c, radius, contact, inside);
    }
}

// 0x10012e30: ray-plane (unreachable in riwc: only stored into colliders[5][4] by fn_1000c5a0
// 0x1000c5a0 from fn_1000c2f0 0x1000c2f0, and neither class is created). g1 and g2 are set only on
// a hit (rea listing 0x10012e30..0x10012f91, seeded pass)
int fn_10012e30(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    if (skip < 0x50) fn_1001ac70();
    if (o1->type != 5) fn_1001ac70();
    if (o2->type != 4) fn_1001ac70();
    const dR* p = o1->pos;
    const dR* n = static_cast<S_plane88*>(o2)->p;
    const dR k = n[3] - ((n[2] * p[2] + n[1] * p[1]) + n[0] * p[0]);
    const dR sign = x87::le(k, 0.0) ? 1.0 : -1.0;
    const dR* R = o1->R;
    const dR nd = (R[10] * n[2] + R[6] * n[1]) + n[0] * R[2];
    if (x87::eq(nd, 0.0)) return 0;
    const dR alpha = k / nd;
    if (x87::lt(alpha, 0.0)) return 0;
    if (!x87::le(alpha, static_cast<S_ray70*>(o1)->length)) return 0;
    contact->pos[0] = alpha * R[2] + p[0];
    contact->pos[1] = alpha * o1->R[6] + o1->pos[1];
    contact->pos[2] = alpha * o1->R[10] + o1->pos[2];
    contact->normal[0] = sign * n[0];
    contact->normal[1] = sign * n[1];
    contact->g1 = o1;
    contact->g2 = o2;
    contact->normal[2] = sign * n[2];
    contact->depth = alpha;
    return 1;
}

// 0x1001ba20: GeomTransform against anything (unreachable in riwc: only stored into colliders[6][*]
// by fn_1000c5a0 0x1000c5a0 from fn_1000c2f0 0x1000c2f0, and the dll has no transform vtable or
// create function). the encapsulated geom is collided at the transform's final pose (rea listing
// 0x1001ba20..0x1001bcaf); eax is 0 without a geom, else 0x1000c0f0's
int fn_1001ba20(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    if (skip < 0x50) fn_1001ac70();
    if (o1->type != 6) fn_1001ac70();
    auto* tr = static_cast<S_gtrans*>(o1);
    if (tr->obj == nullptr) return 0;
    if (tr->obj->parentSpace != nullptr) fn_1001ac70();
    if (tr->obj->body != nullptr) fn_1001ac70();
    S_geom68* obj = tr->obj;
    dR* savedPos = obj->pos;
    dR* savedR = obj->R;
    S_body250* savedBody = obj->body;
    if ((tr->gflags & kGeomAabbBad) != 0) {
        // 0x1001bac8: the final pose, R*pos + pos and R*objR
        const dR* R = tr->R;
        const dR* op = savedPos;
        tr->finalPos[0] = (R[2] * op[2] + R[1] * op[1]) + R[0] * op[0];
        tr->finalPos[1] = (R[6] * op[2] + R[5] * op[1]) + op[0] * R[4];
        tr->finalPos[2] = (R[10] * op[2] + R[9] * op[1]) + op[0] * R[8];
        const dR* tp = tr->pos;
        tr->finalPos[0] = tp[0] + tr->finalPos[0];
        tr->finalPos[1] = tp[1] + tr->finalPos[1];
        tr->finalPos[2] = tp[2] + tr->finalPos[2];
        const dR* oR = obj->R;
        const dR* tR = tr->R;
        dR* f = tr->finalR;
        f[0] = (tR[1] * oR[4] + tR[0] * oR[0]) + oR[8] * tR[2];
        f[1] = (oR[5] * tR[1] + oR[9] * tR[2]) + oR[1] * tR[0];
        f[2] = (oR[6] * tR[1] + oR[10] * tR[2]) + oR[2] * tR[0];
        f[4] = (tR[6] * oR[8] + tR[5] * oR[4]) + tR[4] * oR[0];
        f[5] = (oR[9] * tR[6] + tR[5] * oR[5]) + tR[4] * oR[1];
        f[6] = (oR[10] * tR[6] + oR[6] * tR[5]) + tR[4] * oR[2];
        f[8] = (tR[10] * oR[8] + tR[9] * oR[4]) + tR[8] * oR[0];
        f[9] = (oR[9] * tR[10] + tR[9] * oR[5]) + tR[8] * oR[1];
        f[10] = (oR[10] * tR[10] + oR[6] * tR[9]) + tR[8] * oR[2];
    }
    obj->pos = tr->finalPos;
    obj->R = tr->finalR;
    obj->body = tr->body;
    const int n = fn_1000c0f0(obj, o2, flags, contact, skip);
    // infomode: the contacts name the transform as g1
    if (tr->infomode != 0 && n > 0) {
        for (int i = 0; i < n; i++) contactAt(contact, skip, i)->g1 = o1;
    }
    obj->pos = savedPos;
    obj->R = savedR;
    obj->body = savedBody;
    return n;
}

// 0x1001bcb0: trimesh-ray (unreachable in riwc: only stored into colliders[7][5] by fn_1000c5a0
// 0x1000c5a0 from fn_1000c2f0 0x1000c2f0, and no ray is created). OPCODE's RayCollider on the static
// collider g_10040e10, then a contact for every stabbed face the callbacks keep; the max contacts
// check is the no-op assert, so nothing stops at flags & 0xffff (rea listing 0x1001bcb0..0x1001c262)
int fn_1001bcb0(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    auto* tm = static_cast<S_trimesh90*>(o1);
    const dR* tp = fn_1000c9c0(o1);
    const dR* tR = fn_1000ca10(o1);
    const dR length = fn_1000eb00(o2);
    int firstContact, backfaceCull;
    fn_1000ebc0(o2, &firstContact, &backfaceCull);
    *seam(g_opcode.ray_10040e94, "ray_10040e94") = (fR)length;
    *seam(g_opcode.ray_10040e98, "ray_10040e98") = firstContact != 0;
    *seam(g_opcode.ray_10040e99, "ray_10040e99") = backfaceCull != 0;
    dR start[4], dir[4];
    fn_1000eb30(o2, start, dir);
    fR ray[6];
    ray[0] = (fR)start[0];
    ray[1] = (fR)start[1];
    ray[2] = (fR)start[2];
    ray[3] = (fR)dir[0];
    ray[4] = (fR)dir[1];
    ray[5] = (fR)dir[2];
    // the world matrix, row major with the translation in the last row
    fR world[16];
    world[0] = (fR)tR[0];
    world[4] = (fR)tR[1];
    world[8] = (fR)tR[2];
    world[1] = (fR)tR[4];
    world[5] = (fR)tR[5];
    world[9] = (fR)tR[6];
    world[2] = (fR)tR[8];
    world[6] = (fR)tR[9];
    world[10] = (fR)tR[10];
    world[12] = (fR)tp[0];
    world[13] = (fR)tp[1];
    world[14] = (fR)tp[2];
    world[3] = 0.0f;
    world[7] = 0.0f;
    world[11] = 0.0f;
    world[15] = 1.0f;
    seam(g_opcode.fn_1002a254, "0x1002a254")(seam(g_opcode.ray_10040e10, "ray_10040e10"), ray, tm->triData->model, world, nullptr);
    uint32_t nfaces = *seam(g_opcode.container_10040e04, "container_10040e04") >> 2;
    if (nfaces == 0) return 0;
    int count = 0;
    const uint32_t* face = *seam(g_opcode.container_10040e08, "container_10040e08");
    using RayCallback = int (*)(S_geom68*, S_geom68*, int, dR, dR);
    using TriCallback = int (*)(S_geom68*, S_geom68*, int);
    for (; nfaces != 0; nfaces--, face += 4) {
        const int faceId = (int)face[0];
        fR u, v;
        std::memcpy(&u, &face[2], 4);
        std::memcpy(&v, &face[3], 4);
        if (tm->rayCallback != nullptr &&
            reinterpret_cast<RayCallback>(tm->rayCallback)(o1, o2, faceId, (dR)u, (dR)v) == 0)
            continue;
        if (tm->callback != nullptr && reinterpret_cast<TriCallback>(tm->callback)(o1, o2, faceId) == 0) continue;
        if (count < 0 || count >= (flags & 0xffff)) fn_1001ac70();
        // 0x1001bef6: the triangle's vertices in world space
        const uint8_t* tris;
        const uint8_t* verts;
        uint32_t triStride, vertStride;
        seam(g_opcode.meshFields, "meshFields")(tm->triData->meshInterface, &tris, &verts, &triStride, &vertStride);
        const int32_t* tri = reinterpret_cast<const int32_t*>(tris + (int32_t)(triStride * (uint32_t)faceId));
        const fR* vp[3];
        for (int k = 0; k < 3; k++) vp[k] = reinterpret_cast<const fR*>(verts + (int32_t)((uint32_t)tri[k] * vertStride));
        dR dv[3][4];
        for (int k = 0; k < 3; k++) {
            const dR lv[4] = {(dR)vp[k][0], (dR)vp[k][1], (dR)vp[k][2], 0.0};
            dv[k][0] = fn_10013920(tR, lv);
            dv[k][1] = fn_10013920(tR + 4, lv);
            dv[k][2] = fn_10013920(tR + 8, lv);
            dv[k][0] = tp[0] + dv[k][0];
            dv[k][1] = dv[k][1] + tp[1];
            dv[k][2] = dv[k][2] + tp[2];
            dv[k][3] = 0.0;
        }
        // 0x1001c003: the hit at the barycentric u, v (x87 doubles; the decompile's float casts are
        // not in the listing)
        const dR fu = (dR)u;
        const dR fv = (dR)v;
        const dR w = (1.0 - fu) - fv;
        dR hit[4];
        hit[0] = (fv * dv[2][0] + w * dv[0][0]) + fu * dv[1][0];
        hit[1] = (fv * dv[2][1] + w * dv[0][1]) + fu * dv[1][1];
        hit[2] = (fv * dv[2][2] + w * dv[0][2]) + fu * dv[1][2];
        // the dll turns the world hit by R once more and adds the position again
        contact->pos[0] = (hit[0] * tR[0] + hit[2] * tR[2]) + hit[1] * tR[1];
        contact->pos[1] = fn_10013920(tR + 4, hit);
        const dR p2 = fn_10013920(tR + 8, hit);
        contact->pos[0] = tp[0] + contact->pos[0];
        contact->pos[1] = contact->pos[1] + tp[1];
        contact->pos[2] = p2 + tp[2];
        contact->pos[3] = 0.0;
        // 0x1001c118: the face normal, (v1 - v0) x (v2 - v0) taken the other way round
        const dR e1x = dv[1][0] - dv[0][0];
        const dR e1y = dv[1][1] - dv[0][1];
        const dR e1z = dv[1][2] - dv[0][2];
        const dR e2x = dv[2][0] - dv[0][0];
        const dR e2y = dv[2][1] - dv[0][1];
        const dR e2z = dv[2][2] - dv[0][2];
        dR* n = contact->normal;
        n[0] = e2y * e1z - e2z * e1y;
        n[1] = e2z * e1x - e2x * e1z;
        n[2] = e2x * e1y - e2y * e1x;
        // the depth from the plane of the face, with the normal before it is normalised, stored as
        // a float
        const dR so = (start[2] * n[2] + start[1] * n[1]) + start[0] * n[0];
        const dR vo = (dv[0][2] * n[2] + dv[0][1] * n[1]) + dv[0][0] * n[0];
        const dR dn = (dir[2] * n[2] + dir[1] * n[1]) + dir[0] * n[0];
        const fR depth = (fR)(-((so - vo) / dn));
        fn_1000e000(n);
        contact->depth = (dR)depth;
        contact->g2 = o2;
        count++;
        contact->g1 = o1;
        contact = contactAt(contact, skip, 1);
    }
    return count;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::ode
