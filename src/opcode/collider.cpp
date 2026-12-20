// collider bases, the statics and the sphere collider of riwc's sekai.dll (opcode part)
#include "sekai/num.h"
#include "opcode/collider.h"

#include "opcode/point.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

// ============================ collider bases ============================

// 0x1003a5d0 Collider ctor
Collider* fn_1003a5d0(Collider* c) {
    c->flags = 0;
    c->model = nullptr;
    c->imesh = nullptr;
    c->vt = &vt_1003d7e8;
    return c;
}
// 0x1003a605 Collider dtor
void fn_1003a605(Collider* c) { c->vt = &vt_1003d7e8; }
// 0x1003a620 scalar deleting dtor. unreachable in riwc: slot 0 of vtable 0x1003d7e8 ([S-opcvt])
Collider* fn_1003a620(Collider* c, uint32_t flags) {
    fn_1003a605(c);
    if (flags & 1) opDelete(c);
    return c;
}
// 0x10023250 Collider::InitQuery: clears contact found and temporal hit
void fn_10023250(Collider* c) { c->flags &= 0xfffffff3u; }
// 0x10023220 VolumeCollider::InitQuery: the two test counters, then the base
void fn_10023220(Collider* c) {
    ((VolumeCollider*)c)->nbVolumeBVTests = 0;
    ((VolumeCollider*)c)->nbVolumePrimTests = 0;
    fn_10023250(c);
}
// 0x10023360 Setup(model): the model and its mesh interface
bool fn_10023360(Collider* c, const Model* m) {
    c->model = m;
    if (c->model == nullptr) return false;
    c->imesh = fn_100233a0(m);
    return c->imesh != nullptr;
}
// 0x10039180 VolumeCollider ctor
VolumeCollider* fn_10039180(VolumeCollider* c) {
    fn_1003a5d0(c);
    c->touched = nullptr;
    c->nbVolumeBVTests = 0;
    c->nbVolumePrimTests = 0;
    c->vt = &vt_1003d7d0;
    return c;
}
// 0x100391d3 VolumeCollider dtor
void fn_100391d3(VolumeCollider* c) {
    c->vt = &vt_1003d7d0;
    c->touched = nullptr;
    fn_10023630();
    fn_10023630();
    fn_1003a605(c);
}
// 0x1003920f ValidateSettings: no error. unreachable in riwc: slot 1 of vtables 0x1003d6f0, 0x1003d6fc and
// 0x1003d7d0; direct refs only from the unreachable 0x10021d7f and 0x10026272 ([S-opcvt])
const char* fn_1003920f(Collider*) { return nullptr; }
// 0x1003921c _Dump(node): every primitive under a no-leaf node into the touched list, stopping on
// ContactFound between the two children
void fn_1003921c(VolumeCollider* c, const AABBNoLeafNode* n) {
    if (fn_10023a70(n) == 0) {
        fn_1003921c(c, (const AABBNoLeafNode*)fn_10023870(n));
    } else {
        fn_1002c080(c->touched, fn_10023ab0(n));
    }
    if (!fn_100238b0(c)) {
        if (fn_10023a90(n) == 0) {
            fn_1003921c(c, (const AABBNoLeafNode*)n->negData);
        } else {
            fn_1002c080(c->touched, fn_10023ad0(n));
        }
    }
}
// 0x10025ae0 the cache's model is this one; a different one is stored and false returned
bool fn_10025ae0(Collider* c, SphereCache* cache) {
    const bool same = cache->model == c->model;
    if (!same) cache->model = c->model;
    return same;
}

const VtCollider vt_1003d7e8 = {
    fn_1003a620,
    [](Collider*) -> const char* { purecall(); },
    fn_10023250,
};
const VtCollider vt_1003d7d0 = {
    [](Collider*, uint32_t) -> Collider* { purecall(); },
    fn_1003920f,
    fn_10023220,
};

