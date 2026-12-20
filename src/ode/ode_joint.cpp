// riwc Sekai.dll, ode: joint.cpp. the nine joint records (0x1003f6c0 + 0x18*k), their init, getInfo1
// and getInfo2, the limit/motor block, and the setters the wrapper calls. riwc creates hinges
// (0x1000d450) and contacts (0x1000d560) only; the other types' functions are only kept by their
// records, see each one's comment.
#include "sekai/num.h"
#include <cmath>
#include <cstring>

#include "ode/ode.h"
#include "ode/x87.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::riwc::ode {
BLOOMOO_NUM_BEGIN

namespace {
constexpr dR kInf = HUGE_VAL;  // 0x1003f3d8
constexpr dR kPi = 3.141592653589793;   // 0x1003d580
constexpr dR kTwoPi = 6.283185307179586;  // 0x1003d588

// the limit/motor block's defaults the inits write: vel 0, fmax 0, -inf..+inf, fudge 1, the world's
// cfm, erp, cfm, bounce 0, limit 0, limit_err 0
void limotInit(S_limot58* l, const S_world40* w) {
    l->vel = 0.0;
    l->fmax = 0.0;
    l->lostop = -kInf;
    l->histop = kInf;
    l->fudgeFactor = 1.0;
    l->normalCfm = w->cfm;
    l->stopErp = w->erp;
    l->stopCfm = w->cfm;
    l->bounce = 0.0;
    l->limit = 0;
    l->limitErr = 0.0;
}

// R * v, the row sums last term first as in the listings
inline void mul0(dR* out, const dR* R, const dR* v) {
    out[0] = (R[2] * v[2] + R[1] * v[1]) + R[0] * v[0];
    out[1] = (R[6] * v[2] + R[5] * v[1]) + R[4] * v[0];
    out[2] = (R[10] * v[2] + R[9] * v[1]) + R[8] * v[0];
}
}  // namespace

// 0x10013920: a dot product kept on the x87 stack; at 53 bits it rounds as a double
dR fn_10013920(const dR* a, const dR* b) { return (a[2] * b[2] + a[1] * b[1]) + a[0] * b[0]; }

// 0x10014290: R * v
void fn_10014290(dR* res, const dR* R, const dR* v) {
    res[0] = (R[2] * v[2] + R[1] * v[1]) + R[0] * v[0];
    res[1] = (R[6] * v[2] + R[5] * v[1]) + R[4] * v[0];
    res[2] = (R[10] * v[2] + R[9] * v[1]) + R[8] * v[0];
}

// 0x10015cc0: R^T column dot v (unreachable in riwc: its only caller is 0x10015af0, hinge2)
static dR fn_10015cc0(const dR* R, const dR* v) { return R[0] * v[0] + R[4] * v[1] + R[8] * v[2]; }

// 0x10012fa0: set a limit/motor parameter (thiscall, ret 0xc; each case returns by itself)
void fn_10012fa0(S_limot58* l, int num, dR v) {
    switch ((unsigned)num) {
        case 0:
            if (x87::le(v, l->histop)) l->lostop = v;
            return;
        case 1:
            if (!x87::lt(v, l->lostop)) l->histop = v;
            return;
        case 2: l->vel = v; return;
        case 3:
            if (!x87::lt(v, 0.0)) l->fmax = v;
            return;
        case 4:
            if (!x87::lt(v, 0.0) && x87::le(v, 1.0)) l->fudgeFactor = v;
            return;
        case 5: l->bounce = v; return;
        case 6: l->normalCfm = v; return;
        case 7: l->stopErp = v; return;
        case 8: l->stopCfm = v; return;
        default: return;
    }
}

// 0x100130d0: adds the limit/motor row `row` along ax1 (thiscall on the limot, ret 0x14); 1 when a
// row was added
static int fn_100130d0(S_limot58* l, S_joint38* joint, S_info2* info, int row, const dR* ax1, int rotational) {
    const int srow = info->rowskip * row;
    bool powered;
    if (x87::le(l->fmax, 0.0)) {
        powered = false;
        if (l->limit == 0) return 0;
    } else {
        powered = true;
    }
    dR* J1;
    dR* J2;
    if (rotational == 0) {
        J2 = info->J2l;
        J1 = info->J1l;
    } else {
        J2 = info->J2a;
        J1 = info->J1a;
    }
    J1[srow + 0] = ax1[0];
    J1[srow + 1] = ax1[1];
    J1[srow + 2] = ax1[2];
    S_body250* b1 = joint->node[0].body;
    S_body250* b2 = joint->node[1].body;
    if (b2 != nullptr) {
        J2[srow + 0] = -ax1[0];
        J2[srow + 1] = -ax1[1];
        J2[srow + 2] = -ax1[2];
    }
    dR ltd0 = 0, ltd1 = 0, ltd2 = 0;
    if (rotational == 0 && b2 != nullptr) {
        const dR c0 = (b2->pos[0] - b1->pos[0]) * 0.5;
        const dR c1 = (b2->pos[1] - b1->pos[1]) * 0.5;
        const dR c2 = (b2->pos[2] - b1->pos[2]) * 0.5;
        ltd0 = c1 * ax1[2] - c2 * ax1[1];
        ltd1 = c2 * ax1[0] - c0 * ax1[2];
        ltd2 = c0 * ax1[1] - c1 * ax1[0];
        info->J1a[srow + 0] = ltd0;
        info->J1a[srow + 1] = ltd1;
        info->J1a[srow + 2] = ltd2;
        info->J2a[srow + 0] = ltd0;
        info->J2a[srow + 1] = ltd1;
        info->J2a[srow + 2] = ltd2;
    }
    if ((l->limit == 0 || !x87::eq(l->lostop, l->histop)) && powered) {
        info->cfm[row] = l->normalCfm;
        if (l->limit == 0) {
            info->c[row] = l->vel;
            info->lo[row] = -l->fmax;
            info->hi[row] = l->fmax;
        } else {
            dR fm = l->fmax;
            if (!x87::le(l->vel, 0.0)) fm = -fm;
            if ((l->limit == 1 && !x87::le(l->vel, 0.0)) || (l->limit == 2 && x87::lt(l->vel, 0.0)))
                fm = fm * l->fudgeFactor;
            if (rotational == 0) {
                fn_1000d160(b1, -(fm * ax1[0]), -(fm * ax1[1]), -(fm * ax1[2]));
                if (b2 != nullptr) {
                    fn_1000d160(b2, fm * ax1[0], fm * ax1[1], fm * ax1[2]);
                    fn_1000d1c0(b1, -(fm * ltd0), -(fm * ltd1), -(fm * ltd2));
                    fn_1000d1c0(b2, -(fm * ltd0), -(fm * ltd1), -(fm * ltd2));
                }
            } else {
                fn_1000d1c0(b1, -(fm * ax1[0]), -(fm * ax1[1]), -(fm * ax1[2]));
                if (b2 != nullptr) fn_1000d1c0(b2, fm * ax1[0], fm * ax1[1], fm * ax1[2]);
            }
        }
    }
    if (l->limit == 0) return 1;
    info->c[row] = -(l->stopErp * info->fps * l->limitErr);
    info->cfm[row] = l->stopCfm;
    if (x87::eq(l->lostop, l->histop)) {
        info->lo[row] = -kInf;
        info->hi[row] = kInf;
        return 1;
    }
    if (l->limit == 1) {
        info->lo[row] = 0.0;
        info->hi[row] = kInf;
    } else {
        info->lo[row] = -kInf;
        info->hi[row] = 0.0;
    }
    if (x87::le(l->bounce, 0.0)) return 1;
    dR vel;
    if (rotational == 0) {
        vel = (b1->lvel[1] * ax1[1] + b1->lvel[2] * ax1[2]) + b1->lvel[0] * ax1[0];
        if (b2 != nullptr) vel = vel - ((b2->lvel[1] * ax1[1] + b2->lvel[2] * ax1[2]) + b2->lvel[0] * ax1[0]);
    } else {
        vel = (b1->avel[1] * ax1[1] + b1->avel[2] * ax1[2]) + ax1[0] * b1->avel[0];
        if (b2 != nullptr) vel = vel - ((b2->avel[1] * ax1[1] + b2->avel[2] * ax1[2]) + ax1[0] * b2->avel[0]);
    }
    if (l->limit == 1) {
        if (x87::lt(vel, 0.0)) {
            const dR newc = -(vel * l->bounce);
            if (!x87::le(newc, info->c[row])) info->c[row] = newc;
        }
    } else if (!x87::le(vel, 0.0)) {
        const dR newc = -(vel * l->bounce);
        if (x87::lt(newc, info->c[row])) info->c[row] = newc;
    }
    return 1;
}

// ------------------------------------------------------------------------------------------------
// ball (record 0x1003f6c0; unreachable in riwc: no function creates one, the record is only data)

// 0x10013680
static void fn_10013680(S_joint38* jj) {
    auto* j = static_cast<S_ball78*>(jj);
    fn_1001ac80(j->anchor1, 4);
    fn_1001ac80(j->anchor2, 4);
}

// 0x100136a0
static void fn_100136a0(S_joint38*, S_info1* info) {
    info->m = 3;
    info->nub = 3;
}

