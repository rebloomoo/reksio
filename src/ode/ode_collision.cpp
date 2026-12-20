// riwc Sekai.dll, ode: collision_kernel.cpp (the geom base, the colliders table), collision_std.cpp's
// geom classes and accessors, and collision_space.cpp (the space base and the hash space). the
// vtables are the dll's, slot by slot.
#include "sekai/num.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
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

// 0x1003c716: _purecall (msvcrt ends the process)
[[noreturn]] void purecall() {
    std::fprintf(stderr, "riwc ode: pure virtual call (Sekai.dll 0x1003c716)\n");
    std::abort();
}
void purecallAabb(S_geom68*) { purecall(); }
void purecallCleanGeoms(S_geom68*) { purecall(); }
void purecallCollide(S_geom68*, void*, NearCallback) { purecall(); }
void purecallCollide2(S_geom68*, void*, S_geom68*, NearCallback) { purecall(); }
}  // namespace

// colliders defined in ode_colliders.cpp and ode_trimesh.cpp
int fn_10010b30(S_geom68*, S_geom68*, int, S_cgeom50*, int);
int fn_10010bd0(S_geom68*, S_geom68*, int, S_cgeom50*, int);
int fn_10010ff0(S_geom68*, S_geom68*, int, S_cgeom50*, int);
int fn_10011100(S_geom68*, S_geom68*, int, S_cgeom50*, int);
int fn_10011200(S_geom68*, S_geom68*, int, S_cgeom50*, int);
int fn_10011950(S_geom68*, S_geom68*, int, S_cgeom50*, int);
int fn_10011a80(S_geom68*, S_geom68*, int, S_cgeom50*, int);
int fn_10011bb0(S_geom68*, S_geom68*, int, S_cgeom50*, int);
int fn_10012110(S_geom68*, S_geom68*, int, S_cgeom50*, int);
int fn_10012390(S_geom68*, S_geom68*, int, S_cgeom50*, int);
int fn_100125f0(S_geom68*, S_geom68*, int, S_cgeom50*, int);
int fn_100129c0(S_geom68*, S_geom68*, int, S_cgeom50*, int);
int fn_10012e30(S_geom68*, S_geom68*, int, S_cgeom50*, int);
int fn_1001ba20(S_geom68*, S_geom68*, int, S_cgeom50*, int);
int fn_1001bcb0(S_geom68*, S_geom68*, int, S_cgeom50*, int);
int fn_1001c270(S_geom68*, S_geom68*, int, S_cgeom50*, int);
int fn_1001d850(S_geom68*, S_geom68*, int, S_cgeom50*, int);

// ------------------------------------------------------------------------------------------------
// collision_kernel.cpp

int g_collidersInitialized = 0;                 // DAT_10040da8
static int g_dat10040dac = 0;                   // DAT_10040dac, cleared with it
S_colliderEntry g_colliders[15][15];            // 0x100406a0

// 0x1000c0f0: collides two geoms through the table; a reversed entry swaps them and turns each
// contact's normal and g1/g2 back
int fn_1000c0f0(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    if (o1 == nullptr || o2 == nullptr || contact == nullptr) fn_1001ac70();
    if (g_collidersInitialized == 0) fn_1001ac70();
    if (o1->type < 0 || 0xe < o1->type) fn_1001ac70();
    if (o2->type < 0 || 0xe < o2->type) fn_1001ac70();
    if (o1 == o2) return 0;
    if (o1->body == o2->body && o1->body != nullptr) return 0;
    const S_colliderEntry& ce = g_colliders[o1->type][o2->type];
    if (ce.fn == nullptr) return 0;
    if (ce.reverse == 0) return ce.fn(o1, o2, flags, contact, skip);
    const int n = ce.fn(o2, o1, flags, contact, skip);
    if (n <= 0) return n;
    auto* c = reinterpret_cast<uint8_t*>(contact);
    for (int i = 0; i < n; i++) {
        auto* cg = reinterpret_cast<S_cgeom50*>(c);
        cg->normal[0] = -cg->normal[0];
        cg->normal[1] = -cg->normal[1];
        cg->normal[2] = -cg->normal[2];
        S_geom68* t = cg->g1;
        cg->g1 = cg->g2;
        cg->g2 = t;
        c += skip;
    }
    return n;
}

namespace {
const S_geomvt g_vtGeomBase = {fn_1000c600, purecallAabb, nullptr, nullptr, nullptr, nullptr,
                               nullptr,     nullptr,      nullptr, nullptr};  // 0x1003d528
}  // namespace

static int fn_1001abc0(S_geom68*, S_geom68*, dR*);

// 0x1000c240: the geom base constructor; a placeable geom gets its own pos/R block
S_geom68* fn_1000c240(S_geom68* self, S_space80* space, int placeable) {
    self->vtable = &g_vtGeomBase;
    fn_1000c2f0();
    self->type = -1;
    self->gflags = kGeomDirty | kGeomAabbBad | kGeomEnabled;
    if (placeable != 0) self->gflags = kGeomDirty | kGeomAabbBad | kGeomPlaceable | kGeomEnabled;
    self->data = nullptr;
    self->body = nullptr;
    self->bodyNext = nullptr;
    if (placeable == 0) {
        self->pos = nullptr;
        self->R = nullptr;
    } else {
        auto* block = static_cast<dR*>(fn_1001b980(0x80));
        self->pos = block;
        self->R = block + 4;
        fn_1001ac80(block, 4);
        fn_10018e10(self->R);
    }
    self->next = nullptr;
    self->tome = nullptr;
    self->parentSpace = nullptr;
    fn_1001ac80(self->aabb, 6);
    self->categoryBits = 0xffffffffu;
    self->collideBits = 0xffffffffu;
    if (space != nullptr) fn_1001a4b0(space, self);
    return self;
}

