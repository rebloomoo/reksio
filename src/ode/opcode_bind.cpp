// riwc Sekai.dll: the seam's binding. ode reaches OPCODE through g_opcode (opcode_seam.h); this fills
// it with riwc::opcode's functions and the statics 0x1001aae0 writes, and runs the static initialisers
// the dll's initterm table runs at load (0x1001a960 .. 0x1001aaa0, 0x1003bfdb).
#include "sekai/num.h"
#include "ode/opcode_seam.h"
#include "opcode/collider.h"
#include "opcode/ice.h"
#include "opcode/tree.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN
int fn_1002a254(RayCollider* c, const fR* ray, const Model* m, const Matrix4x4* world, int32_t* cache);
BLOOMOO_NUM_END
}

namespace bloomoo::riwc::ode {
BLOOMOO_NUM_BEGIN

void bindOpcodeSeam() {
    static bool bound = false;
    if (bound) return;
    bound = true;
    namespace op = opcode;
    op::staticInit();

    S_opcodeSeam& s = g_opcode;
    s.modelSize = sizeof(op::Model);
    s.meshInterfaceSize = sizeof(op::MeshInterface);
    s.fn_10021530 = [](void* m) -> void* { return op::fn_10021530(static_cast<op::Model*>(m)); };
    s.fn_1002154f = [](void* m) { op::fn_1002154f(static_cast<op::Model*>(m)); };
    s.fn_10021330 = [](void* mi) -> void* { return op::fn_10021330(static_cast<op::MeshInterface*>(mi)); };
    s.fn_10021379 = op::fn_10021379;
    s.setCounts = [](void* mi, int nbTris, int nbVerts) {
        static_cast<op::MeshInterface*>(mi)->nbTris = (uint32_t)nbTris;
        static_cast<op::MeshInterface*>(mi)->nbVerts = (uint32_t)nbVerts;
    };
    s.fn_10021432 = [](void* mi, const void* tris, const void* verts) {
        return op::fn_10021432(static_cast<op::MeshInterface*>(mi), tris, verts);
    };
    s.fn_10021463 = [](void* mi, uint32_t triStride, uint32_t vertStride) {
        return op::fn_10021463(static_cast<op::MeshInterface*>(mi), triStride, vertStride);
    };
    // 0x1001a770: the 0x100219c0 defaults, then the block's fields, then the model's slot +4
    s.buildModel = [](void* model, void* mi, uint32_t at4, uint32_t at8, uint8_t b0, uint8_t b1, uint8_t b2,
                      uint8_t b3) {
        op::CreateParams p;
        op::fn_100219c0(&p);
        p.imesh = static_cast<const op::MeshInterface*>(mi);
        p.limit = at4;
        p.rules = at8;
        p.noLeaf = b0;
        p.quantized = b1;
        p.keepOriginal = b2;
        p.canRemap = b3;
        auto* m = static_cast<op::Model*>(model);
        return m->vt->build(m, &p);
    };

    s.flags_10040dbc = &op::g_10040db8.flags;
    s.flags_10040ea4 = &op::g_10040ea0.flags;
    s.flags_100410f4 = &op::g_100410f0.flags;
    s.flags_10040fdc = &op::g_10040fd8.flags;
    s.ray_10040e6c = &op::g_10040e10.stabbedFaces;
    s.container_10040e00 = &op::g_10040e00;

    s.fn_10032610 = op::fn_10032610;
    s.fn_10032732 = op::fn_10032732;

    s.g_100410f0 = &op::g_100410f0;
    s.fn_1002439c = op::fn_1002439c;
    s.g_10040ea0 = &op::g_10040ea0;
    s.fn_100262a4 = op::fn_100262a4;
    s.fn_10033720 = op::fn_10033720;

    // trimesh-ray 0x1001bcb0 (unreachable in riwc): the ray collider g_10040e10, its Collide, the
    // three fields it sets first, the stabbed faces container g_10040e00 and the mesh interface's
    // fields
    s.fn_1002a254 = [](void* rc, const fR* ray, const void* model, const fR* world, int32_t* cache) {
        return op::fn_1002a254(static_cast<op::RayCollider*>(rc), ray, static_cast<const op::Model*>(model),
                               reinterpret_cast<const op::Matrix4x4*>(world), cache);
    };
    s.ray_10040e10 = &op::g_10040e10;
    s.ray_10040e94 = &op::g_10040e10.maxDist;
    s.ray_10040e98 = &op::g_10040e10.closestHit;
    s.ray_10040e99 = &op::g_10040e10.culling;
    s.container_10040e04 = &op::g_10040e00.curNb;
    s.container_10040e08 = &op::g_10040e00.entries;
    s.meshFields = [](const void* mi, const uint8_t** tris, const uint8_t** verts, uint32_t* triStride,
                      uint32_t* vertStride) {
        const auto* m = static_cast<const op::MeshInterface*>(mi);
        *tris = m->tris;
        *verts = m->verts;
        *triStride = m->triStride;
        *vertStride = m->vertStride;
    };
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::ode