// ============================ sphere collider ============================

// 0x10024336 ctor
SphereCollider* fn_10024336(SphereCollider* c) {
    fn_10039180(c);
    c->vt = &vt_1003d6f0;
    fn_10025930(&c->center);
    c->radius2 = 0;
    return c;
}
// 0x10024375 dtor (Ghidra's library name for it is a false match)
void fn_10024375(SphereCollider* c) {
    c->vt = &vt_1003d6f0;
    fn_10023630();
    fn_100391d3(c);
}
// 0x10025960 scalar deleting dtor. unreachable in riwc: slot 0 of vtable 0x1003d6f0 ([S-opcvt])
static Collider* fn_10025960(Collider* c, uint32_t flags) {
    fn_10024375((SphereCollider*)c);
    if (flags & 1) opDelete(c);
    return c;
}
const VtCollider vt_1003d6f0 = {fn_10025960, fn_1003920f, fn_10023220};

// 0x100258a0 squared magnitude: (x*x + y*y) + z*z, left on st0
X fn_100258a0(const Point* p) { return (X(p->x) * X(p->x) + X(p->y) * X(p->y)) + X(p->z) * X(p->z); }

// 0x10025b10 sphere - AABB overlap, counting a BV test. per axis: the distance from the near face, squared
// and summed into a stored float; out as soon as the sum is past the radius
bool fn_10025b10(SphereCollider* c, const Point* center, const Point* extents) {
    c->nbVolumeBVTests++;
    fR d = 0.0f;
    for (int k = 0; k < 3; k++) {
        const fR t = (&c->center.x)[k] - (&center->x)[k];
        const fR s = t + (&extents->x)[k];
        if (!(s >= 0.0f)) {  // test ah,1: below 0 or nan
            d = (X(s) * X(s) + X(d)).f();
            if (d > c->radius2) return false;  // test ah,0x41
        } else {
            const fR s2 = t - (&extents->x)[k];
            if (s2 > 0.0f) {
                d = (X(s2) * X(s2) + X(d)).f();
                if (d > c->radius2) return false;
            }
        }
    }
    return !(d > c->radius2);
}
// 0x10025d00 sphere contains AABB: the 8 corners, each squared distance (on st0) below the radius
// (test ah,1: a nan counts as inside). the corner local keeps the components the previous corner left
bool fn_10025d00(SphereCollider* c, const Point* p, const Point* e) {
    Point q;
    auto in = [&]() { return !(fn_100259b0(&c->center, &q) >= X(c->radius2)); };
    bool r = false;
    q.x = p->x + e->x;
    q.y = p->y + e->y;
    q.z = p->z + e->z;
    if (in()) {
        q.x = p->x - e->x;
        if (in()) {
            q.x = p->x + e->x;
            q.y = p->y - e->y;
            if (in()) {
                q.x = p->x - e->x;
                if (in()) {
                    q.x = p->x + e->x;
                    q.y = p->y + e->y;
                    q.z = p->z - e->z;
                    if (in()) {
                        q.x = p->x - e->x;
                        if (in()) {
                            q.x = p->x + e->x;
                            q.y = p->y - e->y;
                            if (in()) {
                                q.x = p->x - e->x;
                                if (in()) r = true;
                            }
                        }
                    }
                }
            }
        }
    }
    fn_10023630();
    return r;
}

