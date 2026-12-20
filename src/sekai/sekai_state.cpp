// Sekai in a save state (sekai_state.h). floats are their bit patterns.
//
// a world's part, version 1:
//   u8 its Load made the simulation that is there; str the .sek of its last Load past the magic ("" none), with
//   the file's size and fnv64 when there is one; World: stopped, frames, lastDt, dtSum, loaded, the mesh set's
//   loaded; Timer: stopped, stopStamp, last, paused; the meshes in order: id, node count, each node's enabled
// the simulation's part, version 1:
//   u8 there is an object list, u8 simInit, u32 n, the entities in list order:
//     u8 kind (0 body, 1 car, 2 trimesh); id, dynamic, type, signal, active, limitOn, collReport, gravCenter;
//     ode ids of body, geom, joint (-1 none); mu, bounce, bounceVel, cfm, maxVel, friction, mass, G; pos, prev,
//     limMax, limMin; fb[16]; speed, dt, breakForce; path; route; gravEx (riwc's entity only); routeIdx;
//     a body's and a car's collision ids; a car's steer, wheelSpeed, len[3], wheelR and the ode ids of its four
//     wheel geoms, bodies and joints; a trimesh's vertex and triangle counts and the fnv64 of its vertices
// not stored: a trimesh's vertices, triangles and centroid (the .sek's, loaded again), the A* scratch of the nodes,
// the vectors' capacities. refused: SetLimits' planes, a timer Release deleted, a route removed with its points
// left, a .sek of an unknown version loaded over another (none of them reached by a shipped script)
#include "sekai/num.h"
#include "sekai/sekai_state.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_set>

#include "sekai/dll.h"
#include "sekai/host.h"
#include "sekai/internal.h"
#include "sekai/variant.h"
#include "engine/x87nan.h"

namespace bloomoo::riwc::sekai::state {
BLOOMOO_NUM_BEGIN

using engine::state::Reader;
using engine::state::Refusal;
using engine::state::Writer;

namespace {

ode::S_body250* ob(S_body250* b) { return reinterpret_cast<ode::S_body250*>(b); }
ode::S_geom68* og(S_geom68* g) { return reinterpret_cast<ode::S_geom68*>(g); }
ode::S_joint38* oj(S_joint38* j) { return reinterpret_cast<ode::S_joint38*>(j); }

bool noGravEx() { return variant() && variant()->noGravEx; }

bool no(Refusal& why, const std::string& what) { return why.set(Refusal::NotSerialized, what), false; }
bool changed(Refusal& why, const std::string& what) { return why.set(Refusal::GameChanged, what), false; }
bool corrupt(Refusal& why) { return why.set(Refusal::Corrupt, "the state is cut short"), false; }

void putF(Writer& w, const fR* a, int n) {
    for (int i = 0; i < n; i++) w.f32(num::raw(a[i]));
}
void getF(Reader& r, fR* a, int n) {
    for (int i = 0; i < n; i++) a[i] = r.f32();
}
void putVec(Writer& w, const IVector<Vec3>& v) {
    w.u32((uint32_t)v.count);
    for (int32_t i = 0; i < v.count; i++) putF(w, v.data[i].v, 3);
}
// the array as long as its count (the capacity only says when a push grows it)
template <class T>
void sized(Reader& r, int32_t& cap, int32_t& count, T*& data) {
    const uint32_t n = r.u32();
    delete[] data;
    data = nullptr;
    cap = count = 0;
    if (n == 0 || !r.need((size_t)n)) return;
    data = new T[n]();
    cap = count = (int32_t)n;
}
void getVec(Reader& r, IVector<Vec3>& v) {
    sized(r, v.cap, v.count, v.data);
    for (int32_t i = 0; i < v.count; i++) getF(r, v.data[i].v, 3);
}

// a .sek as Sekai's fopen gives it: its size and hash
bool sekRef(const std::string& path, uint64_t& size, uint64_t& fnv) {
    size = fnv = 0;
    std::FILE* f = openFile()(path.c_str());
    if (!f) return false;
    std::vector<uint8_t> all;
    uint8_t buf[65536];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) all.insert(all.end(), buf, buf + n);
    std::fclose(f);
    size = all.size();
    fnv = engine::state::fnv64(all.data(), all.size());
    return true;
}

uint64_t vertsHash(const Trimesh& t) { return engine::state::fnv64(t.verts, (size_t)t.vcount * 3 * sizeof(dR)); }

// the object list's push as the factory inlines it (grow 10, then twice)
void push(Entity* e) {
    IVector<Entity*>* v = g().objects;
    const int32_t c = v->cap;
    if (c == v->count || c == v->count + 1) {
        if (c == 0) {
            v->data = new Entity*[10];
            v->cap = 10;
        } else {
            Entity** a = new Entity*[(size_t)c * 2];
            for (int32_t i = 0; i < v->count; i++) a[i] = v->data[i];
            delete[] v->data;
            v->data = a;
            v->cap = c * 2;
        }
    }
    v->data[v->count++] = e;
}

}  // namespace

