// riwc Sekai.dll, ode: lcp.cpp (the Dantzig solver 0x10034790 and its dLCP class) and the matrix
// routines it needs: the LDL^T factoriser 0x1003a650, the unit triangular solves 0x10033140 and
// 0x10032d70, the dot product 0x100336b0, and matrix.cpp's 0x1001b1f0..0x1001b830. the summation
// order of every unrolled loop is the dll's.
#include "sekai/num.h"
#include <cmath>
#include <cstring>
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

// 0x100336b0: dot product, pairs first; left on the x87 stack (53 bits)
static dR fn_100336b0(const dR* a, const dR* b, int n) {
    dR sum = 0.0;
    int rem = n - 2;
    if (-1 < rem) {
        unsigned pairs = (unsigned)n >> 1;
        rem = rem - (int)pairs * 2;
        do {
            sum = a[0] * b[0] + sum + a[1] * b[1];
            a += 2;
            b += 2;
        } while (--pairs != 0);
    }
    rem = rem + 2;
    for (; 0 < rem; rem--) {
        sum = a[0] * b[0] + sum;
        a++;
        b++;
    }
    return sum;
}

// 0x10033140: solves L x = b in place, L unit lower triangular, rows in blocks of 4
static void fn_10033140(const dR* L, dR* B, int n, int lskip) {
    int i = 0;
    if (-1 < n - 4) {
        for (; i <= n - 4; i += 4) {
            dR Z11 = 0.0, Z21 = 0.0, Z31 = 0.0, Z41 = 0.0;
            const dR* ell = L + i * lskip;
            dR* ex = B;
            int k = i;
            // the dll unrolls by 12; each term goes into its sum one at a time (rea listing)
            for (; 0 < k; k--) {
                const dR q = ex[0];
                Z11 = ell[0] * q + Z11;
                Z21 = ell[lskip] * q + Z21;
                Z31 = ell[2 * lskip] * q + Z31;
                Z41 = ell[3 * lskip] * q + Z41;
                ell++;
                ex++;
            }
            Z11 = ex[0] - Z11;
            ex[0] = Z11;
            const dR z2 = (ex[1] - Z21) - ell[lskip] * Z11;
            ex[1] = z2;
            const dR z3 = ((ex[2] - Z31) - ell[2 * lskip] * Z11) - ell[2 * lskip + 1] * z2;
            ex[2] = z3;
            ex[3] = (((ex[3] - Z41) - ell[3 * lskip] * Z11) - ell[3 * lskip + 1] * z2) - ell[3 * lskip + 2] * z3;
        }
    }
    for (; i < n; i++) {
        dR Z11 = 0.0;
        const dR* ell = L + i * lskip;
        const dR* ex = B;
        int k = i;
        for (; 0 < k; k--) {
            Z11 = ex[0] * ell[0] + Z11;
            ell++;
            ex++;
        }
        B[i] = B[i] - Z11;
    }
}

// 0x10032d70: solves L^T x = b in place, L unit lower triangular, from the last row up
static void fn_10032d70(const dR* L, dR* B, int n, int lskip) {
    int done = 0;
    const dR* ellBase = L + (n - 1) * (lskip + 1);
    dR* const exBase = B + (n - 1);
    if (-1 < n - 4) {
        int blocks = (int)((unsigned)n >> 2);
        done = blocks * 4;
        const dR* ell0 = ellBase;
        for (int i = 0; blocks != 0; blocks--, i += 4) {
            dR Z11 = 0.0, Z21 = 0.0, Z31 = 0.0, Z41 = 0.0;
            const dR* ell = ell0;
            dR* ex = exBase;
            int k = i;
            // unrolled by 4 in the dll; the sums take one term at a time (rea listing)
            for (; 0 < k; k--) {
                const dR q = ex[0];
                Z11 = ell[0] * q + Z11;
                Z21 = ell[-1] * q + Z21;
                Z31 = ell[-2] * q + Z31;
                Z41 = q * ell[-3] + Z41;
                ell -= lskip;
                ex--;
            }
            Z11 = ex[0] - Z11;
            ex[0] = Z11;
            const dR z2 = (ex[-1] - Z21) - ell[-1] * Z11;
            ex[-1] = z2;
            const dR z3 = ((ex[-2] - Z31) - ell[-2] * Z11) - ell[-2 - lskip] * z2;
            ex[-2] = z3;
            ex[-3] = (((ex[-3] - Z41) - ell[-3] * Z11) - ell[-3 - lskip] * z2) - ell[-2 * lskip - 3] * z3;
            ell0 -= 4;
        }
    }
    for (int i = done; i < n; i++) {
        dR Z11 = 0.0;
        const dR* ell = ellBase - i;
        dR* ex = exBase;
        int k = i;
        for (; 0 < k; k--) {
            Z11 = ex[0] * ell[0] + Z11;
            ell -= lskip;
            ex--;
        }
        ex[0] = ex[0] - Z11;
    }
}

