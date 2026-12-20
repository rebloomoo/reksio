// Sekai.dll's world: the timer, the world object behind ISekai, the factory and its globals, the per-tick step
// 0x10006ef0 with its contact callback 0x10007100, the setters the exports call and the joints
#include "sekai/num.h"
#include "sekai/fpu.h"
#include "sekai/host.h"
#include "sekai/internal.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <cstring>

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::riwc::sekai {
BLOOMOO_NUM_BEGIN

using namespace fpu;

static Ode& O() { return *ode(); }

Globals& g() {
    static Globals s;
    return s;
}

// 0x10007f70 static initialiser: the zero vector at 0x10040638
void fn_10007f70() {
    g().zero[0] = 0;
    g().zero[1] = 0;
    g().zero[2] = 0;
}

// 0x10009a10 atexit: the helper's vtable put back once
void fn_10009a10() {
    if ((g().helperDone & 1) == 0) {
        g().helperDone |= 1;
        g().helper = kVtHelper;
    }
}

// 0x100099f0 static initialiser: the empty helper object at 0x10040644, 0x10009a10 registered with atexit
void fn_100099f0() {
    g().helper = kVtHelper;
    std::atexit(fn_10009a10);
}

// the two wrapper statics of the initterm table run when the dll loads: dllLoad (dll.cpp)

Entity* lookup(uint32_t id) {
    IVector<Entity*>* v = g().objects;
    for (int32_t i = v->count - 1; i >= 0; i--) {
        if (!v->data[i]) crash("an export's lookup (vt +0x3c through a null object)");
        if (v->data[i]->v3c() == id) return v->data[i];
    }
    return nullptr;
}

// 0x10006920 timer ctor: stopped, the counter frequency when there is one, the stamps zero
Timer* fn_10006920(Timer* t) {
    t->f12 = 1;
    t->stopped = 1;
    t->vtbl = kVtTimer;
    int64_t f = 0;
    const bool ok = timeSource()->queryPerformanceFrequency(&f);
    t->qpf = ok;
    if (ok) t->freq = f;
    t->stopStamp = 0;
    t->last = 0;
    t->paused = 0;
    t->lastSec = 0;
    t->pausedSec = 0;
    t->stopSec = 0;
    return t;
}

// 0x10006990 timer scalar deleting dtor
Timer* fn_10006990(Timer* t, uint8_t flags) {
    t->vtbl = kVtTimer;
    if (flags & 1) delete t;
    return t;
}

// 0x100069b0 Start: only when stopped; the paused time is skipped
void fn_100069b0(Timer* t) {
    if (!t->stopped) return;
    if (t->qpf) {
        int64_t now = 0;
        timeSource()->queryPerformanceCounter(&now);
        if (t->stopped) t->paused = (int64_t)((uint64_t)t->paused + ((uint64_t)now - (uint64_t)t->stopStamp));
        t->stopStamp = 0;
        t->last = now;
        t->stopped = 0;
        return;
    }
    const uint32_t ms = timeSource()->timeGetTime();
    if (t->stopped) t->pausedSec = add(sub(mul((dR)ms, 0.001), t->stopSec), t->pausedSec);
    t->lastSec = mul((dR)ms, 0.001);
    t->stopSec = 0;
    t->stopped = 0;
}

// 0x10006a60 Stop: only when running; the counter read only when no stop stamp is kept
void fn_10006a60(Timer* t) {
    if (t->stopped) return;
    if (t->qpf) {
        int64_t s = t->stopStamp;
        if (s == 0) timeSource()->queryPerformanceCounter(&s);
        t->stopStamp = s;
        t->last = s;
        t->stopped = 1;
        return;
    }
    if (t->stopSec != 0.0) {
        const dR s = t->stopSec;
        t->stopped = 1;
        t->stopSec = s;
        t->lastSec = s;
        return;
    }
    const uint32_t ms = timeSource()->timeGetTime();
    t->stopped = 1;
    t->stopSec = mul((dR)ms, 0.001);
    t->lastSec = mul((dR)ms, 0.001);
}

// 0x10006b00: seconds since the last call, 0 while stopped (fild of the 64-bit tick difference over the frequency)
dR fn_10006b00(Timer* t) {
    if (t->stopped) return 0.0f;
    if (t->qpf) {
        int64_t cur = t->stopStamp;
        if (cur == 0) timeSource()->queryPerformanceCounter(&cur);
        const int64_t d = (int64_t)((uint64_t)cur - (uint64_t)t->last);
        t->last = cur;
        return div((dR)d, (dR)t->freq);
    }
    dR cur;
    if (t->stopSec == 0.0) cur = mul((dR)(int64_t)timeSource()->timeGetTime(), 0.001);
    else cur = t->stopSec;
    const dR prev = t->lastSec;
    t->lastSec = cur;
    return sub(cur, prev);
}

// a timer the world already deleted (Release 0x10005d40 leaves the pointer); the original then reuses freed memory
static Timer* releasedTimer = nullptr;
bool timerReleased(const World* w) { return w->timer && w->timer == releasedTimer; }

// 0x10003880 C_vt1003d1a4 ctor: the timer, and the factory once
World* fn_10003880(World* w) {
    w->stopped = 0;
    w->frames = 0;
    w->lastDt = 0;
    w->dtSum = 0;
    w->f14 = 0;
    fn_10001300(&w->meshes);
    w->loaded = 0;
    w->vtbl = kVtWorld;
    w->timer = fn_10006920(new Timer);
    if (!g().factory) g().factory = fn_10006c80(new Factory);
    return w;
}

// 0x10003960 C_vt1003d1a4 dtor body: the simulation, the factory, the timer, the meshes
void fn_10003960(World* w) {
    w->vtbl = kVtWorld;
    fn_10006e70();
    if (g().factory) {
        fn_10006cc0(g().factory, 1);
        g().factory = nullptr;
    }
    if (w->timer) {
        if (w->timer == releasedTimer) crash("0x10003960 (deletes the timer 0x10005d40 already deleted)");
        fn_10006990(w->timer, 1);
    }
    fn_10001340(&w->meshes);
}

// 0x10003940 C_vt1003d1a4 scalar deleting dtor (its only slot)
World* fn_10003940(World* w, uint8_t flags) {
    fn_10003960(w);
    if (flags & 1) delete w;
    return w;
}

// 0x10005d40 Release: the simulation, the factory (nulled) and the timer (not nulled). unreachable in riwc: only
// ISekai::Release 0x1000aab0 calls it, and World.dll does not import Release
int32_t fn_10005d40(World* w) {
    fn_10006e70();
    if (g().factory) {
        fn_10006cc0(g().factory, 1);
        g().factory = nullptr;
    }
    if (w->timer) {
        if (w->timer == releasedTimer) crash("0x10005d40 (deletes the timer it already deleted)");
        fn_10006990(w->timer, 1);
        releasedTimer = w->timer;
    }
    return 0;
}

// 0x10006c80 CFactory ctor: the object list
Factory* fn_10006c80(Factory* f) {
    f->vtbl = kVtFactory;
    g().objects = new IVector<Entity*>{kVtVecObject, 0, 0, nullptr};
    return f;
}

// 0x10007f40 IVector<C_vt1003d2a0*> scalar deleting dtor
static void fn_10007f40(IVector<Entity*>* v, uint8_t flags) {
    v->vtbl = kVtVecObject;
    delete[] v->data;
    v->data = nullptr;
    if (flags & 1) delete v;
}

// every object deleted from the last down through vt +0x18(1), count 0
static void deleteObjects() {
    IVector<Entity*>* v = g().objects;
    for (int32_t i = v->count - 1; i >= 0; i--) {
        Entity* e = g().objects->data[i];
        if (e) e->v18(1);
    }
    g().objects->count = 0;
}

// the simulation's teardown 0x10006cc0, 0x10006d70 and 0x10006e70 share
static void destroySim() {
    deleteObjects();
    if (g().group) O().fn_1000d840(g().group);
    if (g().space) O().fn_1001a450(g().space);
    if (g().world) O().fn_1000dba0(g().world);
    g().simInit = 0;
}

// 0x10006cc0 CFactory scalar deleting dtor: the simulation, the colliders flag, the object list
Factory* fn_10006cc0(Factory* f, uint8_t flags) {
    f->vtbl = kVtFactory;
    if (g().simInit) destroySim();
    O().fn_1000caa0();
    if (g().objects) {
        fn_10007f40(g().objects, 1);
        g().objects = nullptr;
    }
    if (flags & 1) delete f;
    return f;
}

// 0x10006d70: a new simulation (the old one destroyed first): world, hash space, contact group, gravity (g0, g2, g1),
// cfm 1e-5, erp 0.8. the boundary planes are not made again; 0x10040620 stays as it was
int32_t fn_10006d70(const fR* gravity) {
    if (g().simInit) destroySim();
    g().world = O().fn_1000db50();
    g().space = O().fn_1001a3e0(nullptr);
    g().group = O().fn_1000d810();
    O().fn_1000dc40(g().world, gravity[0], gravity[2], gravity[1]);
    O().fn_1000dce0(g().world, 1e-5);
    O().fn_1000dc90(g().world, 0.8);
    g().simInit = 1;
    return 0;
}

// 0x10006e70: the simulation destroyed when there is one
void fn_10006e70() {
    if (g().simInit) destroySim();
}

// 0x10006ef0 the tick (cdecl, dt the raw float): dt clamped to 0.03; nothing without a simulation or for a dt
// "== 0.0 or unordered". collisions cleared, dt handed out, gravity centres pull (object 0 never a target),
// n = 1 - _ftol(dt * -59.999996) steps of dt / n, then the joint-break test and the read back
void fn_10006ef0(fR dt) {
    if (!c0(dt, 0.03f)) dt = 0.03f;
    if (!g().simInit || c3(dt, 0.0)) return;
    IVector<Entity*>* v = g().objects;
    for (int32_t i = v->count - 1; i >= 0; i--) {
        g().objects->data[i]->v14();
        g().objects->data[i]->vbc(dt);
        Entity* a = g().objects->data[i];
        if (a->gravCenter && a->v28()) {
            int32_t j = g().objects->count;
            while (--j > 0) {
                if (i == j) continue;
                if (!g().objects->data[j]->v28()) continue;
                Entity* b = g().objects->data[j];
                if (b->vc8(g().objects->data[i]->v3c())) continue;
                g().objects->data[i]->fn_10008550(g().objects->data[j]);
            }
        }
    }
    const int32_t n = 1 - ftol(mul(dt, -59.999996f));
    const dR h = div(dt, (dR)n);
    if (n > 0) {
        for (int32_t k = n; k != 0; k--) {
            O().fn_1001a5b0(g().space, nullptr, fn_10007100);
            O().fn_1000dd30(g().world, h);
            O().fn_1000d890(g().group);
        }
    }
    for (int32_t i = g().objects->count - 1; i >= 0; i--) {
        Entity* e = g().objects->data[i];
        if (e->joint) {
            const S_feedback* f = O().fn_1000dad0(e->joint);
            if (f) {
                if (!e->fn_100087b0((fR)f->d[0], (fR)f->d[2], (fR)f->d[1]))
                    e->fn_100087b0((fR)f->d[8], (fR)f->d[10], (fR)f->d[9]);
            }
        }
        g().objects->data[i]->v68();
    }
}

// the contact surface fields 0x10007100 writes (offsets inside S_contactC8)
static void put32(S_contactC8& c, int off, uint32_t v) { std::memcpy(c.raw + off, &v, 4); }
static void put64(S_contactC8& c, int off, dR v) { std::memcpy(c.raw + off, &v, 8); }

// is geom-body pointer p the car's body or one of its wheels' bodies
static bool carPart(Entity* e, S_body250* p) {
    if (e->body == p) return true;
    Car* car = static_cast<Car*>(e);
    for (int i = 0; i < 4; i++)
        if (car->wheelBody[i] == p) return true;
    return false;
}

// 0x10007100 the near callback: two geoms whose bodies a joint already connects are skipped, as are two boundary
// planes; the objects owning o1 and o2 (each the other when one is missing) get up to 4 contacts with mu the
// smaller, bounce and bounce velocity the larger, soft cfm the smaller; contacts are reported through vt +0x10 and
// become joints when both are active
void fn_10007100(void*, S_geom68* o1, S_geom68* o2) {
    S_body250* b1 = O().fn_1000c8b0(o1);
    S_body250* b2 = O().fn_1000c8b0(o2);
    if (b1 && b2 && O().fn_1000db00(b1, b2)) return;
    if (g().planesValid) {
        for (int i = 0; i < 6; i++) {
            if (o1 != g().planes[i]) continue;
            for (int k = 0; k < 6; k++)
                if (o2 == g().planes[k]) return;
            break;
        }
    }
    Entity* A = nullptr;
    for (int32_t i = g().objects->count - 1; i >= 0; i--)
        if (g().objects->data[i]->vb4() == o1) {
            A = g().objects->data[i];
            break;
        }
    Entity* B = nullptr;
    for (int32_t i = g().objects->count - 1; i >= 0; i--)
        if (g().objects->data[i]->vb4() == o2) {
            B = g().objects->data[i];
            break;
        }
    Entity* a = B;
    if (A) {
        a = A;
        if (!B) B = A;
    }
    if (!a && !B) return;
    if (!a || !B) crash("0x10007100 (an object missing)");
    for (Entity* e : {a, B}) {
        if (e->v50() != 4) continue;
        const bool p1 = carPart(e, b1);
        if (carPart(e, b2) && p1) return;
    }
    if (!a->v48() && !B->v48()) return;
    dR mu = B->va4();
    {
        const dR am = a->va4();
        if (c0(am, mu)) mu = am;
    }
    dR bounce = B->v98();
    {
        const dR ab = a->v98();
        if (!c0c3(ab, bounce)) bounce = ab;
    }
    const dR bvB = B->v9c();
    dR bv = a->v9c();
    if (c0c3(bv, bvB)) bv = bvB;
    dR cfm = B->cfm;
    if (c0(a->cfm, B->cfm)) cfm = a->cfm;
    S_contactC8 c[4];
    std::memset(c, 0, sizeof c);
    for (int i = 0; i < 4; i++) {
        put32(c[i], 0x00, 0x3014);
        put64(c[i], 0x08, mu);
        put32(c[i], 0x10, 0);
        put32(c[i], 0x14, 0);
        put64(c[i], 0x18, bounce);
        put64(c[i], 0x20, bv);
        put32(c[i], 0x28, 0xcccccccd);
        put32(c[i], 0x2c, 0x3feccccc);
        put64(c[i], 0x30, cfm);
    }
    const int n = O().fn_1000c0f0(o1, o2, 4, c[0].raw + 0x58, (int)sizeof(S_contactC8));  // 200 in the dll
    if (!n) return;
    if (a->v2c()) a->v10(B->v3c());
    if (B->v2c()) B->v10(a->v3c());
    if (a->v28() && B->v28()) {
        for (int i = 0; i < n; i++) {
            S_joint38* j = O().fn_1000d560(g().world, g().group, &c[i]);
            O().fn_1000d970(j, b1, b2);
        }
    }
}

// the object list's push the factory inlines (grow 10, then twice)
static void pushObject(Entity* e) {
    IVector<Entity*>* v = g().objects;
    const int32_t c = v->cap;
    if (c == v->count || c == v->count + 1) {
        if (c == 0) {
            v->data = new Entity*[10];
            v->cap = 10;
        } else if (c <= c * 2) {
            Entity** a = new Entity*[(size_t)c * 2];
            for (int32_t i = 0; i < v->count; i++) a[i] = v->data[i];
            delete[] v->data;
            v->data = a;
            v->cap = c * 2;
        }
    }
    v->data[v->count] = e;
    v->count++;
}

// 0x100074e0 the factory (thiscall on 0x10040600, `ret 0x28`): null without a simulation; type 3 a trimesh, 4 a car,
// else a body. no duplicate id test here. type 3's size is the vertex buffer
Entity* fn_100074e0(uint32_t id, fR mass, fR mu, fR friction, fR bounce, fR bounceVel, fR maxVel,
                    int32_t dynamic, int32_t type, const fR* size) {
    if (!g().simInit) return nullptr;
    Entity* e;
    if (type == 3) e = fn_100095b0(new Trimesh);
    else if (type == 4) e = fn_10002a60(new Car);
    else e = fn_10008ab0(new Body);
    e->v38(id);
    e->v24(1, 1);
    e->va0(mu);
    e->v90(bounce);
    e->v94(bounceVel);
    e->v44(dynamic);
    e->v4c(type);
    e->friction = friction;
    e->maxVel = maxVel;
    if (type != 3 && dynamic != 0 && type != 4) {
        S_body250* b = O().fn_1000cab0(g().world);
        e->va8(b);
        O().fn_1000cd80(e->vac(), 0, 0, 0);
        uint32_t* idp = e->v40();
        O().fn_1000cd40(e->vac(), idp);
    }
    S_mass unused{};
    O().fn_10018760(&unused);
    S_geom68* gm = nullptr;
    if (type == 0) {
        gm = O().fn_1000e620(g().space, size[0], size[2], size[1]);
    } else if (type == 1) {
        gm = O().fn_1000e890(g().space, size[0], size[1]);
    } else if (type == 2) {
        gm = O().fn_1000e430(g().space, size[0]);
    } else if (type == 3) {
        Trimesh* t = static_cast<Trimesh*>(e);
        t->fn_100096b0(reinterpret_cast<const uint32_t*>(size));
        S_trimeshdata* d = O().fn_1001a8a0();
        t->f158.data = reinterpret_cast<uint32_t*>(d);
        O().fn_1001a910(d, t->verts, (int)t->vcount, t->idx, (int)(t->tcount * 3));
        S_geom68* tg = O().fn_1001ac30(g().space, t->data(), nullptr, nullptr, nullptr);
        e->vb0(tg);
        pushObject(e);
        return e;
    } else if (type == 4) {
        static_cast<Car*>(e)->fn_10003480(g().world, g().space, size[0], size[2], size[1], size[2], mass, 0.0f, 0.0f,
                                          0.0f);
        pushObject(e);
        return e;
    } else {
        // 0x10007854: the geom register is loaded from the slot that holds the object itself, so the object would go
        // to vt +0xb0 and 0x1000c750 as its own geom
        crash("0x100074e0 (a type outside 0..4 hands the object to ode as its geom)");
    }
    e->vb0(gm);
    if (dynamic) O().fn_1000c750(gm, e->vac());
    e->fn_10008440(mass);
    pushObject(e);
    return e;
}

// 0x10007940: every object deleted
void fn_10007940() { deleteObjects(); }

// 0x10007970 RemoveObject: the last object with the id deleted and the gap closed
int32_t fn_10007970(uint32_t id) {
    int32_t i = g().objects->count;
    for (;;) {
        if (--i < 0) return kEFail;
        if (!g().objects->data[i]) crash("0x10007970 (vt +0x3c through a null object)");
        if (g().objects->data[i]->v3c() == id) break;
    }
    Entity* e = g().objects->data[i];
    if (e) e->v18(1);
    IVector<Entity*>* v = g().objects;
    if (i <= v->count) {
        for (int32_t k = i; k < v->count - 1; k++) v->data[k] = v->data[k + 1];
        v->count--;
    }
    return 0;
}

// 0x10007a00 SetGravity impl: (x, z, y) when there is a simulation
void fn_10007a00(const fR* g3) {
    if (g().simInit) O().fn_1000dc40(g().world, g3[0], g3[2], g3[1]);
}

// 0x10007a40 SetLimits impl: six planes facing in through the corners (x, z, y), new ones every call (the old ones
// are left in the space). unreachable in riwc: only 0x10005ed0 calls it, from ISekai::SetLimits, which World.dll does
// not import
void fn_10007a40(const fR* mn, const fR* mx) {
    if (!g().simInit) return;
    const fR pmin[3] = {mn[0], mn[2], mn[1]};
    const fR pmax[3] = {mx[0], mx[2], mx[1]};
    fR planes[6][4];
    const fR normals[6][3] = {{-1, 0, 0}, {0, -1, 0}, {0, 0, -1}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int i = 0; i < 6; i++) fn_100011f0(planes[i], i < 3 ? pmin : pmax, normals[i]);
    for (int i = 0; i < 6; i++)
        g().planes[i] = O().fn_1000ea00(g().space, planes[i][0], planes[i][1], planes[i][2], planes[i][3]);
    g().planesValid = 1;
}

// 0x10007c00 Join2 impl: a hinge2 on obj1's body; the axis 1 setter 0x10016910 runs twice, so axis 1 ends up the
// axis2 argument and axis 2 is never set. unreachable in riwc: only ISekai::Join2 0x1000b9e0 calls it (from the
// unreachable World 0x10003770)
int32_t fn_10007c00(uint32_t id1, uint32_t id2, const fR* anchor, const fR* axis1, const fR* axis2) {
    Entity* a = lookup(id1);
    Entity* b = lookup(id2);
    if (!a) return kEFail;
    if (!a->vac()) return kEFail;
    S_joint38* j = O().fn_1000d690(g().world, nullptr);
    a->fn_10008640(j, 0.0f);
    S_body250* bb = b ? b->vac() : nullptr;
    S_body250* ab = a->vac();
    O().fn_1000d970(j, ab, bb);
    O().fn_100165b0(j, anchor[0], anchor[2], anchor[1]);
    O().fn_10016910(j, axis1[0], axis1[1], axis1[2]);
    O().fn_10016910(j, axis2[0], axis2[1], axis2[2]);
    O().fn_10016dc0(j, 9, 0.8);
    O().fn_10016dc0(j, 10, 1e-5);
    O().fn_10016dc0(j, 0, 0.0);
    O().fn_10016dc0(j, 1, 0.0);
    O().fn_10016dc0(j, 0x102, 0.0);
    O().fn_10016dc0(j, 0x103, 0.1);
    O().fn_10016dc0(j, 2, 0.0);
    O().fn_10016dc0(j, 3, 0.2);
    return 0;
}

// 0x10007de0 Join impl: a hinge on obj1's body with the break force; anchor (x, z, y), axis (x, y, z) unswizzled
int32_t fn_10007de0(uint32_t id1, uint32_t id2, const fR* anchor, const fR* axis, fR breakForce, fR lo,
                    fR hi) {
    Entity* a = lookup(id1);
    Entity* b = lookup(id2);
    if (!a) return kEFail;
    if (!a->vac()) return kEFail;
    S_joint38* j = O().fn_1000d450(g().world, nullptr);
    a->fn_10008640(j, breakForce);
    S_body250* bb = b ? b->vac() : nullptr;
    S_body250* ab = a->vac();
    O().fn_1000d970(j, ab, bb);
    O().fn_100142f0(j, anchor[0], anchor[2], anchor[1]);
    O().fn_100143d0(j, axis[0], axis[1], axis[2]);
    O().fn_10014630(j, 0, lo);
    O().fn_10014630(j, 1, hi);
    return 0;
}

// 0x10005d80 AddBody's checks: a duplicate id shows a message box and gives E_INVALIDARG, as do dynamic outside
// {0, 1} and type outside {0, 1, 2, 4}; then the factory, E_FAIL when it gives null
int32_t fn_10005d80(uint32_t id, fR mass, fR mu, fR friction, fR bounce, fR bounceVel, fR maxVel,
                    int32_t dynamic, int32_t type, const fR* size) {
    if (Entity* e = lookup(id)) {
        (void)e;
        char buf[256];
        std::snprintf(buf, sizeof buf, "Entity with id %u already exists.", id);
        messageBox()(buf, "Unable to add object");
        return kEInvalidArg;
    }
    if (dynamic != 1 && dynamic != 0) return kEInvalidArg;
    if (type != 4 && type != 0 && type != 2 && type != 1) return kEInvalidArg;
    Entity* e = fn_100074e0(id, mass, mu, friction, bounce, bounceVel, maxVel, dynamic, type, size);
    return e ? 0 : kEFail;
}

// 0x10005eb0 SetGravity
int32_t fn_10005eb0(const fR* g3) {
    fn_10007a00(g3);
    return 0;
}

// 0x10005ed0 SetLimits. unreachable in riwc: only ISekai::SetLimits 0x1000b6e0 calls it, not imported by World.dll
int32_t fn_10005ed0(const fR* mn, const fR* mx) {
    fn_10007a40(mn, mx);
    return 0;
}

// 0x10005ef0 SetLimit(id, min, max): the limit is on unless both corners equal the zero vector
int32_t fn_10005ef0(uint32_t id, const fR* mn, const fR* mx) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    e->limitOn = 1;
    if (mx != e->limMax) {
        e->limMax[0] = mx[0];
        e->limMax[1] = mx[1];
        e->limMax[2] = mx[2];
    }
    if (mn != e->limMin) {
        e->limMin[0] = mn[0];
        e->limMin[1] = mn[1];
        e->limMin[2] = mn[2];
    }
    const fR* z = g().zero;
    if (c3(e->limMax[0], z[0]) && c3(e->limMax[1], z[1]) && c3(e->limMax[2], z[2]) && c3(e->limMin[0], z[0]) &&
        c3(e->limMin[1], z[1]) && c3(e->limMin[2], z[2])) {
        e->limitOn = 0;
        return 0;
    }
    e->limitOn = 1;
    return 0;
}

