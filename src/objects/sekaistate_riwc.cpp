// riwc's Sekai for the debug overlay's Sekai layer (platform/overlay_sekai.h): the entities' ode geoms, a car's
// wheels, SetLimits' planes and the waypoint meshes of a WORLD's Sekai, read and never written
#include "objects/world_riwc.h"
#include "platform/overlay_sekai.h"
#include "ode/ode.h"
#include "sekai/sekai.h"
#include "world/sekai_link.h"
#include "world/world.h"
#include "sekai/num.h"

namespace bloomoo::objects {
BLOOMOO_NUM_BEGIN

#ifndef BLOOMOO_X87NAN
// a world made in strict mode is the x87 nan build's (sekai/num.h)
namespace x87nan {
bool sekaiStateRiwc(const Object* obj, platform::SekaiState* st);
}
#endif

namespace {

namespace o = ::bloomoo::riwc::ode;
namespace s = ::bloomoo::riwc::sekai;
namespace num = ::bloomoo::riwc::num;
using platform::SekaiGeom;

// a plane is not placeable in ode, it has no position or rotation of its own
const double kZero[3] = {0, 0, 0};
const double kIdentity[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};

// one geom by ode's class: 0 sphere, 1 box, 2 capped cylinder, 4 plane, 7 trimesh (with its entity's vertices)
void geom(platform::SekaiState& st, const s::S_geom68* handle, const s::Entity* e, bool dynamic) {
    // the wrapper's opaque handle and ode's struct are one object (sekai/dll.cpp)
    const auto* g = reinterpret_cast<const o::S_geom68*>(handle);
    if (!g) return;
    SekaiGeom out{};
    out.dynamic = dynamic;
    out.enabled = (g->gflags & o::kGeomEnabled) != 0;
    out.pos = num::rawPtr(g->pos);
    out.R = num::rawPtr(g->R);
    switch (g->type) {
    case 0:
        out.kind = SekaiGeom::Sphere;
        out.size[0] = num::raw(static_cast<const o::S_sphere70*>(g)->radius);
        break;
    case 1: {
        out.kind = SekaiGeom::Box;
        const auto* b = static_cast<const o::S_box88*>(g);
        for (int i = 0; i < 3; i++) out.size[i] = num::raw(b->side[i]);
        break;
    }
    case 2: {
        out.kind = SekaiGeom::Capsule;
        const auto* c = static_cast<const o::S_ccyl78*>(g);
        out.size[0] = num::raw(c->radius);
        out.size[1] = num::raw(c->lz);
        break;
    }
    case 4: {
        out.kind = SekaiGeom::Plane;
        const auto* p = static_cast<const o::S_plane88*>(g);
        for (int i = 0; i < 4; i++) out.size[i] = num::raw(p->p[i]);
        out.pos = kZero;
        out.R = kIdentity;
        break;
    }
    case 7: {
        if (!e || e->type != 3) return;
        const auto* t = static_cast<const s::Trimesh*>(e);
        out.kind = SekaiGeom::Trimesh;
        out.meshKey = t;
        out.verts = num::rawPtr(t->verts);
        out.idx = t->idx;
        out.vcount = t->vcount;
        out.tcount = t->tcount;
        break;
    }
    default: return;
    }
    st.geoms.push_back(out);
}

// a path or route of an entity, read as it is; none past kMaxPath points or with its index outside it
constexpr int32_t kMaxPath = 4096;
void path(platform::SekaiState& st, const s::Entity* e, const s::Vec3* pts, int32_t count, int32_t target, bool loop) {
    if (!pts || count <= 0 || count > kMaxPath || target < 0 || target >= count) return;
    platform::SekaiPath p;
    p.fromX = num::raw(e->pos[0]);
    p.fromY = num::raw(e->pos[1]);
    p.target = target;
    p.loop = loop;
    p.pts.reserve((size_t)count);
    for (int32_t i = 0; i < count; i++) p.pts.push_back({num::raw(pts[i].v[0]), num::raw(pts[i].v[1])});
    st.paths.push_back(std::move(p));
}

}  // namespace

bool sekaiStateRiwc(const Object* obj, platform::SekaiState* st) {
#ifndef BLOOMOO_X87NAN
    if (riwc::sekaiX87()) return x87nan::sekaiStateRiwc(obj, st);
#endif
    const riwc::world::CMC_World* w = worldOf(obj);
    const s::ISekai* sk = w ? riwc::world::linkedSekaiOf(w->sekai()) : nullptr;
    if (!sk) return false;
    if (!st) return true;
    st->geoms.clear();
    st->edges.clear();
    st->paths.clear();
    st->nodes = 0;
    st->offX = w->camera().offX;
    st->offY = w->camera().offY;
    st->bkgX = w->camera().bkgX;
    st->bkgY = w->camera().bkgY;

    // the waypoint meshes (sekai's own axes): an edge once, the way back too when it has one
    if (const s::World* sw = sk->world)
        for (int32_t m = 0; m < sw->meshes.meshes.count; m++) {
            const s::Mesh* mesh = sw->meshes.meshes.data[m];
            if (!mesh) continue;
            for (int32_t i = 0; i < mesh->nodes.count; i++) {
                const s::Node& a = mesh->nodes.data[i];
                st->nodes++;
                for (int32_t k = 0; k < a.nb.count; k++) {
                    const s::Node* b = a.nb.data[k];
                    if (!b) continue;
                    if (b < &a) {
                        bool back = false;
                        for (int32_t j = 0; j < b->nb.count && !back; j++) back = b->nb.data[j] == &a;
                        if (back) continue;
                    }
                    st->edges.push_back({num::raw(a.pos[0]), num::raw(a.pos[1]), num::raw(b->pos[0]), num::raw(b->pos[1]), a.enabled && b->enabled});
                }
            }
        }

    // Sekai's objects (the process wide list every export looks up), then SetLimits' planes
    if (const s::IVector<s::Entity*>* list = s::g().objects)
        for (int32_t i = 0; i < list->count; i++) {
            const s::Entity* e = list->data[i];
            if (!e) continue;
            const bool dyn = e->dynamic != 0;
            geom(*st, e->geom, e, dyn);
            // the way it walks: Entity::path (+0x124), FindPath's and AddToPath's points, MoveToPath, FollowPath and
            // GotoPath head for its front one; Entity::route (+0x134) with routeIdx (+0x154), FollowRoute's
            path(*st, e, e->path.data, e->path.count, 0, false);
            path(*st, e, e->route.data, e->route.count, e->routeIdx, true);
            if (e->type == 4)
                for (const s::S_geom68* wheel : static_cast<const s::Car*>(e)->wheelGeom) geom(*st, wheel, nullptr, dyn);
        }
    if (s::g().planesValid)
        for (const s::S_geom68* p : s::g().planes) geom(*st, p, nullptr, false);
    return true;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::objects
