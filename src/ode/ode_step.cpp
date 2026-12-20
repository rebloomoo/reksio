// riwc Sekai.dll, ode: step.cpp. one island, one LCP (0x1001e6f0) and its three out-of-line
// multiplies; the alloca'd arrays of the dll are vectors here, same sizes and the same zeroing.
#include "sekai/num.h"
#include <cmath>
#include <vector>

#include "ode/ode.h"
#include "ode/x87.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::riwc::ode {
BLOOMOO_NUM_BEGIN

namespace {
constexpr dR kInf = HUGE_VAL;  // 0x1003f3d8
}

// 0x10020100: A += B * C^T, B p rows and C q rows of 8 (J1l, J1a), A's row stride nskip
static void fn_10020100(dR* A, const dR* B, const dR* C, int p, int q, int nskip) {
    if (p < 1 || q < 1 || A == nullptr || B == nullptr || C == nullptr) fn_1001ac70();
    for (int i = 0; i < p; i++) {
        const dR* b = B + i * 8;
        for (int j = 0; j < q; j++) {
            const dR* c = C + j * 8;
            *A = (((((b[0] * c[0] + c[1] * b[1]) + b[2] * c[2]) + c[4] * b[4]) + c[5] * b[5]) + c[6] * b[6]) + *A;
            A++;
        }
        A += nskip - q;
    }
}

// 0x100201b0: out[0..2], out[4..6] += B^T lambda over q rows of 8
static void fn_100201b0(dR* out, const dR* B, const dR* lambda, int q) {
    if (q < 1 || out == nullptr || B == nullptr || lambda == nullptr) fn_1001ac70();
    static const int cols[6] = {0, 1, 2, 4, 5, 6};
    for (int c : cols) {
        dR sum = 0.0;
        for (int i = 0; i < q; i++) sum = B[i * 8 + c] * lambda[i] + sum;
        out[c] = sum + out[c];
    }
}

// 0x100202e0: out[0..2], out[4..6] = B^T lambda over q rows of 8 (out[3], out[7] untouched)
static void fn_100202e0(dR* out, const dR* B, const dR* lambda, int q) {
    if (q < 1 || out == nullptr || B == nullptr || lambda == nullptr) fn_1001ac70();
    static const int cols[6] = {0, 1, 2, 4, 5, 6};
    for (int c : cols) {
        dR sum = 0.0;
        for (int i = 0; i < q; i++) sum = B[i * 8 + c] * lambda[i] + sum;
        out[c] = sum;
    }
}