// 0x100136c0
static void fn_100136c0(S_joint38* jj, S_info2* info) {
    auto* j = static_cast<S_ball78*>(jj);
    const int s = info->rowskip;
    info->J1l[0] = 1.0;
    info->J1l[s + 1] = 1.0;
    info->J1l[2 * s + 2] = 1.0;
    const S_body250* b1 = j->node[0].body;
    const dR* R1 = b1->R;
    dR a1[3];
    a1[0] = R1[2] * j->anchor1[2] + R1[1] * j->anchor1[1] + R1[0] * j->anchor1[0];
    a1[1] = R1[6] * j->anchor1[2] + R1[5] * j->anchor1[1] + R1[4] * j->anchor1[0];
    a1[2] = R1[10] * j->anchor1[2] + R1[9] * j->anchor1[1] + j->anchor1[0] * R1[8];
    info->J1a[1] = a1[2];
    info->J1a[2] = -a1[1];
    info->J1a[s] = -a1[2];
    info->J1a[s + 2] = a1[0];
    info->J1a[2 * s] = a1[1];
    info->J1a[2 * s + 1] = -a1[0];
    dR a2[3] = {0, 0, 0};
    const S_body250* b2 = j->node[1].body;
    if (b2 != nullptr) {
        info->J2l[0] = -1.0;
        info->J2l[s + 1] = -1.0;
        info->J2l[2 * s + 2] = -1.0;
        const dR* R2 = b2->R;
        a2[0] = R2[1] * j->anchor2[1] + R2[2] * j->anchor2[2] + R2[0] * j->anchor2[0];
        a2[1] = R2[5] * j->anchor2[1] + R2[6] * j->anchor2[2] + j->anchor2[0] * R2[4];
        a2[2] = fn_10013920(R2 + 8, j->anchor2);
        info->J2a[1] = -a2[2];
        info->J2a[2] = a2[1];
        info->J2a[s] = a2[2];
        info->J2a[s + 2] = -a2[0];
        info->J2a[2 * s] = -a2[1];
        info->J2a[2 * s + 1] = a2[0];
    }
    const dR erp = info->erp, fps = info->fps;
    if (b2 != nullptr) {
        for (int k = 0; k < 3; k++) info->c[k] = (((b2->pos[k] + a2[k]) - a1[k]) - b1->pos[k]) * (erp * fps);
        return;
    }
    for (int k = 0; k < 3; k++) info->c[k] = ((j->anchor2[k] - a1[k]) - b1->pos[k]) * (erp * fps);
}

// ------------------------------------------------------------------------------------------------
// hinge (record 0x1003f6d8)

// 0x10013a90
static void fn_10013a90(S_joint38* jj) {
    auto* j = static_cast<S_hinge130*>(jj);
    fn_1001ac80(j->anchor1, 4);
    fn_1001ac80(j->anchor2, 4);
    fn_1001ac80(j->axis1, 4);
    j->axis1[0] = 1.0;
    fn_1001ac80(j->axis2, 4);
    j->axis2[0] = 1.0;
    fn_1001ac80(j->qrel, 4);
    limotInit(&j->limot, j->world);
}

// 0x10013ba0: m is 5, or 6 with a powered motor or a limit hit; the hinge angle is measured inline
static void fn_10013ba0(S_joint38* jj, S_info1* info) {
    auto* j = static_cast<S_hinge130*>(jj);
    info->nub = 5;
    if (x87::le(j->limot.fmax, 0.0)) info->m = 5;
    else info->m = 6;
    if ((!x87::lt(j->limot.lostop, -kPi) || x87::le(j->limot.histop, kPi)) &&
        x87::le(j->limot.lostop, j->limot.histop)) {
        dR q[4];
        if (j->node[1].body == nullptr) {
            fn_10019410(q, j->node[0].body->q, j->qrel);
        } else {
            dR qq[4];
            fn_10019290(qq, j->node[0].body->q, j->node[1].body->q);
            fn_10019350(q, qq, j->qrel);
        }
        dR cost = q[0];
        if (x87::lt((q[3] * j->axis1[2] + q[2] * j->axis1[1]) + q[1] * j->axis1[0], 0.0)) cost = -cost;
        dR theta = 2.0 * x87::st(x87::fpatan(num::sqrt((q[3] * q[3] + q[2] * q[2]) + q[1] * q[1]), cost));
        if (!x87::le(theta, kPi)) theta = theta - kTwoPi;
        const dR angle = -theta;
        if (!x87::le(angle, j->limot.lostop)) {
            if (!x87::lt(angle, j->limot.histop)) {
                j->limot.limit = 2;
                j->limot.limitErr = angle - j->limot.histop;
                info->m = 6;
                return;
            }
            j->limot.limit = 0;
            return;
        }
        j->limot.limit = 1;
        j->limot.limitErr = angle - j->limot.lostop;
        info->m = 6;
    }
}

// 0x10013d50
static void fn_10013d50(S_joint38* jj, S_info2* info) {
    auto* j = static_cast<S_hinge130*>(jj);
    const int s = info->rowskip;
    info->J1l[0] = 1.0;
    info->J1l[s + 1] = 1.0;
    info->J1l[2 * s + 2] = 1.0;
    const S_body250* b1 = j->node[0].body;
    const S_body250* b2 = j->node[1].body;
    dR a1[3];
    a1[0] = fn_10013920(b1->R + 0, j->anchor1);
    a1[1] = fn_10013920(b1->R + 4, j->anchor1);
    a1[2] = fn_10013920(b1->R + 8, j->anchor1);
    info->J1a[1] = a1[2];
    info->J1a[2] = -a1[1];
    info->J1a[s] = -a1[2];
    info->J1a[s + 2] = a1[0];
    info->J1a[2 * s] = a1[1];
    info->J1a[2 * s + 1] = -a1[0];
    dR a2[3] = {0, 0, 0};
    if (b2 != nullptr) {
        info->J2l[0] = -1.0;
        info->J2l[s + 1] = -1.0;
        info->J2l[2 * s + 2] = -1.0;
        fn_10014290(a2, b2->R, j->anchor2);
        info->J2a[1] = -a2[2];
        info->J2a[2] = a2[1];
        info->J2a[s] = a2[2];
        info->J2a[s + 2] = -a2[0];
        info->J2a[2 * s] = -a2[1];
        info->J2a[2 * s + 1] = a2[0];
    }
    // erp * fps is taken once (rea listing 0x10013f48)
    const dR k = info->erp * info->fps;
    if (b2 == nullptr) {
        for (int i = 0; i < 3; i++) info->c[i] = ((j->anchor2[i] - a1[i]) - b1->pos[i]) * k;
    } else {
        for (int i = 0; i < 3; i++) info->c[i] = (((b2->pos[i] + a2[i]) - a1[i]) - b1->pos[i]) * k;
    }
    const dR* R1 = b1->R;
    dR ax1[3];
    ax1[0] = (R1[1] * j->axis1[1] + R1[2] * j->axis1[2]) + R1[0] * j->axis1[0];
    ax1[1] = (R1[5] * j->axis1[1] + R1[6] * j->axis1[2]) + R1[4] * j->axis1[0];
    ax1[2] = fn_10013920(R1 + 8, j->axis1);
    dR p[4], q[4];
    fn_1000e2d0(ax1, p, q);
    const int s3 = 3 * s, s4 = 4 * s;
    info->J1a[s3 + 0] = p[0];
    info->J1a[s3 + 1] = p[1];
    info->J1a[s3 + 2] = p[2];
    info->J1a[s4 + 0] = q[0];
    info->J1a[s4 + 1] = q[1];
    info->J1a[s4 + 2] = q[2];
    if (b2 != nullptr) {
        info->J2a[s3 + 0] = -p[0];
        info->J2a[s3 + 1] = -p[1];
        info->J2a[s3 + 2] = -p[2];
        info->J2a[s4 + 0] = -q[0];
        info->J2a[s4 + 1] = -q[1];
        info->J2a[s4 + 2] = -q[2];
    }
    dR ax2[3];
    if (b2 == nullptr) {
        ax2[0] = j->axis2[0];
        ax2[1] = j->axis2[1];
        ax2[2] = j->axis2[2];
    } else {
        const dR* R2 = b2->R;
        ax2[0] = (R2[2] * j->axis2[2] + R2[1] * j->axis2[1]) + R2[0] * j->axis2[0];
        ax2[1] = fn_10013920(R2 + 4, j->axis2);
        ax2[2] = fn_10013920(R2 + 8, j->axis2);
    }
    const dR b0 = ax1[1] * ax2[2] - ax1[2] * ax2[1];
    const dR bb1 = ax1[2] * ax2[0] - ax1[0] * ax2[2];
    const dR bb2 = ax1[0] * ax2[1] - ax1[1] * ax2[0];
    info->c[3] = ((bb2 * p[2] + bb1 * p[1]) + b0 * p[0]) * k;
    info->c[4] = ((bb2 * q[2] + bb1 * q[1]) + b0 * q[0]) * k;
    fn_100130d0(&j->limot, j, info, 5, ax1, 1);
}

// 0x10013940: the anchor in both bodies' frames
static void fn_10013940(S_joint38* j, dR x, dR y, dR z, dR* anchor1, dR* anchor2) {
    const S_body250* b1 = j->node[0].body;
    if (b1 != nullptr) {
        dR q0 = x - b1->pos[0], q1 = y - b1->pos[1], q2 = z - b1->pos[2];
        const dR* R = b1->R;
        anchor1[0] = (q2 * R[8] + q1 * R[4]) + q0 * R[0];
        anchor1[1] = (q2 * R[9] + q1 * R[5]) + q0 * R[1];
        anchor1[2] = (q2 * R[10] + q1 * R[6]) + q0 * R[2];
        const S_body250* b2 = j->node[1].body;
        if (b2 != nullptr) {
            q0 = x - b2->pos[0];
            q1 = y - b2->pos[1];
            q2 = z - b2->pos[2];
            R = b2->R;
            anchor2[0] = (q2 * R[8] + q1 * R[4]) + q0 * R[0];
            anchor2[1] = (q2 * R[9] + q1 * R[5]) + q0 * R[1];
            anchor2[2] = (q2 * R[10] + q1 * R[6]) + q0 * R[2];
            anchor1[3] = 0.0;
            anchor2[3] = 0.0;
            return;
        }
        anchor2[0] = x;
        anchor2[1] = y;
        anchor2[2] = z;
    }
    anchor1[3] = 0.0;
    anchor2[3] = 0.0;
}