// 0x1000c2f0: fills the colliders table once
void fn_1000c2f0() {
    if (g_collidersInitialized != 0) return;
    for (int i = 0; i < 15; i++)
        for (int j = 0; j < 15; j++) g_colliders[i][j] = {nullptr, 0};
    g_collidersInitialized = 1;
    // rows and columns 8..10 (spaces) go to 0x1000c510
    for (int i = 8; i <= 10; i++) {
        for (int j = 0; j < 15; j++) {
            if (g_colliders[i][j].fn == nullptr) g_colliders[i][j] = {fn_1000c510, 0};
            if (g_colliders[j][i].fn == nullptr) g_colliders[j][i] = {fn_1000c510, 1};
        }
    }
    if (g_colliders[0][0].fn == nullptr) g_colliders[0][0] = {fn_10010b30, 0};
    if (g_colliders[0][1].fn == nullptr) g_colliders[0][1] = {fn_10010bd0, 0};
    if (g_colliders[1][0].fn == nullptr) g_colliders[1][0] = {fn_10010bd0, 1};
    if (g_colliders[0][4].fn == nullptr) g_colliders[0][4] = {fn_10010ff0, 0};
    if (g_colliders[4][0].fn == nullptr) g_colliders[4][0] = {fn_10010ff0, 1};
    if (g_colliders[1][1].fn == nullptr) g_colliders[1][1] = {fn_10011100, 0};
    if (g_colliders[1][4].fn == nullptr) g_colliders[1][4] = {fn_10011200, 0};
    if (g_colliders[4][1].fn == nullptr) g_colliders[4][1] = {fn_10011200, 1};
    if (g_colliders[2][0].fn == nullptr) g_colliders[2][0] = {fn_10011950, 0};
    if (g_colliders[0][2].fn == nullptr) g_colliders[0][2] = {fn_10011950, 1};
    fn_1000c5a0(2, 1, fn_10011a80);
    fn_1000c5a0(2, 2, fn_10011bb0);
    fn_1000c5a0(2, 4, fn_10012110);
    fn_1000c5a0(5, 0, fn_10012390);
    fn_1000c5a0(5, 1, fn_100125f0);
    fn_1000c5a0(5, 2, fn_100129c0);
    fn_1000c5a0(5, 4, fn_10012e30);
    fn_1000c5a0(7, 0, fn_1001d850);
    fn_1000c5a0(7, 1, fn_1001c270);
    fn_1000c5a0(7, 5, fn_1001bcb0);
    for (int j = 0; j < 15; j++) fn_1000c5a0(6, j, fn_1001ba20);
}

// 0x1000c510: a space against a geom or space, through 0x1001a620 with 0x1000c560 as the callback
// (unreachable in riwc: only stored in the table's space rows; riwc's only space is the top one)
int fn_1000c510(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip) {
    struct {
        uint32_t flags;
        S_cgeom50* contact;
        int skip;
    } data = {(uint32_t)flags, contact, skip};
    fn_1001a620(o1, o2, &data, fn_1000c560);
    return (flags & 0xffff) - (int)(data.flags & 0xffff);
}

// 0x1000c560: the callback of 0x1000c510 (unreachable in riwc, its only reference is 0x1000c510)
void fn_1000c560(void* d, S_geom68* o1, S_geom68* o2) {
    struct Data {
        uint32_t flags;
        S_cgeom50* contact;
        int skip;
    };
    auto* data = static_cast<Data*>(d);
    if ((data->flags & 0xffff) != 0) {
        const int n = fn_1000c0f0(o1, o2, (int)data->flags, data->contact, data->skip);
        data->contact = reinterpret_cast<S_cgeom50*>(reinterpret_cast<uint8_t*>(data->contact) + data->skip * n);
        data->flags = data->flags - (uint32_t)n;
    }
}

// 0x1000c5a0: sets a collider and its reverse where they are empty
void fn_1000c5a0(int i, int j, Collider fn) {
    if (g_colliders[i][j].fn == nullptr) g_colliders[i][j] = {fn, 0};
    if (g_colliders[j][i].fn == nullptr) g_colliders[j][i] = {fn, 1};
}

namespace {
// takes a geom out of its body's geom list (inlined in 0x1000c600, 0x1000c690, 0x1000c750)
void unlinkFromBody(S_geom68* g) {
    S_body250* b = g->body;
    if (b == nullptr) return;
    S_geom68** last = &b->geom;
    for (S_geom68* p = b->geom; p != nullptr; p = p->bodyNext) {
        if (p == g) {
            *last = p->bodyNext;
            break;
        }
        last = &p->bodyNext;
    }
    g->body = nullptr;
    g->bodyNext = nullptr;
}
}  // namespace

// 0x1000c690: the geom base destructor
void fn_1000c690(S_geom68* self) {
    self->vtable = &g_vtGeomBase;
    if (self->parentSpace != nullptr) fn_1001a530(self->parentSpace, self);
    if ((self->gflags & kGeomPlaceable) != 0 && self->body == nullptr) fn_1001b9f0(self->pos, 0x80);
    unlinkFromBody(self);
}

// 0x1000c600: the geom base's scalar deleting destructor (unreachable in riwc: only in the base
// vtable 0x1003d528, every concrete geom has its own)
S_geom68* fn_1000c600(S_geom68* self, uint8_t flags) {
    fn_1000c690(self);
    if ((flags & 1) != 0) fn_1001b9f0(self, 0x68);
    return self;
}

// 0x1000c710: the next geom of the body
S_geom68* fn_1000c710(S_geom68* g) { return g->bodyNext; }