ode::S_world40* odeWorld() { return reinterpret_cast<ode::S_world40*>(g().world); }
ode::S_space80* odeSpace() { return reinterpret_cast<ode::S_space80*>(g().space); }

std::string busy() {
    if (!g().objects || !g().simInit) return {};
    if (nearCallbackSet() || odeSpace()->lockCount != 0) return "the physics is in a collide";
    if (reinterpret_cast<ode::S_jgroup14*>(g().group)->num != 0) return "the physics is in a step";
    return {};
}

bool saveWorldPart(Writer& w, const World& world, Refusal& why) {
    if (timerReleased(&world)) return no(why, "a Sekai timer Release deleted and the world still holds");
    if (world.sekResult != 0) return no(why, "a .sek of an unknown version loaded over another (" + world.sekPath + ")");
    w.flag(g().simInit && g().sekOwner == &world);
    w.str(world.sekPath);
    if (!world.sekPath.empty()) {
        uint64_t size, fnv;
        if (!sekRef(world.sekPath, size, fnv)) return no(why, "a .sek that is gone since it was loaded (" + world.sekPath + ")");
        w.u64(size);
        w.u64(fnv);
    }
    w.u8(world.stopped);
    w.u32(world.frames);
    w.f32(num::raw(world.lastDt));
    w.f32(num::raw(world.dtSum));
    w.u8(world.loaded);
    w.u8(world.meshes.loaded);
    const Timer& t = *world.timer;
    w.u8(t.stopped);
    w.i64(t.stopStamp);
    w.i64(t.last);
    w.i64(t.paused);
    w.u32((uint32_t)world.meshes.meshes.count);
    for (int32_t i = 0; i < world.meshes.meshes.count; i++) {
        const Mesh& m = *world.meshes.meshes.data[i];
        w.u32(m.id);
        w.u32((uint32_t)m.nodes.count);
        for (int32_t k = 0; k < m.nodes.count; k++) w.u8(m.nodes.data[k].enabled);
    }
    return true;
}

bool worldPartOwnsSim(Reader r) { return r.flag(); }

bool loadWorldPart(Reader& r, World& world, Refusal& why) {
    const bool owner = r.flag();
    const std::string path = r.str();
    if (path.empty()) {
        if (!world.sekPath.empty()) return changed(why, "the WORLD of this state had no .sek, the game's loads " + world.sekPath);
    } else {
        const uint64_t size = r.u64(), fnv = r.u64();
        uint64_t nowSize, nowFnv;
        if (!sekRef(path, nowSize, nowFnv) || nowSize != size || nowFnv != fnv)
            return why.set(Refusal::DataChanged, "the game data changed: " + path), false;
        // the start's Create loaded FILENAME; a script's LOAD came after it
        const bool ownsNow = g().simInit && g().sekOwner == &world;
        if (world.sekPath != path || world.sekResult != 0 || (owner && !ownsNow)) {
            if (fn_100043a0(&world, path.c_str()) != 0)
                return why.set(Refusal::DataChanged, "the game data changed: " + path), false;
        }
    }
    world.stopped = r.u8();
    world.frames = r.u32();
    world.lastDt = r.f32();
    world.dtSum = r.f32();
    world.loaded = r.u8();
    world.meshes.loaded = r.u8();
    Timer& t = *world.timer;
    t.stopped = r.u8();
    t.stopStamp = r.i64();
    t.last = r.i64();
    t.paused = r.i64();
    const uint32_t n = r.u32();
    if (r.bad) return corrupt(why);
    if ((int32_t)n != world.meshes.meshes.count) return why.set(Refusal::DataChanged, "the game data changed: " + path), false;
    for (uint32_t i = 0; i < n; i++) {
        Mesh& m = *world.meshes.meshes.data[i];
        const uint32_t id = r.u32(), nodes = r.u32();
        if (r.bad) return corrupt(why);
        if (id != m.id || (int32_t)nodes != m.nodes.count)
            return why.set(Refusal::DataChanged, "the game data changed: " + path), false;
        for (uint32_t k = 0; k < nodes; k++) m.nodes.data[k].enabled = r.u8();
    }
    return r.bad ? corrupt(why) : true;
}