// 0x100144b0: the axis, normalised, in both bodies' frames
static void fn_100144b0(S_joint38* j, dR x, dR y, dR z, dR* axis1, dR* axis2) {
    if (j->node[0].body == nullptr) return;
    dR q[4] = {x, y, z, 0.0};
    fn_1000e000(q);
    if (axis1 != nullptr) {
        const dR* R = j->node[0].body->R;
        axis1[0] = (q[2] * R[8] + q[1] * R[4]) + q[0] * R[0];
        axis1[1] = (q[2] * R[9] + q[1] * R[5]) + q[0] * R[1];
        axis1[3] = 0.0;
        axis1[2] = (q[2] * R[10] + q[1] * R[6]) + q[0] * R[2];
    }
    if (axis2 != nullptr) {
        const S_body250* b2 = j->node[1].body;
        if (b2 == nullptr) {
            // the arguments as given, not the normalised vector
            axis2[0] = x;
            axis2[1] = y;
            axis2[2] = z;
            axis2[3] = 0.0;
            return;
        }
        const dR* R = b2->R;
        axis2[0] = (q[2] * R[8] + q[1] * R[4]) + q[0] * R[0];
        axis2[1] = (q[2] * R[9] + q[1] * R[5]) + q[0] * R[1];
        axis2[3] = 0.0;
        axis2[2] = (q[2] * R[10] + q[1] * R[6]) + q[0] * R[2];
    }
}

namespace {
// the relative rotation 0x100142f0 and 0x100143d0 end with
void hingeComputeInitialRelativeRotation(S_hinge130* j) {
    const S_body250* b1 = j->node[0].body;
    if (b1 == nullptr) return;
    if (j->node[1].body != nullptr) {
        fn_10019290(j->qrel, b1->q, j->node[1].body->q);
        return;
    }
    j->qrel[0] = b1->q[0];
    for (int i = 1; i < 4; i++) j->qrel[i] = -b1->q[i];
}
}  // namespace

// 0x100142f0: hinge set anchor
void fn_100142f0(S_joint38* jj, dR x, dR y, dR z) {
    auto* j = static_cast<S_hinge130*>(jj);
    if (j == nullptr) fn_1001ac70();
    if (j->vtable != &g_jointHinge) fn_1001ac70();
    fn_10013940(j, x, y, z, j->anchor1, j->anchor2);
    hingeComputeInitialRelativeRotation(j);
}

// 0x100143d0: hinge set axis
void fn_100143d0(S_joint38* jj, dR x, dR y, dR z) {
    auto* j = static_cast<S_hinge130*>(jj);
    if (j == nullptr) fn_1001ac70();
    if (j->vtable != &g_jointHinge) fn_1001ac70();
    fn_100144b0(j, x, y, z, j->axis1, j->axis2);
    hingeComputeInitialRelativeRotation(j);
}

// 0x10014630: hinge set param
void fn_10014630(S_joint38* jj, int parameter, dR value) {
    auto* j = static_cast<S_hinge130*>(jj);
    if (j == nullptr) fn_1001ac70();
    if (j->vtable != &g_jointHinge) fn_1001ac70();
    fn_10012fa0(&j->limot, parameter, value);
}

// ------------------------------------------------------------------------------------------------
// slider (record 0x1003f6f0; unreachable in riwc: nothing creates one)

// 0x10014690
static void fn_10014690(S_joint38* jj) {
    auto* j = static_cast<S_slider0f0*>(jj);
    fn_1001ac80(j->axis1, 4);
    j->axis1[0] = 1.0;
    fn_1001ac80(j->qrel, 4);
    fn_1001ac80(j->offset, 4);
    limotInit(&j->limot, j->world);
}

// 0x10014770: slider position, returned on the x87 stack (rea listing; the decompile lost the
// return). unreachable in riwc: its only caller is 0x10014920
dR fn_10014770(S_joint38* jj) {
    auto* j = static_cast<S_slider0f0*>(jj);
    if (j == nullptr) fn_1001ac70();
    if (j->vtable != &g_jointSlider) fn_1001ac70();
    const S_body250* b1 = j->node[0].body;
    const S_body250* b2 = j->node[1].body;
    dR q[3];
    if (b2 != nullptr) {
        dR r[3];
        mul0(r, b2->R, j->offset);
        for (int k = 0; k < 3; k++) q[k] = (b1->pos[k] - r[k]) - b2->pos[k];
    } else {
        for (int k = 0; k < 3; k++) q[k] = b1->pos[k] - j->offset[k];
    }
    dR ax[3];
    mul0(ax, b1->R, j->axis1);
    return (q[2] * ax[2] + q[1] * ax[1]) + q[0] * ax[0];
}

// 0x10014920
static void fn_10014920(S_joint38* jj, S_info1* info) {
    auto* j = static_cast<S_slider0f0*>(jj);
    info->nub = 5;
    if (x87::le(j->limot.fmax, 0.0)) info->m = 5;
    else info->m = 6;
    j->limot.limit = 0;
    if ((x87::lt(-kInf, j->limot.lostop) || x87::lt(j->limot.histop, kInf)) &&
        x87::le(j->limot.lostop, j->limot.histop)) {
        const dR pos = fn_10014770(j);
        if (x87::le(pos, j->limot.lostop)) {
            j->limot.limit = 1;
            j->limot.limitErr = pos - j->limot.lostop;
            info->m = 6;
            return;
        }
        if (!x87::lt(pos, j->limot.histop)) {
            j->limot.limit = 2;
            j->limot.limitErr = pos - j->limot.histop;
            info->m = 6;
            return;
        }
    }
}

// 0x10014a00: the angular rows go to J1a/J2a, the two linear ones to J1l/J2l; the cross terms of rows
// 3 and 4 are written to J2a twice and never to J1a
static void fn_10014a00(S_joint38* jj, S_info2* info) {
    auto* j = static_cast<S_slider0f0*>(jj);
    const int s = info->rowskip;
    const S_body250* b1 = j->node[0].body;
    const S_body250* b2 = j->node[1].body;
    dR c[3] = {0, 0, 0};
    if (b2 != nullptr) {
        for (int k = 0; k < 3; k++) c[k] = b2->pos[k] - b1->pos[k];
    }
    info->J1a[0] = 1.0;
    info->J1a[s + 1] = 1.0;
    info->J1a[2 * s + 2] = 1.0;
    if (b2 != nullptr) {
        info->J2a[0] = -1.0;
        info->J2a[s + 1] = -1.0;
        info->J2a[2 * s + 2] = -1.0;
    }
    const dR* R1 = b1->R;
    dR ax1[4];
    ax1[0] = R1[2] * j->axis1[2] + R1[1] * j->axis1[1] + j->axis1[0] * R1[0];
    ax1[1] = R1[6] * j->axis1[2] + R1[5] * j->axis1[1] + R1[4] * j->axis1[0];
    ax1[2] = R1[10] * j->axis1[2] + R1[9] * j->axis1[1] + j->axis1[0] * R1[8];
    dR p[4], q[4];
    fn_1000e2d0(ax1, p, q);
    const int s3 = 3 * s, s4 = 4 * s;
    if (b2 != nullptr) {
        dR t[3];
        t[0] = (p[2] * c[1] - p[1] * c[2]) * 0.5;
        t[1] = (p[0] * c[2] - c[0] * p[2]) * 0.5;
        t[2] = (c[0] * p[1] - p[0] * c[1]) * 0.5;
        for (int k = 0; k < 3; k++) info->J2a[s3 + k] = t[k];
        for (int k = 0; k < 3; k++) info->J2a[s3 + k] = t[k];
        t[0] = (q[2] * c[1] - q[1] * c[2]) * 0.5;
        t[1] = (q[0] * c[2] - q[2] * c[0]) * 0.5;
        t[2] = (q[1] * c[0] - q[0] * c[1]) * 0.5;
        for (int k = 0; k < 3; k++) info->J2a[s4 + k] = t[k];
        for (int k = 0; k < 3; k++) info->J2a[s4 + k] = t[k];
        for (int k = 0; k < 3; k++) info->J2l[s3 + k] = -p[k];
        for (int k = 0; k < 3; k++) info->J2l[s4 + k] = -q[k];
    }
    for (int k = 0; k < 3; k++) info->J1l[s3 + k] = p[k];
    for (int k = 0; k < 3; k++) info->J1l[s4 + k] = q[k];
    dR qq[4];
    if (b2 == nullptr) {
        fn_10019410(qq, b1->q, j->qrel);
    } else {
        dR qt[4];
        fn_10019290(qt, b1->q, b2->q);
        fn_10019350(qq, qt, j->qrel);
    }
    if (x87::lt(qq[0], 0.0)) {
        qq[1] = -qq[1];
        qq[2] = -qq[2];
        qq[3] = -qq[3];
    }
    const dR e1 = qq[3] * R1[6] + qq[2] * R1[5] + qq[1] * R1[4];
    const dR e2 = qq[3] * R1[10] + qq[2] * R1[9] + qq[1] * R1[8];
    const dR k = info->erp * info->fps;
    dR t = (qq[3] * R1[2] + qq[2] * R1[1] + qq[1] * R1[0]) * k;
    info->c[0] = t + t;
    t = e1 * k;
    info->c[1] = t + t;
    t = e2 * k;
    info->c[2] = t + t;
    if (b2 == nullptr) {
        dR d[3];
        for (int i = 0; i < 3; i++) d[i] = j->offset[i] - b1->pos[i];
        info->c[3] = (d[1] * p[1] + d[2] * p[2] + d[0] * p[0]) * k;
        info->c[4] = (d[1] * q[1] + d[2] * q[2] + d[0] * q[0]) * k;
    } else {
        const dR* R2 = b2->R;
        dR r[3];
        r[0] = R2[1] * j->offset[1] + R2[2] * j->offset[2] + j->offset[0] * R2[0];
        r[1] = R2[5] * j->offset[1] + R2[6] * j->offset[2] + R2[4] * j->offset[0];
        r[2] = R2[9] * j->offset[1] + R2[10] * j->offset[2] + j->offset[0] * R2[8];
        for (int i = 0; i < 3; i++) c[i] = r[i] + c[i];
        info->c[3] = (c[0] * p[0] + c[2] * p[2] + p[1] * c[1]) * k;
        info->c[4] = (q[0] * c[0] + q[2] * c[2] + q[1] * c[1]) * k;
    }
    fn_100130d0(&j->limot, j, info, 5, ax1, 0);
}

// ------------------------------------------------------------------------------------------------
// contact (record 0x1003f708)