// 0x1000c720: destroy a geom (vcall of the deleting destructor)
void fn_1000c720(S_geom68* g) {
    if (g == nullptr) {
        fn_1001ac70();
        return;
    }
    g->vtable->dtor(g, 1);
}

// 0x1000c750: set body; leaving a body copies only the first dword of its pos and R into the new
// block (the rest of the block is what the allocator gave)
void fn_1000c750(S_geom68* g, S_body250* body) {
    if (g == nullptr) fn_1001ac70();
    if ((g->gflags & kGeomPlaceable) == 0) fn_1001ac70();
    if (g->parentSpace != nullptr && g->parentSpace->lockCount != 0) fn_1001ac70();
    if (body == nullptr) {
        if (g->body != nullptr) {
            auto* block = static_cast<dR*>(fn_1001b980(0x80));
            g->pos = block;
            g->R = block + 4;
            reinterpret_cast<uint32_t*>(g->pos)[0] = reinterpret_cast<const uint32_t*>(g->body->pos)[0];
            reinterpret_cast<uint32_t*>(g->R)[0] = reinterpret_cast<const uint32_t*>(g->body->R)[0];
            unlinkFromBody(g);
        }
        return;
    }
    if (g->body == nullptr) fn_1001b9f0(g->pos, 0x80);
    g->pos = body->pos;
    g->R = body->R;
    fn_10019810(g);
    if (g->body != body) {
        unlinkFromBody(g);
        g->body = body;
        g->bodyNext = body->geom;
        body->geom = g;
    }
}

// 0x1000c8b0: the body
S_body250* fn_1000c8b0(S_geom68* g) {
    if (g == nullptr) fn_1001ac70();
    return g->body;
}

// 0x1000c8e0: set position (the body's when it has one)
void fn_1000c8e0(S_geom68* g, dR x, dR y, dR z) {
    if (g == nullptr) fn_1001ac70();
    if ((g->gflags & kGeomPlaceable) == 0) fn_1001ac70();
    if (g->parentSpace != nullptr && g->parentSpace->lockCount != 0) fn_1001ac70();
    if (g->body != nullptr) {
        fn_1000cd80(g->body, x, y, z);
        return;
    }
    g->pos[0] = x;
    g->pos[1] = y;
    g->pos[2] = z;
    fn_10019810(g);
}

// 0x1000c9c0: the position
dR* fn_1000c9c0(S_geom68* g) {
    if (g == nullptr) fn_1001ac70();
    if ((g->gflags & kGeomPlaceable) == 0) fn_1001ac70();
    return g->pos;
}

// 0x1000ca10: the rotation
dR* fn_1000ca10(S_geom68* g) {
    if (g == nullptr) fn_1001ac70();
    if ((g->gflags & kGeomPlaceable) == 0) fn_1001ac70();
    return g->R;
}

// 0x1000ca60: is it a space (classes 8..10)
int fn_1000ca60(S_geom68* g) {
    if (g == nullptr) fn_1001ac70();
    return (7 < g->type && g->type < 0xb) ? 1 : 0;
}

// 0x1000caa0: the colliders table is filled again on the next geom
void fn_1000caa0() {
    g_collidersInitialized = 0;
    g_dat10040dac = 0;
}

// ------------------------------------------------------------------------------------------------
// collision_std.cpp: sphere, box, ccylinder, plane, ray

// 0x1001abc0: aabb test, always 1 (thiscall, two stack arguments)
static int fn_1001abc0(S_geom68*, S_geom68*, dR*) { return 1; }

// 0x1001abd0: the infinite aabb of planes and trimeshes
static void fn_1001abd0(S_geom68* g) {
    g->aabb[0] = -kInf;
    g->aabb[1] = kInf;
    g->aabb[2] = -kInf;
    g->aabb[3] = kInf;
    g->aabb[4] = -kInf;
    g->aabb[5] = kInf;
}

// 0x1000e3d0: sphere deleting destructor
static S_geom68* fn_1000e3d0(S_geom68* self, uint8_t flags) {
    fn_1000c690(self);
    if ((flags & 1) != 0) fn_1001b9f0(self, 0x70);
    return self;
}

// 0x1000e3f0: sphere aabb
static void fn_1000e3f0(S_geom68* gg) {
    auto* g = static_cast<S_sphere70*>(gg);
    const dR* p = g->pos;
    g->aabb[0] = p[0] - g->radius;
    g->aabb[1] = g->radius + p[0];
    g->aabb[2] = p[1] - g->radius;
    g->aabb[3] = g->radius + p[1];
    g->aabb[4] = p[2] - g->radius;
    g->aabb[5] = p[2] + g->radius;
}

// 0x1000e540: box and plane deleting destructor (one folded function)
static S_geom68* fn_1000e540(S_geom68* self, uint8_t flags) {
    fn_1000c690(self);
    if ((flags & 1) != 0) fn_1001b9f0(self, 0x88);
    return self;
}

// 0x1000e570: box aabb
static void fn_1000e570(S_geom68* gg) {
    auto* g = static_cast<S_box88*>(gg);
    const dR* R = g->R;
    const dR xr = (num::fabs(R[0] * g->side[0]) + num::fabs(R[1] * g->side[1]) + num::fabs(R[2] * g->side[2])) * 0.5;
    const dR yr = (num::fabs(R[4] * g->side[0]) + num::fabs(R[5] * g->side[1]) + num::fabs(R[6] * g->side[2])) * 0.5;
    const dR* p = g->pos;
    const dR zr = (num::fabs(R[8] * g->side[0]) + num::fabs(R[9] * g->side[1]) + num::fabs(R[10] * g->side[2])) * 0.5;
    g->aabb[0] = p[0] - xr;
    g->aabb[1] = xr + p[0];
    g->aabb[2] = p[1] - yr;
    g->aabb[3] = yr + p[1];
    g->aabb[4] = p[2] - zr;
    g->aabb[5] = zr + p[2];
}