// 0x1003a650: A = L D L^T in place (L in the lower triangle, d the inverted diagonal), rows in pairs
static void fn_1003a650(dR* A, dR* d, int n, int nskip) {
    if (n < 1) return;
    int i = 0;
    if (-1 < n - 2) {
        dR* ellRow = A;
        dR* dd = d;
        for (; i <= n - 2; i += 2) {
            if (0 < i) {
                // solve L1 for the two rows i, i+1 against rows j, j+1
                dR* exRow = A;
                for (int j = 0; j < i; j += 2) {
                    dR Z11 = 0.0, Z12 = 0.0, Z21 = 0.0, Z22 = 0.0;
                    dR* ell = ellRow;
                    const dR* ex = exRow;
                    int k = j;
                    for (; 0 < k; k--) {
                        const dR e = ex[0];
                        const dR l0 = ell[0];
                        Z11 = l0 * e + Z11;
                        Z12 = ell[nskip] * e + Z12;
                        Z21 = ex[nskip] * l0 + Z21;
                        Z22 = ex[nskip] * ell[nskip] + Z22;
                        ell++;
                        ex++;
                    }
                    const dR q1 = ell[0];
                    ell[0] = q1 - Z11;
                    const dR q2 = ell[nskip];
                    ell[nskip] = q2 - Z12;
                    const dR p = ex[nskip];
                    ell[1] = (ell[1] - Z21) - p * (q1 - Z11);
                    ell[nskip + 1] = (ell[nskip + 1] - Z22) - p * (q2 - Z12);
                    exRow += 2 * nskip;
                }
            }
            // scale by d and find the new diagonal
            dR Z11 = 0.0, Z21 = 0.0, Z22 = 0.0;
            dR* ell = ellRow;
            const dR* dee = d;
            int k = i;
            for (; 0 < k; k--) {
                const dR p1 = ell[0];
                const dR p2 = ell[nskip];
                const dR dk = dee[0];
                const dR q1 = dk * p1;
                ell[0] = q1;
                ell[nskip] = dk * p2;
                Z11 = q1 * p1 + Z11;
                Z21 = q1 * p2 + Z21;
                Z22 = dk * p2 * p2 + Z22;
                ell++;
                dee++;
            }
            const dR p1 = ell[nskip];
            const dR p2 = ell[nskip + 1];
            dR q1 = 1.0 / (ell[0] - Z11);
            dd[0] = q1;
            q1 = q1 * (p1 - Z21);
            dd[1] = 1.0 / ((p2 - Z22) - q1 * (p1 - Z21));
            ell[nskip] = q1;
            ellRow += 2 * nskip;
            dd += 2;
        }
    }
    if (n != i) {
        if (n - i != 1) {
            // the dll's debug trap: a write to address 0
            *static_cast<volatile int*>(nullptr) = 0;
            return;
        }
        dR* const ellRow = A + i * nskip;
        if (0 < i) {
            const dR* exRow = A;
            for (int j = 0; j < i; j += 2) {
                dR Z11 = 0.0, Z21 = 0.0;
                dR* ell = ellRow;
                const dR* ex = exRow;
                int k = j;
                for (; 0 < k; k--) {
                    const dR l0 = ell[0];
                    Z11 = ex[0] * l0 + Z11;
                    Z21 = l0 * ex[nskip] + Z21;
                    ell++;
                    ex++;
                }
                const dR q1 = ell[0];
                ell[0] = q1 - Z11;
                ell[1] = (ell[1] - Z21) - ex[nskip] * (q1 - Z11);
                exRow += 2 * nskip;
            }
        }
        dR Z11 = 0.0;
        dR* ell = ellRow;
        const dR* dee = d;
        int k = i;
        for (; 0 < k; k--) {
            const dR p1 = ell[0];
            const dR q1 = dee[0] * p1;
            ell[0] = q1;
            Z11 = q1 * p1 + Z11;
            ell++;
            dee++;
        }
        d[i] = 1.0 / (ell[0] - Z11);
    }
}

