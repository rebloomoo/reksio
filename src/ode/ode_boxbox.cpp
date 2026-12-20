// riwc Sekai.dll, ode: the box-box collider (0x10011100, 0x1000ee20) with its helpers 0x10020560
// and 0x1000ec10. the sums and compares follow the rea listing of 0x1000ee20.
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

// 0x10020560: the closest points of two lines (pa + alpha*ua, pb + beta*ub)
static void fn_10020560(const dR* pa, const dR* ua, const dR* pb, const dR* ub, dR* alpha,
                        dR* beta) {
    const dR uaub = (ua[2] * ub[2] + ub[1] * ua[1]) + ua[0] * ub[0];
    const dR q1 = ((pb[2] - pa[2]) * ua[2] + (pb[0] - pa[0]) * ua[0]) + (pb[1] - pa[1]) * ua[1];
    const dR q2 = -(((pb[1] - pa[1]) * ub[1] + (pb[0] - pa[0]) * ub[0]) + (pb[2] - pa[2]) * ub[2]);
    dR d = 1.0 - uaub * uaub;
    if (x87::le(d, 0.0)) {
        *alpha = 0.0;
        *beta = 0.0;
        return;
    }
    d = 1.0 / d;
    *alpha = (q2 * uaub + q1) * d;
    *beta = (q1 * uaub + q2) * d;
}

// 0x1000ec10: picks m of the n polygon points (x, y pairs) spread round the centroid, from i0
static void fn_1000ec10(int n, const dR* p, int m, int i0, int* iret) {
    dR cx, cy;
    if (n == 1) {
        cx = p[0];
        cy = p[1];
    } else if (n == 2) {
        cx = (p[2] + p[0]) * 0.5;
        cy = (p[3] + p[1]) * 0.5;
    } else {
        dR a = 0.0, sx = 0.0, sy = 0.0;
        for (int i = 0; i < n - 1; i++) {
            const dR* q = p + 2 * i;
            const dR t = q[3] * q[0] - q[2] * q[1];
            a = t + a;
            sx = (q[2] + q[0]) * t + sx;
            sy = (q[3] + q[1]) * t + sy;
        }
        const dR t = p[n * 2 - 2] * p[1] - p[n * 2 - 1] * p[0];
        const dR q = 1.0 / ((t + a) * 3.0);
        cx = ((p[n * 2 - 2] + p[0]) * t + sx) * q;
        cy = ((p[n * 2 - 1] + p[1]) * t + sy) * q;
    }
    dR A[8];
    for (int i = 0; i < n; i++) A[i] = x87::st(x87::fpatan(p[2 * i + 1] - cy, p[2 * i] - cx));
    int avail[8];
    for (int i = 0; i < n; i++) avail[i] = 1;
    iret[0] = i0;
    avail[i0] = 0;
    int* out = iret;
    for (int j = 1; j < m; j++) {
        out++;
        dR a = (dR)j * (6.283185307179586 / (dR)m) + A[i0];
        if (!x87::le(a, 3.141592653589793)) a = a - 6.283185307179586;
        dR maxdiff = 1000000000.0;
        for (int i = 0; i < n; i++) {
            if (avail[i] != 0) {
                dR diff = num::fabs(A[i] - a);
                if (!x87::le(diff, 3.141592653589793)) diff = 6.283185307179586 - diff;
                if (x87::lt(diff, maxdiff)) {
                    *out = i;
                    maxdiff = diff;
                }
            }
        }
        avail[*out] = 0;
    }
}

