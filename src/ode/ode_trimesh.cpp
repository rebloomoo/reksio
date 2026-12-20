// riwc Sekai.dll, ode: collision_trimesh.cpp's glue (the trimesh data and geom) and the growable
// arrays of the trimesh colliders. OPCODE is reached only through the seam (opcode_seam.h); the
// trimesh colliders themselves (0x1001c270, 0x1001d850) are in ode_trimesh_colliders.cpp.
#include "sekai/num.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "ode/ode.h"
#include "ode/opcode_seam.h"

namespace bloomoo::riwc::ode {
BLOOMOO_NUM_BEGIN

S_opcodeSeam g_opcode;

namespace {
template <class F>
F need(F f, const char* what) {
    if (!f) {
        std::fprintf(stderr, "riwc ode: the OPCODE seam has no %s\n", what);
        std::abort();
    }
    return f;
}
}  // namespace

extern const S_geomvt g_vtTrimesh;

// 0x1001a770: builds the OPCODE model of a mesh; without `single` the double vertices are copied
// to floats first (a second build drops the first copy's pointer, as the dll does)
void fn_1001a770(S_tridata30* d, const dR* vertices, int vertexStride, int vertexCount, const int* indices,
                 int indexCount, int triStride, bool single) {
    need(g_opcode.setCounts, "setCounts")(d->meshInterface, indexCount / 3, vertexCount);
    if (!single) {
        if (d->vertices != nullptr) fn_1001ac70();  // "Call build 2nd times"
        d->vertices = static_cast<fR*>(::operator new((size_t)vertexCount * 0xc));
        auto* v = reinterpret_cast<const uint8_t*>(vertices);
        for (int i = 0; i < vertexCount; i++) {
            const auto* p = reinterpret_cast<const dR*>(v);
            d->vertices[i * 3 + 0] = (fR)p[0];
            d->vertices[i * 3 + 1] = (fR)p[1];
            d->vertices[i * 3 + 2] = (fR)p[2];
            v += vertexStride;
        }
        need(g_opcode.fn_10021432, "0x10021432")(d->meshInterface, indices, d->vertices);
        vertexStride = 0xc;
    } else {
        need(g_opcode.fn_10021432, "0x10021432")(d->meshInterface, indices, vertices);
    }
    need(g_opcode.fn_10021463, "0x10021463")(d->meshInterface, (uint32_t)triStride, (uint32_t)vertexStride);
    // 0x100219c0's defaults, then {meshi, 1, 4, 1, 0, 0, 0} and the model's Build (vtable +4)
    need(g_opcode.buildModel, "buildModel")(d->model, d->meshInterface, 1, 4, 1, 0, 0, 0);
}

// 0x1001a8a0: new trimesh data
S_tridata30* fn_1001a8a0() {
    auto* d = static_cast<S_tridata30*>(::operator new(sizeof(S_tridata30), std::nothrow));
    if (d == nullptr) return nullptr;
    d->model = ::operator new(need(g_opcode.modelSize, "modelSize"));
    need(g_opcode.fn_10021530, "0x10021530")(d->model);
    d->meshInterface = ::operator new(need(g_opcode.meshInterfaceSize, "meshInterfaceSize"));
    need(g_opcode.fn_10021330, "0x10021330")(d->meshInterface);
    d->vertices = nullptr;
    return d;
}

// 0x1001a8d0: delete trimesh data
void fn_1001a8d0(S_tridata30* d) {
    if (d == nullptr) return;
    if (d->vertices != nullptr) {
        ::operator delete(d->vertices);
        d->vertices = nullptr;
    }
    need(g_opcode.fn_10021379, "0x10021379")();
    need(g_opcode.fn_1002154f, "0x1002154f")(d->model);
    ::operator delete(d->meshInterface);
    ::operator delete(d->model);
    ::operator delete(d);
}

// 0x1001a910: build from double vertices (stride 0x18) and int triangles (stride 0xc)
void fn_1001a910(S_tridata30* d, const dR* vertices, int vertexCount, const int* indices, int indexCount) {
    if (d == nullptr) fn_1001ac70();
    fn_1001a770(d, vertices, 0x18, vertexCount, indices, indexCount, 0xc, false);
}

// 0x1001aae0: the trimesh geom's constructor; it also sets the flags of the OPCODE static colliders
S_geom68* fn_1001aae0(S_geom68* self, S_space80* space, S_tridata30* data) {
    fn_1000c240(self, space, 1);
    auto* t = static_cast<S_trimesh90*>(self);
    t->cacheA = {0, 0, nullptr};
    t->cacheB = {0, 0, nullptr};
    t->vtable = &g_vtTrimesh;
    t->type = 7;
    t->triData = data;
    *need(g_opcode.flags_10040dbc, "flags_10040dbc") |= 2;
    *need(g_opcode.flags_10040ea4, "flags_10040ea4") |= 2;
    *need(g_opcode.flags_100410f4, "flags_100410f4") |= 0x12;
    *need(g_opcode.ray_10040e6c, "ray_10040e6c") = g_opcode.container_10040e00;
    *need(g_opcode.flags_10040fdc, "flags_10040fdc") |= 2;
    return self;
}

// 0x10032cb0: frees an array's data unless it is the inline buffer right after it (for the first
// trimesh cache that is the second cache's start)
void fn_10032cb0(S_tarray0c* a, int elemSize) {
    void* data = a->data;
    if (data != nullptr && data != static_cast<void*>(reinterpret_cast<uint8_t*>(a) + sizeof(S_tarray0c)))
        fn_1001b9f0(data, (size_t)(a->capacity * elemSize));
}

// 0x10032ce0: set size, growing the capacity to a power of two
void fn_10032ce0(S_tarray0c* a, int newsize, int elemSize) {
    if (newsize < 0) return;
    if (a->capacity < newsize) {
        if (a->data == static_cast<void*>(reinterpret_cast<uint8_t*>(a) + sizeof(S_tarray0c))) fn_1001ac70();
        int cap = 1;
        while (cap < newsize) cap = cap * 2;
        if (a->data != nullptr) {
            void* p = fn_1001b9b0(a->data, (size_t)(a->capacity * elemSize), (size_t)(cap * elemSize));
            a->capacity = cap;
            a->data = p;
            a->size = newsize;
            return;
        }
        void* p = fn_1001b980((size_t)(cap * elemSize));
        a->capacity = cap;
        a->data = p;
    }
    a->size = newsize;
}

// 0x1001ab70: the trimesh's deleting destructor
S_geom68* fn_1001ab70(S_geom68* self, uint8_t flags) {
    auto* t = static_cast<S_trimesh90*>(self);
    t->vtable = &g_vtTrimesh;
    // the entries are 0x58 and 0x2c bytes in the dll (the port's sizes where pointers are wider)
    fn_10032cb0(&t->cacheB, (int)sizeof(S_obbEntry58));
    fn_10032cb0(&t->cacheA, (int)sizeof(S_sphereEntry2c));
    fn_1000c690(self);
    if ((flags & 1) != 0) fn_1001b9f0(self, 0x90);
    return self;
}

// 0x1001ac30: create a trimesh (an allocation failure writes through a null pointer in the dll)
S_geom68* fn_1001ac30(S_space80* space, S_tridata30* data, void* callback, void* arrayCallback, void* rayCallback) {
    auto* mem = static_cast<S_trimesh90*>(fn_1001b980(sizeof(S_trimesh90)));
    S_trimesh90* t = mem == nullptr ? nullptr : static_cast<S_trimesh90*>(fn_1001aae0(mem, space, data));
    t->callback = callback;
    t->arrayCallback = arrayCallback;
    t->rayCallback = rayCallback;
    return t;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::ode