// 0x1001b1f0: solves L D L^T x = b
void fn_1001b1f0(const dR* L, const dR* d, dR* b, int n, int nskip) {
    if (L == nullptr || d == nullptr || b == nullptr || n < 1 || nskip < n) fn_1001ac70();
    fn_10033140(L, b, n, nskip);
    if (b == nullptr || d == nullptr || n < 0) fn_1001ac70();
    for (int i = 0; i < n; i++) b[i] = d[i] * b[i];
    fn_10032d70(L, b, n, nskip);
}

// 0x1001b2a0: L D L^T += a a' style update of the top left; d[0] is not written
void fn_1001b2a0(dR* L, dR* d, const dR* a, int n, int nskip) {
    if (L == nullptr || d == nullptr || a == nullptr || n < 1 || nskip < n) fn_1001ac70();
    if (n < 2) return;
    std::vector<dR> W1((size_t)n), W2((size_t)n);
    W1[0] = 0.0;
    W2[0] = 0.0;
    for (int j = 1; j < n; j++) {
        const dR v = a[j] * 0.7071067811865476;
        W2[(size_t)j] = v;
        W1[(size_t)j] = v;
    }
    const dR W11 = (a[0] * 0.5 + 1.0) * 0.7071067811865476;
    const dR W21 = (a[0] * 0.5 - 1.0) * 0.7071067811865476;
    dR alpha1 = W11 * W11 * d[0] + 1.0;
    const dR dee = d[0] / alpha1;
    const dR k1 = dee * W11 * W21;
    for (int j = 1; j < n; j++) {
        const dR Ell = L[j * nskip];
        const dR w1 = W1[(size_t)j];
        W1[(size_t)j] = w1 - Ell * W11;
        W2[(size_t)j] = w1 * (1.0 - k1) + Ell * (k1 * W11 - W21);
    }
    dR alpha2 = 1.0 - W21 * W21 * dee;
    for (int p = 1; p < n; p++) {
        const dR dp = d[p];
        const dR w1p = W1[(size_t)p];
        const dR alpha1n = w1p * w1p * dp + alpha1;
        const dR gamma1 = dp / alpha1n;
        dR t = gamma1 * alpha1;
        const dR w2p = W2[(size_t)p];
        const dR alpha2n = alpha2 - w2p * w2p * t;
        t = t / alpha2n;
        d[p] = t * alpha2;
        const dR k1p = W1[(size_t)p];
        const dR k2p = W2[(size_t)p];
        const dR g1w = gamma1 * w1p;  // kept from the division on (rea listing 0x1001b483)
        const dR g2w = t * w2p;       // 0x1001b4a5
        for (int j = p + 1; j < n; j++) {
            dR& Ell = L[j * nskip + p];
            const dR w1 = W1[(size_t)j] - Ell * k1p;
            const dR e = w1 * g1w + Ell;
            W1[(size_t)j] = w1;
            const dR w2 = W2[(size_t)j] - e * k2p;
            W2[(size_t)j] = w2;
            Ell = e - w2 * g2w;
        }
        alpha2 = alpha2n;
        alpha1 = alpha1n;
    }
}