// 0x100150e0
static void fn_100150e0(S_joint38* jj) {
    auto* j = static_cast<S_jcontact108*>(jj);
    j->contact.surface.mu = 0.0;
    j->contact.surface.mode = 0;
    fn_1001ac80(j->contact.geom.pos, 4);
    fn_1001ac80(j->contact.geom.normal, 4);
    j->contact.geom.depth = 0.0;
}

// 0x10015120: m 1 to 3 by mu, mu2 and the mode's mu2 bit; nub counts the infinite ones
static void fn_10015120(S_joint38* jj, S_info1* info) {
    auto* j = static_cast<S_jcontact108*>(jj);
    S_surf58& s = j->contact.surface;
    int m = 1;
    int nub = 0;
    if (x87::lt(s.mu, 0.0)) s.mu = 0.0;
    if ((s.mode & 1) == 0) {
        if (!x87::le(s.mu, 0.0)) m = 3;
        if (x87::eq(s.mu, kInf)) nub = 2;
    } else {
        if (!x87::le(s.mu, 0.0)) m = 2;
        if (x87::lt(s.mu2, 0.0)) s.mu2 = 0.0;
        if (!x87::le(s.mu2, 0.0)) m = m + 1;
        nub = x87::eq(s.mu, kInf) ? 1 : 0;
        if (x87::eq(s.mu2, kInf)) {
            j->theM = m;
            info->nub = nub + 1;
            info->m = m;
            return;
        }
    }
    j->theM = m;
    info->nub = nub;
    info->m = m;
}

// 0x100151f0
static void fn_100151f0(S_joint38* jj, S_info2* info) {
    auto* j = static_cast<S_jcontact108*>(jj);
    const int s = info->rowskip;
    const int s2 = 2 * s;
    const S_contactC8& ct = j->contact;
    const S_surf58& sf = ct.surface;
    dR normal[3];
    normal[0] = ct.geom.normal[0];
    if ((j->flags & kJointReverse) == 0) {
        normal[1] = ct.geom.normal[1];
        normal[2] = ct.geom.normal[2];
    } else {
        normal[0] = -normal[0];
        normal[1] = -ct.geom.normal[1];
        normal[2] = -ct.geom.normal[2];
    }
    const S_body250* b1 = j->node[0].body;
    const S_body250* b2 = j->node[1].body;
    dR c1[3], c2[3] = {0, 0, 0};
    for (int k = 0; k < 3; k++) c1[k] = ct.geom.pos[k] - b1->pos[k];
    info->J1l[0] = normal[0];
    info->J1l[1] = normal[1];
    info->J1l[2] = normal[2];
    info->J1a[0] = c1[1] * normal[2] - c1[2] * normal[1];
    info->J1a[1] = c1[2] * normal[0] - c1[0] * normal[2];
    info->J1a[2] = c1[0] * normal[1] - c1[1] * normal[0];
    if (b2 != nullptr) {
        for (int k = 0; k < 3; k++) c2[k] = ct.geom.pos[k] - b2->pos[k];
        info->J2l[0] = -normal[0];
        info->J2l[1] = -normal[1];
        info->J2l[2] = -normal[2];
        info->J2a[0] = -(c2[1] * normal[2] - c2[2] * normal[1]);
        info->J2a[1] = -(c2[2] * normal[0] - c2[0] * normal[2]);
        info->J2a[2] = -(c2[0] * normal[1] - c2[1] * normal[0]);
    }
    dR erp = info->erp;
    if ((sf.mode & 8) != 0) erp = sf.softErp;
    info->c[0] = erp * info->fps * ct.geom.depth;
    if ((sf.mode & 0x10) != 0) info->cfm[0] = sf.softCfm;
    if ((sf.mode & 4) != 0) {
        const dR* J1l = info->J1l;
        const dR* J1a = info->J1a;
        // each body's angular and linear sums, last term first (rea listing 0x100154ba)
        dR outgoing = ((J1a[2] * b1->avel[2] + J1a[1] * b1->avel[1]) + J1a[0] * b1->avel[0]) +
                          ((J1l[2] * b1->lvel[2] + J1l[1] * b1->lvel[1]) + b1->lvel[0] * J1l[0]);
        if (b2 != nullptr) {
            const dR* J2l = info->J2l;
            const dR* J2a = info->J2a;
            outgoing = (((J2a[2] * b2->avel[2] + J2a[1] * b2->avel[1]) + J2a[0] * b2->avel[0]) +
                        ((J2l[2] * b2->lvel[2] + J2l[1] * b2->lvel[1]) + b2->lvel[0] * J2l[0])) +
                       outgoing;
        }
        if (!x87::lt(sf.bounceVel, 0.0) && !x87::le(-outgoing, sf.bounceVel)) {
            const dR newc = -(outgoing * sf.bounce);
            if (!x87::le(newc, info->c[0])) info->c[0] = newc;
        }
    }
    info->lo[0] = 0.0;
    info->hi[0] = kInf;
    dR t1[3], t2[3];
    if (1 < j->theM) {
        if ((sf.mode & 2) == 0) {
            dR p[4], q[4];
            fn_1000e2d0(normal, p, q);
            for (int k = 0; k < 3; k++) {
                t1[k] = p[k];
                t2[k] = q[k];
            }
        } else {
            const dR* f = ct.fdir1;
            t1[0] = f[0];
            t1[1] = f[1];
            t1[2] = f[2];
            t2[0] = f[2] * normal[1] - f[1] * normal[2];
            t2[1] = f[0] * normal[2] - f[2] * normal[0];
            t2[2] = f[1] * normal[0] - f[0] * normal[1];
        }
        info->J1l[s + 0] = t1[0];
        info->J1l[s + 1] = t1[1];
        info->J1l[s + 2] = t1[2];
        info->J1a[s + 0] = t1[2] * c1[1] - t1[1] * c1[2];
        info->J1a[s + 1] = t1[0] * c1[2] - t1[2] * c1[0];
        info->J1a[s + 2] = t1[1] * c1[0] - t1[0] * c1[1];
        if (b2 != nullptr) {
            info->J2l[s + 0] = -t1[0];
            info->J2l[s + 1] = -t1[1];
            info->J2l[s + 2] = -t1[2];
            info->J2a[s + 0] = -(t1[2] * c2[1] - t1[1] * c2[2]);
            info->J2a[s + 1] = -(t1[0] * c2[2] - t1[2] * c2[0]);
            info->J2a[s + 2] = -(t1[1] * c2[0] - t1[0] * c2[1]);
        }
        if ((sf.mode & 0x20) != 0) info->c[1] = sf.motion1;
        info->lo[1] = -sf.mu;
        info->hi[1] = sf.mu;
        if ((sf.mode & 0x1000) != 0) info->findex[1] = 0;
        if ((sf.mode & 0x80) != 0) info->cfm[1] = sf.slip1;
    }
    if (2 < j->theM) {
        info->J1l[s2 + 0] = t2[0];
        info->J1l[s2 + 1] = t2[1];
        info->J1l[s2 + 2] = t2[2];
        info->J1a[s2 + 0] = t2[2] * c1[1] - t2[1] * c1[2];
        info->J1a[s2 + 1] = t2[0] * c1[2] - t2[2] * c1[0];
        info->J1a[s2 + 2] = t2[1] * c1[0] - t2[0] * c1[1];
        if (b2 != nullptr) {
            info->J2l[s2 + 0] = -t2[0];
            info->J2l[s2 + 1] = -t2[1];
            info->J2l[s2 + 2] = -t2[2];
            info->J2a[s2 + 0] = -(t2[2] * c2[1] - t2[1] * c2[2]);
            info->J2a[s2 + 1] = -(t2[0] * c2[2] - t2[2] * c2[0]);
            info->J2a[s2 + 2] = -(t2[1] * c2[0] - t2[0] * c2[1]);
        }
        if ((sf.mode & 0x40) != 0) info->c[2] = sf.motion2;
        if ((sf.mode & 1) == 0) {
            info->lo[2] = -sf.mu;
            info->hi[2] = sf.mu;
        } else {
            info->lo[2] = -sf.mu2;
            info->hi[2] = sf.mu2;
        }
        if ((sf.mode & 0x2000) != 0) info->findex[2] = 0;
        if ((sf.mode & 0x100) != 0) info->cfm[2] = sf.slip2;
    }
}

// ------------------------------------------------------------------------------------------------
// hinge2 (record 0x1003f720; unreachable in riwc: its create function 0x1000d690 is only called from
// 0x10003480 and 0x10007c00, both unreachable)

// 0x100158d0
static void fn_100158d0(S_joint38* jj) {
    auto* j = static_cast<S_hinge2_1c8*>(jj);
    fn_1001ac80(j->anchor1, 4);
    fn_1001ac80(j->anchor2, 4);
    fn_1001ac80(j->axis1, 4);
    j->axis1[0] = 1.0;
    fn_1001ac80(j->axis2, 4);
    j->axis2[1] = 1.0;
    j->c0 = 0.0;
    j->s0 = 0.0;
    fn_1001ac80(j->v1, 4);
    j->v1[0] = 1.0;
    fn_1001ac80(j->v2, 4);
    j->v2[1] = 1.0;
    limotInit(&j->limot1, j->world);
    limotInit(&j->limot2, j->world);
    j->suspErp = j->world->erp;
    j->suspCfm = j->world->cfm;
    j->flags = j->flags | 4;
}

// 0x10016e90: hinge2 angle 1
dR fn_10016e90(S_joint38* jj) {
    auto* j = static_cast<S_hinge2_1c8*>(jj);
    if (j == nullptr) fn_1001ac70();
    if (j->vtable != &g_jointHinge2) fn_1001ac70();
    const S_body250* b1 = j->node[0].body;
    if (b1 == nullptr) return 0.0;
    const dR* R2 = j->node[1].body->R;
    const dR a0 = R2[2] * j->axis2[2] + R2[1] * j->axis2[1] + j->axis2[0] * R2[0];
    const dR a1 = R2[6] * j->axis2[2] + R2[5] * j->axis2[1] + j->axis2[0] * R2[4];
    const dR a2 = R2[10] * j->axis2[2] + R2[9] * j->axis2[1] + j->axis2[0] * R2[8];
    const dR* R1 = b1->R;
    const dR w0 = a2 * R1[8] + a1 * R1[4] + a0 * R1[0];
    const dR w1 = a2 * R1[9] + a1 * R1[5] + a0 * R1[1];
    const dR w2 = a2 * R1[10] + a1 * R1[6] + a0 * R1[2];
    return -x87::st(x87::fpatan((w2 * j->v2[2] + w1 * j->v2[1]) + w0 * j->v2[0],
                                (w2 * j->v1[2] + w1 * j->v1[1]) + w0 * j->v1[0]));
}

