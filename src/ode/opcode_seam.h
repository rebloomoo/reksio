#pragma once
// the narrow seam between the ode port and the OPCODE/Ice port (src/opcode). the ode trimesh
// glue and colliders call OPCODE only through these pointers, each named after the dll function it
// stands for; bindOpcodeSeam (opcode_bind.cpp) fills them with riwc::opcode's functions and runs
// the dll's static initialisers. an unset pointer fails loudly when ode needs it. the OPCODE types
// (caches, volumes, matrices, the mesh interface) come from its headers.
#include "sekai/num.h"
#include <cstddef>
#include <cstdint>

#include "opcode/collider.h"

namespace bloomoo::riwc::ode {
BLOOMOO_NUM_BEGIN

struct S_geom68;

struct S_opcodeSeam {
    // the trimesh data's two OPCODE objects, at the dll's offsets +0 (Model, 0x14) and +0x14
    // (MeshInterface, 0x18) of its 0x30 block; the port keeps them as separate objects
    size_t modelSize = 0;
    size_t meshInterfaceSize = 0;
    void* (*fn_10021530)(void* model) = nullptr;     // Model::Model
    void (*fn_1002154f)(void* model) = nullptr;      // Model::~Model
    void* (*fn_10021330)(void* meshi) = nullptr;     // MeshInterface ctor
    void (*fn_10021379)() = nullptr;                 // MeshInterface dtor (empty)
    // 0x1001a770's two stores into the MeshInterface: +0 the triangle count, +4 the vertex count
    void (*setCounts)(void* meshi, int nbTris, int nbVerts) = nullptr;
    bool (*fn_10021432)(void* meshi, const void* tris, const void* verts) = nullptr;  // SetPointers
    bool (*fn_10021463)(void* meshi, uint32_t triStride, uint32_t vertStride) = nullptr;  // SetStrides
    // the create block 0x1001a770 fills after 0x100219c0's defaults, then Model's vtable slot +4
    // (0x10021586, Build): {meshInterface +0, +4 = 1, +8 = 4, bytes +0xc..+0xf = 1, 0, 0, 0}
    bool (*buildModel)(void* model, void* meshi, uint32_t at4, uint32_t at8, uint8_t b0, uint8_t b1, uint8_t b2,
                       uint8_t b3) = nullptr;
    // the static colliders' flag words and the ray collider's stabbed-faces pointer that 0x1001aae0
    // writes: g_10040db8 (planes) +4, g_10040ea0 (obb) +4, g_100410f0 (sphere) +4, g_10040fd8 +4,
    // g_10040e10 (ray) +0x5c = &g_10040e00 (the container)
    uint32_t* flags_10040dbc = nullptr;
    uint32_t* flags_10040ea4 = nullptr;
    uint32_t* flags_100410f4 = nullptr;
    uint32_t* flags_10040fdc = nullptr;
    opcode::Container** ray_10040e6c = nullptr;
    opcode::Container* container_10040e00 = nullptr;
    // Container (Ice) for the trimesh colliders' caches
    opcode::Container* (*fn_10032610)(opcode::Container* c) = nullptr;  // ctor
    void (*fn_10032732)(opcode::Container* c) = nullptr;                // dtor
    // the trimesh colliders: the static sphere collider 0x100410f0 and its Collide (trimesh-sphere
    // 0x1001d850), the static OBB collider 0x10040ea0 and its Collide (trimesh-box 0x1001c270), and
    // InvertPR 0x10033720 (trimesh-box). each collider's touched container is its +0x10
    opcode::SphereCollider* g_100410f0 = nullptr;
    int (*fn_1002439c)(opcode::SphereCollider* c, opcode::SphereCache* cache, const opcode::Sphere* s,
                       const opcode::Model* m, const opcode::Matrix4x4* worldS,
                       const opcode::Matrix4x4* worldM) = nullptr;
    opcode::OBBCollider* g_10040ea0 = nullptr;
    int (*fn_100262a4)(opcode::OBBCollider* c, opcode::OBBCache* cache, const opcode::OBB* box,
                       const opcode::Model* m, const opcode::Matrix4x4* worldB,
                       const opcode::Matrix4x4* worldM) = nullptr;
    void (*fn_10033720)(opcode::Matrix4x4* out, const opcode::Matrix4x4* m) = nullptr;
    // trimesh-ray 0x1001bcb0 (unreachable in riwc): RayCollider::Collide (thiscall) on the static ray
    // collider g_10040e10, with the ray as six floats {origin, dir}, the trimesh data's Model and a
    // 4x4 float world matrix
    int (*fn_1002a254)(void* rayCollider, const fR* ray, const void* model, const fR* world,
                       int32_t* cache) = nullptr;
    void* ray_10040e10 = nullptr;
    // the ray collider's fields 0x1001bcb0 sets first: +0x84 max distance, +0x88 closest hit, +0x89
    // culling
    fR* ray_10040e94 = nullptr;
    uint8_t* ray_10040e98 = nullptr;
    uint8_t* ray_10040e99 = nullptr;
    // the stabbed faces container g_10040e00: +4 the count in dwords, +8 the entries (four dwords a
    // face: id, distance, u, v)
    uint32_t* container_10040e04 = nullptr;
    uint32_t** container_10040e08 = nullptr;
    // the MeshInterface fields 0x1001bcb0 reads: +8 tris, +0xc verts, +0x10 tri stride, +0x14 vertex
    // stride
    void (*meshFields)(const void* meshi, const uint8_t** tris, const uint8_t** verts, uint32_t* triStride,
                       uint32_t* vertStride) = nullptr;
};

extern S_opcodeSeam g_opcode;

// fills g_opcode with riwc::opcode's functions and statics and runs the dll's static initialisers
// (the initterm table 0x1003f00c..0x1003f024) once, as loading Sekai.dll does
void bindOpcodeSeam();

// the trimesh's two cache arrays (+0x78, +0x84): an OPCODE cache, then ode's geom pointer as the
// entry's last dword (0x2c and 0x58 bytes in the dll)
struct S_sphereEntry2c {
    opcode::SphereCache cache;  // +0x00
    S_geom68* geom;             // +0x28
};
struct S_obbEntry58 {
    opcode::OBBCache cache;  // +0x00
    S_geom68* geom;          // +0x54
};
#if OPCODE_PTR32
static_assert(sizeof(S_sphereEntry2c) == 0x2c && sizeof(S_obbEntry58) == 0x58);
#endif

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::ode