// 0x1001b830: removes row and column r of an n x n matrix
void fn_1001b830(dR* A, int n, int nskip, int r) {
    if (A == nullptr || n < 1 || nskip < n || r < 0 || n <= r) fn_1001ac70();
    if (r >= n - 1) return;
    if (0 < r) {
        for (int i = 0; i < r; i++) std::memmove(A + i * nskip + r, A + i * nskip + r + 1, (size_t)(n - r - 1) * 8);
        for (int i = r; i < n - 1; i++) std::memcpy(A + i * nskip, A + (i + 1) * nskip, (size_t)r * 8);
    }
    for (int i = r; i < n - 1; i++) std::memcpy(A + i * nskip + r, A + (i + 1) * nskip + r + 1, (size_t)(n - r - 1) * 8);
}

// 0x1001b580: removes row/column r from the factorisation L D L^T of A(p, p), n2 of the n1 rows used
void fn_1001b580(dR** A, const int* p, dR* L, dR* d, int n1, int n2, int r, int nskip) {
    if (A == nullptr || p == nullptr || L == nullptr || d == nullptr || n1 < 1 || n2 < 1 || r < 0 || n2 <= r ||
        n1 < n2 || nskip < n1)
        fn_1001ac70();
    for (int i = 0; i < n2; i++) {
        if (p[i] < 0 || n1 <= p[i]) fn_1001ac70();
    }
    if (r == n2 - 1) return;
    auto geta = [&](int i, int j) { return j < i ? A[i][j] : A[j][i]; };
    if (r == 0) {
        std::vector<dR> a((size_t)n2);
        for (int i = 0; i < n2; i++) a[(size_t)i] = -geta(p[i], p[0]);
        a[0] = a[0] + 1.0;
        fn_1001b2a0(L, d, a.data(), n2, nskip);
    } else {
        std::vector<dR> t((size_t)r);
        std::vector<dR> a((size_t)(n2 - r));
        for (int i = 0; i < r; i++) t[(size_t)i] = L[r * nskip + i] / d[i];
        for (int i = 0; i < n2 - r; i++)
            a[(size_t)i] = fn_100336b0(L + (r + i) * nskip, t.data(), r) - geta(p[r + i], p[r]);
        a[0] = a[0] + 1.0;
        fn_1001b2a0(L + r * nskip + r, d + r, a.data(), n2 - r, nskip);
    }
    fn_1001b830(L, n2, nskip, r);
    if (r < n2 - 1) std::memmove(d + r, d + r + 1, (size_t)(n2 - r - 1) * 8);
}

// ------------------------------------------------------------------------------------------------
// the dLCP class (0x54 bytes in the dll)

namespace {
struct S_lcp54 {
    int n;          // +0
    int nskip;      // +4
    int nub;        // +8
    dR** A;     // +0xc
    dR* Adata;  // +0x10
    dR* x;      // +0x14
    dR* b;      // +0x18
    dR* w;      // +0x1c
    dR* lo;     // +0x20
    dR* hi;     // +0x24
    dR* L;      // +0x28
    dR* d;      // +0x2c
    dR* Dell;   // +0x30
    dR* ell;    // +0x34
    dR* tmp;    // +0x38
    int* state;     // +0x3c
    int* findex;    // +0x40
    int* p;         // +0x44
    int* C;         // +0x48
    int nC;         // +0x4c
    int nN;         // +0x50
};
}  // namespace