// 0x10015af0
static void fn_10015af0(S_joint38* jj, S_info1* info) {
    auto* j = static_cast<S_hinge2_1c8*>(jj);
    info->m = 4;
    info->nub = 4;
    bool count;
    if ((x87::lt(j->limot1.lostop, -kPi) && !x87::le(j->limot1.histop, kPi)) ||
        !x87::le(j->limot1.lostop, j->limot1.histop)) {
        count = !x87::le(j->limot1.fmax, 0.0);
    } else {
        const dR* R2 = j->node[1].body->R;
        dR a[3];
        a[0] = R2[2] * j->axis2[2] + R2[1] * j->axis2[1] + R2[0] * j->axis2[0];
        a[1] = fn_10013920(R2 + 4, j->axis2);
        a[2] = fn_10013920(R2 + 8, j->axis2);
        const dR* R1 = j->node[0].body->R;
        const dR w0 = a[2] * R1[8] + a[1] * R1[4] + a[0] * R1[0];
        const dR w1 = fn_10015cc0(R1 + 1, a);
        const dR w2 = fn_10015cc0(R1 + 2, a);
        const dR angle = -x87::st(x87::fpatan((w2 * j->v2[2] + w1 * j->v2[1]) + w0 * j->v2[0],
                                                  (w2 * j->v1[2] + w1 * j->v1[1]) + w0 * j->v1[0]));
        if (!x87::le(angle, j->limot1.lostop)) {
            if (x87::lt(angle, j->limot1.histop)) {
                j->limot1.limit = 0;
                count = !x87::le(j->limot1.fmax, 0.0);
            } else {
                j->limot1.limit = 2;
                j->limot1.limitErr = angle - j->limot1.histop;
                count = true;
            }
        } else {
            j->limot1.limit = 1;
            j->limot1.limitErr = angle - j->limot1.lostop;
            count = true;
        }
    }
    if (count) info->m = info->m + 1;
    j->limot2.limit = 0;
    if (!x87::le(j->limot2.fmax, 0.0)) info->m = info->m + 1;
}

// 0x10015f60: the four rows of a hinge2 with the suspension along ax1
static void fn_10015f60(S_hinge2_1c8* j, S_info2* info, const dR* anchor1, const dR* anchor2,
                        const dR* ax1, dR suspErp) {
    const int s = info->rowskip;
    dR p[4], q[4];
    fn_1000e2d0(ax1, p, q);
    for (int k = 0; k < 3; k++) info->J1l[k] = ax1[k];
    for (int k = 0; k < 3; k++) info->J1l[s + k] = p[k];
    for (int k = 0; k < 3; k++) info->J1l[2 * s + k] = q[k];
    const S_body250* b1 = j->node[0].body;
    const S_body250* b2 = j->node[1].body;
    dR a1[3], a2[3] = {0, 0, 0};
    mul0(a1, b1->R, anchor1);
    info->J1a[0] = a1[1] * ax1[2] - a1[2] * ax1[1];
    info->J1a[1] = a1[2] * ax1[0] - a1[0] * ax1[2];
    info->J1a[2] = a1[0] * ax1[1] - a1[1] * ax1[0];
    info->J1a[s + 0] = p[2] * a1[1] - p[1] * a1[2];
    info->J1a[s + 1] = p[0] * a1[2] - p[2] * a1[0];
    info->J1a[s + 2] = p[1] * a1[0] - p[0] * a1[1];
    info->J1a[2 * s + 0] = q[2] * a1[1] - q[1] * a1[2];
    info->J1a[2 * s + 1] = q[0] * a1[2] - q[2] * a1[0];
    info->J1a[2 * s + 2] = q[1] * a1[0] - q[0] * a1[1];
    if (b2 != nullptr) {
        for (int k = 0; k < 3; k++) info->J2l[k] = -ax1[k];
        for (int k = 0; k < 3; k++) info->J2l[s + k] = -p[k];
        for (int k = 0; k < 3; k++) info->J2l[2 * s + k] = -q[k];
        const dR* R2 = b2->R;
        a2[0] = R2[2] * anchor2[2] + R2[1] * anchor2[1] + R2[0] * anchor2[0];
        a2[1] = R2[6] * anchor2[2] + R2[5] * anchor2[1] + anchor2[0] * R2[4];
        a2[2] = R2[10] * anchor2[2] + R2[9] * anchor2[1] + R2[8] * anchor2[0];
        info->J2a[0] = -(a2[1] * ax1[2] - a2[2] * ax1[1]);
        info->J2a[1] = -(a2[2] * ax1[0] - a2[0] * ax1[2]);
        info->J2a[2] = -(a2[0] * ax1[1] - a2[1] * ax1[0]);
        info->J2a[s + 0] = -(a2[1] * p[2] - a2[2] * p[1]);
        info->J2a[s + 1] = -(a2[2] * p[0] - a2[0] * p[2]);
        info->J2a[s + 2] = -(a2[0] * p[1] - a2[1] * p[0]);
        info->J2a[2 * s + 0] = -(a2[1] * q[2] - a2[2] * q[1]);
        info->J2a[2 * s + 1] = -(a2[2] * q[0] - a2[0] * q[2]);
        info->J2a[2 * s + 2] = -(a2[0] * q[1] - a2[1] * q[0]);
    }
    const dR fps = info->fps;
    const dR k = info->erp * info->fps;
    for (int i = 0; i < 3; i++) a1[i] = b1->pos[i] + a1[i];
    if (b2 != nullptr) {
        for (int i = 0; i < 3; i++) a2[i] = b2->pos[i] + a2[i];
        info->c[0] = ((a2[0] * ax1[0] + a2[1] * ax1[1] + a2[2] * ax1[2]) -
                      (a1[0] * ax1[0] + a1[1] * ax1[1] + a1[2] * ax1[2])) * suspErp * fps;
        info->c[1] = (a2[0] * p[0] + a2[1] * p[1] + a2[2] * p[2] - (p[0] * a1[0] + p[2] * a1[2] + p[1] * a1[1])) * k;
        info->c[2] = (a2[0] * q[0] + a2[1] * q[1] + a2[2] * q[2] - (q[0] * a1[0] + q[2] * a1[2] + q[1] * a1[1])) * k;
        return;
    }
    info->c[0] = ((anchor2[1] * ax1[1] + anchor2[2] * ax1[2] + anchor2[0] * ax1[0]) -
                  (a1[0] * ax1[0] + a1[1] * ax1[1] + a1[2] * ax1[2])) * suspErp * fps;
    info->c[1] = ((p[0] * anchor2[0] + p[1] * anchor2[1] + p[2] * anchor2[2]) -
                  (p[1] * a1[1] + p[2] * a1[2] + p[0] * a1[0])) * k;
    info->c[2] = ((q[0] * anchor2[0] + q[1] * anchor2[1] + q[2] * anchor2[2]) -
                  (q[1] * a1[1] + q[2] * a1[2] + q[0] * a1[0])) * k;
}

// 0x10015ce0
static void fn_10015ce0(S_joint38* jj, S_info2* info) {
    auto* j = static_cast<S_hinge2_1c8*>(jj);
    const dR* R1 = j->node[0].body->R;
    dR ax1[3], ax2[3];
    ax1[0] = R1[1] * j->axis1[1] + R1[2] * j->axis1[2] + R1[0] * j->axis1[0];
    ax1[1] = R1[5] * j->axis1[1] + R1[6] * j->axis1[2] + j->axis1[0] * R1[4];
    ax1[2] = R1[9] * j->axis1[1] + R1[10] * j->axis1[2] + j->axis1[0] * R1[8];
    const dR* R2 = j->node[1].body->R;
    ax2[0] = R2[2] * j->axis2[2] + R2[1] * j->axis2[1] + R2[0] * j->axis2[0];
    ax2[1] = R2[6] * j->axis2[2] + R2[5] * j->axis2[1] + j->axis2[0] * R2[4];
    ax2[2] = R2[10] * j->axis2[2] + R2[9] * j->axis2[1] + j->axis2[0] * R2[8];
    dR q[4];
    q[0] = ax2[2] * ax1[1] - ax2[1] * ax1[2];
    q[1] = ax2[0] * ax1[2] - ax1[0] * ax2[2];
    q[2] = ax1[0] * ax2[1] - ax2[0] * ax1[1];
    const dR q2z = q[2] * q[2], q2y = q[1] * q[1], q2x = q[0] * q[0];
    const dR d0 = ax1[0] * ax2[0], d2 = ax1[2] * ax2[2], d1 = ax2[1] * ax1[1];
    fn_1000e000(q);
    fn_10015f60(j, info, j->anchor1, j->anchor2, ax1, j->suspErp);
    const int s3 = 3 * info->rowskip;
    info->J1a[s3 + 0] = q[0];
    info->J1a[s3 + 1] = q[1];
    info->J1a[s3 + 2] = q[2];
    if (j->node[1].body != nullptr) {
        info->J2a[s3 + 0] = -q[0];
        info->J2a[s3 + 1] = -q[1];
        info->J2a[s3 + 2] = -q[2];
    }
    info->c[3] = info->erp * info->fps * (num::sqrt(q2z + q2y + q2x) * j->c0 - (d0 + d2 + d1) * j->s0);
    const int row = fn_100130d0(&j->limot1, j, info, 4, ax1, 1);
    fn_100130d0(&j->limot2, j, info, row + 4, ax2, 1);
    info->cfm[0] = j->suspCfm;
}