bool saveSim(Writer& w, Refusal& why) {
    w.flag(g().objects != nullptr);
    if (!g().objects) return true;
    w.flag(g().simInit != 0);
    if (g().planesValid) return no(why, "the planes of Sekai's SetLimits");
    ode::state::Tables t;
    if (g().simInit) {
        std::string text;
        if (!ode::state::tablesOf(odeWorld(), odeSpace(), t, text)) return no(why, text);
    }
    // every ode object is one entity's, once
    std::unordered_set<const void*> held;
    bool twice = false, outside = false;
    auto body = [&](S_body250* b) {
        const int32_t id = t.idOf(ob(b));
        if (b && !held.insert(b).second) twice = true;
        if (id == -2) outside = true;
        return id;
    };
    auto geom = [&](S_geom68* p) {
        const int32_t id = t.idOf(og(p));
        if (p && !held.insert(p).second) twice = true;
        if (id == -2) outside = true;
        return id;
    };
    auto joint = [&](S_joint38* j) {
        const int32_t id = t.idOf(oj(j));
        if (j && !held.insert(j).second) twice = true;
        if (id == -2) outside = true;
        return id;
    };
    const IVector<Entity*>& v = *g().objects;
    w.u32((uint32_t)v.count);
    for (int32_t i = 0; i < v.count; i++) {
        Entity* e = v.data[i];
        if (!e) return no(why, "a null entry in Sekai's object list");
        auto* car = dynamic_cast<Car*>(e);
        auto* tri = dynamic_cast<Trimesh*>(e);
        w.u8(car ? 1 : tri ? 2 : 0);
        w.u32(e->id);
        w.i32(e->dynamic);
        w.i32(e->type);
        w.i32(e->signal);
        w.u8(e->active);
        w.u8(e->limitOn);
        w.u8(e->collReport);
        w.u8(e->gravCenter);
        w.i32(body(e->body));
        w.i32(geom(e->geom));
        w.i32(joint(e->joint));
        if (e->body && ob(e->body)->userdata != &e->id) return no(why, "an ode body whose user data is not its entity's id");
        if (e->joint && oj(e->joint)->feedback && oj(e->joint)->feedback != reinterpret_cast<ode::S_feedback80*>(&e->fb))
            return no(why, "an ode joint whose feedback block is not its entity's");
        w.f64(num::raw(e->mu));
        w.f64(num::raw(e->bounce));
        w.f64(num::raw(e->bounceVel));
        w.f64(num::raw(e->cfm));
        w.f64(num::raw(e->maxVel));
        w.f64(num::raw(e->friction));
        w.f32(num::raw(e->mass));
        w.f64(num::raw(e->G));
        putF(w, e->pos, 3);
        putF(w, e->prev, 3);
        putF(w, e->limMax, 3);
        putF(w, e->limMin, 3);
        for (dR d : e->fb.d) w.f64(num::raw(d));
        w.f32(num::raw(e->speed));
        w.f32(num::raw(e->dt));
        w.f32(num::raw(e->breakForce));
        putVec(w, e->path);
        if (e->route.count == 0 && e->route.data) return no(why, "a Sekai route removed with its points left");
        putVec(w, e->route);
        if (!noGravEx()) {
            w.u32((uint32_t)e->gravEx.count);
            for (int32_t k = 0; k < e->gravEx.count; k++) w.u32(e->gravEx.data[k]);
        }
        w.i32(e->routeIdx);
        if (!tri) {
            w.u32((uint32_t)e->f158.count);
            for (int32_t k = 0; k < e->f158.count; k++) w.u32(e->f158.data[k]);
        }
        if (car) {
            w.f32(num::raw(car->steer));
            w.f32(num::raw(car->wheelSpeed));
            putF(w, car->len, 3);
            w.f32(num::raw(car->wheelR));
            for (int k = 0; k < 4; k++) {
                w.i32(geom(car->wheelGeom[k]));
                w.i32(body(car->wheelBody[k]));
                w.i32(joint(car->wheelJoint[k]));
                if (car->wheelJoint[k] && oj(car->wheelJoint[k])->feedback)
                    return no(why, "a car wheel's joint with a feedback block");
            }
        }
        if (tri) {
            w.u32(tri->vcount);
            w.u32(tri->tcount);
            w.u64(vertsHash(*tri));
        }
    }
    if (outside) return no(why, "a Sekai entity's ode object that is in no list of the world");
    if (twice) return no(why, "an ode object two Sekai entities hold");
    if (held.size() != t.bodies.size() + t.geoms.size() + t.joints.size())
        return no(why, "an ode object no Sekai entity holds");
    return true;
}