// 0x10033f10: swaps the problem's rows/columns i1 and i2 (i1 <= i2); with fast row swaps the row
// pointers trade places, otherwise the rows are copied
static void fn_10033f10(dR** A, dR* x, dR* b, dR* w, dR* lo, dR* hi, int* p, int* state,
                        int* findex, int n, int i1, int i2, int nskip, int fastRowSwaps) {
    if (n < 1 || i1 < 0 || i2 < 0 || n <= i1 || n <= i2 || nskip < n || i2 < i1) fn_1001ac70();
    if (i1 == i2) return;
    if (A == nullptr || n < 1 || i1 < 0 || i2 < 0 || n <= i1 || n <= i2 || nskip < n || i2 <= i1) fn_1001ac70();
    for (int k = i1 + 1; k < i2; k++) A[i1][k] = A[k][i1];
    for (int k = i1 + 1; k < i2; k++) A[k][i1] = A[i2][k];
    A[i1][i2] = A[i1][i1];
    A[i1][i1] = A[i2][i1];
    A[i2][i1] = A[i2][i2];
    if (fastRowSwaps == 0) {
        std::vector<dR> tmp(A[i1], A[i1] + n);
        std::memcpy(A[i1], A[i2], (size_t)n * 8);
        std::memcpy(A[i2], tmp.data(), (size_t)n * 8);
    } else {
        dR* t = A[i1];
        A[i1] = A[i2];
        A[i2] = t;
    }
    for (int k = i2 + 1; k < n; k++) {
        const dR t = A[k][i1];
        A[k][i1] = A[k][i2];
        A[k][i2] = t;
    }
    auto swapd = [&](dR* a) {
        const dR t = a[i1];
        a[i1] = a[i2];
        a[i2] = t;
    };
    auto swapi = [&](int* a) {
        const int t = a[i1];
        a[i1] = a[i2];
        a[i2] = t;
    };
    swapd(x);
    swapd(b);
    swapd(w);
    swapd(lo);
    swapd(hi);
    swapi(p);
    swapi(state);
    if (findex != nullptr) swapi(findex);
}

namespace {
inline void swapProblem(S_lcp54* s, int i1, int i2, int fast) {
    fn_10033f10(s->A, s->x, s->b, s->w, s->lo, s->hi, s->p, s->state, s->findex, s->n, i1, i2, s->nskip, fast);
}
}  // namespace

// 0x10033c90: the dLCP constructor: unbounded rows go to the front, the nub block is factored and
// solved, rows with a friction index go to the back
static void fn_10033c90(S_lcp54* s, int n, int nub, dR* Adata, dR* x, dR* b, dR* w, dR* lo,
                        dR* hi, dR* L, dR* d, dR* Dell, dR* ell, dR* tmp, int* state,
                        int* findex, int* p, int* C, dR** Arows) {
    s->nub = nub;
    s->b = b;
    s->w = w;
    s->lo = lo;
    s->hi = hi;
    s->L = L;
    s->d = d;
    s->Dell = Dell;
    s->ell = ell;
    s->tmp = tmp;
    s->state = state;
    s->findex = findex;
    s->Adata = Adata;
    s->p = p;
    s->n = n;
    s->A = nullptr;
    s->x = x;
    s->C = C;
    s->nskip = n < 2 ? n : (int)(((unsigned)(n - 1) | 3u) + 1);
    fn_1001ac80(x, n);
    s->A = Arows;
    for (int k = 0; k < s->n; k++) s->A[k] = s->Adata + k * s->nskip;
    s->nC = 0;
    s->nN = 0;
    for (int k = 0; k < s->n; k++) s->p[k] = k;
    for (int k = s->nub; k < s->n; k++) {
        if ((s->findex == nullptr || s->findex[k] < 0) && x87::eq(-kInf, s->lo[k]) && x87::eq(s->hi[k], kInf)) {
            swapProblem(s, s->nub, k, 0);
            s->nub = s->nub + 1;
        }
    }
    if (0 < s->nub) {
        for (int j = 0; j < s->nub; j++) std::memcpy(s->L + j * s->nskip, s->A[j], (size_t)(j + 1) * 8);
        fn_1003a650(s->L, s->d, s->nub, s->nskip);
        std::memcpy(s->x, s->b, (size_t)s->nub * 8);
        fn_1001b1f0(s->L, s->d, s->x, s->nub, s->nskip);
        fn_1001ac80(s->w, s->nub);
        for (int k = 0; k < s->nub; k++) s->C[k] = k;
        s->nC = s->nub;
    }
    if (s->findex != nullptr) {
        int numAtEnd = 0;
        for (int k = s->n - 1; s->nub <= k; k--) {
            if (-1 < s->findex[k]) {
                swapProblem(s, k, s->n - numAtEnd - 1, 1);
                numAtEnd++;
            }
        }
    }
}