// 0x1001e6f0: steps one island
void fn_1001e6f0(S_world40* world, S_body250** body, int nb, S_joint38** jointIn, int nj, dR stepsize) {
    const dR stepsize1 = 1.0 / stepsize;
    for (int i = 0; i < nb; i++) body[i]->tag = i;

    // the joints are copied: the ones with m > 0 are packed to the front below
    std::vector<S_joint38*> joint(jointIn, jointIn + nj);
    std::vector<dR> I((size_t)nb * 12, 0.0);     // world frame inertia
    std::vector<dR> invI((size_t)nb * 12, 0.0);  // and its inverse
    for (int i = 0; i < nb; i++) {
        S_body250* b = body[i];
        const dR* R = b->R;
        const dR* bI = b->mass.I;
        // tmp = I_body * R^T, then R * tmp; the sums in the listing's order (last term first)
        const dR t00 = (bI[2] * R[2] + bI[1] * R[1]) + bI[0] * R[0];
        const dR t01 = (R[5] * bI[1] + R[6] * bI[2]) + R[4] * bI[0];
        const dR t02 = (R[9] * bI[1] + R[10] * bI[2]) + R[8] * bI[0];
        const dR t10 = (bI[6] * R[2] + bI[5] * R[1]) + bI[4] * R[0];
        const dR t11 = (bI[6] * R[6] + bI[5] * R[5]) + bI[4] * R[4];
        const dR t12 = (bI[6] * R[10] + bI[5] * R[9]) + bI[4] * R[8];
        const dR t20 = (bI[10] * R[2] + bI[9] * R[1]) + bI[8] * R[0];
        const dR t21 = (bI[10] * R[6] + bI[9] * R[5]) + bI[8] * R[4];
        const dR t22 = (bI[10] * R[10] + bI[9] * R[9]) + bI[8] * R[8];
        dR* Iw = &I[(size_t)i * 12];
        Iw[0] = (t00 * R[0] + t20 * R[2]) + t10 * R[1];
        Iw[1] = (t01 * R[0] + t21 * R[2]) + t11 * R[1];
        Iw[2] = (t02 * R[0] + t22 * R[2]) + t12 * R[1];
        Iw[4] = (t20 * R[6] + t10 * R[5]) + t00 * R[4];
        Iw[5] = (t21 * R[6] + t11 * R[5]) + t01 * R[4];
        Iw[6] = (t22 * R[6] + t12 * R[5]) + t02 * R[4];
        Iw[8] = (t20 * R[10] + t10 * R[9]) + t00 * R[8];
        Iw[9] = (t21 * R[10] + t11 * R[9]) + t01 * R[8];
        Iw[10] = (t22 * R[10] + t12 * R[9]) + t02 * R[8];
        const dR* iI = b->invI;
        const dR u00 = (R[1] * iI[1] + iI[0] * R[0]) + R[2] * iI[2];
        const dR u01 = (R[5] * iI[1] + R[6] * iI[2]) + R[4] * iI[0];
        const dR u02 = (R[9] * iI[1] + R[10] * iI[2]) + iI[0] * R[8];
        const dR u10 = (iI[6] * R[2] + iI[5] * R[1]) + iI[4] * R[0];
        const dR u11 = (iI[6] * R[6] + iI[5] * R[5]) + iI[4] * R[4];
        const dR u12 = (iI[6] * R[10] + iI[5] * R[9]) + iI[4] * R[8];
        const dR u20 = (iI[10] * R[2] + iI[9] * R[1]) + iI[8] * R[0];
        const dR u21 = (iI[10] * R[6] + iI[9] * R[5]) + R[4] * iI[8];
        const dR u22 = (iI[10] * R[10] + iI[9] * R[9]) + iI[8] * R[8];
        dR* iw = &invI[(size_t)i * 12];
        iw[0] = (u00 * R[0] + u20 * R[2]) + u10 * R[1];
        iw[1] = (u01 * R[0] + u21 * R[2]) + u11 * R[1];
        iw[2] = (u02 * R[0] + u22 * R[2]) + u12 * R[1];
        iw[4] = (u20 * R[6] + u10 * R[5]) + u00 * R[4];
        iw[5] = (u21 * R[6] + u11 * R[5]) + u01 * R[4];
        iw[6] = (u22 * R[6] + u12 * R[5]) + u02 * R[4];
        iw[8] = (u20 * R[10] + u10 * R[9]) + u00 * R[8];
        iw[9] = (u21 * R[10] + u11 * R[9]) + u01 * R[8];
        iw[10] = (u22 * R[10] + u12 * R[9]) + u02 * R[8];
        // the gyroscopic term: tacc -= w x (I w)
        const dR* w = b->avel;
        const dR a0 = (Iw[1] * w[1] + w[2] * Iw[2]) + w[0] * Iw[0];
        const dR a1 = (Iw[5] * w[1] + w[2] * Iw[6]) + w[0] * Iw[4];
        const dR a2 = (w[2] * Iw[10] + w[0] * Iw[8]) + w[1] * Iw[9];
        b->tacc[0] = b->tacc[0] - (a2 * w[1] - a1 * w[2]);
        b->tacc[1] = b->tacc[1] - (a0 * w[2] - a2 * w[0]);
        b->tacc[2] = b->tacc[2] - (a1 * w[0] - a0 * w[1]);
    }
    for (int i = 0; i < nb; i++) {
        S_body250* b = body[i];
        if ((b->flags & kBodyNoGravity) == 0) {
            b->facc[0] = b->mass.mass * world->gravity[0] + b->facc[0];
            b->facc[1] = b->mass.mass * world->gravity[1] + b->facc[1];
            b->facc[2] = b->mass.mass * world->gravity[2] + b->facc[2];
        }
    }

    // getInfo1 of every joint; m == 0 drops the joint (tag -1)
    std::vector<S_info1> info((size_t)(nj > 0 ? nj : 1));
    int njp = 0;
    for (int i = 0; i < nj; i++) {
        S_joint38* j = joint[(size_t)i];
        S_info1* in = &info[(size_t)njp];
        j->vtable->getInfo1(j, in);
        if (in->m < 0 || 6 < in->m || in->nub < 0 || in->m < in->nub) fn_1001ac70();
        if (in->m < 1) {
            j->tag = -1;
        } else {
            joint[(size_t)njp] = j;
            j->tag = njp;
            njp++;
        }
    }
    // row offsets: the joints with nub == m first, then 0 < nub < m, then nub == 0
    std::vector<int> ofs((size_t)(nj > 0 ? nj : 1), 0);
    int m = 0;
    for (int i = 0; i < njp; i++) {
        if (info[(size_t)i].nub == info[(size_t)i].m) {
            ofs[(size_t)i] = m;
            m += info[(size_t)i].m;
        }
    }
    const int nub = m;
    for (int i = 0; i < njp; i++) {
        if (0 < info[(size_t)i].nub && info[(size_t)i].nub < info[(size_t)i].m) {
            ofs[(size_t)i] = m;
            m += info[(size_t)i].m;
        }
    }
    for (int i = 0; i < njp; i++) {
        if (info[(size_t)i].nub == 0) {
            ofs[(size_t)i] = m;
            m += info[(size_t)i].m;
        }
    }

    std::vector<dR> cforce((size_t)nb * 8, 0.0);
    if (0 < m) {
        std::vector<dR> c((size_t)m, 0.0);
        std::vector<dR> cfm((size_t)m);
        std::vector<dR> lo((size_t)m);
        std::vector<dR> hi((size_t)m);
        std::vector<int> findex((size_t)m, -1);
        fn_1001acc0(cfm.data(), m, world->cfm);
        fn_1001acc0(lo.data(), m, -kInf);
        fn_1001acc0(hi.data(), m, kInf);
        std::vector<dR> J((size_t)m * 16, 0.0);
        S_info2 Jinfo;
        Jinfo.rowskip = 8;
        Jinfo.erp = world->erp;
        Jinfo.fps = stepsize1;
        for (int i = 0; i < njp; i++) {
            const int o = ofs[(size_t)i];
            Jinfo.J1l = &J[(size_t)o * 16];
            Jinfo.J1a = Jinfo.J1l + 4;
            Jinfo.J2l = Jinfo.J1l + info[(size_t)i].m * 8;
            Jinfo.J2a = Jinfo.J2l + 4;
            Jinfo.c = &c[(size_t)o];
            Jinfo.cfm = &cfm[(size_t)o];
            Jinfo.lo = &lo[(size_t)o];
            Jinfo.hi = &hi[(size_t)o];
            Jinfo.findex = &findex[(size_t)o];
            S_joint38* j = joint[(size_t)i];
            j->vtable->getInfo2(j, &Jinfo);
            for (int k = 0; k < info[(size_t)i].m; k++) {
                if (-1 < findex[(size_t)(o + k)]) findex[(size_t)(o + k)] += o;
            }
        }

        // JinvM = J * {invMass, invI} of each joint's bodies
        std::vector<dR> JinvM((size_t)m * 16, 0.0);
        for (int i = 0; i < njp; i++) {
            S_joint38* j = joint[(size_t)i];
            const int mi = info[(size_t)i].m;
            const dR* Jr = &J[(size_t)ofs[(size_t)i] * 16];
            dR* Mr = &JinvM[(size_t)ofs[(size_t)i] * 16];
            int b = j->node[0].body->tag;
            dR im = body[b]->invMass;
            const dR* iw = &invI[(size_t)b * 12];
            for (int r = 0; r < mi; r++) {
                for (int k = 0; k < 3; k++) Mr[k] = im * Jr[k];
                Mr[4] = (iw[8] * Jr[6] + iw[4] * Jr[5]) + iw[0] * Jr[4];
                Mr[5] = (iw[9] * Jr[6] + iw[5] * Jr[5]) + iw[1] * Jr[4];
                Mr[6] = (iw[10] * Jr[6] + iw[6] * Jr[5]) + Jr[4] * iw[2];
                Jr += 8;
                Mr += 8;
            }
            if (j->node[1].body != nullptr) {
                b = j->node[1].body->tag;
                im = body[b]->invMass;
                iw = &invI[(size_t)b * 12];
                for (int r = 0; r < mi; r++) {
                    for (int k = 0; k < 3; k++) Mr[k] = im * Jr[k];
                    Mr[4] = (iw[8] * Jr[6] + iw[4] * Jr[5]) + iw[0] * Jr[4];
                    Mr[5] = (iw[9] * Jr[6] + iw[5] * Jr[5]) + Jr[4] * iw[1];
                    Mr[6] = (iw[10] * Jr[6] + iw[6] * Jr[5]) + iw[2] * Jr[4];
                    Jr += 8;
                    Mr += 8;
                }
            }
        }

        // A = J invM J^T: the off-diagonal blocks of joints sharing a body, then the diagonal ones
        const int nskip = m < 2 ? m : (int)(((unsigned)(m - 1) | 3u) + 1);
        std::vector<dR> A((size_t)nskip * m, 0.0);
        auto ofsOf = [&](int t) { return t < 0 ? 0 : ofs[(size_t)t]; };  // the dll reads ofs[-1] too
        for (int bi = 0; bi < nb; bi++) {
            S_body250* b = body[bi];
            for (S_jnode0c* n1 = b->firstjoint; n1 != nullptr; n1 = n1->next) {
                for (S_jnode0c* n2 = n1->next; n2 != nullptr; n2 = n2->next) {
                    int j1 = n1->joint->tag;
                    int j2 = n2->joint->tag;
                    int jl = j2;
                    if (ofsOf(j1) < ofsOf(j2)) {
                        jl = j1;
                        j1 = j2;
                    }
                    if (j1 != -1 && jl != -1) {
                        const int b1 = joint[(size_t)j1]->node[1].body == b ? 1 : 0;
                        const int b2 = joint[(size_t)jl]->node[1].body == b ? 1 : 0;
                        const int o1 = ofs[(size_t)j1], o2 = ofs[(size_t)jl];
                        const int m1 = info[(size_t)j1].m, m2 = info[(size_t)jl].m;
                        fn_10020100(&A[(size_t)(o1 * nskip + o2)], &JinvM[(size_t)(m1 * b1 + o1 * 2) * 8],
                                    &J[(size_t)(m2 * b2 + o2 * 2) * 8], m1, m2, nskip);
                    }
                }
            }
        }
        for (int i = 0; i < njp; i++) {
            const int mi = info[(size_t)i].m;
            const int o = ofs[(size_t)i];
            const dR* Jr = &J[(size_t)o * 16];
            const dR* Mr = &JinvM[(size_t)o * 16];
            dR* Ar = &A[(size_t)((nskip + 1) * o)];
            if (mi < 1) fn_1001ac70();
            for (int r = 0; r < mi; r++) {
                const dR* Mq = Mr + r * 8;
                for (int k = 0; k < mi; k++) {
                    const dR* Jq = Jr + k * 8;
                    *Ar = ((((Jq[0] * Mq[0] + Jq[1] * Mq[1]) + Mq[2] * Jq[2]) + Jq[4] * Mq[4]) + Jq[5] * Mq[5]) + Jq[6] * Mq[6];
                    Ar++;
                }
                Ar += nskip - mi;
            }
            if (joint[(size_t)i]->node[1].body != nullptr) {
                const int r2 = mi + o * 2;
                fn_10020100(&A[(size_t)((nskip + 1) * o)], &JinvM[(size_t)r2 * 8], &J[(size_t)r2 * 8], mi, mi, nskip);
            }
        }
        for (int i = 0; i < m; i++) A[(size_t)(i * (nskip + 1))] = stepsize1 * cfm[(size_t)i] + A[(size_t)(i * (nskip + 1))];

        // tmp1 = v/h + invM * fe
        std::vector<dR> tmp1((size_t)nb * 8, 0.0);
        for (int i = 0; i < nb; i++) {
            S_body250* b = body[i];
            dR* t = &tmp1[(size_t)i * 8];
            for (int k = 0; k < 3; k++) t[k] = stepsize1 * b->lvel[k] + b->invMass * b->facc[k];
            const dR* iw = &invI[(size_t)i * 12];
            t[4] = (iw[2] * b->tacc[2] + iw[1] * b->tacc[1]) + b->tacc[0] * iw[0];
            t[5] = (iw[5] * b->tacc[1] + iw[6] * b->tacc[2]) + iw[4] * b->tacc[0];
            t[6] = (iw[9] * b->tacc[1] + iw[10] * b->tacc[2]) + iw[8] * b->tacc[0];
            for (int k = 0; k < 3; k++) t[4 + k] = stepsize1 * b->avel[k] + t[4 + k];
        }
        // rhs = c/h - J tmp1
        std::vector<dR> rhs((size_t)m, 0.0);
        for (int i = 0; i < njp; i++) {
            S_joint38* j = joint[(size_t)i];
            const int mi = info[(size_t)i].m;
            const int o = ofs[(size_t)i];
            const dR* Jr = &J[(size_t)o * 16];
            const dR* t = &tmp1[(size_t)j->node[0].body->tag * 8];
            dR* rr = &rhs[(size_t)o];
            if (mi < 1) fn_1001ac70();
            for (int r = 0; r < mi; r++) {
                const dR* q = Jr + r * 8;
                rr[r] = ((((q[0] * t[0] + q[1] * t[1]) + q[2] * t[2]) + q[4] * t[4]) + q[5] * t[5]) + q[6] * t[6];
            }
            if (j->node[1].body != nullptr) {
                const dR* t2 = &tmp1[(size_t)j->node[1].body->tag * 8];
                const dR* J2 = Jr + mi * 8;
                for (int r = 0; r < mi; r++) {
                    const dR* q = J2 + r * 8;
                    rr[r] = (((((q[0] * t2[0] + q[1] * t2[1]) + q[2] * t2[2]) + q[4] * t2[4]) + q[5] * t2[5]) + q[6] * t2[6]) + rr[r];
                }
            }
        }
        for (int i = 0; i < m; i++) rhs[(size_t)i] = stepsize1 * c[(size_t)i] - rhs[(size_t)i];

        std::vector<dR> lambda((size_t)m);
        std::vector<dR> residual((size_t)m);
        fn_10034790(m, A.data(), lambda.data(), rhs.data(), residual.data(), nub, lo.data(), hi.data(), findex.data());

        // cforce = J^T lambda, through the feedback buffer where a joint has one
        for (int i = 0; i < njp; i++) {
            S_joint38* j = joint[(size_t)i];
            const int mi = info[(size_t)i].m;
            const int o = ofs[(size_t)i];
            const dR* Jr = &J[(size_t)o * 16];
            const dR* lam = &lambda[(size_t)o];
            S_body250* b1 = j->node[0].body;
            S_body250* b2 = j->node[1].body;
            S_feedback80* fb = j->feedback;
            if (fb == nullptr) {
                fn_100201b0(&cforce[(size_t)b1->tag * 8], Jr, lam, mi);
                if (b2 != nullptr) fn_100201b0(&cforce[(size_t)b2->tag * 8], Jr + mi * 8, lam, mi);
            } else {
                dR data[8];
                fn_100202e0(data, Jr, lam, mi);
                dR* cf = &cforce[(size_t)b1->tag * 8];
                for (int k = 0; k < 3; k++) {
                    fb->f1[k] = data[k];
                    cf[k] = data[k] + cf[k];
                }
                for (int k = 0; k < 3; k++) {
                    fb->t1[k] = data[4 + k];
                    cf[4 + k] = data[4 + k] + cf[4 + k];
                }
                if (b2 != nullptr) {
                    fn_100202e0(data, Jr + mi * 8, lam, mi);
                    cf = &cforce[(size_t)b2->tag * 8];
                    for (int k = 0; k < 3; k++) {
                        fb->f2[k] = data[k];
                        cf[k] = data[k] + cf[k];
                    }
                    for (int k = 0; k < 3; k++) {
                        fb->t2[k] = data[4 + k];
                        cf[4 + k] = data[4 + k] + cf[4 + k];
                    }
                }
            }
        }
    }

    // cforce += fe, then * h; the velocities take it
    for (int i = 0; i < nb; i++) {
        dR* cf = &cforce[(size_t)i * 8];
        for (int k = 0; k < 3; k++) cf[k] = body[i]->facc[k] + cf[k];
        for (int k = 0; k < 3; k++) cf[4 + k] = body[i]->tacc[k] + cf[4 + k];
    }
    for (int i = 0; i < nb * 8; i++) cforce[(size_t)i] = stepsize * cforce[(size_t)i];
    for (int i = 0; i < nb; i++) {
        S_body250* b = body[i];
        const dR* cf = &cforce[(size_t)i * 8];
        for (int k = 0; k < 3; k++) b->lvel[k] = b->invMass * cf[k] + b->lvel[k];
        const dR* iw = &invI[(size_t)i * 12];
        b->avel[0] = ((iw[2] * cf[6] + iw[1] * cf[5]) + iw[0] * cf[4]) + b->avel[0];
        b->avel[1] = ((iw[6] * cf[6] + iw[5] * cf[5]) + iw[4] * cf[4]) + b->avel[1];
        b->avel[2] = ((iw[10] * cf[6] + iw[9] * cf[5]) + iw[8] * cf[4]) + b->avel[2];
    }

    // moveAndRotateBody, inlined
    for (int i = 0; i < nb; i++) {
        S_body250* b = body[i];
        for (int k = 0; k < 3; k++) b->pos[k] = stepsize * b->lvel[k] + b->pos[k];
        if ((b->flags & kBodyFiniteRot) == 0) {
            dR dq[4];
            fn_10019760(b->avel, b->q, dq);
            for (int k = 0; k < 4; k++) b->q[k] = stepsize * dq[k] + b->q[k];
        } else {
            // dead in riwc: nothing sets the finite rotation flags
            const dR hh = stepsize * 0.5;
            dR qrot[4];
            dR irv[3];
            dR theta;
            if ((b->flags & kBodyFiniteRotAxis) == 0) {
                theta = num::sqrt((b->avel[0] * b->avel[0] + b->avel[1] * b->avel[1]) + b->avel[2] * b->avel[2]) * hh;
                irv[0] = b->avel[0];
                irv[1] = b->avel[1];
                irv[2] = b->avel[2];
            } else {
                const dR k = (b->finiteRotAxis[2] * b->avel[2] + b->finiteRotAxis[1] * b->avel[1]) +
                                 b->finiteRotAxis[0] * b->avel[0];
                irv[0] = k * b->finiteRotAxis[0];
                irv[1] = k * b->finiteRotAxis[1];
                irv[2] = k * b->finiteRotAxis[2];
                theta = stepsize * 0.5 * k;
            }
            const x87::DD cosv = x87::fcos(theta);
            dR s;
            if (!x87::lt(num::fabs(theta), 0.0001)) s = x87::div(x87::fsin(theta), theta);
            else s = 1.0 - theta * theta * 0.16666666666666666;
            s = s * hh;
            qrot[0] = x87::st(cosv);
            qrot[1] = s * irv[0];
            qrot[2] = s * irv[1];
            qrot[3] = s * irv[2];
            dR q2[4];
            fn_100191d0(q2, qrot, b->q);
            for (int k = 0; k < 4; k++) b->q[k] = q2[k];
            if ((b->flags & kBodyFiniteRotAxis) != 0) {
                // the dll passes a stack vector this branch never writes ([ebp-0x74]); zero here
                const dR leftover[3] = {0.0, 0.0, 0.0};
                dR dq[4];
                fn_10019760(leftover, b->q, dq);
                for (int k = 0; k < 4; k++) b->q[k] = hh * dq[k] + b->q[k];
            }
        }
        fn_1000e210(b->q);
        fn_100194d0(b->q, b->R);
        for (S_geom68* g = b->geom; g != nullptr; g = fn_1000c710(g)) fn_10019810(g);
    }
    for (int i = 0; i < nb; i++) {
        S_body250* b = body[i];
        for (int k = 0; k < 4; k++) b->facc[k] = 0.0;
        for (int k = 0; k < 4; k++) b->tacc[k] = 0.0;
    }
}

// 0x10020400: forwards to 0x1001e6f0
void fn_10020400(S_world40* w, S_body250** body, int nb, S_joint38** joint, int nj, dR stepsize) {
    fn_1001e6f0(w, body, nb, joint, nj, stepsize);
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::ode