// 0x10006000 SetBodyDynamics: each value that is given (a null pointer skips it)
int32_t fn_10006000(uint32_t id, const fR* mu, const fR* friction, const fR* bounce, const fR* bounceVel,
                    const fR* maxVel) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    if (mu) e->va0(*mu);
    if (friction) e->friction = *friction;
    if (bounce) e->v90(*bounce);
    if (bounceVel) e->v94(*bounceVel);
    if (maxVel) e->maxVel = *maxVel;
    return 0;
}

// 0x100060b0 SetBodyProperties: the mass, and the size when all three are given (the mass is not redone).
// unreachable in riwc: its callers ISekai::SetBodyProperties/SetMass/SetRadius have no reached World caller
int32_t fn_100060b0(uint32_t id, const fR* mass, const fR* rx, const fR* ry, const fR* rz) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    if (mass) e->fn_10008440(*mass);
    if (rx && ry && rz) e->vb8(*rx, *ry, *rz);
    return 0;
}

// 0x10006150 SetCFM. unreachable in riwc: only ISekai::SetCFM 0x1000b910 calls it, not imported by World.dll
int32_t fn_10006150(uint32_t id, fR cfm) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    e->cfm = cfm;
    return 0;
}

// 0x100061b0 SetGravityCenter
int32_t fn_100061b0(uint32_t id, uint8_t b) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    e->fn_10008610(b);
    return 0;
}

// 0x10006210 SetG
int32_t fn_10006210(uint32_t id, dR gv) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    e->fn_10008620(gv);
    return 0;
}

BLOOMOO_NUM_END
}