// 0x1000ee20: separating axes, then the face clip or the closest points of the edge pair
int fn_1000ee20(const dR* p1, const dR* R1, const dR* side1, const dR* p2, const dR* R2,
                const dR* side2, dR* normal, dR* depth, int* return_code, int maxc,
                S_cgeom50* contact, int skip) {
    constexpr dR kFudge = 1.05;  // 0x1003d5a0
    dR p[3], pp[3];
    p[0] = p2[0] - p1[0];
    p[1] = p2[1] - p1[1];
    p[2] = p2[2] - p1[2];
    pp[0] = (p[2] * R1[8] + p[1] * R1[4]) + p[0] * R1[0];
    pp[1] = (p[2] * R1[9] + p[1] * R1[5]) + p[0] * R1[1];
    pp[2] = (p[2] * R1[10] + p[1] * R1[6]) + p[0] * R1[2];
    dR A[3], B[3];
    A[0] = side1[0] * 0.5;
    A[1] = side1[1] * 0.5;
    A[2] = side1[2] * 0.5;
    B[0] = side2[0] * 0.5;
    B[1] = side2[1] * 0.5;
    B[2] = side2[2] * 0.5;
    const dR R11 = (R1[0] * R2[0] + R1[8] * R2[8]) + R1[4] * R2[4];
    const dR R12 = (R1[8] * R2[9] + R1[4] * R2[5]) + R1[0] * R2[1];
    const dR R13 = (R1[8] * R2[10] + R1[4] * R2[6]) + R1[0] * R2[2];
    const dR R21 = (R1[9] * R2[8] + R1[5] * R2[4]) + R1[1] * R2[0];
    const dR R22 = (R1[9] * R2[9] + R1[5] * R2[5]) + R1[1] * R2[1];
    const dR R23 = (R1[9] * R2[10] + R1[5] * R2[6]) + R2[2] * R1[1];
    const dR R31 = (R1[10] * R2[8] + R1[6] * R2[4]) + R1[2] * R2[0];
    const dR R32 = (R1[10] * R2[9] + R1[6] * R2[5]) + R1[2] * R2[1];
    const dR R33 = (R1[10] * R2[10] + R1[6] * R2[6]) + R1[2] * R2[2];
    const dR Q11 = num::fabs(R11), Q12 = num::fabs(R12), Q13 = num::fabs(R13);
    const dR Q21 = num::fabs(R21), Q22 = num::fabs(R22), Q23 = num::fabs(R23);
    const dR Q31 = num::fabs(R31), Q32 = num::fabs(R32), Q33 = num::fabs(R33);

    dR s = -HUGE_VAL;
    bool invertNormal = false;
    int code = 0;
    const dR* normalR = nullptr;
    dR normalC[3] = {0, 0, 0};

    // a face axis: a positive gap is a miss
    auto face = [&](dR expr, dR sum, const dR* nr, int cc) -> bool {
        const dR s2 = num::fabs(expr) - sum;
        if (!x87::le(s2, 0.0)) return false;
        if (!x87::le(s2, s)) {
            s = s2;
            normalR = nr;
            invertNormal = x87::lt(expr, 0.0);
            code = cc;
        }
        return true;
    };
    if (!face(pp[0], ((Q13 * B[2] + Q12 * B[1]) + Q11 * B[0]) + A[0], R1, 1)) return 0;
    if (!face(pp[1], ((Q23 * B[2] + Q22 * B[1]) + Q21 * B[0]) + A[1], R1 + 1, 2)) return 0;
    if (!face(pp[2], ((Q33 * B[2] + Q32 * B[1]) + Q31 * B[0]) + A[2], R1 + 2, 3)) return 0;
    const dR pb0 = (p[2] * R2[8] + p[1] * R2[4]) + p[0] * R2[0];
    if (!face(pb0, ((Q31 * A[2] + Q21 * A[1]) + Q11 * A[0]) + B[0], R2, 4)) return 0;
    const dR pb1 = (p[2] * R2[9] + p[1] * R2[5]) + p[0] * R2[1];
    if (!face(pb1, ((Q32 * A[2] + Q22 * A[1]) + Q12 * A[0]) + B[1], R2 + 1, 5)) return 0;
    const dR pb2 = (p[2] * R2[10] + p[1] * R2[6]) + p[0] * R2[2];
    if (!face(pb2, ((Q33 * A[2] + Q23 * A[1]) + Q13 * A[0]) + B[2], R2 + 2, 6)) return 0;

    // an edge pair: the gap over the axis length, taken against the best with the 1.05 fudge. the
    // axis has one zero component (at `zero`) and the others -a and b, summed (-a)^2 + b^2
    auto edge = [&](dR expr, dR sum, int zero, dR a, dR b, int cc) -> bool {
        dR s2 = num::fabs(expr) - sum;
        if (!x87::le(s2, 0.0)) return false;
        const dR na = -a;
        const dR l = num::sqrt(na * na + b * b);
        if (!x87::le(l, 0.0)) {
            s2 = s2 / l;
            if (!x87::le(s2 * kFudge, s)) {
                normalR = nullptr;
                if (zero == 0) {
                    normalC[0] = 0.0 / l;
                    normalC[1] = na / l;
                    normalC[2] = b / l;
                } else if (zero == 1) {
                    normalC[0] = b / l;
                    normalC[1] = 0.0 / l;
                    normalC[2] = na / l;
                } else {
                    normalC[0] = na / l;
                    normalC[1] = b / l;
                    normalC[2] = 0.0 / l;
                }
                s = s2;
                invertNormal = x87::lt(expr, 0.0);
                code = cc;
            }
        }
        return true;
    };
    if (!edge(pp[2] * R21 - pp[1] * R31, ((Q12 * B[2] + Q13 * B[1]) + Q31 * A[1]) + Q21 * A[2], 0, R31, R21, 7))
        return 0;
    if (!edge(pp[2] * R22 - pp[1] * R32, ((Q11 * B[2] + Q13 * B[0]) + Q32 * A[1]) + Q22 * A[2], 0, R32, R22, 8))
        return 0;
    if (!edge(pp[2] * R23 - pp[1] * R33, ((Q33 * A[1] + Q11 * B[1]) + Q23 * A[2]) + Q12 * B[0], 0, R33, R23, 9))
        return 0;
    if (!edge(pp[0] * R31 - pp[2] * R11, ((Q22 * B[2] + Q23 * B[1]) + Q31 * A[0]) + Q11 * A[2], 1, R11, R31, 10))
        return 0;
    if (!edge(pp[0] * R32 - pp[2] * R12, ((Q21 * B[2] + Q23 * B[0]) + Q32 * A[0]) + Q12 * A[2], 1, R12, R32, 11))
        return 0;
    if (!edge(pp[0] * R33 - pp[2] * R13, ((Q21 * B[1] + Q22 * B[0]) + Q33 * A[0]) + Q13 * A[2], 1, R13, R33, 12))
        return 0;
    if (!edge(pp[1] * R11 - pp[0] * R21, ((Q32 * B[2] + Q33 * B[1]) + Q21 * A[0]) + Q11 * A[1], 2, R21, R11, 13))
        return 0;
    if (!edge(pp[1] * R12 - pp[0] * R22, ((Q31 * B[2] + Q33 * B[0]) + Q22 * A[0]) + Q12 * A[1], 2, R22, R12, 14))
        return 0;
    if (!edge(pp[1] * R13 - pp[0] * R23, ((Q31 * B[1] + Q32 * B[0]) + Q23 * A[0]) + Q13 * A[1], 2, R23, R13, 15))
        return 0;

    if (code == 0) return 0;
    if (normalR != nullptr) {
        normal[0] = normalR[0];
        normal[1] = normalR[4];
        normal[2] = normalR[8];
    } else {
        normal[0] = (normalC[0] * R1[0] + normalC[1] * R1[1]) + normalC[2] * R1[2];
        normal[1] = (normalC[2] * R1[6] + normalC[1] * R1[5]) + normalC[0] * R1[4];
        normal[2] = (normalC[2] * R1[10] + normalC[1] * R1[9]) + normalC[0] * R1[8];
    }
    if (invertNormal) {
        normal[0] = -normal[0];
        normal[1] = -normal[1];
        normal[2] = -normal[2];
    }
    *depth = -s;

    if (6 < code) {
        // an edge against an edge: one contact between the closest points
        dR pa[3] = {p1[0], p1[1], p1[2]};
        for (int j = 0; j < 3; j++) {
            const dR dot = (R1[8 + j] * normal[2] + normal[1] * R1[4 + j]) + normal[0] * R1[j];
            const dR sign = !x87::le(dot, 0.0) ? 1.0 : -1.0;
            for (int k = 0; k < 3; k++) pa[k] = R1[4 * k + j] * A[j] * sign + pa[k];
        }
        dR pb[3] = {p2[0], p2[1], p2[2]};
        for (int j = 0; j < 3; j++) {
            const dR dot = (R2[8 + j] * normal[2] + normal[1] * R2[4 + j]) + normal[0] * R2[j];
            const dR sign = !x87::le(dot, 0.0) ? -1.0 : 1.0;
            for (int k = 0; k < 3; k++) pb[k] = sign * R2[4 * k + j] * B[j] + pb[k];
        }
        dR ua[3], ub[3];
        for (int k = 0; k < 3; k++) {
            ua[k] = R1[(code - 7) / 3 + 4 * k];
            ub[k] = R2[(code - 7) % 3 + 4 * k];
        }
        dR alpha, beta;
        fn_10020560(pa, ua, pb, ub, &alpha, &beta);
        for (int k = 0; k < 3; k++) pa[k] = alpha * ua[k] + pa[k];
        for (int k = 0; k < 3; k++) pb[k] = beta * ub[k] + pb[k];
        for (int k = 0; k < 3; k++) contact->pos[k] = (pb[k] + pa[k]) * 0.5;
        contact->depth = *depth;
        *return_code = code;
        return 1;
    }

    // a face: the incident face of the other box is clipped to the reference face
    const dR *Ra, *Rb, *pa, *pb, *Sa, *Sb;
    dR normal2[3];
    if (code < 4) {
        Ra = R1;
        Rb = R2;
        pa = p1;
        pb = p2;
        Sa = A;
        Sb = B;
        normal2[0] = normal[0];
        normal2[1] = normal[1];
        normal2[2] = normal[2];
    } else {
        Ra = R2;
        Rb = R1;
        pa = p2;
        pb = p1;
        Sa = B;
        Sb = A;
        normal2[0] = -normal[0];
        normal2[1] = -normal[1];
        normal2[2] = -normal[2];
    }
    dR nr[3], anr[3];
    nr[0] = (normal2[2] * Rb[8] + normal2[1] * Rb[4]) + normal2[0] * Rb[0];
    nr[1] = (normal2[2] * Rb[9] + normal2[1] * Rb[5]) + normal2[0] * Rb[1];
    nr[2] = (normal2[2] * Rb[10] + normal2[1] * Rb[6]) + normal2[0] * Rb[2];
    anr[0] = num::fabs(nr[0]);
    anr[1] = num::fabs(nr[1]);
    anr[2] = num::fabs(nr[2]);
    int lanr, a1, a2;
    if (x87::le(anr[1], anr[0])) {
        if (!x87::le(anr[0], anr[2])) {
            lanr = 0;
            a1 = 1;
            a2 = 2;
        } else {
            lanr = 2;
            a1 = 0;
            a2 = 1;
        }
    } else if (!x87::le(anr[1], anr[2])) {
        lanr = 1;
        a1 = 0;
        a2 = 2;
    } else {
        lanr = 2;
        a1 = 0;
        a2 = 1;
    }
    dR center[3];
    if (!x87::lt(nr[lanr], 0.0)) {
        for (int k = 0; k < 3; k++) center[k] = (pb[k] - pa[k]) - Rb[lanr + 4 * k] * Sb[lanr];
    } else {
        for (int k = 0; k < 3; k++) center[k] = Rb[lanr + 4 * k] * Sb[lanr] + (pb[k] - pa[k]);
    }
    const int codeN = code < 4 ? code - 1 : code - 4;
    int code1, code2;
    if (codeN == 0) {
        code1 = 1;
        code2 = 2;
    } else if (codeN == 1) {
        code1 = 0;
        code2 = 2;
    } else {
        code1 = 0;
        code2 = 1;
    }
    const dR c1 = (center[2] * Ra[code1 + 8] + center[1] * Ra[code1 + 4]) + center[0] * Ra[code1];
    const dR c2 = (center[2] * Ra[code2 + 8] + center[1] * Ra[code2 + 4]) + center[0] * Ra[code2];
    const dR m11 = (Ra[code1 + 8] * Rb[a1 + 8] + Ra[code1 + 4] * Rb[a1 + 4]) + Ra[code1] * Rb[a1];
    const dR m12 = (Ra[code1 + 8] * Rb[a2 + 8] + Ra[code1 + 4] * Rb[a2 + 4]) + Ra[code1] * Rb[a2];
    const dR m21 = (Ra[code2 + 8] * Rb[a1 + 8] + Ra[code2 + 4] * Rb[a1 + 4]) + Rb[a1] * Ra[code2];
    const dR m22 = (Ra[code2 + 8] * Rb[a2 + 8] + Ra[code2 + 4] * Rb[a2 + 4]) + Ra[code2] * Rb[a2];
    const dR k1 = m11 * Sb[a1];
    const dR k2 = m21 * Sb[a1];
    const dR k3 = m12 * Sb[a2];
    const dR k4 = m22 * Sb[a2];
    dR quad[8];
    quad[0] = (c1 - k1) - k3;
    quad[1] = (c2 - k2) - k4;
    quad[2] = (c1 - k1) + k3;
    quad[3] = (c2 - k2) + k4;
    quad[4] = (k3 + k1) + c1;
    quad[5] = (k4 + k2) + c2;
    quad[6] = (k1 + c1) - k3;
    quad[7] = (k2 + c2) - k4;
    dR rect[2];
    rect[0] = Sa[code1];
    rect[1] = Sa[code2];

    // the rectangle clip, side by side; it stops at 8 points
    dR buffer[16];
    dR ret[16];
    int nq = 4;
    int nr2 = 0;
    dR* q = quad;
    dR* r = ret;
    for (int dir = 0; dir <= 1; dir++) {
        for (int sign = -1; sign <= 1; sign += 2) {
            dR* pq = q;
            dR* pr = r;
            nr2 = 0;
            for (int i = nq; i > 0; i--) {
                if (x87::lt(sign * pq[dir], rect[dir])) {
                    pr[0] = pq[0];
                    pr[1] = pq[1];
                    pr += 2;
                    nr2++;
                    if (nr2 & 8) {
                        q = r;
                        goto done;
                    }
                }
                dR* nextq = (i > 1) ? pq + 2 : q;
                if (x87::lt(sign * nextq[dir], rect[dir]) != x87::lt(sign * pq[dir], rect[dir])) {
                    const dR h = sign * rect[dir];
                    pr[1 - dir] =
                        ((nextq[1 - dir] - pq[1 - dir]) / (nextq[dir] - pq[dir])) * (h - pq[dir]) + pq[1 - dir];
                    pr[dir] = h;
                    pr += 2;
                    nr2++;
                    if (nr2 & 8) {
                        q = r;
                        goto done;
                    }
                }
                pq += 2;
            }
            q = r;
            r = (q == ret) ? buffer : ret;
            nq = nr2;
        }
    }
done:
    if (q != ret) std::memcpy(ret, q, (size_t)nr2 * 2 * sizeof(dR));
    const int n = nr2;
    if (n < 1) return 0;

    const dR det1 = 1.0 / (m22 * m11 - m21 * m12);
    const dR s11 = det1 * m11;
    const dR s12 = det1 * m12;
    const dR s21 = det1 * m21;
    const dR s22 = det1 * m22;
    dR point[24];
    dR dep[8];
    int cnum = 0;
    for (int j = 0; j < n; j++) {
        const dR X = ret[j * 2] - c1;
        const dR Y = ret[j * 2 + 1] - c2;
        const dR kk1 = X * s22 - Y * s12;
        const dR kk2 = Y * s11 - X * s21;
        for (int i = 0; i < 3; i++) point[cnum * 3 + i] = (kk2 * Rb[a2 + 4 * i] + kk1 * Rb[a1 + 4 * i]) + center[i];
        const dR* pt = &point[cnum * 3];
        dep[cnum] = Sa[codeN] - ((normal2[2] * pt[2] + normal2[0] * pt[0]) + normal2[1] * pt[1]);
        if (!x87::lt(dep[cnum], 0.0)) {
            ret[cnum * 2] = ret[j * 2];
            ret[cnum * 2 + 1] = ret[j * 2 + 1];
            cnum++;
        }
    }
    if (cnum < 1) return 0;
    if (cnum < maxc) maxc = cnum;
    if (maxc < 1) maxc = 1;
    auto* out = reinterpret_cast<uint8_t*>(contact);
    if (maxc < cnum) {
        int i1 = 0;
        dR maxdepth = dep[0];
        for (int i = 1; i < cnum; i++) {
            if (x87::lt(maxdepth, dep[i])) {
                maxdepth = dep[i];
                i1 = i;
            }
        }
        int iret[8];
        fn_1000ec10(cnum, ret, maxc, i1, iret);
        for (int j = 0; j < maxc; j++) {
            auto* con = reinterpret_cast<S_cgeom50*>(out);
            for (int i = 0; i < 3; i++) con->pos[i] = pa[i] + point[iret[j] * 3 + i];
            con->depth = dep[iret[j]];
            out += skip;
        }
        *return_code = code;
        return maxc;
    }
    for (int j = 0; j < cnum; j++) {
        auto* con = reinterpret_cast<S_cgeom50*>(out);
        for (int i = 0; i < 3; i++) con->pos[i] = pa[i] + point[j * 3 + i];
        con->depth = dep[j];
        out += skip;
    }
    *return_code = code;
    return cnum;
}

// 0x10011100: box-box; the normal turned round onto every contact, which keeps EAX's count
int fn_10011100(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    if (skip < (int)sizeof(S_cgeom50)) fn_1001ac70();
    if (o1->type != 1) fn_1001ac70();
    if (o2->type != 1) fn_1001ac70();
    dR normal[3];
    dR depth;
    int code;
    const int num = fn_1000ee20(o1->pos, o1->R, static_cast<S_box88*>(o1)->side, o2->pos, o2->R,
                                static_cast<S_box88*>(o2)->side, normal, &depth, &code, flags & 0xffff, contact, skip);
    auto* c = reinterpret_cast<uint8_t*>(contact);
    for (int i = 0; i < num; i++) {
        auto* cg = reinterpret_cast<S_cgeom50*>(c);
        cg->normal[0] = -normal[0];
        cg->normal[1] = -normal[1];
        cg->normal[2] = -normal[2];
        cg->g1 = o1;
        cg->g2 = o2;
        c += skip;
    }
    return num;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::ode