// 0x10023be0 sphere - triangle overlap, counting a primitive test: a vertex inside the sphere is a hit,
// else the squared distance from the center to the triangle (the region code below, in the listing's order
// and roundings) against the radius
bool fn_10023be0(SphereCollider* c, const Point* v0, const Point* v1, const Point* v2) {
    c->nbVolumePrimTests++;
    Point kd;
    fn_100258e0(v2, &kd, &c->center);
    fR f = fn_100258a0(&kd).f();
    if (!(f > c->radius2)) return true;
    Point t;
    kd = *fn_100258e0(v1, &t, &c->center);
    fn_10023630();
    f = fn_100258a0(&kd).f();
    if (!(f > c->radius2)) return true;
    kd = *fn_100258e0(v0, &t, &c->center);
    fn_10023630();
    f = fn_100258a0(&kd).f();
    if (!(f > c->radius2)) return true;

    Point e0, e1;
    fn_100258e0(v1, &e0, v0);
    fn_100258e0(v2, &e1, v0);
    const fR a = fn_100258a0(&e0).f();
    const fR b = fn_10023520(&e0, &e1).f();
    const fR cc = fn_100258a0(&e1).f();
    const fR d = fn_10023520(&kd, &e0).f();
    const fR e = fn_10023520(&kd, &e1).f();
    const fR det = fn_100239f0((X(a) * X(cc) - X(b) * X(b)).f()).f();
    fR s = (X(b) * X(e) - X(cc) * X(d)).f();
    fR tt = (X(b) * X(d) - X(a) * X(e)).f();
    const X two(2.0f);  // 0x1003d6ec
    // ((a*s + b*t) + 2d)*s + ((b*s + c*t) + 2e)*t + f
    auto quad = [&]() {
        return ((X(a) * X(s) + X(b) * X(tt)) + two * X(d)) * X(s) +
               ((X(b) * X(s) + X(cc) * X(tt)) + two * X(e)) * X(tt) + X(f);
    };
    fR sq;
    if (!(X(s) + X(tt) > X(det))) {
        if (!(s >= 0.0f)) {
            if (!(tt >= 0.0f)) {
                // region 4
                if (!(d >= 0.0f)) {
                    if (!(-d >= a)) {
                        s = (-X(d) / X(a)).f();
                        sq = (X(d) * X(s) + X(f)).f();
                    } else {
                        sq = ((two * X(d) + X(a)) + X(f)).f();
                    }
                } else if (!(e >= 0.0f)) {
                    if (!(-e >= cc)) {
                        tt = (-X(e) / X(cc)).f();
                        sq = (X(e) * X(tt) + X(f)).f();
                    } else {
                        sq = ((two * X(e) + X(cc)) + X(f)).f();
                    }
                } else {
                    sq = f;
                }
            } else {
                // region 3
                if (!(e >= 0.0f)) {
                    if (!(-e >= cc)) {
                        tt = (-X(e) / X(cc)).f();
                        sq = (X(e) * X(tt) + X(f)).f();
                    } else {
                        sq = ((two * X(e) + X(cc)) + X(f)).f();
                    }
                } else {
                    sq = f;
                }
            }
        } else if (!(tt >= 0.0f)) {
            // region 5
            if (!(d >= 0.0f)) {
                if (!(-d >= a)) {
                    s = (-X(d) / X(a)).f();
                    sq = (X(d) * X(s) + X(f)).f();
                } else {
                    sq = ((two * X(d) + X(a)) + X(f)).f();
                }
            } else {
                sq = f;
            }
        } else {
            // region 0: test ah,0x40 on det against 0 (a nan counts as 0)
            if (det == 0.0f || det != det) {
                sq = 3.40282347e+38f;  // 0x7f7fffff
            } else {
                const fR inv = 1.0f / det;
                s = s * inv;
                tt = tt * inv;
                sq = quad().f();
            }
        }
    } else if (!(s >= 0.0f)) {
        // region 2
        const fR t0 = b + d;
        const fR t1 = cc + e;
        if (t1 > t0) {
            const fR numer = t1 - t0;
            const fR denom = ((X(a) - two * X(b)) + X(cc)).f();
            if (!(numer >= denom)) {
                s = numer / denom;
                tt = 1.0f - s;
                sq = quad().f();
            } else {
                sq = ((two * X(d) + X(a)) + X(f)).f();
            }
        } else if (!(t1 > 0.0f)) {
            sq = ((two * X(e) + X(cc)) + X(f)).f();
        } else if (!(e >= 0.0f)) {
            tt = (-X(e) / X(cc)).f();
            sq = (X(e) * X(tt) + X(f)).f();
        } else {
            sq = f;
        }
    } else if (!(tt >= 0.0f)) {
        // region 6
        const fR t0 = b + e;
        const fR t1 = a + d;
        if (t1 > t0) {
            const fR numer = t1 - t0;
            const fR denom = ((X(a) - two * X(b)) + X(cc)).f();
            if (!(numer >= denom)) {
                tt = numer / denom;
                s = 1.0f - tt;
                sq = quad().f();
            } else {
                sq = ((two * X(e) + X(cc)) + X(f)).f();
            }
        } else if (!(t1 > 0.0f)) {
            sq = ((two * X(d) + X(a)) + X(f)).f();
        } else if (!(d >= 0.0f)) {
            s = (-X(d) / X(a)).f();
            sq = (X(d) * X(s) + X(f)).f();
        } else {
            sq = f;
        }
    } else {
        // region 1
        const fR numer = ((((X(cc) + X(e)) - X(b)) - X(d))).f();
        if (!(numer > 0.0f)) {
            sq = ((two * X(e) + X(cc)) + X(f)).f();
        } else {
            const fR denom = ((X(a) - two * X(b)) + X(cc)).f();
            if (!(numer >= denom)) {
                s = numer / denom;
                tt = 1.0f - s;
                sq = quad().f();
            } else {
                sq = ((two * X(d) + X(a)) + X(f)).f();
            }
        }
    }
    const bool hit = !(fn_100239f0(sq) >= X(c->radius2));  // test ah,1
    fn_10023630();
    fn_10023630();
    fn_10023630();
    return hit;
}