bool loadSim(Reader& r, Pending& p, Refusal& why) {
    p = Pending();
    const bool has = r.flag();
    if (!has) {
        if (g().objects && (g().simInit || g().objects->count != 0)) return changed(why, "this state has no Sekai, the game's scene has one");
        return r.bad ? corrupt(why) : true;
    }
    if (!g().objects) return changed(why, "this state has a Sekai simulation, the game's scene has no WORLD");
    p.sim = r.flag();
    if (p.sim != (g().simInit != 0)) return changed(why, "the .sek a WORLD of this state loaded");
    if (g().planesValid) return no(why, "the planes of Sekai's SetLimits");
    // what the start made goes; the .sek's trimeshes stay for the saved ones, without their geoms
    std::vector<Trimesh*> fromFile;
    for (int32_t i = 0; i < g().objects->count; i++) {
        Entity* e = g().objects->data[i];
        if (auto* tri = dynamic_cast<Trimesh*>(e)) {
            if (tri->geom) ode()->fn_1000c720(tri->geom);
            tri->geom = nullptr;
            fromFile.push_back(tri);
        } else if (e) {
            e->v18(1);
        }
    }
    g().objects->count = 0;
    size_t next = 0;
    const uint32_t n = r.u32();
    for (uint32_t i = 0; i < n && !r.bad; i++) {
        const uint8_t kind = r.u8();
        Entity* e = nullptr;
        if (kind == 0) e = fn_10008ab0(new Body);
        else if (kind == 1) e = fn_10002a60(new Car);
        else if (kind != 2) return corrupt(why);
        // a trimesh's fields are read into a stand-in until its own is found
        Body standIn;
        Entity* into = e ? e : fn_10008ab0(&standIn);
        Pending::Handles h;
        into->id = r.u32();
        into->dynamic = r.i32();
        into->type = r.i32();
        into->signal = r.i32();
        into->active = r.u8();
        into->limitOn = r.u8();
        into->collReport = r.u8();
        into->gravCenter = r.u8();
        h.body = r.i32();
        h.geom = r.i32();
        h.joint = r.i32();
        into->mu = r.f64();
        into->bounce = r.f64();
        into->bounceVel = r.f64();
        into->cfm = r.f64();
        into->maxVel = r.f64();
        into->friction = r.f64();
        into->mass = r.f32();
        into->G = r.f64();
        getF(r, into->pos, 3);
        getF(r, into->prev, 3);
        getF(r, into->limMax, 3);
        getF(r, into->limMin, 3);
        for (dR& d : into->fb.d) d = r.f64();
        into->speed = r.f32();
        into->dt = r.f32();
        into->breakForce = r.f32();
        getVec(r, into->path);
        getVec(r, into->route);
        if (!noGravEx()) sized(r, into->gravEx.cap, into->gravEx.count, into->gravEx.data);
        if (!noGravEx())
            for (int32_t k = 0; k < into->gravEx.count; k++) into->gravEx.data[k] = r.u32();
        into->routeIdx = r.i32();
        if (kind != 2) {
            sized(r, into->f158.cap, into->f158.count, into->f158.data);
            for (int32_t k = 0; k < into->f158.count; k++) into->f158.data[k] = r.u32();
        }
        if (kind == 1) {
            Car* car = static_cast<Car*>(e);
            car->steer = r.f32();
            car->wheelSpeed = r.f32();
            getF(r, car->len, 3);
            car->wheelR = r.f32();
            for (int k = 0; k < 4; k++) {
                h.wheelGeom[k] = r.i32();
                h.wheelBody[k] = r.i32();
                h.wheelJoint[k] = r.i32();
            }
        }
        if (kind == 2) {
            const uint32_t vcount = r.u32(), tcount = r.u32();
            const uint64_t hash = r.u64();
            // the saved list's trimeshes are the file's in the file's order, less the removed ones
            Trimesh* tri = nullptr;
            while (next < fromFile.size() && !tri) {
                Trimesh* c = fromFile[next++];
                if (c->vcount == vcount && c->tcount == tcount && vertsHash(*c) == hash) tri = c;
                else c->v18(1);
            }
            if (!tri) {
                standIn.fn_10008b00();
                if (r.bad) return corrupt(why);
                return why.set(Refusal::DataChanged, "the game data changed: a trimesh of the state's .sek"), false;
            }
            // the entity's own fields over the file's; +0x158 (the centroid, the mesh data) and the vertices stay
            tri->id = standIn.id;
            tri->dynamic = standIn.dynamic;
            tri->type = standIn.type;
            tri->signal = standIn.signal;
            tri->active = standIn.active;
            tri->limitOn = standIn.limitOn;
            tri->collReport = standIn.collReport;
            tri->gravCenter = standIn.gravCenter;
            tri->mu = standIn.mu;
            tri->bounce = standIn.bounce;
            tri->bounceVel = standIn.bounceVel;
            tri->cfm = standIn.cfm;
            tri->maxVel = standIn.maxVel;
            tri->friction = standIn.friction;
            tri->mass = standIn.mass;
            tri->G = standIn.G;
            std::memcpy(tri->pos, standIn.pos, sizeof tri->pos);
            std::memcpy(tri->prev, standIn.prev, sizeof tri->prev);
            std::memcpy(tri->limMax, standIn.limMax, sizeof tri->limMax);
            std::memcpy(tri->limMin, standIn.limMin, sizeof tri->limMin);
            tri->fb = standIn.fb;
            tri->speed = standIn.speed;
            tri->dt = standIn.dt;
            tri->breakForce = standIn.breakForce;
            std::swap(tri->path, standIn.path);
            std::swap(tri->route, standIn.route);
            std::swap(tri->gravEx, standIn.gravEx);
            tri->routeIdx = standIn.routeIdx;
            standIn.fn_10008b00();
            e = tri;
        }
        if ((kind == 2) != (e->type == 3) || (kind == 1) != (e->type == 4)) return corrupt(why);
        push(e);
        p.handles.push_back(h);
    }
    while (next < fromFile.size()) fromFile[next++]->v18(1);
    if (r.bad) return corrupt(why);
    if (p.sim && (odeWorld()->nb != 0 || odeWorld()->nj != 0 || odeSpace()->count != 0))
        return no(why, "an ode object no Sekai entity holds");
    return true;
}