// 0x10016630: makes v1, v2 from the two axes (hinge2)
static void fn_10016630(S_hinge2_1c8* j) {
    const S_body250* b1 = j->node[0].body;
    if (b1 == nullptr) return;
    const dR* R1 = b1->R;
    dR ax1[3], ax2[3];
    ax1[0] = R1[2] * j->axis1[2] + R1[1] * j->axis1[1] + R1[0] * j->axis1[0];
    ax1[1] = R1[6] * j->axis1[2] + R1[5] * j->axis1[1] + R1[4] * j->axis1[0];
    ax1[2] = R1[10] * j->axis1[2] + R1[9] * j->axis1[1] + R1[8] * j->axis1[0];
    const dR* R2 = j->node[1].body->R;
    ax2[0] = R2[1] * j->axis2[1] + R2[2] * j->axis2[2] + R2[0] * j->axis2[0];
    ax2[1] = R2[5] * j->axis2[1] + R2[6] * j->axis2[2] + j->axis2[0] * R2[4];
    ax2[2] = R2[9] * j->axis2[1] + R2[10] * j->axis2[2] + j->axis2[0] * R2[8];
    const bool any1 = !x87::eq(ax1[0], 0.0) || !x87::eq(ax1[1], 0.0) || !x87::eq(ax1[2], 0.0);
    const bool any2 = !x87::eq(ax2[0], 0.0) || !x87::eq(ax2[1], 0.0) || !x87::eq(ax2[2], 0.0);
    const bool diff = !x87::eq(ax1[0], ax2[0]) || !x87::eq(ax1[1], ax2[1]) || !x87::eq(ax1[2], ax2[2]);
    if (any1 && any2 && diff) {
        const dR a20 = ax2[0], a21 = ax2[1], a22 = ax2[2];
        dR w[4];
        for (int i = 0; i < 3; i++) w[i] = ax2[i] - (a20 * ax1[0] + a21 * ax1[1] + a22 * ax1[2]) * ax1[i];
        fn_1000e000(w);
        const dR c0 = w[2] * ax1[1] - w[1] * ax1[2];
        const dR c1 = w[0] * ax1[2] - w[2] * ax1[0];
        const dR c2 = w[1] * ax1[0] - w[0] * ax1[1];
        j->v1[0] = w[2] * R1[8] + w[1] * R1[4] + w[0] * R1[0];
        j->v1[1] = w[2] * R1[9] + w[1] * R1[5] + w[0] * R1[1];
        j->v1[2] = w[2] * R1[10] + w[1] * R1[6] + w[0] * R1[2];
        const dR* R = j->node[0].body->R;
        j->v2[0] = c2 * R[8] + c1 * R[4] + c0 * R[0];
        j->v2[1] = c2 * R[9] + c1 * R[5] + c0 * R[1];
        j->v2[2] = c2 * R[10] + c1 * R[6] + c0 * R[2];
    }
}

// 0x100165b0: hinge2 set anchor
void fn_100165b0(S_joint38* jj, dR x, dR y, dR z) {
    auto* j = static_cast<S_hinge2_1c8*>(jj);
    if (j == nullptr) fn_1001ac70();
    if (j->vtable != &g_jointHinge2) fn_1001ac70();
    fn_10013940(j, x, y, z, j->anchor1, j->anchor2);
    fn_10016630(j);
}

namespace {
// what 0x10016910 and 0x10016b60 do after their axis: the axis[3] zero and c0, s0 from both axes
void hinge2AxesAngle(S_hinge2_1c8* j) {
    j->axis1[3] = 0.0;
    const dR* R1 = j->node[0].body->R;
    const dR a0 = j->axis1[0] * R1[0] + R1[1] * j->axis1[1] + R1[2] * j->axis1[2];
    const dR a1 = R1[4] * j->axis1[0] + R1[5] * j->axis1[1] + R1[6] * j->axis1[2];
    const dR a2 = R1[8] * j->axis1[0] + R1[9] * j->axis1[1] + R1[10] * j->axis1[2];
    const dR* R2 = j->node[1].body->R;
    const dR b0 = R2[0] * j->axis2[0] + R2[2] * j->axis2[2] + R2[1] * j->axis2[1];
    const dR b1 = j->axis2[0] * R2[4] + R2[6] * j->axis2[2] + R2[5] * j->axis2[1];
    const dR b2 = j->axis2[0] * R2[8] + R2[10] * j->axis2[2] + R2[9] * j->axis2[1];
    const dR c0 = b2 * a1 - b1 * a2;
    const dR c1 = b0 * a2 - a0 * b2;
    const dR c2 = a0 * b1 - b0 * a1;
    j->s0 = num::sqrt(c0 * c0 + c1 * c1 + c2 * c2);
    j->c0 = b1 * a1 + a2 * b2 + a0 * b0;
}
}  // namespace

// 0x10016910: hinge2 set axis 1
void fn_10016910(S_joint38* jj, dR x, dR y, dR z) {
    auto* j = static_cast<S_hinge2_1c8*>(jj);
    if (j == nullptr) fn_1001ac70();
    if (j->vtable != &g_jointHinge2) fn_1001ac70();
    if (j->node[0].body != nullptr) {
        dR q[4] = {x, y, z, 0.0};
        fn_1000e000(q);
        const dR* R = j->node[0].body->R;
        j->axis1[0] = q[2] * R[8] + q[1] * R[4] + q[0] * R[0];
        j->axis1[1] = q[2] * R[9] + q[1] * R[5] + q[0] * R[1];
        j->axis1[2] = q[2] * R[10] + q[1] * R[6] + q[0] * R[2];
        hinge2AxesAngle(j);
    }
    fn_10016630(j);
}

// 0x10016b60: hinge2 set axis 2
void fn_10016b60(S_joint38* jj, dR x, dR y, dR z) {
    auto* j = static_cast<S_hinge2_1c8*>(jj);
    if (j == nullptr) fn_1001ac70();
    if (j->vtable != &g_jointHinge2) fn_1001ac70();
    if (j->node[1].body != nullptr) {
        dR q[4] = {x, y, z, 0.0};
        fn_1000e000(q);
        const dR* R = j->node[1].body->R;
        j->axis2[0] = q[2] * R[8] + q[1] * R[4] + q[0] * R[0];
        j->axis2[1] = q[2] * R[9] + q[1] * R[5] + q[0] * R[1];
        j->axis2[2] = q[2] * R[10] + q[1] * R[6] + q[0] * R[2];
        // axis1 is read the other way round here
        j->axis1[3] = 0.0;
        const dR* R1 = j->node[0].body->R;
        const dR a0 = R1[1] * j->axis1[1] + R1[2] * j->axis1[2] + j->axis1[0] * R1[0];
        const dR a1 = R1[5] * j->axis1[1] + R1[6] * j->axis1[2] + R1[4] * j->axis1[0];
        const dR a2 = R1[9] * j->axis1[1] + R1[10] * j->axis1[2] + R1[8] * j->axis1[0];
        const dR* R2 = j->node[1].body->R;
        const dR b0 = R2[1] * j->axis2[1] + R2[2] * j->axis2[2] + R2[0] * j->axis2[0];
        const dR b1 = R2[5] * j->axis2[1] + R2[6] * j->axis2[2] + j->axis2[0] * R2[4];
        const dR b2 = R2[9] * j->axis2[1] + R2[10] * j->axis2[2] + j->axis2[0] * R2[8];
        const dR c0 = b2 * a1 - b1 * a2;
        const dR c1 = b0 * a2 - a0 * b2;
        const dR c2 = a0 * b1 - b0 * a1;
        j->s0 = num::sqrt(c2 * c2 + c1 * c1 + c0 * c0);
        j->c0 = a0 * b0 + a2 * b2 + b1 * a1;
    }
    fn_10016630(j);
}

// 0x10016dc0: hinge2 set param: 0x100 + n the second limot, 9 suspension erp, 10 suspension cfm
void fn_10016dc0(S_joint38* jj, int parameter, dR value) {
    auto* j = static_cast<S_hinge2_1c8*>(jj);
    if (j == nullptr) fn_1001ac70();
    if (j->vtable != &g_jointHinge2) fn_1001ac70();
    if ((parameter & 0xff00) == 0x100) {
        fn_10012fa0(&j->limot2, parameter & 0xff, value);
        return;
    }
    if (parameter == 9) {
        j->suspErp = value;
        return;
    }
    if (parameter == 10) {
        j->suspCfm = value;
        return;
    }
    fn_10012fa0(&j->limot1, parameter, value);
}

// ------------------------------------------------------------------------------------------------
// universal (record 0x1003f738; unreachable in riwc: nothing creates one)

// 0x10017000
static void fn_10017000(S_joint38* jj) {
    auto* j = static_cast<S_universal1a8*>(jj);
    fn_1001ac80(j->anchor1, 4);
    fn_1001ac80(j->anchor2, 4);
    fn_1001ac80(j->axis1, 4);
    j->axis1[0] = 1.0;
    fn_1001ac80(j->axis2, 4);
    j->axis2[1] = 1.0;
    fn_1001ac80(j->qrel1, 4);
    fn_1001ac80(j->qrel2, 4);
    limotInit(&j->limot1, j->world);
    limotInit(&j->limot2, j->world);
}

// 0x10017510: the angle of a relative quaternion about an axis
static dR fn_10017510(const dR* q, const dR* axis) {
    dR cost = q[0];
    if (x87::lt((q[3] * axis[2] + q[2] * axis[1]) + q[1] * axis[0], 0.0)) cost = -cost;
    dR theta = 2.0 * x87::st(x87::fpatan(num::sqrt(q[1] * q[1] + q[2] * q[2] + q[3] * q[3]), cost));
    if (!x87::le(theta, kPi)) theta = theta - kTwoPi;
    return -theta;
}