// 0x10024574 InitQuery(cache, sphere, worldS, worldM): the sphere into model space, then the temporal
// coherence and single triangle shortcuts. returns 1 when the query is done
uint32_t fn_10024574(SphereCollider* c, SphereCache* cache, const Sphere* s, const Matrix4x4* worldS,
                     const Matrix4x4* worldM) {
    fn_10023220(c);
    c->radius2 = s->radius * s->radius;
    c->center = s->center;
    if (worldS != nullptr) fn_10025a10(&c->center, worldS);  // unreachable in riwc: 0x1001d850 passes 0
    if (worldM != nullptr) {
        Matrix4x4 inv;
        fn_10033720(&inv, worldM);
        fn_10025a10(&c->center, &inv);
        fn_10023630();
    }
    c->touched = &cache->touched;
    if (c->model == nullptr || fn_10023740(c->model) == 0 || fn_10023340(c) != 0) {
        if (fn_100232c0(c) == 0) {
            // unreachable in riwc: 0x1001aae0 sets temporal coherence (0x12 on 0x100410f4)
            fn_100233e0(c->touched);
        } else if (fn_100232a0(c) == 0) {
            // temporal coherence without first contact: what riwc runs
            const X fat = fn_10025990(cache->fatRadius2);
            const fR r = s->radius;
            const fR dd = (fat - X(r)).f();
            if (fn_10025ae0(c, cache) && fn_100259b0(&cache->center, &c->center) < X(dd) * X(dd)) {
                if (fn_100233a0c(c->touched) != 0) c->flags |= 0xc;
                return 1;
            }
            fn_100233e0(c->touched);
            c->radius2 = c->radius2 * cache->fatCoeff;
            cache->center = c->center;
            cache->fatRadius2 = c->radius2;
        } else {
            // unreachable in riwc: flags are 0x12, first contact is not set
            if (fn_100233a0c(c->touched) != 0) {
                const uint32_t prev = fn_10023400(c->touched, 0);
                fn_100233e0(c->touched);
                VertexPointers vp;
                fn_100214b0(c->imesh, &vp, prev);
                if (fn_10023be0(c, vp.v[0], vp.v[1], vp.v[2])) {
                    c->flags |= 0xc;
                    fn_1002c080(c->touched, prev);
                }
                if (fn_10023760(c) != 0) return 1;
            }
        }
        return 0;
    }
    // a single triangle model. unreachable in riwc: skip primitive tests is set (0x10 on 0x100410f4)
    fn_100233e0(c->touched);
    VertexPointers vp;
    fn_100214b0(c->imesh, &vp, 0);
    if (fn_10023be0(c, vp.v[0], vp.v[1], vp.v[2])) {
        c->flags |= 4;
        fn_1002c080(c->touched, 0);
    }
    return 1;
}