ode::state::SaveHooks odeSaveHooks() {
    ode::state::SaveHooks h;
    h.meshOf = [](const ode::S_geom68* gm) -> uint32_t {
        for (int32_t i = 0; i < g().objects->count; i++)
            if (og(g().objects->data[i]->geom) == gm) return (uint32_t)i;
        return 0xffffffffu;
    };
    return h;
}

ode::state::LoadHooks odeLoadHooks() {
    ode::state::LoadHooks h;
    h.mesh = [](uint32_t ref) -> ode::S_tridata30* {
        if (!g().objects || ref >= (uint32_t)g().objects->count) return nullptr;
        auto* tri = dynamic_cast<Trimesh*>(g().objects->data[ref]);
        return tri ? reinterpret_cast<ode::S_tridata30*>(tri->data()) : nullptr;
    };
    return h;
}

bool linkSim(const Pending& p, const ode::state::Tables& t, Refusal& why) {
    if (!g().objects) return true;
    if (p.handles.size() != (size_t)g().objects->count) return corrupt(why);
    bool bad = false;
    auto body = [&](int32_t id) -> S_body250* {
        if (id == -1) return nullptr;
        if (id < 0 || (size_t)id >= t.bodies.size()) return bad = true, nullptr;
        return reinterpret_cast<S_body250*>(t.bodies[(size_t)id]);
    };
    auto geom = [&](int32_t id) -> S_geom68* {
        if (id == -1) return nullptr;
        if (id < 0 || (size_t)id >= t.geoms.size()) return bad = true, nullptr;
        return reinterpret_cast<S_geom68*>(t.geoms[(size_t)id]);
    };
    auto joint = [&](int32_t id) -> S_joint38* {
        if (id == -1) return nullptr;
        if (id < 0 || (size_t)id >= t.joints.size()) return bad = true, nullptr;
        return reinterpret_cast<S_joint38*>(t.joints[(size_t)id]);
    };
    for (size_t i = 0; i < p.handles.size(); i++) {
        const Pending::Handles& h = p.handles[i];
        Entity* e = g().objects->data[i];
        e->body = body(h.body);
        e->geom = geom(h.geom);
        e->joint = joint(h.joint);
        if (bad) return corrupt(why);
        // 0x100074e0 and the car's 0x10003480: the body's user data is the entity's id
        if (e->body) ob(e->body)->userdata = &e->id;
        // 0x10008640: the feedback block is the entity's own
        if (e->joint) oj(e->joint)->feedback = t.feedback[(size_t)h.joint] ? reinterpret_cast<ode::S_feedback80*>(&e->fb) : nullptr;
        if (auto* tri = dynamic_cast<Trimesh*>(e)) {
            if (!e->geom || og(e->geom)->type != 7 ||
                static_cast<ode::S_trimesh90*>(og(e->geom))->triData != reinterpret_cast<ode::S_tridata30*>(tri->data()))
                return corrupt(why);
        }
        if (auto* car = dynamic_cast<Car*>(e)) {
            for (int k = 0; k < 4; k++) {
                car->wheelGeom[k] = geom(h.wheelGeom[k]);
                car->wheelBody[k] = body(h.wheelBody[k]);
                car->wheelJoint[k] = joint(h.wheelJoint[k]);
            }
            if (bad) return corrupt(why);
        }
    }
    return true;
}