// 0x10017580: universal angle 2
static dR fn_10017580(S_universal1a8* j) {
    const S_body250* b1 = j->node[0].body;
    if (b1 == nullptr) return 0.0;
    const dR* R1 = b1->R;
    dR ax1[3], ax2[3];
    ax1[0] = R1[2] * j->axis1[2] + R1[1] * j->axis1[1] + R1[0] * j->axis1[0];
    ax1[1] = R1[6] * j->axis1[2] + R1[5] * j->axis1[1] + R1[4] * j->axis1[0];
    ax1[2] = R1[10] * j->axis1[2] + R1[9] * j->axis1[1] + R1[8] * j->axis1[0];
    const S_body250* b2 = j->node[1].body;
    if (b2 == nullptr) {
        ax2[0] = j->axis2[0];
        ax2[1] = j->axis2[1];
        ax2[2] = j->axis2[2];
    } else {
        const dR* R2 = b2->R;
        ax2[0] = R2[2] * j->axis2[2] + R2[1] * j->axis2[1] + R2[0] * j->axis2[0];
        ax2[1] = R2[6] * j->axis2[2] + R2[5] * j->axis2[1] + j->axis2[0] * R2[4];
        ax2[2] = fn_10013920(R2 + 8, j->axis2);
    }
    dR R[12], qcross[4], qq[4], qrel[4];
    fn_10018f90(R, ax2[0], ax2[1], ax2[2], ax1[0], ax1[1], ax1[2]);
    fn_100195c0(R, qcross);
    if (b2 == nullptr) {
        fn_10019350(qrel, qcross, j->qrel2);
    } else {
        fn_10019290(qq, b2->q, qcross);
        fn_10019350(qrel, qq, j->qrel2);
    }
    dR cost = qrel[0];
    if (x87::lt((qrel[3] * j->axis2[2] + qrel[2] * j->axis2[1]) + qrel[1] * j->axis2[0], 0.0)) cost = -cost;
    dR theta = 2.0 * x87::st(x87::fpatan(num::sqrt(qrel[3] * qrel[3] + qrel[2] * qrel[2] + qrel[1] * qrel[1]), cost));
    if (!x87::le(theta, kPi)) theta = theta - kTwoPi;
    return theta;  // the dll's `--fVar4`: negated twice
}

// 0x100171c0
static void fn_100171c0(S_joint38* jj, S_info1* info) {
    auto* j = static_cast<S_universal1a8*>(jj);
    info->nub = 4;
    info->m = 4;
    bool limiting1 = !x87::le(j->limot1.fmax, 0.0);
    bool limiting2 = !x87::le(j->limot2.fmax, 0.0);
    bool constraint1 = (!x87::lt(j->limot1.lostop, -kPi) || x87::le(j->limot1.histop, kPi)) &&
                       x87::le(j->limot1.lostop, j->limot1.histop);
    bool constraint2 = (!x87::lt(j->limot2.lostop, -kPi) || x87::le(j->limot2.histop, kPi)) &&
                       x87::le(j->limot2.lostop, j->limot2.histop);
    if (constraint1 || constraint2) {
        dR angle1;
        const S_body250* b1 = j->node[0].body;
        if (b1 == nullptr) {
            angle1 = 0.0;
        } else {
            dR ax1[3], ax2[3];
            ax1[0] = fn_10013920(b1->R + 0, j->axis1);
            ax1[1] = fn_10013920(b1->R + 4, j->axis1);
            ax1[2] = fn_10013920(b1->R + 8, j->axis1);
            if (j->node[1].body == nullptr) {
                ax2[0] = j->axis2[0];
                ax2[1] = j->axis2[1];
                ax2[2] = j->axis2[2];
            } else {
                fn_10014290(ax2, j->node[1].body->R, j->axis2);
            }
            dR R[12], qcross[4], qq[4], qrel[4];
            fn_10018f90(R, ax1[0], ax1[1], ax1[2], ax2[0], ax2[1], ax2[2]);
            fn_100195c0(R, qcross);
            fn_10019290(qq, b1->q, qcross);
            fn_10019350(qrel, qq, j->qrel1);
            angle1 = fn_10017510(qrel, j->axis1);
        }
        const dR angle2 = fn_10017580(j);
        if (constraint1) {
            if (!x87::le(angle1, j->limot1.lostop)) {
                if (x87::lt(angle1, j->limot1.histop)) {
                    j->limot1.limit = 0;
                    goto second;
                }
                j->limot1.limit = 2;
                j->limot1.limitErr = angle1 - j->limot1.histop;
            } else {
                j->limot1.limit = 1;
                j->limot1.limitErr = angle1 - j->limot1.lostop;
            }
            limiting1 = true;
        }
    second:
        if (constraint2) {
            if (!x87::le(angle2, j->limot2.lostop)) {
                if (x87::lt(angle2, j->limot2.histop)) {
                    j->limot2.limit = 0;
                } else {
                    j->limot2.limit = 2;
                    limiting2 = true;
                    j->limot2.limitErr = angle2 - j->limot2.histop;
                }
            } else {
                j->limot2.limit = 1;
                limiting2 = true;
                j->limot2.limitErr = angle2 - j->limot2.lostop;
            }
        }
    }
    if (limiting1) info->m = info->m + 1;
    if (limiting2) info->m = info->m + 1;
}

// 0x100177e0
static void fn_100177e0(S_joint38* jj, S_info2* info) {
    auto* j = static_cast<S_universal1a8*>(jj);
    const int s = info->rowskip;
    info->J1l[0] = 1.0;
    info->J1l[s + 1] = 1.0;
    info->J1l[2 * s + 2] = 1.0;
    const S_body250* b1 = j->node[0].body;
    const S_body250* b2 = j->node[1].body;
    dR a1[3];
    a1[0] = fn_10013920(b1->R + 0, j->anchor1);
    a1[1] = fn_10013920(b1->R + 4, j->anchor1);
    a1[2] = fn_10013920(b1->R + 8, j->anchor1);
    info->J1a[1] = a1[2];
    info->J1a[2] = -a1[1];
    info->J1a[s] = -a1[2];
    info->J1a[s + 2] = a1[0];
    info->J1a[2 * s] = a1[1];
    info->J1a[2 * s + 1] = -a1[0];
    dR a2[3] = {0, 0, 0};
    if (b2 != nullptr) {
        info->J2l[0] = -1.0;
        info->J2l[s + 1] = -1.0;
        info->J2l[2 * s + 2] = -1.0;
        fn_10014290(a2, b2->R, j->anchor2);
        info->J2a[1] = -a2[2];
        info->J2a[2] = a2[1];
        info->J2a[s] = a2[2];
        info->J2a[s + 2] = -a2[0];
        info->J2a[2 * s] = -a2[1];
        info->J2a[2 * s + 1] = a2[0];
    }
    const dR erp = info->erp, fps = info->fps;
    if (b2 == nullptr) {
        for (int k = 0; k < 3; k++) info->c[k] = ((j->anchor2[k] - a1[k]) - b1->pos[k]) * (erp * fps);
    } else {
        for (int k = 0; k < 3; k++) info->c[k] = (((b2->pos[k] + a2[k]) - a1[k]) - b1->pos[k]) * (erp * fps);
    }
    dR ax1[3], ax2[3];
    ax1[0] = fn_10013920(b1->R + 0, j->axis1);
    ax1[1] = fn_10013920(b1->R + 4, j->axis1);
    ax1[2] = fn_10013920(b1->R + 8, j->axis1);
    if (b2 == nullptr) {
        ax2[0] = j->axis2[0];
        ax2[1] = j->axis2[1];
        ax2[2] = j->axis2[2];
    } else {
        fn_10014290(ax2, b2->R, j->axis2);
    }
    dR k = ax1[2] * ax2[2] + ax1[1] * ax2[1] + ax1[0] * ax2[0];
    const dR t0 = ax2[0] - ax1[0] * k;
    const dR t1 = ax2[1] - ax1[1] * k;
    const dR t2 = ax2[2] - k * ax1[2];
    dR p[4];
    p[0] = t2 * ax1[1] - ax1[2] * t1;
    p[1] = ax1[2] * t0 - t2 * ax1[0];
    p[2] = t1 * ax1[0] - ax1[1] * t0;
    fn_1000e000(p);
    const int s3 = 3 * info->rowskip;
    info->J1a[s3 + 0] = p[0];
    info->J1a[s3 + 1] = p[1];
    info->J1a[s3 + 2] = p[2];
    if (b2 != nullptr) {
        info->J2a[s3 + 0] = -p[0];
        info->J2a[s3 + 1] = -p[1];
        info->J2a[s3 + 2] = -p[2];
    }
    info->c[3] = -((ax1[2] * ax2[2] + ax1[1] * ax2[1] + ax1[0] * ax2[0]) * info->erp * info->fps);
    const int row = fn_100130d0(&j->limot1, j, info, 4, ax1, 1);
    fn_100130d0(&j->limot2, j, info, row + 4, ax2, 1);
}

// ------------------------------------------------------------------------------------------------
// amotor (record 0x1003f750; unreachable in riwc: nothing creates one)

// 0x10017c50
static void fn_10017c50(S_joint38* jj) {
    auto* j = static_cast<S_amotor210*>(jj);
    j->num = 0;
    j->mode = 0;
    for (int i = 0; i < 3; i++) {
        j->rel[i] = 0;
        fn_1001ac80(j->axis[i], 4);
        limotInit(&j->limot[i], j->world);
        j->angle[i] = 0.0;
    }
    fn_1001ac80(j->reference1, 4);
    fn_1001ac80(j->reference2, 4);
    j->flags = j->flags | 4;
}