// 0x10024ead the no-leaf walker without primitive tests (the one riwc runs: no-leaf, not quantized, skip set)
void fn_10024ead(SphereCollider* c, const AABBNoLeafNode* n) {
    if (!fn_10025b10(c, &n->center, &n->extents)) return;
    if (fn_10025d00(c, &n->center, &n->extents)) {
        c->flags |= 4;
        fn_1003921c(c, n);
        return;
    }
    if (fn_10023a70(n) == 0) {
        fn_10024ead(c, (const AABBNoLeafNode*)fn_10023870(n));
    } else {
        c->flags |= 4;
        fn_1002c080(c->touched, fn_10023ab0(n));
    }
    if (fn_100238b0(c)) return;
    if (fn_10023a90(n) == 0) {
        fn_10024ead(c, (const AABBNoLeafNode*)n->negData);
    } else {
        c->flags |= 4;
        fn_1002c080(c->touched, fn_10023ad0(n));
    }
}

// 0x1002439c Collide(cache, sphere, model, worldS, worldM): called by 0x1001d850 on the static 0x100410f0.
// the walker is chosen by the model's no-leaf / quantized flags and skip primitive tests; riwc reaches only
// 0x10024ead ([S-opcvar]). the other walkers are unreachable in riwc
int fn_1002439c(SphereCollider* c, SphereCache* cache, const Sphere* s, const Model* m, const Matrix4x4* worldS,
                const Matrix4x4* worldM) {
    if (!fn_10023360(c, m)) return 0;
    if (fn_10024574(c, cache, s, worldS, worldM) != 0) return 1;
    OptTree* tree = fn_10023b30(m);
    if (!fn_10023300(m)) {
        if (fn_10023320(m) == 0) {
            if (fn_10023340(c) == 0) {
                fn_10024d59(c, (const AABBNoLeafNode*)fn_100232e0(tree));
            } else {
                fn_10024ead(c, (const AABBNoLeafNode*)fn_100232e0(tree));
            }
        } else {
            c->localScale = ((QuantizedTree*)tree)->centerCoeff;
            c->extentsCoeff = ((QuantizedTree*)tree)->extentsCoeff;
            if (fn_10023340(c) == 0) {
                fn_10024f9e(c, (const AABBQuantizedNoLeafNode*)fn_100232e0(tree));
            } else {
                fn_100251d1(c, (const AABBQuantizedNoLeafNode*)fn_100232e0(tree));
            }
        }
    } else if (fn_10023320(m) == 0) {
        if (fn_10023340(c) == 0) {
            fn_10024838(c, (const AABBCollisionNode*)fn_100232e0(tree));
        } else {
            fn_1002492b(c, (const AABBCollisionNode*)fn_100232e0(tree));
        }
    } else {
        c->localScale = ((QuantizedTree*)tree)->centerCoeff;
        c->extentsCoeff = ((QuantizedTree*)tree)->extentsCoeff;
        if (fn_10023340(c) == 0) {
            fn_100249e8(c, (const AABBQuantizedNode*)fn_100232e0(tree));
        } else {
            fn_10024bb8(c, (const AABBQuantizedNode*)fn_100232e0(tree));
        }
    }
    return 1;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