// 0x1000e7f0: ccylinder deleting destructor (unreachable in riwc: no ccylinder is created, the
// vtable 0x1003d568 is only stored by 0x1000e890)
static S_geom68* fn_1000e7f0(S_geom68* self, uint8_t flags) {
    fn_1000c690(self);
    if ((flags & 1) != 0) fn_1001b9f0(self, 0x78);
    return self;
}

// 0x1000e810: ccylinder aabb (unreachable in riwc, the same vtable)
static void fn_1000e810(S_geom68* gg) {
    auto* g = static_cast<S_ccyl78*>(gg);
    const dR* R = g->R;
    const dR xr = num::fabs(R[2] * g->lz) * 0.5 + g->radius;
    const dR yr = num::fabs(R[6] * g->lz) * 0.5 + g->radius;
    const dR* p = g->pos;
    const dR zr = num::fabs(R[10] * g->lz) * 0.5 + g->radius;
    g->aabb[0] = p[0] - xr;
    g->aabb[1] = xr + p[0];
    g->aabb[2] = p[1] - yr;
    g->aabb[3] = yr + p[1];
    g->aabb[4] = p[2] - zr;
    g->aabb[5] = zr + p[2];
}

// 0x1001ab70 (trimesh deleting destructor) lives in ode_trimesh.cpp
S_geom68* fn_1001ab70(S_geom68* self, uint8_t flags);

extern const S_geomvt g_vtSphere;
const S_geomvt g_vtSphere = {fn_1000e3d0, fn_1000e3f0, fn_1001abc0, nullptr, nullptr,
                             nullptr,     nullptr,     nullptr,     nullptr, nullptr};  // 0x1003d550
extern const S_geomvt g_vtBox;
const S_geomvt g_vtBox = {fn_1000e540, fn_1000e570, fn_1001abc0, nullptr, nullptr,
                          nullptr,     nullptr,     nullptr,     nullptr, nullptr};  // 0x1003d55c
extern const S_geomvt g_vtCcyl;
const S_geomvt g_vtCcyl = {fn_1000e7f0, fn_1000e810, fn_1001abc0, nullptr, nullptr,
                           nullptr,     nullptr,     nullptr,     nullptr, nullptr};  // 0x1003d568
extern const S_geomvt g_vtPlane;
const S_geomvt g_vtPlane = {fn_1000e540, fn_1001abd0, fn_1001abc0, nullptr, nullptr,
                            nullptr,     nullptr,     nullptr,     nullptr, nullptr};  // 0x1003d574
extern const S_geomvt g_vtTrimesh;
const S_geomvt g_vtTrimesh = {fn_1001ab70, fn_1001abd0, fn_1001abc0, nullptr, nullptr,
                              nullptr,     nullptr,     nullptr,     nullptr, nullptr};  // 0x1003d634

// 0x1000e430: create a sphere
S_geom68* fn_1000e430(S_space80* space, dR radius) {
    auto* g = static_cast<S_sphere70*>(fn_1001b980(sizeof(S_sphere70)));
    if (g == nullptr) return nullptr;
    fn_1000c240(g, space, 1);
    g->vtable = &g_vtSphere;
    if (x87::le(radius, 0.0)) fn_1001ac70();
    g->radius = radius;
    g->type = 0;
    return g;
}

// 0x1000e4a0: sphere set radius (unreachable in riwc: its only caller 0x10003020 is unreachable)
void fn_1000e4a0(S_geom68* g, dR radius) {
    if (g == nullptr || g->type != 0) fn_1001ac70();
    if (x87::le(radius, 0.0)) fn_1001ac70();
    static_cast<S_sphere70*>(g)->radius = radius;
    fn_10019810(g);
}

// 0x1000e510: sphere radius
dR fn_1000e510(S_geom68* g) {
    if (g == nullptr || g->type != 0) fn_1001ac70();
    return static_cast<S_sphere70*>(g)->radius;
}

// 0x1000e620: create a box
S_geom68* fn_1000e620(S_space80* space, dR lx, dR ly, dR lz) {
    auto* g = static_cast<S_box88*>(fn_1001b980(sizeof(S_box88)));
    if (g == nullptr) return nullptr;
    fn_1000c240(g, space, 1);
    g->vtable = &g_vtBox;
    if (x87::lt(lx, 0.0) || x87::lt(ly, 0.0) || x87::lt(lz, 0.0)) fn_1001ac70();
    g->side[0] = lx;
    g->side[1] = ly;
    g->side[2] = lz;
    g->type = 1;
    return g;
}

// 0x1000e6e0: box set lengths (unreachable in riwc: its only caller 0x10003020 is unreachable)
void fn_1000e6e0(S_geom68* g, dR lx, dR ly, dR lz) {
    if (g == nullptr || g->type != 1) fn_1001ac70();
    if (x87::le(lx, 0.0) || x87::le(ly, 0.0) || x87::le(lz, 0.0)) fn_1001ac70();
    auto* b = static_cast<S_box88*>(g);
    b->side[0] = lx;
    b->side[1] = ly;
    b->side[2] = lz;
    fn_10019810(g);
}

// 0x1000e790: box lengths
void fn_1000e790(S_geom68* g, dR* result) {
    if (g == nullptr || g->type != 1) fn_1001ac70();
    auto* b = static_cast<S_box88*>(g);
    result[0] = b->side[0];
    result[1] = b->side[1];
    result[2] = b->side[2];
}

