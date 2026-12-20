// an ode world and its space in a save state (ode_state.h). floats are their bit
// patterns, nothing the step produced is computed again.
//
// version 1:
//   world    gravity[4], erp, cfm
//   space    gflags, aabb[6]
//   bodies   u32 n, in the world's list order: flags, mass (mass, c[4], I[12]), invI[12], invMass, pos[4], q[4],
//            R[12], lvel[4], avel[4], facc[4], tacc[4], finiteRotAxis[4]
//   geoms    u32 n, in the space's list order: class, gflags, body id (-1 none), category, collide, aabb[6];
//            with no body and placeable: pos[4], R[12]; then the class's own: sphere radius | box side[3] |
//            ccylinder radius, lz | plane p[4] | trimesh: the owner's mesh ref, the sphere cache entries
//            (geom id or -1 for a geom that is gone, model set, center, fatRadius2, fatCoeff, the touched
//            triangles), the box cache entries (the same with the fat box: center, extents, rot[9])
//   joints   u32 n, in the world's list order: type number (2 hinge, 6 hinge2), flags, node[0] body id,
//            node[1] body id, has feedback; hinge: anchor1, anchor2, axis1, axis2, qrel, limot | hinge2: anchor1,
//            anchor2, axis1, axis2, c0, s0, v1, v2, limot1, limot2, suspErp, suspCfm
//            (a limot: vel, fmax, lostop, histop, fudgeFactor, normalCfm, stopErp, stopCfm, bounce, limit, limitErr)
//   lists    per body: its joint nodes head first (joint id, node 0 or 1), its geoms head first (geom id)
// not stored: tags (zeroed before a step reads them), nb / nj / count (the lists' lengths), the cached walk of the
// space, a box's side[3] and a geom's +4 (never written), the caches' capacities
#include "sekai/num.h"
#include "ode/ode_state.h"

#include <cstring>

#include "ode/opcode_seam.h"
#include "opcode/ice.h"