// 0x10018060: the global axes; in user mode an axis relative to body 1 is computed and then copied
// over with the raw axis (only rel == 2 keeps its product)
static void fn_10018060(S_amotor210* j, dR ax[3][4]) {
    if (j->mode != 1) {
        for (int i = 0; i < j->num; i++) {
            const dR* a = j->axis[i];
            if (j->rel[i] == 1) {
                const dR* R = j->node[0].body->R;
                ax[i][0] = R[2] * a[2] + R[1] * a[1] + R[0] * a[0];
                ax[i][1] = R[6] * a[2] + R[5] * a[1] + R[4] * a[0];
                ax[i][2] = R[10] * a[2] + R[9] * a[1] + R[8] * a[0];
            }
            if (j->rel[i] == 2) {
                const dR* R = j->node[1].body->R;
                ax[i][0] = R[2] * a[2] + R[1] * a[1] + R[0] * a[0];
                ax[i][1] = R[6] * a[2] + R[5] * a[1] + R[4] * a[0];
                ax[i][2] = R[10] * a[2] + R[9] * a[1] + R[8] * a[0];
            } else {
                ax[i][0] = a[0];
                ax[i][1] = a[1];
                ax[i][2] = a[2];
            }
        }
        return;
    }
    const dR* R = j->node[0].body->R;
    const dR* a = j->axis[0];
    ax[0][0] = R[1] * a[1] + R[2] * a[2] + R[0] * a[0];
    ax[0][1] = R[5] * a[1] + R[6] * a[2] + a[0] * R[4];
    ax[0][2] = R[9] * a[1] + R[10] * a[2] + a[0] * R[8];
    R = j->node[1].body->R;
    a = j->axis[2];
    ax[2][0] = R[2] * a[2] + R[1] * a[1] + R[0] * a[0];
    ax[2][1] = R[6] * a[2] + R[5] * a[1] + a[0] * R[4];
    ax[2][2] = R[10] * a[2] + R[9] * a[1] + a[0] * R[8];
    ax[1][0] = ax[2][1] * ax[0][2] - ax[0][1] * ax[2][2];
    ax[1][1] = ax[2][2] * ax[0][0] - ax[2][0] * ax[0][2];
    ax[1][2] = ax[2][0] * ax[0][1] - ax[2][1] * ax[0][0];
    fn_1000e000(ax[1]);
}

// 0x10017d70
static void fn_10017d70(S_joint38* jj, S_info1* info) {
    auto* j = static_cast<S_amotor210*>(jj);
    info->m = 0;
    info->nub = 0;
    if (j->mode == 1) {
        dR ax[3][4];
        fn_10018060(j, ax);
        const dR* R1 = j->node[0].body->R;
        const dR r10 = fn_10013920(R1 + 0, j->reference1);
        const dR r11 = fn_10013920(R1 + 4, j->reference1);
        const dR r12 = fn_10013920(R1 + 8, j->reference1);
        const dR* R2 = j->node[1].body->R;
        dR r2[3];
        r2[0] = fn_10013920(R2 + 0, j->reference2);
        r2[1] = fn_10013920(R2 + 4, j->reference2);
        r2[2] = fn_10013920(R2 + 8, j->reference2);
        const dR a01 = ax[0][1], a02 = ax[0][2];
        j->angle[0] = -x87::st(x87::fpatan(
            (ax[2][2] * (ax[0][0] * r11 - a01 * r10) + ax[2][1] * (a02 * r10 - ax[0][0] * r12)) +
                ax[2][0] * (a01 * r12 - a02 * r11),
            (ax[2][0] * r10 + ax[2][1] * r11) + ax[2][2] * r12));
        dR c[3];
        c[0] = ax[1][2] * a01 - ax[1][1] * a02;
        c[1] = ax[1][0] * a02 - ax[1][2] * ax[0][0];
        c[2] = ax[1][1] * ax[0][0] - ax[1][0] * a01;
        j->angle[1] = -x87::st(x87::fpatan(fn_10013920(ax[2], ax[0]), fn_10013920(ax[2], c)));
        c[0] = ax[2][2] * ax[1][1] - ax[2][1] * ax[1][2];
        c[1] = ax[2][0] * ax[1][2] - ax[2][2] * ax[1][0];
        c[2] = ax[2][1] * ax[1][0] - ax[2][0] * ax[1][1];
        j->angle[2] = -x87::st(x87::fpatan(fn_10013920(r2, ax[1]), fn_10013920(r2, c)));
    }
    for (int i = 0; i < j->num; i++) {
        S_limot58& l = j->limot[i];
        const dR angle = j->angle[i];
        if (!x87::le(angle, l.lostop)) {
            if (!x87::lt(angle, l.histop)) {
                l.limit = 2;
                l.limitErr = angle - l.histop;
            } else {
                l.limit = 0;
                if (x87::le(l.fmax, 0.0)) continue;
            }
        } else {
            l.limit = 1;
            l.limitErr = angle - l.lostop;
        }
        info->m = info->m + 1;
    }
}

// 0x10018280
static void fn_10018280(S_joint38* jj, S_info2* info) {
    auto* j = static_cast<S_amotor210*>(jj);
    dR ax[3][4];
    fn_10018060(j, ax);
    const dR* axptr[3] = {ax[0], ax[1], ax[2]};
    dR e0[3], e2[3];
    if (j->mode == 1) {
        e2[0] = ax[1][2] * ax[0][1] - ax[1][1] * ax[0][2];
        e2[1] = ax[1][0] * ax[0][2] - ax[0][0] * ax[1][2];
        e2[2] = ax[0][0] * ax[1][1] - ax[1][0] * ax[0][1];
        e0[0] = ax[2][2] * ax[1][1] - ax[2][1] * ax[1][2];
        e0[1] = ax[2][0] * ax[1][2] - ax[2][2] * ax[1][0];
        e0[2] = ax[2][1] * ax[1][0] - ax[2][0] * ax[1][1];
        axptr[0] = e0;
        axptr[2] = e2;
    }
    int row = 0;
    for (int i = 0; i < j->num; i++) row = row + fn_100130d0(&j->limot[i], j, info, row, axptr[i], 1);
}

// ------------------------------------------------------------------------------------------------
// fixed (record 0x1003f768) and null (0x1003f780); unreachable in riwc: nothing creates either

// 0x100183d0
static void fn_100183d0(S_joint38* jj) { fn_1001ac80(static_cast<S_fixed58*>(jj)->offset, 4); }

// 0x100183f0
static void fn_100183f0(S_joint38*, S_info1* info) {
    info->m = 6;
    info->nub = 6;
}

// 0x10018410
static void fn_10018410(S_joint38* jj, S_info2* info) {
    auto* j = static_cast<S_fixed58*>(jj);
    const int s = info->rowskip;
    info->J1l[0] = 1.0;
    info->J1l[s + 1] = 1.0;
    info->J1l[2 * s + 2] = 1.0;
    info->J1a[3 * s] = 1.0;
    info->J1a[4 * s + 1] = 1.0;
    info->J1a[5 * s + 2] = 1.0;
    const S_body250* b1 = j->node[0].body;
    const S_body250* b2 = j->node[1].body;
    dR ofs[3] = {0, 0, 0};
    if (b2 != nullptr) {
        const dR* R = b1->R;
        ofs[0] = R[1] * j->offset[1] + R[2] * j->offset[2] + R[0] * j->offset[0];
        ofs[1] = R[5] * j->offset[1] + R[6] * j->offset[2] + j->offset[0] * R[4];
        ofs[2] = R[9] * j->offset[1] + R[10] * j->offset[2] + j->offset[0] * R[8];
        info->J1a[1] = -ofs[2];
        info->J1a[2] = ofs[1];
        info->J1a[s] = ofs[2];
        info->J1a[s + 2] = -ofs[0];
        info->J1a[2 * s] = -ofs[1];
        info->J1a[2 * s + 1] = ofs[0];
        info->J2l[0] = -1.0;
        info->J2l[s + 1] = -1.0;
        info->J2l[2 * s + 2] = -1.0;
        info->J2a[3 * s] = -1.0;
        info->J2a[4 * s + 1] = -1.0;
        info->J2a[5 * s + 2] = -1.0;
    }
    const dR k = info->erp * info->fps;
    if (b2 == nullptr) {
        for (int i = 0; i < 3; i++) info->c[i] = (j->offset[i] - b1->pos[i]) * k;
    } else {
        for (int i = 0; i < 3; i++) info->c[i] = ((b2->pos[i] - b1->pos[i]) + ofs[i]) * k;
    }
    dR qerr[4];
    if (b2 == nullptr) {
        qerr[0] = b1->q[0];
        for (int i = 1; i < 4; i++) qerr[i] = -b1->q[i];
    } else {
        fn_10019290(qerr, b1->q, b2->q);
    }
    if (x87::lt(qerr[0], 0.0)) {
        qerr[1] = -qerr[1];
        qerr[2] = -qerr[2];
        qerr[3] = -qerr[3];
    }
    const dR* R = b1->R;
    dR t = (qerr[3] * R[2] + qerr[2] * R[1] + qerr[1] * R[0]) * k;
    info->c[3] = t + t;
    t = (qerr[3] * R[6] + qerr[2] * R[5] + qerr[1] * R[4]) * k;
    info->c[4] = t + t;
    t = (qerr[3] * R[10] + qerr[2] * R[9] + qerr[1] * R[8]) * k;
    info->c[5] = t + t;
}

// 0x10018730
static void fn_10018730(S_joint38*, S_info1* info) {
    info->m = 0;
    info->nub = 0;
}

// 0x10018750: only an assert call
static void fn_10018750(S_joint38*, S_info2*) { fn_1001ac70(); }

// ------------------------------------------------------------------------------------------------
// the records; size is this port's struct, binSize the dll's

const S_jointvt g_jointBall = {(int)sizeof(S_ball78), fn_10013680, fn_100136a0, fn_100136c0, 1, 0x78};
const S_jointvt g_jointHinge = {(int)sizeof(S_hinge130), fn_10013a90, fn_10013ba0, fn_10013d50, 2, 0x130};
const S_jointvt g_jointSlider = {(int)sizeof(S_slider0f0), fn_10014690, fn_10014920, fn_10014a00, 3, 0xf0};
const S_jointvt g_jointContact = {(int)sizeof(S_jcontact108), fn_100150e0, fn_10015120, fn_100151f0, 4, 0x108};
const S_jointvt g_jointHinge2 = {(int)sizeof(S_hinge2_1c8), fn_100158d0, fn_10015af0, fn_10015ce0, 6, 0x1c8};
const S_jointvt g_jointUniversal = {(int)sizeof(S_universal1a8), fn_10017000, fn_100171c0, fn_100177e0, 5, 0x1a8};
const S_jointvt g_jointAMotor = {(int)sizeof(S_amotor210), fn_10017c50, fn_10017d70, fn_10018280, 9, 0x210};
const S_jointvt g_jointFixed = {(int)sizeof(S_fixed58), fn_100183d0, fn_100183f0, fn_10018410, 7, 0x58};
const S_jointvt g_jointNull = {(int)sizeof(S_joint38), nullptr, fn_10018730, fn_10018750, 8, 0x38};

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::ode