// 0x1000e890: create a ccylinder (unreachable in riwc: its only call in 0x100074e0 is on the
// ccylinder branch, which riwc's .sek data never takes)
S_geom68* fn_1000e890(S_space80* space, dR radius, dR length) {
    auto* g = static_cast<S_ccyl78*>(fn_1001b980(sizeof(S_ccyl78)));
    if (g == nullptr) return nullptr;
    fn_1000c240(g, space, 1);
    g->vtable = &g_vtCcyl;
    if (x87::le(radius, 0.0) || x87::le(length, 0.0)) fn_1001ac70();
    g->radius = radius;
    g->lz = length;
    g->type = 2;
    return g;
}

// 0x1000e920: ccylinder set params (unreachable in riwc: its only caller 0x10003020 is unreachable)
void fn_1000e920(S_geom68* g, dR radius, dR length) {
    if (g == nullptr || g->type != 2) fn_1001ac70();
    if (x87::le(radius, 0.0) || x87::le(length, 0.0)) fn_1001ac70();
    auto* c = static_cast<S_ccyl78*>(g);
    c->radius = radius;
    c->lz = length;
    fn_10019810(g);
}

// 0x1000e9b0: ccylinder params (unreachable in riwc: its only call in 0x10008440 is on the ccylinder
// branch)
void fn_1000e9b0(S_geom68* g, dR* radius, dR* length) {
    if (g == nullptr || g->type != 2) fn_1001ac70();
    auto* c = static_cast<S_ccyl78*>(g);
    *radius = c->radius;
    *length = c->lz;
}

// 0x1000ea00: create a plane, normalised (unreachable in riwc: its only caller 0x10007a40 is not
// reached by any script)
S_geom68* fn_1000ea00(S_space80* space, dR a, dR b, dR c, dR d) {
    auto* g = static_cast<S_plane88*>(fn_1001b980(sizeof(S_plane88)));
    if (g == nullptr) return nullptr;
    fn_1000c240(g, space, 0);
    g->p[0] = a;
    g->p[1] = b;
    g->p[2] = c;
    g->p[3] = d;
    dR l = c * c + b * b + a * a;
    g->vtable = &g_vtPlane;
    g->type = 4;
    if (!x87::le(l, 0.0)) {
        l = 1.0 / num::sqrt(l);
        g->p[0] = l * a;
        g->p[1] = l * b;
        g->p[2] = l * c;
        g->p[3] = l * d;
        return g;
    }
    g->p[0] = 1.0;
    g->p[1] = 0.0;
    g->p[2] = 0.0;
    g->p[3] = 0.0;
    return g;
}

// 0x1000eb00: ray length (unreachable in riwc: its only caller is the trimesh-ray collider 0x1001bcb0;
// no ray can be created)
dR fn_1000eb00(S_geom68* g) {
    if (g == nullptr || g->type != 5) fn_1001ac70();
    return static_cast<S_ray70*>(g)->length;
}

// 0x1000eb30: ray start and direction (unreachable in riwc, the same)
void fn_1000eb30(S_geom68* g, dR* start, dR* dir) {
    if (g == nullptr || g->type != 5) fn_1001ac70();
    start[0] = g->pos[0];
    start[1] = g->pos[1];
    start[2] = g->pos[2];
    dir[0] = g->R[2];
    dir[1] = g->R[6];
    dir[2] = g->R[10];
}

// 0x1000ebc0: ray flags (unreachable in riwc, the same)
void fn_1000ebc0(S_geom68* g, int* firstContact, int* backfaceCull) {
    if (g == nullptr || g->type != 5) fn_1001ac70();
    *firstContact = (int)(g->gflags >> 16 & 1);
    *backfaceCull = (int)(g->gflags >> 17 & 1);
}

// ------------------------------------------------------------------------------------------------
// collision_space.cpp

// 0x10019810: marks a geom and its spaces dirty up the chain
void fn_10019810(S_geom68* g) {
    if (g == nullptr) fn_1001ac70();
    S_space80* parent = g->parentSpace;
    while (parent != nullptr && (g->gflags & kGeomDirty) == 0) {
        if (parent != nullptr && parent->lockCount != 0) fn_1001ac70();
        g->gflags = g->gflags | kGeomDirty | kGeomAabbBad;
        parent->vtable->dirty(parent, g);
        g = parent;
        parent = parent->parentSpace;
    }
    for (; g != nullptr; g = g->parentSpace) {
        g->gflags = g->gflags | kGeomDirty | kGeomAabbBad;
        if (g->parentSpace != nullptr && g->parentSpace->lockCount != 0) fn_1001ac70();
    }
}

// 0x100198f0: the space destructor: with cleanup its geoms are destroyed, else they are let go
static void fn_100198f0(S_geom68* self);

// 0x100198c0: space deleting destructor (unreachable in riwc: only in the base space vtable
// 0x1003d5e0, the hash space has its own)
static S_geom68* fn_100198c0(S_geom68* self, uint8_t flags) {
    fn_100198f0(self);
    if ((flags & 1) != 0) fn_1001b9f0(self, 0x80);
    return self;
}

// 0x10019e00: hash space deleting destructor
static S_geom68* fn_10019e00(S_geom68* self, uint8_t flags) {
    fn_100198f0(self);
    if ((flags & 1) != 0) fn_1001b9f0(self, 0x88);
    return self;
}