namespace bloomoo::riwc::ode::state {
BLOOMOO_NUM_BEGIN

using engine::state::Reader;
using engine::state::Writer;

namespace {

void put(Writer& w, const dR* a, int n) {
    for (int i = 0; i < n; i++) w.f64(num::raw(a[i]));
}
void get(Reader& r, dR* a, int n) {
    for (int i = 0; i < n; i++) a[i] = r.f64();
}
void put(Writer& w, const S_limot58& l) {
    put(w, &l.vel, 1);
    put(w, &l.fmax, 1);
    put(w, &l.lostop, 1);
    put(w, &l.histop, 1);
    put(w, &l.fudgeFactor, 1);
    put(w, &l.normalCfm, 1);
    put(w, &l.stopErp, 1);
    put(w, &l.stopCfm, 1);
    put(w, &l.bounce, 1);
    w.i32(l.limit);
    w.f64(num::raw(l.limitErr));
}
void get(Reader& r, S_limot58& l) {
    l.vel = r.f64();
    l.fmax = r.f64();
    l.lostop = r.f64();
    l.histop = r.f64();
    l.fudgeFactor = r.f64();
    l.normalCfm = r.f64();
    l.stopErp = r.f64();
    l.stopCfm = r.f64();
    l.bounce = r.f64();
    l.limit = r.i32();
    l.limitErr = r.f64();
}
void put(Writer& w, const opcode::Point& p) {
    w.f32(num::raw(p.x));
    w.f32(num::raw(p.y));
    w.f32(num::raw(p.z));
}
void get(Reader& r, opcode::Point& p) {
    p.x = r.f32();
    p.y = r.f32();
    p.z = r.f32();
}
void putTouched(Writer& w, const opcode::Container& c) {
    w.u32(c.curNb);
    for (uint32_t i = 0; i < c.curNb; i++) w.u32(c.entries[i]);
}
// the entry's container made as the collider's push makes it, then filled
void getTouched(Reader& r, opcode::Container& c) {
    g_opcode.fn_10032610(&c);
    const uint32_t n = r.u32();
    for (uint32_t i = 0; i < n && !r.bad; i++) opcode::fn_1002c080(&c, r.u32());
}

template <class T>
S_objhdr14** headOf(T** field) {
    return reinterpret_cast<S_objhdr14**>(field);
}

// what a cache entry of a geom that is gone points at after a load: no live geom has this address, so the entry
// matches none again (in the saved run it could, when the allocator gave a new geom the freed address)
S_geom68 g_gone{};

bool fail(std::string& why, const std::string& text) {
    if (why.empty()) why = text;
    return false;
}

}  // namespace

int32_t Tables::idOf(const S_body250* b) const {
    if (!b) return -1;
    auto it = bodyId.find(b);
    return it == bodyId.end() ? -2 : it->second;
}
int32_t Tables::idOf(const S_geom68* g) const {
    if (!g) return -1;
    auto it = geomId.find(g);
    return it == geomId.end() ? -2 : it->second;
}
int32_t Tables::idOf(const S_joint38* j) const {
    if (!j) return -1;
    auto it = jointId.find(j);
    return it == jointId.end() ? -2 : it->second;
}

bool tablesOf(S_world40* w, S_space80* s, Tables& t, std::string& why) {
    t = Tables();
    if (s->lockCount != 0) return fail(why, "the physics is in a collide");
    for (S_objhdr14* b = w->firstbody; b; b = b->next) {
        t.bodyId[static_cast<S_body250*>(b)] = (int32_t)t.bodies.size();
        t.bodies.push_back(static_cast<S_body250*>(b));
    }
    for (S_objhdr14* h = w->firstjoint; h; h = h->next) {
        auto* j = static_cast<S_joint38*>(h);
        if (j->vtable == &g_jointContact || (j->flags & kJointInGroup) != 0)
            return fail(why, "the physics is in a step (a contact joint is alive)");
        if (j->vtable != &g_jointHinge && j->vtable != &g_jointHinge2)
            return fail(why, "an ode joint of a kind no game makes");
        t.jointId[j] = (int32_t)t.joints.size();
        t.joints.push_back(j);
    }
    for (S_geom68* g = s->first; g; g = g->next) {
        if (g->type != 0 && g->type != 1 && g->type != 2 && g->type != 4 && g->type != 7)
            return fail(why, "an ode geom of a kind no game makes");
        t.geomId[g] = (int32_t)t.geoms.size();
        t.geoms.push_back(g);
    }
    if ((int)t.bodies.size() != w->nb || (int)t.joints.size() != w->nj || (int)t.geoms.size() != s->count)
        return fail(why, "an ode list that is not as long as its count");
    // every pointer between them names one of them, and the lists agree with the objects
    for (S_geom68* g : t.geoms) {
        if (t.idOf(g->body) == -2) return fail(why, "an ode geom on a body outside the world");
        if (g->parentSpace != s) return fail(why, "an ode geom outside the space");
    }
    for (S_joint38* j : t.joints)
        for (int k = 0; k < 2; k++)
            if (t.idOf(j->node[k].body) == -2) return fail(why, "an ode joint on a body outside the world");
    for (S_body250* b : t.bodies) {
        for (S_jnode0c* n = b->firstjoint; n; n = n->next) {
            S_joint38* j = n->joint;
            if (t.idOf(j) < 0) return fail(why, "an ode body's joint outside the world");
            const int k = n == &j->node[0] ? 0 : 1;
            // node k is in the list of the body the other node names
            if (j->node[1 - k].body != b) return fail(why, "an ode joint node in another body's list");
        }
        for (S_geom68* g = b->geom; g; g = g->bodyNext) {
            if (t.idOf(g) < 0) return fail(why, "an ode body's geom outside the space");
            if (g->body != b) return fail(why, "an ode geom in another body's list");
        }
    }
    return true;
}

bool saveWorld(Writer& w, S_world40* world, S_space80* space, const SaveHooks& hooks, std::string& why) {
    Tables t;
    if (!tablesOf(world, space, t, why)) return false;
    put(w, world->gravity, 4);
    w.f64(num::raw(world->erp));
    w.f64(num::raw(world->cfm));
    w.u32(space->gflags);
    put(w, space->aabb, 6);

    w.u32((uint32_t)t.bodies.size());
    for (const S_body250* b : t.bodies) {
        w.u32(b->flags);
        w.f64(num::raw(b->mass.mass));
        put(w, b->mass.c, 4);
        put(w, b->mass.I, 12);
        put(w, b->invI, 12);
        w.f64(num::raw(b->invMass));
        put(w, b->pos, 4);
        put(w, b->q, 4);
        put(w, b->R, 12);
        put(w, b->lvel, 4);
        put(w, b->avel, 4);
        put(w, b->facc, 4);
        put(w, b->tacc, 4);
        put(w, b->finiteRotAxis, 4);
    }

    w.u32((uint32_t)t.geoms.size());
    for (const S_geom68* g : t.geoms) {
        w.i32(g->type);
        w.u32(g->gflags);
        w.i32(t.idOf(g->body));
        w.u32(g->categoryBits);
        w.u32(g->collideBits);
        put(w, g->aabb, 6);
        if (!g->body && (g->gflags & kGeomPlaceable) != 0) {
            put(w, g->pos, 4);
            put(w, g->R, 12);
        }
        switch (g->type) {
        case 0: w.f64(num::raw(static_cast<const S_sphere70*>(g)->radius)); break;
        case 1: put(w, static_cast<const S_box88*>(g)->side, 3); break;
        case 2:
            w.f64(num::raw(static_cast<const S_ccyl78*>(g)->radius));
            w.f64(num::raw(static_cast<const S_ccyl78*>(g)->lz));
            break;
        case 4: put(w, static_cast<const S_plane88*>(g)->p, 4); break;
        case 7: {
            auto* m = static_cast<const S_trimesh90*>(g);
            if (m->callback || m->arrayCallback || m->rayCallback) return fail(why, "an ode trimesh with a callback");
            w.u32(hooks.meshOf ? hooks.meshOf(g) : 0);
            w.u32((uint32_t)m->cacheA.size);
            for (int i = 0; i < m->cacheA.size; i++) {
                const S_sphereEntry2c& e = static_cast<const S_sphereEntry2c*>(m->cacheA.data)[i];
                const int32_t id = t.idOf(e.geom);
                w.i32(id < 0 ? -1 : id);
                w.flag(e.cache.model != nullptr && e.cache.model == m->triData->model);
                put(w, e.cache.center);
                w.f32(num::raw(e.cache.fatRadius2));
                w.f32(num::raw(e.cache.fatCoeff));
                putTouched(w, e.cache.touched);
            }
            w.u32((uint32_t)m->cacheB.size);
            for (int i = 0; i < m->cacheB.size; i++) {
                const S_obbEntry58& e = static_cast<const S_obbEntry58*>(m->cacheB.data)[i];
                const int32_t id = t.idOf(e.geom);
                w.i32(id < 0 ? -1 : id);
                w.flag(e.cache.model != nullptr && e.cache.model == m->triData->model);
                put(w, e.cache.fatBox.center);
                put(w, e.cache.fatBox.extents);
                for (fR f : e.cache.fatBox.rot.m) w.f32(num::raw(f));
                w.f32(num::raw(e.cache.fatCoeff));
                putTouched(w, e.cache.touched);
            }
            break;
        }
        }
    }

    w.u32((uint32_t)t.joints.size());
    for (const S_joint38* j : t.joints) {
        w.i32(j->vtable->typenum);
        w.u32(j->flags);
        w.i32(t.idOf(j->node[0].body));
        w.i32(t.idOf(j->node[1].body));
        w.flag(j->feedback != nullptr);
        if (j->vtable == &g_jointHinge) {
            auto* h = static_cast<const S_hinge130*>(j);
            put(w, h->anchor1, 4);
            put(w, h->anchor2, 4);
            put(w, h->axis1, 4);
            put(w, h->axis2, 4);
            put(w, h->qrel, 4);
            put(w, h->limot);
        } else {
            auto* h = static_cast<const S_hinge2_1c8*>(j);
            put(w, h->anchor1, 4);
            put(w, h->anchor2, 4);
            put(w, h->axis1, 4);
            put(w, h->axis2, 4);
            w.f64(num::raw(h->c0));
            w.f64(num::raw(h->s0));
            put(w, h->v1, 4);
            put(w, h->v2, 4);
            put(w, h->limot1);
            put(w, h->limot2);
            w.f64(num::raw(h->suspErp));
            w.f64(num::raw(h->suspCfm));
        }
    }

    for (const S_body250* b : t.bodies) {
        uint32_t n = 0;
        for (const S_jnode0c* k = b->firstjoint; k; k = k->next) n++;
        w.u32(n);
        for (const S_jnode0c* k = b->firstjoint; k; k = k->next) {
            w.i32(t.idOf(k->joint));
            w.u8(k == &k->joint->node[0] ? 0 : 1);
        }
        n = 0;
        for (const S_geom68* g = b->geom; g; g = g->bodyNext) n++;
        w.u32(n);
        for (const S_geom68* g = b->geom; g; g = g->bodyNext) w.i32(t.idOf(g));
    }
    return true;
}

bool loadWorld(Reader& r, S_world40* world, S_space80* space, const LoadHooks& hooks, Tables& t, std::string& why) {
    t = Tables();
    if (world->nb != 0 || world->nj != 0 || world->firstbody || world->firstjoint || space->count != 0 || space->first)
        return fail(why, "the ode world a state is loaded into is not empty");
    if (space->lockCount != 0) return fail(why, "the physics is in a collide");
    get(r, world->gravity, 4);
    world->erp = r.f64();
    world->cfm = r.f64();
    const uint32_t spaceFlags = r.u32();
    dR spaceAabb[6];
    get(r, spaceAabb, 6);

    const uint32_t nb = r.u32();
    for (uint32_t i = 0; i < nb && !r.bad; i++) {
        S_body250* b = fn_1000cab0(world);
        t.bodyId[b] = (int32_t)t.bodies.size();
        t.bodies.push_back(b);
        b->flags = r.u32();
        b->mass.mass = r.f64();
        get(r, b->mass.c, 4);
        get(r, b->mass.I, 12);
        get(r, b->invI, 12);
        b->invMass = r.f64();
        get(r, b->pos, 4);
        get(r, b->q, 4);
        get(r, b->R, 12);
        get(r, b->lvel, 4);
        get(r, b->avel, 4);
        get(r, b->facc, 4);
        get(r, b->tacc, 4);
        get(r, b->finiteRotAxis, 4);
    }
    auto bodyAt = [&](int32_t id, S_body250*& out) {
        out = nullptr;
        if (id == -1) return true;
        if (id < 0 || (size_t)id >= t.bodies.size()) return false;
        out = t.bodies[(size_t)id];
        return true;
    };

    // a cache entry's geom is a later geom of the list as well: put in once every geom is made
    struct Fix {
        S_geom68* mesh;
        bool box;
        int at;
        int32_t geom;
    };
    std::vector<Fix> fixes;
    const uint32_t ng = r.u32();
    for (uint32_t i = 0; i < ng && !r.bad; i++) {
        const int32_t type = r.i32();
        const uint32_t gflags = r.u32();
        S_body250* body = nullptr;
        if (!bodyAt(r.i32(), body)) return fail(why, "the state's ode geom names a body it does not have");
        const uint32_t cat = r.u32(), col = r.u32();
        dR aabb[6];
        get(r, aabb, 6);
        dR own[16] = {};
        const bool hasOwn = !body && (gflags & kGeomPlaceable) != 0;
        if (hasOwn) get(r, own, 16);
        S_geom68* g = nullptr;
        switch (type) {
        case 0: g = fn_1000e430(space, r.f64()); break;
        case 1: {
            dR s[3];
            get(r, s, 3);
            g = fn_1000e620(space, s[0], s[1], s[2]);
            break;
        }
        case 2: {
            const dR rad = r.f64(), lz = r.f64();
            g = fn_1000e890(space, rad, lz);
            break;
        }
        case 4: {
            dR p[4];
            get(r, p, 4);
            g = fn_1000ea00(space, p[0], p[1], p[2], p[3]);
            // the create normalised what it was given; the state has the normalised ones
            std::memcpy(static_cast<S_plane88*>(g)->p, p, sizeof p);
            break;
        }
        case 7: {
            const uint32_t ref = r.u32();
            S_tridata30* d = hooks.mesh ? hooks.mesh(ref) : nullptr;
            if (!d) return fail(why, "the state's trimesh has no mesh in the started game");
            g = fn_1001ac30(space, d, nullptr, nullptr, nullptr);
            auto* m = static_cast<S_trimesh90*>(g);
            const uint32_t na = r.u32();
            for (uint32_t k = 0; k < na && !r.bad; k++) {
                S_sphereEntry2c e;
                const int32_t id = r.i32();
                e.geom = nullptr;
                const bool model = r.flag();
                get(r, e.cache.center);
                e.cache.fatRadius2 = r.f32();
                e.cache.fatCoeff = r.f32();
                getTouched(r, e.cache.touched);
                e.cache.model = model ? static_cast<const opcode::Model*>(d->model) : nullptr;
                if (hooks.coldCaches) {
                    g_opcode.fn_10032732(&e.cache.touched);
                    continue;
                }
                fn_10032ce0(&m->cacheA, m->cacheA.size + 1, (int)sizeof(S_sphereEntry2c));
                std::memcpy(static_cast<S_sphereEntry2c*>(m->cacheA.data) + (m->cacheA.size - 1), &e, sizeof e);
                fixes.push_back({g, false, m->cacheA.size - 1, id});
            }
            const uint32_t nbx = r.u32();
            for (uint32_t k = 0; k < nbx && !r.bad; k++) {
                S_obbEntry58 e;
                const int32_t id = r.i32();
                e.geom = nullptr;
                const bool model = r.flag();
                get(r, e.cache.fatBox.center);
                get(r, e.cache.fatBox.extents);
                for (fR& f : e.cache.fatBox.rot.m) f = r.f32();
                e.cache.fatCoeff = r.f32();
                getTouched(r, e.cache.touched);
                e.cache.model = model ? static_cast<const opcode::Model*>(d->model) : nullptr;
                if (hooks.coldCaches) {
                    g_opcode.fn_10032732(&e.cache.touched);
                    continue;
                }
                fn_10032ce0(&m->cacheB, m->cacheB.size + 1, (int)sizeof(S_obbEntry58));
                std::memcpy(static_cast<S_obbEntry58*>(m->cacheB.data) + (m->cacheB.size - 1), &e, sizeof e);
                fixes.push_back({g, true, m->cacheB.size - 1, id});
            }
            t.meshRef.resize(t.geoms.size(), 0);
            t.meshRef.push_back(ref);
            break;
        }
        default: return fail(why, "the state has an ode geom of a kind this build does not make");
        }
        if (r.bad) break;
        if (body) {
            // 0x1000c750's attach without its dirty marking: the geom's own block goes, the body's is its
            if ((g->gflags & kGeomPlaceable) == 0) return fail(why, "the state puts a plane on a body");
            fn_1001b9f0(g->pos, 0x80);
            g->pos = body->pos;
            g->R = body->R;
            g->body = body;
        } else if (hasOwn) {
            if ((g->gflags & kGeomPlaceable) == 0) return fail(why, "the state gives a plane a position");
            std::memcpy(g->pos, own, 4 * sizeof(dR));
            std::memcpy(g->R, own + 4, 12 * sizeof(dR));
        }
        g->gflags = gflags;
        g->categoryBits = cat;
        g->collideBits = col;
        std::memcpy(g->aabb, aabb, sizeof aabb);
        t.geomId[g] = (int32_t)t.geoms.size();
        t.geoms.push_back(g);
    }
    t.meshRef.resize(t.geoms.size(), 0);
    for (const Fix& f : fixes) {
        S_geom68* target = nullptr;
        if (f.geom >= 0) {
            if ((size_t)f.geom >= t.geoms.size()) return fail(why, "the state's trimesh cache names a geom it does not have");
            target = t.geoms[(size_t)f.geom];
        }
        auto* m = static_cast<S_trimesh90*>(f.mesh);
        if (f.box) {
            S_obbEntry58* e = static_cast<S_obbEntry58*>(m->cacheB.data) + f.at;
            e->geom = target ? target : &g_gone;
        } else {
            S_sphereEntry2c* e = static_cast<S_sphereEntry2c*>(m->cacheA.data) + f.at;
            e->geom = target ? target : &g_gone;
        }
    }

    const uint32_t nj = r.u32();
    for (uint32_t i = 0; i < nj && !r.bad; i++) {
        const int32_t type = r.i32();
        const uint32_t flags = r.u32();
        S_body250 *b0 = nullptr, *b1 = nullptr;
        if (!bodyAt(r.i32(), b0) || !bodyAt(r.i32(), b1)) return fail(why, "the state's ode joint names a body it does not have");
        const bool feedback = r.flag();
        S_joint38* j = nullptr;
        if (type == g_jointHinge.typenum) {
            j = fn_1000d450(world, nullptr);
            auto* h = static_cast<S_hinge130*>(j);
            get(r, h->anchor1, 4);
            get(r, h->anchor2, 4);
            get(r, h->axis1, 4);
            get(r, h->axis2, 4);
            get(r, h->qrel, 4);
            get(r, h->limot);
        } else if (type == g_jointHinge2.typenum) {
            j = fn_1000d690(world, nullptr);
            auto* h = static_cast<S_hinge2_1c8*>(j);
            get(r, h->anchor1, 4);
            get(r, h->anchor2, 4);
            get(r, h->axis1, 4);
            get(r, h->axis2, 4);
            h->c0 = r.f64();
            h->s0 = r.f64();
            get(r, h->v1, 4);
            get(r, h->v2, 4);
            get(r, h->limot1);
            get(r, h->limot2);
            h->suspErp = r.f64();
            h->suspCfm = r.f64();
        } else {
            return fail(why, "the state has an ode joint of a kind this build does not make");
        }
        j->flags = flags;
        j->node[0].body = b0;
        j->node[1].body = b1;
        t.jointId[j] = (int32_t)t.joints.size();
        t.joints.push_back(j);
        t.feedback.push_back(feedback ? 1 : 0);
    }

    // each body's two lists as they were
    for (S_body250* b : t.bodies) {
        if (r.bad) break;
        S_jnode0c** tail = &b->firstjoint;
        const uint32_t nn = r.u32();
        for (uint32_t k = 0; k < nn && !r.bad; k++) {
            const int32_t id = r.i32();
            const int node = r.u8();
            if (id < 0 || (size_t)id >= t.joints.size() || node > 1)
                return fail(why, "the state's ode body names a joint it does not have");
            S_joint38* j = t.joints[(size_t)id];
            if (j->node[1 - node].body != b) return fail(why, "the state's ode joint node is in another body's list");
            *tail = &j->node[node];
            tail = &j->node[node].next;
        }
        *tail = nullptr;
        S_geom68** gt = &b->geom;
        const uint32_t gn = r.u32();
        for (uint32_t k = 0; k < gn && !r.bad; k++) {
            const int32_t id = r.i32();
            if (id < 0 || (size_t)id >= t.geoms.size() || t.geoms[(size_t)id]->body != b)
                return fail(why, "the state's ode body names a geom that is not its");
            *gt = t.geoms[(size_t)id];
            gt = &t.geoms[(size_t)id]->bodyNext;
        }
        *gt = nullptr;
    }
    if (r.bad) return fail(why, "the state's ode world is cut short");

    // the three lists of the world and the space in the ids' order (each create put its object at the head)
    {
        S_objhdr14** tome = headOf(&world->firstbody);
        for (S_body250* b : t.bodies) {
            *tome = b;
            b->tome = tome;
            tome = &b->next;
        }
        *tome = nullptr;
        tome = headOf(&world->firstjoint);
        for (S_joint38* j : t.joints) {
            *tome = j;
            j->tome = tome;
            tome = &j->next;
        }
        *tome = nullptr;
        S_geom68** gt = &space->first;
        for (S_geom68* g : t.geoms) {
            *gt = g;
            g->tome = gt;
            gt = &g->next;
        }
        *gt = nullptr;
        space->currentGeom = nullptr;
        space->currentIndex = 0;
    }
    space->gflags = spaceFlags;
    std::memcpy(space->aabb, spaceAabb, sizeof spaceAabb);
    return true;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::ode::state
