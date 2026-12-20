// riwc Sekai.dll, ode: the trimesh colliders, trimesh-sphere 0x1001d850 and trimesh-box 0x1001c270, with
// their helpers (0x1001d2b0, 0x1001d2d0, 0x1001d360, 0x1001d800, 0x1001e4e0). ported from the REA
// listings: the decompile prints sums last term first and drops the x87's unordered cases. every
// operation rounds as a double (the game's 0x27f); OPCODE's floats are stored where the dll stores
// them. OPCODE is reached through the seam (opcode_seam.h).
#include "sekai/num.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "objects/behaviour.h"
#include "ode/ode.h"
#include "ode/opcode_seam.h"
#include "ode/x87.h"

namespace bloomoo::riwc::ode {
BLOOMOO_NUM_BEGIN

namespace op = opcode;

namespace {
template <class F>
F need(F f, const char* what) {
    if (!f) {
        std::fprintf(stderr, "riwc ode: the OPCODE seam has no %s\n", what);
        std::abort();
    }
    return f;
}

// the trimesh's callbacks: +0x68 per triangle (0x1001c270 calls it with the triangle index; zero
// skips the triangle), +0x6c the whole touched list
using TriCallback = int (*)(S_geom68* trimesh, S_geom68* other, int triangle);
using TriArrayCallback = void (*)(S_geom68* trimesh, S_geom68* other, const int* triangles, int count);

// the contact at index i of the caller's array, skip bytes apart
S_cgeom50* contactAt(S_cgeom50* c, int i, int skip) {
    return reinterpret_cast<S_cgeom50*>(reinterpret_cast<uint8_t*>(c) + (ptrdiff_t)i * skip);
}

// 0x1001c270 counts merged contacts in the dword at +0x48 (g1) until it writes the geoms at the end
int32_t g1Count(const S_cgeom50* c) {
    int32_t n;
    std::memcpy(&n, &c->g1, 4);
    return n;
}
void setG1Count(S_cgeom50* c, int32_t n) { std::memcpy(&c->g1, &n, 4); }

// the trimesh's rotation and position as the float Matrix4x4 the colliders pass OPCODE: the rows
// are R's columns, the translation the last row
void worldMatrix(op::Matrix4x4* m, const dR* R, const dR* pos) {
    m->m[0] = (fR)R[0];
    m->m[4] = (fR)R[1];
    m->m[8] = (fR)R[2];
    m->m[1] = (fR)R[4];
    m->m[5] = (fR)R[5];
    m->m[9] = (fR)R[6];
    m->m[2] = (fR)R[8];
    m->m[6] = (fR)R[9];
    m->m[10] = (fR)R[10];
    m->m[12] = (fR)pos[0];
    m->m[13] = (fR)pos[1];
    m->m[14] = (fR)pos[2];
    m->m[3] = 0.0f;
    m->m[7] = 0.0f;
    m->m[11] = 0.0f;
    m->m[15] = 1.0f;
}

// one triangle of the touched list in world space: the three float vertices of the mesh interface
// widened to doubles, rotated (the first row inline, the others through 0x10013920) and moved
void worldTriangle(const S_tridata30* data, uint32_t index, const dR* R, const dR* pos, dR V[3][4]) {
    const auto* mi = static_cast<const op::MeshInterface*>(data->meshInterface);
    const auto* tri = reinterpret_cast<const int32_t*>(mi->tris + (int32_t)(mi->triStride * index));
    for (int j = 0; j < 3; j++) {
        const auto* p = reinterpret_cast<const fR*>(mi->verts + (int32_t)((uint32_t)tri[j] * mi->vertStride));
        dR v[4];
        v[0] = p[0];
        v[1] = p[1];
        v[2] = p[2];
        v[3] = 0.0;
        V[j][0] = (v[2] * R[2] + v[1] * R[1]) + v[0] * R[0];
        V[j][1] = fn_10013920(R + 4, v);
        V[j][2] = fn_10013920(R + 8, v);
        V[j][0] = pos[0] + V[j][0];
        V[j][1] = V[j][1] + pos[1];
        V[j][2] = V[j][2] + pos[2];
        V[j][3] = 0.0;
    }
}

// the clip polygon of 0x1001c270: up to 8 vertices of 4 doubles, the count at +0x100
struct S_poly104 {
    dR v[8][4];
    int32_t n;
};

// the output is built in a 0x100 byte local of 0x1001d360 that ends where its frame does: a ninth
// vertex is written over the saved ebp, the return address and the arguments, and the dll crashes on
// the return. BLOOMOO_STRICT=1 crashes the same way; otherwise the guard keeps the eight vertices the
// buffer holds and drops the ninth and any after it
void ninthVertex() {
    if (objects::strictMode()) objects::strictCrash("Sekai.dll 0x1001d360 (a ninth clipped vertex over its frame)");
}
}  // namespace

// 0x1001d2b0: the cache's constructor shared by both caches: the touched container, model = 0
template <class C>
C* fn_1001d2b0(C* c) {
    need(g_opcode.fn_10032610, "0x10032610")(&c->touched);
    c->model = nullptr;
    return c;
}

// 0x1001d2d0: R's three columns as 4 double vectors (the fourth 0)
void fn_1001d2d0(const dR* R, dR* a, dR* b, dR* c) {
    a[0] = R[0];
    a[1] = R[4];
    a[2] = R[8];
    a[3] = 0.0;
    b[0] = R[1];
    b[1] = R[5];
    b[2] = R[9];
    b[3] = 0.0;
    c[0] = R[2];
    c[1] = R[6];
    c[2] = R[10];
    c[3] = 0.0;
}

// 0x1001d800: push_back of an OBB cache entry taken by value (`ret 0x58`): grow by one (0x10032ce0
// when full), copy the 0x58 bytes, then destroy the argument's container
void fn_1001d800(S_tarray0c* a, S_obbEntry58 value) {
    if (a->size < a->capacity) {
        a->size = a->size + 1;
    } else {
        fn_10032ce0(a, a->size + 1, (int)sizeof(S_obbEntry58));
    }
    std::memcpy(static_cast<S_obbEntry58*>(a->data) + (a->size - 1), &value, sizeof(S_obbEntry58));
    need(g_opcode.fn_10032732, "0x10032732")(&value.cache.touched);
}

// 0x1001e4e0: the same for a sphere cache entry (`ret 0x2c`)
void fn_1001e4e0(S_tarray0c* a, S_sphereEntry2c value) {
    if (a->size < a->capacity) {
        a->size = a->size + 1;
    } else {
        fn_10032ce0(a, a->size + 1, (int)sizeof(S_sphereEntry2c));
    }
    std::memcpy(static_cast<S_sphereEntry2c*>(a->data) + (a->size - 1), &value, sizeof(S_sphereEntry2c));
    need(g_opcode.fn_10032732, "0x10032732")(&value.cache.touched);
}

// 0x1001d360: clips the polygon to the side of the plane (n, d) where n.p - d + |d| * 1e-8 >= 0.
// the inside run of vertices is kept, with the crossing points (each lerped from the edge's second
// vertex toward its first) put where the run leaves and re-enters
void fn_1001d360(const dR* n, dR d, S_poly104* poly) {
    const int N = poly->n;
    int pos = 0, neg = 0, first = -1;
    if (N <= 0) {
        poly->n = 0;
        return;
    }
    const dR eps = num::fabs(d) * 1e-8;  // 0x1003d650
    dR dist[8];
    for (int i = 0; i < N; i++) {
        const dR* v = poly->v[i];
        dist[i] = (((v[0] * n[0] + v[2] * n[2]) + v[1] * n[1]) - d) + eps;
        if (x87::lt(dist[i], 0.0)) {
            neg++;
        } else {
            pos++;
            if (first < 0) first = i;
        }
    }
    if (pos <= 0) {
        poly->n = 0;
        return;
    }
    if (neg <= 0) {
        poly->n = N;
        return;
    }
    dR out[8][4];
    int m = 0;
    // the point on the edge a b where the distance is zero, lerped from b toward a
    auto lerp = [&](int a, int b) {
        if (m >= 8) {
            ninthVertex();
            return;
        }
        const dR t = dist[b] / (dist[b] - dist[a]);
        for (int c = 0; c < 4; c++) out[m][c] = (poly->v[a][c] - poly->v[b][c]) * t + poly->v[b][c];
        m++;
    };
    auto copy = [&](int i) {
        if (m >= 8) {
            ninthVertex();
            return;
        }
        std::memcpy(out[m], poly->v[i], sizeof out[m]);
        m++;
    };
    if (first > 0) {
        // the first vertex is outside: enter at first, keep the run, leave where it ends
        lerp(first - 1, first);
        int i = first;
        for (; i < N; i++) {
            if (x87::lt(dist[i], 0.0)) break;
            copy(i);
        }
        if (i < N)
            lerp(i - 1, i);
        else
            lerp(N - 1, 0);
    } else {
        // the first vertex is inside: keep the run from 0, leave, then find where it comes back
        int i = 0;
        for (; i < N; i++) {
            if (x87::lt(dist[i], 0.0)) break;
            copy(i);
        }
        lerp(i - 1, i);
        for (; i < N; i++)
            if (!x87::lt(dist[i], 0.0)) break;
        if (i >= N) {
            lerp(N - 1, 0);
        } else {
            lerp(i - 1, i);
            for (; i < N; i++) {
                if (x87::lt(dist[i], 0.0)) break;
                copy(i);
            }
        }
    }
    std::memcpy(poly->v, out, (size_t)m * sizeof out[0]);
    poly->n = m;
}

// 0x1001d850: trimesh (o1) against a sphere (o2). OPCODE's sphere collider (static 0x100410f0, flags
// 0x12 from 0x1001aae0: temporal coherence, no primitive tests) lists the triangles whose boxes touch
// the sphere, with a cache per sphere geom; each is tested with a closest point on the triangle in
// floats. all contacts are merged into one: positions averaged, normals weighted by depth.
int fn_1001d850(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    dR* pos1 = fn_1000c9c0(o1);
    dR* R1 = fn_1000ca10(o1);
    dR* pos2 = fn_1000c9c0(o2);
    const dR radius = fn_1000e510(o2);
    op::Sphere sphere;
    sphere.center.x = (fR)pos2[0];
    sphere.center.y = (fR)pos2[1];
    sphere.center.z = (fR)pos2[2];
    sphere.radius = (fR)radius;

    auto* t = static_cast<S_trimesh90*>(o1);
    S_sphereEntry2c* cache = nullptr;
    for (int i = 0; i < t->cacheA.size; i++) {
        S_sphereEntry2c* e = static_cast<S_sphereEntry2c*>(t->cacheA.data) + i;
        if (e->geom == o2) {
            cache = e;
            break;
        }
    }
    if (cache == nullptr) {
        S_sphereEntry2c v;
        v.geom = nullptr;  // stack garbage in the dll; set below
        fn_1001d2b0(&v.cache);
        v.cache.center.x = 0.0f;
        v.cache.center.y = 0.0f;
        v.cache.center.z = 0.0f;
        v.cache.fatRadius2 = 0.0f;
        v.cache.fatCoeff = 1.1f;  // 0x3f8ccccd
        fn_1001e4e0(&t->cacheA, v);
        cache = static_cast<S_sphereEntry2c*>(t->cacheA.data) + (t->cacheA.size - 1);
        cache->geom = o2;
    }

    op::Matrix4x4 world;
    worldMatrix(&world, R1, pos1);
    op::SphereCollider* sc = need(g_opcode.g_100410f0, "0x100410f0");
    need(g_opcode.fn_1002439c, "0x1002439c")(sc, &cache->cache, &sphere,
                                             static_cast<const op::Model*>(t->triData->model), nullptr, &world);
    const op::Container* touched = sc->touched;
    const int count = touched == nullptr ? 0 : (int)touched->curNb;
    const uint32_t* entries = touched == nullptr ? nullptr : touched->entries;
    if (count == 0) return 0;
    if (t->arrayCallback != nullptr)
        reinterpret_cast<TriArrayCallback>(t->arrayCallback)(o1, o2, reinterpret_cast<const int*>(entries), count);

    int n = 0;
    for (int k = 0; k < count; k++) {
        if (n >= flags) break;
        dR V[3][4];
        worldTriangle(t->triData, entries[k], R1, pos1, V);
        dR e1[4], e2[4], D[4];
        e1[0] = V[1][0] - V[0][0];
        e1[1] = V[1][1] - V[0][1];
        e1[2] = V[1][2] - V[0][2];
        e1[3] = 0.0;
        e2[0] = V[2][0] - V[0][0];
        e2[1] = V[2][1] - V[0][1];
        e2[2] = V[2][2] - V[0][2];
        e2[3] = 0.0;
        D[0] = V[0][0] - pos2[0];
        D[1] = V[0][1] - pos2[1];
        D[2] = V[0][2] - pos2[2];
        D[3] = V[0][3] - pos2[3];
        const fR a = (fR)fn_10013920(e1, e1);
        const fR b = (fR)fn_10013920(e1, e2);
        const fR c = (fR)fn_10013920(e2, e2);
        const fR dd = (fR)fn_10013920(D, e1);
        const fR e = (fR)fn_10013920(D, e2);
        const dR f = fn_10013920(D, D);
        const fR det = (fR)num::fabs((dR)c * a - (dR)b * b);
        fR s = (fR)((dR)e * b - (dR)dd * c);
        const dR tt = (dR)dd * b - (dR)e * a;  // stays on the x87 stack
        fR tp = 0.0f;
        dR sq;
        dR tmp0, tmp1, numer, denom;
        if (!((dR)s + tt > (dR)det)) {
            // 0x1001dd65: inside the triangle's region, or one of the regions next to an edge
            if (!x87::lt(s, 0.0)) goto L_de44;
            if (!x87::lt(tt, 0.0)) goto L_ddc6;
            if (!x87::lt(dd, 0.0)) goto L_ddc6;
            tp = 0.0f;
            goto L_dd94;
        }
        // 0x1001dece: beyond the edge v1 v2
        if (!x87::lt(s, 0.0)) goto L_df97;
        tmp0 = (fR)((dR)dd + b);
        tmp1 = (dR)e + c;
        if (!(tmp1 > tmp0)) goto L_df45;
        numer = tmp1 - tmp0;
        denom = ((dR)a - ((dR)b + b)) + c;
        if (x87::lt(numer, denom)) {
            s = (fR)(numer / denom);
            tp = (fR)(1.0 - s);
            goto L_e118;
        }
        s = 1.0f;
        tp = 0.0f;
        sq = (((dR)dd + dd) + f) + a;
        goto L_end;
    L_df45:
        s = 0.0f;
        if (tmp1 > 0.0) goto L_df75;
        goto L_df5a;
    L_df75:
        if (x87::lt(e, 0.0)) goto L_de27;
        tp = 0.0f;
        sq = f;
        goto L_end;
    L_df97:
        if (!x87::lt(tt, 0.0)) goto L_e095;
        tmp0 = (fR)((dR)e + b);
        tmp1 = (dR)dd + a;
        if (!(tmp1 > tmp0)) goto L_e02a;
        numer = tmp1 - tmp0;
        denom = ((dR)a - ((dR)b + b)) + c;
        if (x87::lt(numer, denom)) {
            tp = (fR)(numer / denom);
            s = (fR)(1.0 - tp);
            goto L_e118;
        }
        tp = 1.0f;
        s = 0.0f;
        sq = (((dR)e + e) + f) + c;
        goto L_end;
    L_e02a:
        tp = 0.0f;
        if (tmp1 > 0.0) goto L_e05a;
        goto L_e03f;
    L_e05a:
        if (x87::lt(dd, 0.0)) {
            s = (fR)(-((dR)dd / a));
            sq = f + (dR)dd * s;
            goto L_end;
        }
        s = 0.0f;
        sq = f;
        goto L_end;
    L_e095: {
        const dR nd = (((dR)e + c) - b) - dd;
        const fR nf = (fR)nd;
        if (!(nd > 0.0)) {
            s = 0.0f;
            goto L_df5a;
        }
        denom = ((dR)a - ((dR)b + b)) + c;
        if (x87::lt((dR)nf, denom)) {
            s = (fR)((dR)nf / denom);
            tp = (fR)(1.0 - s);
            goto L_e118;
        }
        s = 1.0f;
        tp = 0.0f;
        sq = (((dR)dd + dd) + f) + a;
        goto L_end;
    }
    L_de44:
        if (!x87::lt(tt, 0.0)) goto L_de7d;
        tp = 0.0f;
        if (x87::lt(dd, 0.0)) goto L_dd94;
        s = 0.0f;
        sq = f;
        goto L_end;
    L_de7d:
        if (x87::eq(det, 0.0)) {
            sq = HUGE_VAL;  // 0x1003f3d8
            s = 0.0f;
            tp = 0.0f;
            goto L_end;
        }
        {
            const dR inv = 1.0 / (dR)det;
            s = (fR)(inv * s);
            tp = (fR)(inv * tt);
        }
        goto L_e118;
    L_ddc6:
        s = 0.0f;
        if (x87::lt(e, 0.0)) goto L_de12;
        tp = 0.0f;
        sq = f;
        goto L_end;
    L_de12:
        if (!x87::lt(-e, c)) goto L_df5a;
    L_de27:
        tp = (fR)(-((dR)e / c));
        sq = f + (dR)e * tp;
        goto L_end;
    L_df5a:
        tp = 1.0f;
        sq = (((dR)e + e) + f) + c;
        goto L_end;
    L_dd94:
        if (!x87::lt(-dd, a)) goto L_e03f;
        s = (fR)(-((dR)dd / a));
        sq = f + (dR)dd * s;
        goto L_end;
    L_e03f:
        s = 1.0f;
        sq = (((dR)dd + dd) + f) + a;
        goto L_end;
    L_e118:
        sq = ((((dR)c * tp + (dR)b * s) + ((dR)e + e)) * tp +
              (((dR)a * s + (dR)b * tp) + ((dR)dd + dd)) * s) +
             f;
    L_end: {
        const dR dist = num::sqrt(num::fabs(sq));
        if (dist > radius) continue;
        dR depth = radius - dist;
        const dR w = (1.0 - s) - tp;
        if (x87::lt(depth, 0.0)) depth = 0.0;
        if (n < 0 || (flags & 0xffff) <= n) fn_1001ac70();
        S_cgeom50* cg = contactAt(contact, n, skip);
        cg->pos[3] = 0.0;
        cg->pos[0] = ((dR)tp * V[2][0] + (dR)s * V[1][0]) + V[0][0] * w;
        cg->pos[1] = ((dR)tp * V[2][1] + (dR)s * V[1][1]) + V[0][1] * w;
        cg->pos[2] = ((dR)tp * V[2][2] + (dR)s * V[1][2]) + V[0][2] * w;
        const dR nx = e2[1] * e1[2] - e2[2] * e1[1];
        const dR ny = e2[2] * e1[0] - e2[0] * e1[2];
        const dR nz = e2[0] * e1[1] - e2[1] * e1[0];
        const dR len = num::sqrt((nz * nz + ny * ny) + nx * nx);
        cg->normal[0] = nx / len;
        cg->normal[1] = ny / len;
        cg->normal[2] = nz / len;
        cg->normal[3] = 0.0;
        cg->depth = depth;
        n++;
    }
    }
    if (n == 0) return 0;
    if ((flags & 0xffff) <= 0) fn_1001ac70();
    if (n != 1) {
        contact->normal[0] = contact->normal[0] * contact->depth;
        contact->normal[1] = contact->normal[1] * contact->depth;
        contact->normal[2] = contact->normal[2] * contact->depth;
        contact->normal[3] = contact->normal[3] * contact->depth;
        for (int i = 1; i < n; i++) {
            if (i < 0 || (flags & 0xffff) <= i) fn_1001ac70();
            const S_cgeom50* ci = contactAt(contact, i, skip);
            for (int j = 0; j < 4; j++) contact->pos[j] = ci->pos[j] + contact->pos[j];
            for (int j = 0; j < 4; j++) contact->normal[j] = ci->normal[j] * ci->depth + contact->normal[j];
        }
        const dR cnt = (dR)n;
        for (int j = 0; j < 4; j++) contact->pos[j] = contact->pos[j] / cnt;
        const dR* nn = contact->normal;
        contact->depth = num::sqrt(((nn[2] * nn[2] + nn[1] * nn[1]) + nn[0] * nn[0]) / cnt);
        fn_1000e000(contact->normal);
    }
    contact->g1 = o1;
    contact->g2 = o2;
    return 1;
}

// 0x1001c270: trimesh (o1) against a box (o2). OPCODE's OBB collider (static 0x10040ea0, flags 2 from
// 0x1001aae0: temporal coherence) lists the triangles the box touches, with a cache per box geom; each
// triangle is clipped to the box's six faces, and every vertex of what is left becomes a contact with
// the triangle's normal. the depth is the deepest box corner below the triangle's plane, cut down to
// the vertex's distance from the triangle's edges. contacts closer than 0.001 (squared) merge.
int fn_1001c270(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    dR* pos1 = fn_1000c9c0(o1);
    dR* R1 = fn_1000ca10(o1);
    dR* pos2 = fn_1000c9c0(o2);
    dR half[4] = {0.0, 0.0, 0.0, 0.0};  // the dll's fourth is a stack dword 0x1000e790 leaves
    fn_1000e790(o2, half);
    half[0] = half[0] * 0.5;
    half[1] = half[1] * 0.5;
    half[2] = half[2] * 0.5;
    half[3] = half[3] * 0.5;
    dR* R2 = fn_1000ca10(o2);
    op::OBB box;
    box.center.x = (fR)pos2[0];
    box.center.y = (fR)pos2[1];
    box.center.z = (fR)pos2[2];
    box.extents.x = (fR)half[0];
    box.extents.y = (fR)half[1];
    box.extents.z = (fR)half[2];
    box.rot.m[0] = (fR)R2[0];
    box.rot.m[3] = (fR)R2[1];
    box.rot.m[6] = (fR)R2[2];
    box.rot.m[1] = (fR)R2[4];
    box.rot.m[4] = (fR)R2[5];
    box.rot.m[7] = (fR)R2[6];
    box.rot.m[2] = (fR)R2[8];
    box.rot.m[5] = (fR)R2[9];
    box.rot.m[8] = (fR)R2[10];
    // the box's world matrix is inverted into a local nothing reads
    {
        op::Matrix4x4 boxWorld, unused;
        worldMatrix(&boxWorld, R2, pos2);
        need(g_opcode.fn_10033720, "0x10033720")(&unused, &boxWorld);
    }

    auto* t = static_cast<S_trimesh90*>(o1);
    S_obbEntry58* cache = nullptr;
    for (int i = 0; i < t->cacheB.size; i++) {
        S_obbEntry58* e = static_cast<S_obbEntry58*>(t->cacheB.data) + i;
        if (e->geom == o2) {
            cache = e;
            break;
        }
    }
    if (cache == nullptr) {
        S_obbEntry58 v;
        v.geom = nullptr;  // stack garbage in the dll; set below
        fn_1001d2b0(&v.cache);
        v.cache.fatCoeff = 1.1f;  // 0x3f8ccccd
        v.cache.fatBox.center.z = 0.0f;
        v.cache.fatBox.center.y = 0.0f;
        v.cache.fatBox.center.x = 0.0f;
        v.cache.fatBox.extents.z = 0.0f;
        v.cache.fatBox.extents.y = 0.0f;
        v.cache.fatBox.extents.x = 0.0f;
        for (fR& r : v.cache.fatBox.rot.m) r = 0.0f;
        v.cache.fatBox.rot.m[8] = 1.0f;
        v.cache.fatBox.rot.m[4] = 1.0f;
        v.cache.fatBox.rot.m[0] = 1.0f;
        fn_1001d800(&t->cacheB, v);
        cache = static_cast<S_obbEntry58*>(t->cacheB.data) + (t->cacheB.size - 1);
        cache->geom = o2;
        cache->cache.fatCoeff = 5.0f;  // 0x40a00000
    }

    op::Matrix4x4 world;
    worldMatrix(&world, R1, pos1);
    op::OBBCollider* oc = need(g_opcode.g_10040ea0, "0x10040ea0");
    need(g_opcode.fn_100262a4, "0x100262a4")(oc, &cache->cache, &box,
                                             static_cast<const op::Model*>(t->triData->model), nullptr, &world);
    const op::Container* touched = oc->touched;
    const int count = touched == nullptr ? 0 : (int)touched->curNb;
    const uint32_t* entries = touched == nullptr ? nullptr : touched->entries;
    if (count == 0) return 0;
    if (t->arrayCallback != nullptr)
        reinterpret_cast<TriArrayCallback>(t->arrayCallback)(o1, o2, reinterpret_cast<const int*>(entries), count);

    // the box's faces as clip planes: the three upper faces (sign -1), then the three lower ones
    dR A[3][4];
    fn_1001d2d0(R2, A[0], A[1], A[2]);
    dR planes[6][4];
    {
        dR s = -1.0;  // 0x1003d598
        int p = 0;
        do {
            for (int k = 0; k < 3; k++, p++) {
                planes[p][0] = s * A[k][0];
                planes[p][1] = s * A[k][1];
                planes[p][2] = s * A[k][2];
                const dR P = pos2[0] - (half[k] * A[k][0]) * s;
                const dR Q = pos2[1] - (A[k][1] * half[k]) * s;
                const dR R = pos2[2] - (s * half[k]) * A[k][2];
                planes[p][3] = ((Q * A[k][1] + P * A[k][0]) + R * A[k][2]) * s;
            }
            s = s + 2.0;
        } while (x87::le(s, 1.0));
    }

    int n = 0;
    for (int k = 0; k < count; k++) {
        const uint32_t index = entries[k];
        if (t->callback != nullptr && reinterpret_cast<TriCallback>(t->callback)(o1, o2, (int)index) == 0)
            continue;
        dR V[3][4];
        worldTriangle(t->triData, index, R1, pos1, V);
        S_poly104 poly;
        std::memcpy(poly.v, V, sizeof V);
        poly.n = 3;
        for (int p = 0; p < 6; p++) fn_1001d360(planes[p], planes[p][3], &poly);
        if (poly.n <= 0) continue;

        // the triangle's plane (unit normal, distance)
        const dR e1x = V[1][0] - V[0][0];
        const dR e1y = V[1][1] - V[0][1];
        const dR e1z = V[1][2] - V[0][2];
        const dR e2x = V[2][0] - V[0][0];
        const dR e2y = V[2][1] - V[0][1];
        const dR e2z = V[2][2] - V[0][2];
        dR P[4];
        P[0] = e2z * e1y - e2y * e1z;
        P[1] = e2x * e1z - e2z * e1x;
        const dR nz = e1x * e2y - e2x * e1y;
        P[3] = (nz * V[0][2] + P[1] * V[0][1]) + P[0] * V[0][0];
        const dR len = num::sqrt((nz * nz + P[1] * P[1]) + P[0] * P[0]);
        P[0] = P[0] / len;
        P[1] = P[1] / len;
        P[2] = nz / len;
        P[3] = P[3] / len;

        // the box's half axes and its corners
        dR B[3][4], H[3][4];
        fn_1001d2d0(R2, B[0], B[1], B[2]);
        for (int a = 0; a < 3; a++)
            for (int c = 0; c < 4; c++) H[a][c] = B[a][c] * half[a];
        dR C[8][4];
        const dR ax = pos2[0] - H[0][0];
        C[0][0] = (ax + H[2][0]) + H[1][0];
        const dR ay = pos2[1] - H[0][1];
        C[0][1] = (ay + H[2][1]) + H[1][1];
        const dR az = pos2[2] - H[0][2];
        C[0][2] = (az + H[2][2]) + H[1][2];
        C[1][0] = ((H[2][0] + H[1][0]) + H[0][0]) + pos2[0];
        C[1][1] = ((H[2][1] + pos2[1]) + H[1][1]) + H[0][1];
        C[1][2] = ((H[2][2] + pos2[2]) + H[1][2]) + H[0][2];
        const dR bx = (H[0][0] + pos2[0]) - H[1][0];
        C[2][0] = bx + H[2][0];
        const dR by = (H[0][1] + pos2[1]) - H[1][1];
        C[2][1] = by + H[2][1];
        const dR bz = (H[0][2] + pos2[2]) - H[1][2];
        C[2][2] = bz + H[2][2];
        const dR cx = ax - H[1][0];
        C[3][0] = cx + H[2][0];
        const dR cy = ay - H[1][1];
        C[3][1] = cy + H[2][1];
        const dR cz = az - H[1][2];
        C[3][2] = cz + H[2][2];
        C[4][0] = (ax + H[1][0]) - H[2][0];
        C[4][1] = (ay + H[1][1]) - H[2][1];
        C[4][2] = (az + H[1][2]) - H[2][2];
        C[5][0] = ((H[1][0] + H[0][0]) + pos2[0]) - H[2][0];
        C[5][1] = ((H[1][1] + pos2[1]) + H[0][1]) - H[2][1];
        C[5][2] = ((H[1][2] + pos2[2]) + H[0][2]) - H[2][2];
        C[6][0] = bx - H[2][0];
        C[6][1] = by - H[2][1];
        C[6][2] = bz - H[2][2];
        C[7][0] = cx - H[2][0];
        C[7][1] = cy - H[2][1];
        C[7][2] = cz - H[2][2];
        for (int c = 0; c < 8; c++) C[c][3] = 0.0;

        // the deepest corner below the plane (1e-5 counts as below), not less than 0
        dR maxDepth = 0.0;
        for (int c = 0; c < 8; c++) {
            const dR dist = ((P[2] * C[c][2] + P[0] * C[c][0]) + P[1] * C[c][1]) - P[3];
            if (x87::lt(dist, 1e-5)) {  // 0x1003d5a8
                const dR neg = -dist;
                maxDepth = maxDepth > neg ? maxDepth : neg;
            }
        }
        if (!(maxDepth > 0.0)) maxDepth = 0.0;

        for (int i = 0; i < poly.n; i++) {
            if (n >= flags) break;
            if (n < 0 || (flags & 0xffff) <= n) fn_1001ac70();
            S_cgeom50* cg = contactAt(contact, n, skip);
            std::memcpy(cg->pos, poly.v[i], sizeof cg->pos);
            cg->normal[0] = -P[0];
            cg->normal[1] = -P[1];
            cg->normal[2] = -P[2];
            cg->normal[3] = 0.0;
            dR minDepth = maxDepth;
            for (int j = 1; j <= 3; j++) {
                const dR* cur = V[j - 1];
                const dR* nxt = V[j % 3];
                const dR ex = nxt[0] - cur[0];
                dR e[4];
                e[1] = nxt[1] - cur[1];
                e[2] = nxt[2] - cur[2];
                e[3] = nxt[3] - cur[3];
                dR w[4];
                w[0] = cg->pos[0] - cur[0];
                w[1] = cg->pos[1] - cur[1];
                w[2] = cg->pos[2] - cur[2];
                w[3] = cg->pos[3] - cur[3];
                const dR dt = (w[0] * ex + w[2] * e[2]) + w[1] * e[1];
                if (dt > 0.0) {
                    const dR len2 = (e[2] * e[2] + e[1] * e[1]) + ex * ex;
                    if (x87::lt(dt, len2)) {
                        const dR q = dt / len2;
                        w[0] = w[0] - q * ex;
                        w[1] = w[1] - q * e[1];
                        w[2] = w[2] - q * e[2];
                        w[3] = w[3] - q * e[3];
                    } else {
                        w[0] = w[0] - ex;
                        w[1] = w[1] - e[1];
                        w[2] = w[2] - e[2];
                        w[3] = w[3] - e[3];
                    }
                }
                const dR dist = num::sqrt(fn_10013920(w, w));
                if (x87::le(dist, minDepth)) minDepth = dist;
            }
            cg->depth = minDepth;
            setG1Count(cg, 1);
            int j = 0;
            for (; j < n; j++) {
                if (j < 0 || (flags & 0xffff) <= j) fn_1001ac70();
                const S_cgeom50* cj = contactAt(contact, j, skip);
                const dR dx = cj->pos[0] - cg->pos[0];
                const dR dy = cj->pos[1] - cg->pos[1];
                const dR dz = cj->pos[2] - cg->pos[2];
                if (x87::lt((dz * dz + dy * dy) + dx * dx, 0.001)) break;  // 0x1003d280
            }
            if (j == n) {
                n++;
            } else {
                // merged into j; the dll counts the merge in the new slot's dword, not in j's
                if (j < 0 || (flags & 0xffff) <= j) fn_1001ac70();
                S_cgeom50* cj = contactAt(contact, j, skip);
                for (int c = 0; c < 4; c++) cj->normal[c] = cg->normal[c] + cj->normal[c];
                cj->depth = cj->depth + cg->depth;
                setG1Count(cg, g1Count(cg) + 1);
            }
        }
    }
    for (int i = 0; i < n; i++) {
        if (i < 0 || (flags & 0xffff) <= i) fn_1001ac70();
        S_cgeom50* cg = contactAt(contact, i, skip);
        fn_1000e000(cg->normal);
        const int32_t merged = g1Count(cg);
        cg->g1 = o1;
        cg->g2 = o2;
        cg->depth = cg->depth / (dR)merged;
    }
    return n;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::ode