// 0x10019a00: space aabb, the union of its geoms'
static void fn_10019a00(S_geom68* ss) {
    auto* s = static_cast<S_space80*>(ss);
    S_geom68* g = s->first;
    if (g == nullptr) {
        fn_1001ac80(s->aabb, 6);
        return;
    }
    dR a[6] = {kInf, -kInf, kInf, -kInf, kInf, -kInf};
    do {
        if ((g->gflags & kGeomAabbBad) != 0) {
            g->vtable->computeAABB(g);
            g->gflags = g->gflags & ~kGeomAabbBad;
        }
        for (int k = 0; k < 3; k++) {
            if (x87::lt(g->aabb[2 * k], a[2 * k])) a[2 * k] = g->aabb[2 * k];
        }
        for (int k = 0; k < 3; k++) {
            if (!x87::le(g->aabb[2 * k + 1], a[2 * k + 1])) a[2 * k + 1] = g->aabb[2 * k + 1];
        }
        g = g->next;
    } while (g != nullptr);
    for (int k = 0; k < 6; k++) s->aabb[k] = a[k];
}

// 0x10019b00: get geom i, with the cached walk (unreachable in riwc: vtable slot +0xc, which no
// reached code calls)
static S_geom68* fn_10019b00(S_geom68* ss, int i) {
    auto* s = static_cast<S_space80*>(ss);
    if (i < 0 || s->count <= i) fn_1001ac70();
    if (s->currentGeom != nullptr && s->currentIndex == i - 1) {
        S_geom68* g = s->currentGeom->next;
        s->currentIndex = i;
        s->currentGeom = g;
        return g;
    }
    S_geom68* g = s->first;
    for (int k = 0; k < i; k++) {
        if (g == nullptr) return nullptr;
        g = g->next;
    }
    s->currentIndex = i;
    s->currentGeom = g;
    return g;
}

// 0x10019b80: add, prepended
static void fn_10019b80(S_geom68* ss, S_geom68* g) {
    auto* s = static_cast<S_space80*>(ss);
    if (s != nullptr && s->lockCount != 0) fn_1001ac70();
    if (g == nullptr) fn_1001ac70();
    if (g->parentSpace != nullptr || g->next != nullptr) fn_1001ac70();
    g->parentSpace = s;
    g->tome = &s->first;
    g->next = s->first;
    if (s->first != nullptr) s->first->tome = &g->next;
    s->first = g;
    s->currentGeom = nullptr;
    s->count = s->count + 1;
    g->gflags = g->gflags | kGeomDirty | kGeomAabbBad;
    fn_10019810(s);
}

// 0x10019c30: remove
static void fn_10019c30(S_geom68* ss, S_geom68* g) {
    auto* s = static_cast<S_space80*>(ss);
    if (s != nullptr && s->lockCount != 0) fn_1001ac70();
    if (g == nullptr) fn_1001ac70();
    if (g->parentSpace != s) fn_1001ac70();
    if (g->next != nullptr) g->next->tome = g->tome;
    *g->tome = g->next;
    s->count = s->count - 1;
    g->next = nullptr;
    g->tome = nullptr;
    g->parentSpace = nullptr;
    s->currentGeom = nullptr;
    fn_10019810(s);
}

// 0x10019cd0: dirty: the geom moves to the front of the list
static void fn_10019cd0(S_geom68* ss, S_geom68* g) {
    auto* s = static_cast<S_space80*>(ss);
    if (g->next != nullptr) g->next->tome = g->tome;
    *g->tome = g->next;
    g->tome = &s->first;
    g->next = s->first;
    if (s->first != nullptr) s->first->tome = &g->next;
    s->first = g;
}

// 0x10019e30: clean geoms: the dirty ones at the front get their aabb, child spaces first
static void fn_10019e30(S_geom68* ss) {
    auto* s = static_cast<S_space80*>(ss);
    s->lockCount = s->lockCount + 1;
    for (S_geom68* g = s->first; g != nullptr && (g->gflags & kGeomDirty) != 0; g = g->next) {
        if (7 < g->type && g->type < 0xb) g->vtable->cleanGeoms(g);
        if ((g->gflags & kGeomAabbBad) != 0) {
            g->vtable->computeAABB(g);
            g->gflags = g->gflags & ~kGeomAabbBad;
        }
        g->gflags = g->gflags & ~(kGeomDirty | kGeomAabbBad);
    }
    s->lockCount = s->lockCount - 1;
}

// 0x10019d10: two geoms whose cells met: body, category and aabb tests, then the callback
static void fn_10019d10(S_geom68* g1, S_geom68* g2, void* data, NearCallback callback) {
    if ((g1->gflags & kGeomAabbBad) != 0) fn_1001ac70();
    if ((g2->gflags & kGeomAabbBad) != 0) fn_1001ac70();
    if (g1->body == g2->body && g1->body != nullptr) return;
    if ((g2->collideBits & g1->categoryBits) == 0 && (g2->categoryBits & g1->collideBits) == 0) return;
    const dR* b1 = g1->aabb;
    const dR* b2 = g2->aabb;
    if (!x87::le(b1[0], b2[1]) || x87::lt(b1[1], b2[0]) || !x87::le(b1[2], b2[3]) || x87::lt(b1[3], b2[2]) ||
        !x87::le(b1[4], b2[5]) || x87::lt(b1[5], b2[4]))
        return;
    if (g1->vtable->aabbTest(g1, g2, g2->aabb) == 0) return;
    if (g2->vtable->aabbTest(g2, g1, g1->aabb) == 0) return;
    callback(data, g1, g2);
}