// 0x100341d0: transfer_i_to_C (Dell and ell are already set)
static void fn_100341d0(S_lcp54* s, int i) {
    if (s->nC < 1) {
        s->d[0] = 1.0 / s->A[i][i];
    } else {
        for (int j = 0; j < s->nC; j++) s->L[s->nskip * s->nC + j] = s->ell[j];
        s->d[s->nC] = 1.0 / (s->A[i][i] - fn_100336b0(s->ell, s->Dell, s->nC));
    }
    swapProblem(s, s->nC, i, 1);
    s->C[s->nC] = s->nC;
    s->nC = s->nC + 1;
}

// 0x100342a0: transfer_i_from_N_to_C
static void fn_100342a0(S_lcp54* s, int i) {
    if (s->nC < 1) {
        s->d[0] = 1.0 / s->A[i][i];
    } else {
        const dR* aptr = s->A[i];
        for (int j = 0; j < s->nub; j++) s->Dell[j] = aptr[j];
        for (int j = s->nub; j < s->nC; j++) s->Dell[j] = aptr[s->C[j]];
        fn_10033140(s->L, s->Dell, s->nC, s->nskip);
        for (int j = 0; j < s->nC; j++) s->ell[j] = s->Dell[j] * s->d[j];
        for (int j = 0; j < s->nC; j++) s->L[s->nskip * s->nC + j] = s->ell[j];
        s->d[s->nC] = 1.0 / (s->A[i][i] - fn_100336b0(s->ell, s->Dell, s->nC));
    }
    swapProblem(s, s->nC, i, 1);
    s->C[s->nC] = s->nC;
    s->nN = s->nN - 1;
    s->nC = s->nC + 1;
}

// 0x10034430: transfer_i_from_C_to_N
static void fn_10034430(S_lcp54* s, int i) {
    int j = 0;
    for (; j < s->nC; j++) {
        if (s->C[j] == i) {
            fn_1001b580(s->A, s->C, s->L, s->d, s->n, s->nC, j, s->nskip);
            int k = 0;
            for (; k < s->nC; k++) {
                if (s->C[k] == s->nC - 1) {
                    s->C[k] = s->C[j];
                    if (j < s->nC - 1) std::memmove(s->C + j, s->C + j + 1, (size_t)(s->nC - j - 1) * 4);
                    break;
                }
            }
            if (s->nC <= k) fn_1001ac70();
            goto found;
        }
    }
found:
    if (s->nC <= j) fn_1001ac70();
    swapProblem(s, i, s->nC - 1, 1);
    s->nC = s->nC - 1;
    s->nN = s->nN + 1;
}

// 0x10034560: solve1: a = the column i solved through the C set (a's C entries only)
static void fn_10034560(S_lcp54* s, dR* a, int i, int dirPositive, int onlyTransfer) {
    if (s->nC < 1) return;
    const dR* aptr = s->A[i];
    for (int j = 0; j < s->nub; j++) s->Dell[j] = aptr[j];
    for (int j = s->nub; j < s->nC; j++) s->Dell[j] = aptr[s->C[j]];
    fn_10033140(s->L, s->Dell, s->nC, s->nskip);
    for (int j = 0; j < s->nC; j++) s->ell[j] = s->Dell[j] * s->d[j];
    if (onlyTransfer != 0) return;
    for (int j = 0; j < s->nC; j++) s->tmp[j] = s->ell[j];
    fn_10032d70(s->L, s->tmp, s->nC, s->nskip);
    if (dirPositive < 1) {
        for (int j = 0; j < s->nC; j++) a[s->C[j]] = s->tmp[j];
    } else {
        for (int j = 0; j < s->nC; j++) a[s->C[j]] = -s->tmp[j];
    }
}