static bool fullAll() {
    static const bool all = [] {
        const char* v = std::getenv("BLOOMOO_TRACEPHYS");
        return v && v[0] == '3';
    }();
    return all;
}

std::string traceLine(bool full) {
    if (!g().objects) return "none";
    std::string out;
    uint64_t hash = 0xcbf29ce484222325ull;
    auto mix = [&](const void* p, size_t n) {
        const auto* b = static_cast<const uint8_t*>(p);
        for (size_t i = 0; i < n; i++) hash = (hash ^ b[i]) * 0x100000001b3ull;
    };
    char buf[160];
    for (int32_t i = 0; i < g().objects->count; i++) {
        const Entity* e = g().objects->data[i];
        mix(&e->id, 4);
        for (fR f : e->pos) {
            const fR v = num::shown(f);
            mix(&v, 4);
        }
        mix(&e->signal, 4);
        if (e->type != 3) {
            mix(&e->f158.count, 4);
            mix(e->f158.data, (size_t)e->f158.count * 4);
        }
        const ode::S_body250* b = ob(e->body);
        if (b) {
            mix(&b->flags, 4);
            // each double as the x87 would have it (engine/x87nan.h): the same line on every host
            auto mixd = [&](const dR* d, size_t n) {
                for (size_t k = 0; k < n; k++) {
                    const dR v = num::shown(d[k]);
                    mix(&v, 8);
                }
            };
            mixd(b->pos, 4);
            mixd(b->q, 4);
            mixd(b->lvel, 4);
            mixd(b->avel, 4);
            mixd(b->facc, 4);
            mixd(b->tacc, 4);
        }
        if (full && b && fullAll()) {
            // BLOOMOO_TRACEPHYS=3: every double of the body as it is in memory, for a nan hunt across hosts
            out += " [" + std::to_string(i);
            auto hexs = [&](const dR* d, int n) {
                for (int k = 0; k < n; k++) {
                    uint64_t u;
                    std::memcpy(&u, &d[k], 8);
                    std::snprintf(buf, sizeof buf, " %016llx", (unsigned long long)u);
                    out += buf;
                }
            };
            hexs(b->pos, 3), hexs(b->q, 4), hexs(b->lvel, 3), hexs(b->avel, 3), hexs(b->facc, 3), hexs(b->tacc, 3);
            out += "]";
        } else if (full) {
            uint64_t bits[3] = {0, 0, 0};
            if (b)
                for (int k = 0; k < 3; k++) {
                    const dR v = num::shown(b->pos[k]);
                    std::memcpy(&bits[k], &v, 8);
                }
            std::snprintf(buf, sizeof buf, " [%d id %u c %d %016llx %016llx %016llx]", i, e->id, e->type != 3 ? e->f158.count : 0,
                          (unsigned long long)bits[0], (unsigned long long)bits[1], (unsigned long long)bits[2]);
            out += buf;
        }
    }
    std::snprintf(buf, sizeof buf, "n %d %016llx", g().objects->count, (unsigned long long)hash);
    return buf + out;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::sekai::state