namespace {
// the hash space's alloca'd records
struct Aabb38 {
    Aabb38* next;    // +0
    int level;       // +4
    int dbounds[6];  // +8
    S_geom68* geom;  // +0x20
    int index;       // +0x24
};
struct Node14 {
    Node14* next;  // +0
    int x, y, z;   // +4
    Aabb38* aabb;  // +0x10
};
// 0x1003f910: the hash table sizes
const int kPrimes[31] = {1,        2,        3,        7,        13,        31,        61,       127,
                         251,      509,      1021,     2039,     4093,     8191,      16381,     32749,
                         65521,    131071,   262139,   524287,   1048573,   2097143,   4194301,  8388593,
                         16777213, 33554393, 67108859, 134217689, 268435399, 536870909, 1073741789};
}  // namespace

// 0x10019e90: the hash space's collide
static void fn_10019e90(S_geom68* ss, void* data, NearCallback callback) {
    auto* s = static_cast<S_hashspace88*>(ss);
    if (s == nullptr || callback == nullptr) fn_1001ac70();
    if (s->count < 2) return;
    s->lockCount = s->lockCount + 1;
    s->vtable->cleanGeoms(s);
    // the records live for the call, as the dll's alloca does
    std::vector<std::unique_ptr<Aabb38>> aabbStore;
    std::vector<std::unique_ptr<Node14>> nodeStore;
    int maxlevel = s->globalMinlevel - 1;
    int n = 0;
    Aabb38* first_aabb = nullptr;
    Aabb38* big_boxes = nullptr;
    for (S_geom68* g = s->first; g != nullptr; g = g->next) {
        if ((g->gflags & kGeomEnabled) == 0) continue;
        aabbStore.push_back(std::make_unique<Aabb38>());
        Aabb38* aabb = aabbStore.back().get();
        aabb->geom = g;
        dR maxside = g->aabb[1] - g->aabb[0];
        dR side = g->aabb[3] - g->aabb[2];
        if (!x87::le(side, maxside)) maxside = side;
        side = g->aabb[5] - g->aabb[4];
        if (!x87::le(side, maxside)) maxside = side;
        int level;
        if (x87::eq(maxside, kInf) || x87::eq(-kInf, maxside)) {
            level = 0x7fffffff;
        } else {
            int e = 0;
            num::frexp(maxside, &e);
            level = e;
        }
        if (level < s->globalMinlevel) level = s->globalMinlevel;
        if (s->globalMaxlevel < level) {
            aabb->next = big_boxes;
            big_boxes = aabb;
        } else {
            aabb->next = first_aabb;
            aabb->level = level;
            if (maxlevel < level) maxlevel = level;
            first_aabb = aabb;
            const dR cellsize = num::ldexp(1.0, level);
            for (int k = 0; k < 6; k++) aabb->dbounds[k] = x87::ftol(num::floor(g->aabb[k] / cellsize));
            aabb->index = n;
            n++;
        }
    }
    const int tested_rowsize = (n + 7) >> 3;
    std::vector<uint8_t> tested((size_t)(tested_rowsize * n), 0);
    int k = 0;
    for (; k < 31; k++) {
        if (n * 8 <= kPrimes[k]) break;
    }
    if (k >= 31) k = 30;
    const unsigned sz = (unsigned)kPrimes[k];
    std::vector<Node14*> table(sz, nullptr);
    for (Aabb38* aabb = first_aabb; aabb != nullptr; aabb = aabb->next) {
        for (int xi = aabb->dbounds[0]; xi <= aabb->dbounds[1]; xi++) {
            for (int yi = aabb->dbounds[2]; yi <= aabb->dbounds[3]; yi++) {
                for (int zi = aabb->dbounds[4]; zi <= aabb->dbounds[5]; zi++) {
                    const unsigned i = (unsigned)(zi + (yi + (xi + aabb->level * 10) * 10) * 10) % sz;
                    nodeStore.push_back(std::make_unique<Node14>());
                    Node14* node = nodeStore.back().get();
                    node->x = xi;
                    node->y = yi;
                    node->z = zi;
                    node->aabb = aabb;
                    node->next = table[i];
                    table[i] = node;
                }
            }
        }
    }
    for (Aabb38* aabb = first_aabb; aabb != nullptr; aabb = aabb->next) {
        int db[6];
        for (int t = 0; t < 6; t++) db[t] = aabb->dbounds[t];
        for (int level = aabb->level; level <= maxlevel; level++) {
            for (int xi = db[0]; xi <= db[1]; xi++) {
                for (int yi = db[2]; yi <= db[3]; yi++) {
                    for (int zi = db[4]; zi <= db[5]; zi++) {
                        const unsigned hi = (unsigned)(zi + (yi + (level * 10 + xi) * 10) * 10);
                        for (Node14* node = table[hi % sz]; node != nullptr; node = node->next) {
                            Aabb38* other = node->aabb;
                            if (other != aabb && other->level == level && node->x == xi && node->y == yi &&
                                node->z == zi) {
                                int i = aabb->index, j = other->index;
                                int pos;
                                uint8_t mask;
                                if (j < i) {
                                    pos = j * tested_rowsize + (i >> 3);
                                    mask = (uint8_t)(1u << (i & 7));
                                } else {
                                    pos = i * tested_rowsize + (j >> 3);
                                    mask = (uint8_t)(1u << (j & 7));
                                }
                                if (pos < 0 || (tested_rowsize * n) <= pos) fn_1001ac70();
                                if ((tested[(size_t)pos] & mask) == 0) fn_10019d10(aabb->geom, other->geom, data, callback);
                                tested[(size_t)pos] = tested[(size_t)pos] | mask;
                            }
                        }
                    }
                }
            }
            for (int t = 0; t < 6; t++) db[t] = db[t] >> 1;
        }
    }
    for (Aabb38* aabb = first_aabb; aabb != nullptr; aabb = aabb->next) {
        for (Aabb38* aabb2 = big_boxes; aabb2 != nullptr; aabb2 = aabb2->next)
            fn_10019d10(aabb->geom, aabb2->geom, data, callback);
    }
    for (Aabb38* aabb = big_boxes; aabb != nullptr; aabb = aabb->next) {
        for (Aabb38* aabb2 = aabb->next; aabb2 != nullptr; aabb2 = aabb2->next)
            fn_10019d10(aabb->geom, aabb2->geom, data, callback);
    }
    s->lockCount = s->lockCount - 1;
}