// 0x100346d0: unpermute x and w
static void fn_100346d0(S_lcp54* s) {
    std::vector<dR> tmp(s->x, s->x + s->n);
    for (int j = 0; j < s->n; j++) s->x[s->p[j]] = tmp[(size_t)j];
    std::memcpy(tmp.data(), s->w, (size_t)s->n * 8);
    for (int j = 0; j < s->n; j++) s->w[s->p[j]] = tmp[(size_t)j];
}

// 0x10034790: the Dantzig LCP solver. A x = b + w, lo <= x <= hi, findex rows scale their bounds by
// another row's x. the delta_w array is the class's tmp
void fn_10034790(int n, dR* A, dR* x, dR* b, dR* w, int nub, dR* lo, dR* hi, int* findex) {
    if (n < 1 || A == nullptr || x == nullptr || b == nullptr || w == nullptr || lo == nullptr || hi == nullptr ||
        nub < 0 || n < nub)
        fn_1001ac70();
    int hitFirstFriction = 0;
    const int nskip = n < 2 ? n : (int)(((unsigned)(n - 1) | 3u) + 1);
    if (n <= nub) {
        fn_1003a650(A, w, n, nskip);
        fn_1001b1f0(A, w, b, n, nskip);
        std::memcpy(x, b, (size_t)n * 8);
        fn_1001ac80(w, n);
        return;
    }
    for (int k = 0; k < n; k++) {
        if (!x87::le(hi[k], 0.0) || x87::lt(lo[k], 0.0)) {
        }
    }
    std::vector<dR> L((size_t)(n * nskip));
    std::vector<dR> d((size_t)n);
    std::vector<dR> deltaX((size_t)n);
    std::vector<dR> deltaW((size_t)n);
    std::vector<dR> Dell((size_t)n);
    std::vector<dR> ell((size_t)n);
    std::vector<dR*> Arows((size_t)n);
    std::vector<int> p((size_t)n);
    std::vector<int> C((size_t)n);
    std::vector<int> state((size_t)n);
    S_lcp54 lcp;
    fn_10033c90(&lcp, n, nub, A, x, b, w, lo, hi, L.data(), d.data(), Dell.data(), ell.data(), deltaW.data(),
                state.data(), findex, p.data(), C.data(), Arows.data());
    dR* const dw = deltaW.data();
    dR* const dx = deltaX.data();
    for (int i = lcp.nub; i < n; i++) {
        if (hitFirstFriction == 0 && findex != nullptr && -1 < findex[i]) {
            // the friction bounds: x back in the original order (in delta_w's buffer)
            for (int j = 0; j < n; j++) dw[p[(size_t)j]] = x[j];
            for (int k = i; k < n; k++) {
                const dR wfk = dw[findex[k]];
                if (x87::eq(wfk, 0.0)) {
                    hi[k] = 0.0;
                    lo[k] = 0.0;
                } else {
                    hi[k] = num::fabs(wfk * hi[k]);
                    lo[k] = -hi[k];
                }
            }
            hitFirstFriction = 1;
        }
        const dR d1 = fn_100336b0(lcp.A[i], x, lcp.nC);
        w[i] = (fn_100336b0(lcp.A[i] + lcp.nC, x + lcp.nC, lcp.nN) + d1) - b[i];
        if (x87::eq(lo[i], 0.0) && !x87::lt(w[i], 0.0)) {
            lcp.nN = lcp.nN + 1;
            state[(size_t)i] = 0;
        } else if (x87::eq(hi[i], 0.0) && x87::le(w[i], 0.0)) {
            lcp.nN = lcp.nN + 1;
            state[(size_t)i] = 1;
        } else if (x87::eq(w[i], 0.0)) {
            fn_10034560(&lcp, dx, i, 0, 1);
            fn_100341d0(&lcp, i);
        } else {
            int cmd;
            do {
                int dir;
                dR dirf;
                if (!x87::le(w[i], 0.0)) {
                    dir = -1;
                    dirf = -1.0;
                } else {
                    dir = 1;
                    dirf = 1.0;
                }
                fn_10034560(&lcp, dx, i, dir, 0);
                for (int j = 0; j < lcp.nN; j++)
                    dw[lcp.nC + j] = fn_100336b0(lcp.A[lcp.nC + j], dx, lcp.nC);
                const dR* aptr = lcp.A[i] + lcp.nC;
                if (dir < 1) {
                    for (int j = 0; j < lcp.nN; j++) dw[lcp.nC + j] = dw[lcp.nC + j] - aptr[j];
                } else {
                    for (int j = 0; j < lcp.nN; j++) dw[lcp.nC + j] = aptr[j] + dw[lcp.nC + j];
                }
                dw[i] = lcp.A[i][i] * dirf + fn_100336b0(lcp.A[i], dx, lcp.nC);
                dR s = -(w[i] / dw[i]);
                int si = 0;
                cmd = 1;
                if (dir < 1) {
                    if (x87::lt(-kInf, lo[i])) {
                        const dR s2 = (lo[i] - x[i]) / dirf;
                        if (x87::lt(s2, s)) {
                            s = s2;
                            cmd = 2;
                        }
                    }
                } else if (x87::lt(hi[i], kInf)) {
                    const dR s2 = (hi[i] - x[i]) / dirf;
                    if (x87::lt(s2, s)) {
                        s = s2;
                        cmd = 3;
                    }
                }
                for (int k = 0; k < lcp.nN; k++) {
                    const int idx = lcp.nC + k;
                    const bool towards = state[(size_t)idx] == 0 ? x87::lt(dw[idx], 0.0) : !x87::le(dw[idx], 0.0);
                    if (towards && (!x87::eq(lo[idx], 0.0) || !x87::eq(hi[idx], 0.0))) {
                        const dR s2 = -(w[idx] / dw[idx]);
                        if (x87::lt(s2, s)) {
                            cmd = 4;
                            s = s2;
                            si = idx;
                        }
                    }
                }
                for (int k = lcp.nub; k < lcp.nC; k++) {
                    if (x87::lt(dx[k], 0.0) && x87::lt(-kInf, lo[k])) {
                        const dR s2 = (lo[k] - x[k]) / dx[k];
                        if (x87::lt(s2, s)) {
                            s = s2;
                            cmd = 5;
                            si = k;
                        }
                    }
                    if (!x87::le(dx[k], 0.0) && x87::lt(hi[k], kInf)) {
                        const dR s2 = (hi[k] - x[k]) / dx[k];
                        if (x87::lt(s2, s)) {
                            s = s2;
                            cmd = 6;
                            si = k;
                        }
                    }
                }
                if (x87::le(s, 0.0)) {
                    // "LCP internal error, s <= 0 (s=%.4e)" goes to the stub
                    fn_1001ac70();
                    if (i < n - 1) {
                        fn_1001ac80(x + i, n - i);
                        fn_1001ac80(w + i, n - i);
                    }
                    fn_100346d0(&lcp);
                    return;
                }
                for (int k = 0; k < lcp.nC; k++) x[k] = s * dx[k] + x[k];
                x[i] = s * dirf + x[i];
                for (int k = 0; k < lcp.nN; k++) w[lcp.nC + k] = s * dw[lcp.nC + k] + w[lcp.nC + k];
                w[i] = s * dw[i] + w[i];
                switch (cmd) {
                    case 1:
                        w[i] = 0.0;
                        fn_100341d0(&lcp, i);
                        break;
                    case 2:
                        x[i] = lo[i];
                        state[(size_t)i] = 0;
                        lcp.nN = lcp.nN + 1;
                        break;
                    case 3:
                        x[i] = hi[i];
                        state[(size_t)i] = 1;
                        lcp.nN = lcp.nN + 1;
                        break;
                    case 4:
                        w[si] = 0.0;
                        fn_100342a0(&lcp, si);
                        break;
                    case 5:
                        x[si] = lo[si];
                        state[(size_t)si] = 0;
                        fn_10034430(&lcp, si);
                        break;
                    case 6:
                        x[si] = hi[si];
                        state[(size_t)si] = 1;
                        fn_10034430(&lcp, si);
                        break;
                }
            } while (3 < cmd);
        }
    }
    fn_100346d0(&lcp);
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::ode
