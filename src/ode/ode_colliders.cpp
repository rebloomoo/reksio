// riwc Sekai.dll, ode: collision_std.cpp's colliders. the expressions follow the rea listings' x87
// order (the decompile prints most sums last term first).
#include "sekai/num.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "ode/ode.h"
#include "ode/x87.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::riwc::ode {
BLOOMOO_NUM_BEGIN

// 0x10020430: two spheres; 0 apart, else one contact (also called by the ccylinder colliders)
int fn_10020430(const dR* p1, dR r1, const dR* p2, dR r2, S_cgeom50* c) {
    const dR d0 = p1[0] - p2[0];
    const dR dist = num::sqrt((d0 * d0 + (p1[1] - p2[1]) * (p1[1] - p2[1])) + (p1[2] - p2[2]) * (p1[2] - p2[2]));
    const dR sum = r1 + r2;
    if (!x87::le(dist, sum)) return 0;
    if (x87::le(dist, 0.0)) {
        c->pos[0] = p1[0];
        c->pos[1] = p1[1];
        c->pos[2] = p1[2];
        c->normal[0] = 1.0;
        c->normal[1] = 0.0;
        c->normal[2] = 0.0;
        c->depth = sum;
        return 1;
    }
    const dR k = 1.0 / dist;
    c->normal[0] = d0 * k;
    c->normal[1] = (p1[1] - p2[1]) * k;
    c->normal[2] = (p1[2] - p2[2]) * k;
    const dR s = ((r2 - r1) - dist) * 0.5;
    c->pos[0] = s * c->normal[0] + p1[0];
    c->pos[1] = s * c->normal[1] + p1[1];
    c->pos[2] = s * c->normal[2] + p1[2];
    c->depth = sum - dist;
    return 1;
}

// 0x10010b30: sphere-sphere
int fn_10010b30(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    if (skip < (int)sizeof(S_cgeom50)) fn_1001ac70();
    if (o1->type != 0) fn_1001ac70();
    if (o2->type != 0) fn_1001ac70();
    contact->g1 = o1;
    contact->g2 = o2;
    return fn_10020430(o1->pos, static_cast<S_sphere70*>(o1)->radius, o2->pos,
                       static_cast<S_sphere70*>(o2)->radius, contact);
}

// 0x10010bd0: sphere-box, from its rea listing (0x10010c4d..0x10010fec)
int fn_10010bd0(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    int onborder = 0;
    if (skip < (int)sizeof(S_cgeom50)) fn_1001ac70();
    if (o1->type != 0) fn_1001ac70();
    if (o2->type != 1) fn_1001ac70();
    contact->g1 = o1;
    contact->g2 = o2;
    const dR* sp = o1->pos;
    const dR* bp = o2->pos;
    const dR* R = o2->R;
    const dR radius = static_cast<S_sphere70*>(o1)->radius;
    const dR* side = static_cast<S_box88*>(o2)->side;
    const dR p0 = sp[0] - bp[0];
    const dR p1 = sp[1] - bp[1];
    const dR p2 = sp[2] - bp[2];
    dR l[3], t[3];
    l[0] = side[0] * 0.5;
    t[0] = (p2 * R[8] + p1 * R[4]) + p0 * R[0];
    if (x87::lt(t[0], -l[0])) {
        t[0] = -l[0];
        onborder = 1;
    }
    if (!x87::le(t[0], l[0])) {
        t[0] = l[0];
        onborder = 1;
    }
    l[1] = side[1] * 0.5;
    t[1] = (p2 * R[9] + p1 * R[5]) + p0 * R[1];
    if (x87::lt(t[1], -l[1])) {
        t[1] = -l[1];
        onborder = 1;
    }
    if (!x87::le(t[1], l[1])) {
        t[1] = l[1];
        onborder = 1;
    }
    t[2] = (p2 * R[10] + p1 * R[6]) + p0 * R[2];
    l[2] = side[2] * 0.5;
    if (x87::lt(t[2], -l[2])) {
        t[2] = -l[2];
        onborder = 1;
    }
    dR t2;
    if (!x87::le(t[2], l[2])) {
        t2 = l[2];  // the clamp is only on the stack, the stored t2 keeps its value
    } else {
        if (onborder == 0) {
            // the centre is inside: the face of the largest |t|
            dR mag = num::fabs(t[0]);
            int mi = 0;
            for (int i = 1; i < 3; i++) {
                const dR a = num::fabs(t[i]);
                if (!x87::le(a, mag)) {
                    mag = a;
                    mi = i;
                }
            }
            contact->pos[0] = sp[0];
            contact->pos[1] = sp[1];
            contact->pos[2] = sp[2];
            dR tmp[3] = {0.0, 0.0, 0.0};
            tmp[mi] = !x87::le(t[mi], 0.0) ? 1.0 : -1.0;
            const dR* R2 = o2->R;
            contact->normal[0] = (tmp[2] * R2[2] + tmp[1] * R2[1]) + tmp[0] * R2[0];
            contact->normal[1] = (tmp[2] * R2[6] + tmp[1] * R2[5]) + tmp[0] * R2[4];
            contact->normal[2] = (tmp[2] * R2[10] + tmp[1] * R2[9]) + tmp[0] * R2[8];
            contact->depth = (l[mi] - mag) + radius;
            return 1;
        }
        t2 = t[2];
    }
    dR q[3];
    q[0] = (t2 * R[2] + t[1] * R[1]) + t[0] * R[0];
    q[1] = (t2 * R[6] + t[1] * R[5]) + t[0] * R[4];
    q[2] = (t2 * R[10] + t[1] * R[9]) + t[0] * R[8];
    const dR r0 = p0 - q[0];
    const dR r1 = p1 - q[1];
    const dR r2 = p2 - q[2];
    const dR depth = radius - num::sqrt((r2 * r2 + r1 * r1) + r0 * r0);
    if (x87::lt(depth, 0.0)) return 0;
    contact->pos[0] = q[0] + bp[0];
    contact->pos[1] = q[1] + o2->pos[1];
    contact->pos[2] = q[2] + o2->pos[2];
    contact->normal[0] = r0;
    contact->normal[1] = r1;
    contact->normal[2] = r2;
    fn_1000e000(contact->normal);
    contact->depth = depth;
    return 1;
}

// 0x10010ff0: sphere-plane (unreachable in riwc: no plane is created, see 0x1000ea00)
int fn_10010ff0(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    if (skip < (int)sizeof(S_cgeom50)) fn_1001ac70();
    if (o1->type != 0) fn_1001ac70();
    if (o2->type != 4) fn_1001ac70();
    contact->g1 = o1;
    contact->g2 = o2;
    const dR* p = o1->pos;
    const dR* n = static_cast<S_plane88*>(o2)->p;
    const dR r = static_cast<S_sphere70*>(o1)->radius;
    const dR depth = (n[3] - ((p[2] * n[2] + p[1] * n[1]) + p[0] * n[0])) + r;
    if (x87::lt(depth, 0.0)) return 0;
    contact->normal[0] = n[0];
    contact->normal[1] = n[1];
    contact->normal[2] = n[2];
    contact->pos[0] = o1->pos[0] - n[0] * r;
    contact->pos[1] = o1->pos[1] - n[1] * r;
    contact->pos[2] = o1->pos[2] - n[2] * r;
    contact->depth = depth;
    return 1;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::ode