// 0x1001a3c0: the hash space's collide2, not implemented: only the stub call (unreachable in riwc:
// vtable slot +0x24, called only by 0x1001a620, which only the unreachable 0x1000c510 calls)
static void fn_1001a3c0(S_geom68*, void*, S_geom68*, NearCallback) { fn_1001ac70(); }

const S_geomvt g_vtSpace = {fn_100198c0, fn_10019a00, fn_1001abc0, fn_10019b00, fn_10019b80,
                            fn_10019c30, fn_10019cd0, purecallCleanGeoms, purecallCollide,
                            purecallCollide2};  // 0x1003d5e0
const S_geomvt g_vtHashSpace = {fn_10019e00, fn_10019a00, fn_1001abc0, fn_10019b00, fn_10019b80,
                                fn_10019c30, fn_10019cd0, fn_10019e30, fn_10019e90, fn_1001a3c0};  // 0x1003d608

static void fn_100198f0(S_geom68* ss) {
    auto* s = static_cast<S_space80*>(ss);
    s->vtable = &g_vtSpace;
    if (s != nullptr && s->lockCount != 0) fn_1001ac70();
    if (s->cleanup == 0) {
        S_geom68* g = s->first;
        while (g != nullptr) {
            S_geom68* next = g->next;
            if (s != nullptr && s->lockCount != 0) fn_1001ac70();
            if (g == nullptr) fn_1001ac70();
            if (g->parentSpace != s) fn_1001ac70();
            if (g->next != nullptr) g->next->tome = g->tome;
            *g->tome = g->next;
            s->count = s->count - 1;
            g->next = nullptr;
            g->tome = nullptr;
            g->parentSpace = nullptr;
            s->currentGeom = nullptr;
            fn_10019810(s);
            g = next;
        }
    } else {
        S_geom68* g = s->first;
        while (g != nullptr) {
            S_geom68* next = g->next;
            fn_1000c720(g);
            g = next;
        }
    }
    fn_1000c690(s);
}

// 0x1001a3e0: create a hash space (levels -3..10)
S_space80* fn_1001a3e0(S_space80* space) {
    auto* s = static_cast<S_hashspace88*>(fn_1001b980(sizeof(S_hashspace88)));
    if (s == nullptr) return nullptr;
    fn_1000c240(s, space, 0);
    s->count = 0;
    s->first = nullptr;
    s->currentIndex = 0;
    s->currentGeom = nullptr;
    s->lockCount = 0;
    s->cleanup = 1;
    s->vtable = &g_vtHashSpace;
    s->type = 9;
    s->globalMinlevel = -3;
    s->globalMaxlevel = 10;
    return s;
}

// 0x1001a450: destroy a space
void fn_1001a450(S_space80* space) {
    if (space == nullptr) fn_1001ac70();
    if (fn_1000ca60(space) == 0) fn_1001ac70();
    fn_1000c720(space);
}

// 0x1001a4b0: space add
void fn_1001a4b0(S_space80* space, S_geom68* g) {
    if (space == nullptr) fn_1001ac70();
    if (fn_1000ca60(space) == 0) fn_1001ac70();
    if (space != nullptr && space->lockCount != 0) fn_1001ac70();
    space->vtable->add(space, g);
}

// 0x1001a530: space remove
void fn_1001a530(S_space80* space, S_geom68* g) {
    if (space == nullptr) fn_1001ac70();
    if (fn_1000ca60(space) == 0) fn_1001ac70();
    if (space != nullptr && space->lockCount != 0) fn_1001ac70();
    space->vtable->remove(space, g);
}

// 0x1001a5b0: space collide
void fn_1001a5b0(S_space80* space, void* data, NearCallback cb) {
    if (space == nullptr || cb == nullptr) fn_1001ac70();
    if (fn_1000ca60(space) == 0) fn_1001ac70();
    space->vtable->collide(space, data, cb);
}

// 0x1001a620: collide two geoms or spaces (unreachable in riwc: its only caller is 0x1000c510)
void fn_1001a620(S_geom68* o1, S_geom68* o2, void* data, NearCallback cb) {
    if (o1 == nullptr || o2 == nullptr || cb == nullptr) fn_1001ac70();
    S_geom68* s1 = (o1->type < 8 || 10 < o1->type) ? nullptr : o1;
    S_geom68* s2 = (o2->type < 8 || 10 < o2->type) ? nullptr : o2;
    if (s1 == nullptr) {
        if (s2 != nullptr) {
            s2->vtable->collide2(s2, data, o1, cb);
            return;
        }
        cb(data, o1, o2);
        return;
    }
    if (s2 == nullptr) {
        s1->vtable->collide2(s1, data, o2, cb);
        return;
    }
    if (s1 == s2) {
        s1->vtable->collide(s1, data, cb);
        return;
    }
    if (static_cast<S_space80*>(s1)->count < static_cast<S_space80*>(s2)->count) {
        for (S_geom68* g = static_cast<S_space80*>(s1)->first; g != nullptr; g = g->next)
            s2->vtable->collide2(s2, data, g, cb);
    } else {
        for (S_geom68* g = static_cast<S_space80*>(s2)->first; g != nullptr; g = g->next)
            s1->vtable->collide2(s1, data, g, cb);
    }
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::ode
