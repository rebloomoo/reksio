// newton::World in a save state (newton_state_rikwa.h). every float is its bits: some
// carry the precision the x87 had when a script call or a step made them, none can be worked out again.
//
// version 1, in this order:
//   what the constructor makes, as a check of the build's own: solver model, friction model, grid origin [3], grid
//     scale [4], the material pairs (key, softness, elasticity, static, kinetic, flags, callback)
//   tick (+0xf8e0), gravity [2], the force reset flag, dt, 1 / dt, the largest normal speed, the next recording id,
//     the phy lines' digest and count
//   the sphere shapes by radius bits: step, inverse, cos, sin, bodies
//   the wall: vertices, faces, nodes (min, max, leaves, children)
//   the slot table's length; the free queue from its head on; then every slot: live or not, and a live body's
//     m q v w f t mass inv min max angDamp cm freeze, linDamp, stamp, index, group, flags, on the active list's
//     byte, shape, size, the tree's max, user, user force, recording id, its cell's level and place
//   the active list as slots, in its order
//   the joints, numbered by a walk of the rings in slot order: type, both bodies' slots (-1 none), stamp, rows,
//     collidable, tick, points, points in use, stiffness, forces [6], the pin's matrix, then each point in list
//     order: pos normal pen unused extra t0 t1 softness elasticity static [2] kinetic [2] force [3] flags
//   every joint's two ring ends: next and prev as joint * 2 + end
//   every slot's ring head the same way (-1 none)
//   the grid, four levels: per cell count, dirty, the last sweep's axis (-1 none), and per axis the chunk count and
//     each chunk's bodies as slots in order
// not stored: the chunk pool (which chunk a list gets is not seen), a chunk's entries past its count (never read),
// the zero body and the solver's arrays (written before they are read in every step), the callbacks, the trace
// switches. a step under way is no save point (worldBusy)
#include "objects/newton_state_rikwa.h"

#include "engine/state/io.h"
#include "objects/x87_math.h"

#include <cstring>
#include <unordered_map>

namespace bloomoo::engine::state {

using namespace objects::newton;

template <>
struct StateIo<World> {
    static void floats(Writer& w, const float* f, size_t n) {
        for (size_t i = 0; i < n; i++) w.f32(f[i]);
    }
    static void floats(Reader& r, float* f, size_t n) {
        for (size_t i = 0; i < n; i++) f[i] = r.f32();
    }
    static int32_t slotOf(const Body* b) { return b ? b->slot : -1; }
    static Body* slot(World& o, int i) { return i >= 0 && (size_t)i < o.slots_.size() ? o.slots_[(size_t)i] : nullptr; }
    static int slotCount(const World& o) { return (int)o.slots_.size(); }

    // what the constructor alone decides
    static void built(Writer& w, const World& o) {
        w.i32(o.solverModel_);
        w.i32(o.frictionModel_);
        floats(w, o.gridOrigin_, 3);
        floats(w, o.gridScale_, 4);
        w.u32((uint32_t)o.materials_.size());
        for (auto& [key, m] : o.materials_) {
            w.u32(key);
            w.f32(m.softness), w.f32(m.elasticity), w.f32(m.staticFriction), w.f32(m.kineticFriction);
            w.u32(m.flags);
            w.i32(m.callback);
        }
    }

    static std::string busy(const World& o) {
        if (o.stepping_ || objects::x87::inStep || objects::x87::flushing) return "the physics is in a step";
        if (!o.dead_.empty() || !o.doomed_.empty()) return "the physics has bodies or joints waiting for their end";
        for (const Body* b : o.slots_)
            if (b && !b->user) return "a physics body is waiting for its end";
        return {};
    }

    // the joints in the order of a walk: the bodies by slot, each ring from its head
    static std::vector<const Joint*> joints(const World& o, std::unordered_map<const Joint*, int32_t>& ids) {
        std::vector<const Joint*> out;
        for (const Body* b : o.slots_) {
            if (!b || !b->ring) continue;
            const Node* e = b->ring;
            do {
                if (ids.emplace(e->joint, (int32_t)out.size()).second) out.push_back(e->joint);
                e = e->twin->next;
            } while (e != b->ring);
        }
        return out;
    }

    static std::string save(Writer& w, const World& o, const std::function<int32_t(const void*)>& userIndex) {
        if (std::string why = busy(o); !why.empty()) return why;
        built(w, o);
        w.u32(o.tick_);
        floats(w, o.gravity_, 2);
        w.flag(o.clearForces_);
        w.f32(o.dt_), w.f32(o.invDt_), w.f32(o.maxNormalSpeed_);
        w.i32(o.nextRid_);
        w.u64(o.digest), w.u64(o.digestCount);
        w.u32((uint32_t)o.sphereShapes_.size());
        for (auto& [key, s] : o.sphereShapes_) {
            w.u32(key);
            w.f32(s.step), w.f32(s.inv), w.f32(s.cs), w.f32(s.sn);
            w.i32(s.refs);
        }
        w.u32((uint32_t)o.treeVerts_.size());
        floats(w, o.treeVerts_.data(), o.treeVerts_.size());
        w.u32((uint32_t)o.treeFaces_.size());
        for (int f : o.treeFaces_) w.i32(f);
        w.u32((uint32_t)o.treeNodes_.size());
        for (const TreeNode& n : o.treeNodes_) {
            floats(w, n.min, 3), floats(w, n.max, 3);
            w.i32(n.leaf[0]), w.i32(n.leaf[1]), w.i32(n.child[0]), w.i32(n.child[1]);
        }
        w.u32((uint32_t)o.slots_.size());
        w.u32((uint32_t)(o.free_.size() - o.freeHead_));
        for (size_t i = o.freeHead_; i < o.free_.size(); i++) w.i32(o.free_[i]);
        for (size_t i = 0; i < o.slots_.size(); i++) {
            const Body* b = o.slots_[i];
            w.flag(b != nullptr);
            if (!b) continue;
            if (b->slot != (int)i || b->addr != bodyAddress(b->slot)) return "a physics body outside its slot";
            floats(w, b->m, 16), floats(w, b->q, 4), floats(w, b->v, 4), floats(w, b->w, 4), floats(w, b->f, 4), floats(w, b->t, 4);
            floats(w, b->mass, 4), floats(w, b->inv, 4), floats(w, b->min, 4), floats(w, b->max, 4), floats(w, b->angDamp, 4);
            floats(w, b->cm, 16), floats(w, b->freeze, 4);
            w.f32(b->linDamp);
            w.u32(b->stamp);
            w.i32(b->index);
            w.i32(b->group);
            w.u32(b->flags);
            w.flag(b->inActive);
            w.u8((uint8_t)b->shape);
            floats(w, b->size, 3), floats(w, b->treeMax, 3);
            w.i32(userIndex(b->user));
            floats(w, b->userForce, 2);
            w.i32(b->rid);
            const int level = o.gridLevel(b);
            if (level < 0) return "a physics body in no cell";
            w.i32(level);
            w.i32(o.gridIndex(b));
        }
        w.u32((uint32_t)o.active_.size());
        for (auto& [addr, b] : o.active_) {
            if (addr != b->addr) return "the physics' active list out of its order";
            w.i32(b->slot);
        }
        std::unordered_map<const Joint*, int32_t> ids;
        std::vector<const Joint*> list = joints(o, ids);
        auto nodeId = [&](const Node* n) -> int32_t {
            if (!n) return -1;
            auto it = ids.find(n->joint);
            if (it == ids.end()) return -2;
            return it->second * 2 + (n == n->joint->node ? 0 : 1);
        };
        w.u32((uint32_t)list.size());
        for (const Joint* j : list) {
            w.i32(j->type);
            w.i32(slotOf(j->b0)), w.i32(slotOf(j->b1));
            w.u32(j->stamp);
            w.i32(j->rows);
            w.flag(j->collidable);
            w.u32(j->tick);
            w.i32(j->count), w.i32(j->used);
            w.f32(j->stiffness);
            floats(w, j->forces, 6), floats(w, j->local0, 16);
            int n = 0;
            const Point* last = nullptr;
            for (const Point* p = j->head; p; p = p->next, n++) {
                if (p->prev != last) return "a contact's points out of their list";
                last = p;
                floats(w, p->pos, 4), floats(w, p->normal, 4);
                w.f32(p->pen), w.f32(p->unused);
                floats(w, p->extra, 4), floats(w, p->t0, 4), floats(w, p->t1, 4);
                w.f32(p->softness), w.f32(p->elasticity);
                floats(w, p->staticFriction, 2), floats(w, p->kineticFriction, 2), floats(w, p->force, 3);
                w.u32(p->flags);
            }
            if (n != j->count || last != j->tail) return "a contact's points out of their list";
        }
        for (const Joint* j : list)
            for (const Node* n : {(const Node*)j->node, (const Node*)j->node->twin}) {
                const int32_t next = nodeId(n->next), prev = nodeId(n->prev);
                if (next < 0 || prev < 0 || n->joint != j || n->other != (n == j->node ? j->b0 : j->b1)) return "a joint's ring out of its bodies";
                w.i32(next), w.i32(prev);
            }
        for (const Body* b : o.slots_) {
            const int32_t ring = b ? nodeId(b->ring) : -1;
            if (ring == -2) return "a joint's ring out of its bodies";
            w.i32(ring);
        }
        for (int level = 0; level < 4; level++)
            for (const GridCell& cell : o.cells_[level]) {
                w.i32(cell.count);
                w.i32(cell.dirty);
                w.i32(cell.cur ? (int32_t)(cell.cur - cell.lists) : -1);
                for (const GridList& l : cell.lists) {
                    w.i32(l.count);
                    int chunks = 0;
                    const GridChunk* last = nullptr;
                    for (const GridChunk* c = l.head; c; c = c->next, chunks++) {
                        if (c->prev != last || c->n < 0 || c->n > 32) return "the physics' grid out of its lists";
                        last = c;
                        w.i32(c->n);
                        for (int i = 0; i < c->n; i++) w.i32(c->b[i]->slot);
                    }
                    if (chunks != l.count || last != l.tail) return "the physics' grid out of its lists";
                }
            }
        return {};
    }

    // back to what the constructor left: no body, no joint, no chunk
    static void clear(World& o) {
        for (Body* b : o.slots_) {
            if (!b) continue;
            while (b->ring) {
                Joint* j = b->ring->joint;
                o.detach(j);
                for (Point* p = j->head; p;) {
                    Point* next = p->next;
                    delete p;
                    p = next;
                }
                delete j;
            }
            delete b;
        }
        o.slots_.clear();
        o.free_.clear();
        o.freeHead_ = 0;
        o.active_.clear();
        o.sphereShapes_.clear();
        o.treeVerts_.clear();
        o.treeFaces_.clear();
        o.treeNodes_.clear();
        for (GridChunk* c : o.chunkAll_) delete c;
        o.chunkAll_.clear();
        o.chunkFree_.clear();
        for (auto& level : o.cells_)
            for (GridCell& cell : level) {
                cell.count = 0;
                cell.dirty = 0;
                cell.cur = nullptr;
                for (GridList& l : cell.lists) {
                    l.count = 0;
                    l.head = l.tail = nullptr;
                }
            }
    }

    static std::string load(Reader& r, World& o, const std::function<void*(int32_t)>& userOf) {
        if (!o.dead_.empty() || !o.doomed_.empty() || o.stepping_) return "the physics is in a step";
        const char* cut = "the state is cut short: the physics";
        {
            // the constructor's part has no setter a script reaches: another one is another build's world
            Writer mine;
            built(mine, o);
            std::vector<uint8_t> saved(mine.b.size());
            r.raw(saved.data(), saved.size());
            if (r.bad) return cut;
            if (saved != mine.b) return "the physics' materials and grid as this build makes them";
        }
        clear(o);
        o.tick_ = r.u32();
        floats(r, o.gravity_, 2);
        o.clearForces_ = r.flag();
        o.dt_ = r.f32(), o.invDt_ = r.f32(), o.maxNormalSpeed_ = r.f32();
        o.nextRid_ = r.i32();
        o.digest = r.u64(), o.digestCount = r.u64();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            SphereShape& s = o.sphereShapes_[r.u32()];
            s.step = r.f32(), s.inv = r.f32(), s.cs = r.f32(), s.sn = r.f32();
            s.refs = r.i32();
        }
        uint32_t n = r.u32();
        if (!r.need((size_t)n * 4)) return cut;
        o.treeVerts_.resize(n);
        floats(r, o.treeVerts_.data(), n);
        n = r.u32();
        if (!r.need((size_t)n * 4)) return cut;
        for (uint32_t i = 0; i < n; i++) o.treeFaces_.push_back(r.i32());
        n = r.u32();
        if (!r.need((size_t)n * 40)) return cut;
        o.treeNodes_.resize(n);
        for (TreeNode& t : o.treeNodes_) {
            floats(r, t.min, 3), floats(r, t.max, 3);
            t.leaf[0] = r.i32(), t.leaf[1] = r.i32(), t.child[0] = r.i32(), t.child[1] = r.i32();
        }
        const uint32_t slots = r.u32();
        if (r.bad || slots > (uint32_t)kBodiesPerPage) return cut;
        o.slots_.assign(slots, nullptr);
        n = r.u32();
        if (!r.need((size_t)n * 4)) return cut;
        for (uint32_t i = 0; i < n; i++) o.free_.push_back(r.i32());
        for (uint32_t i = 0; i < slots && !r.bad; i++) {
            if (!r.flag()) continue;
            Body* b = new Body();
            o.slots_[i] = b;
            b->slot = (int)i;
            b->addr = bodyAddress((int)i);
            floats(r, b->m, 16), floats(r, b->q, 4), floats(r, b->v, 4), floats(r, b->w, 4), floats(r, b->f, 4), floats(r, b->t, 4);
            floats(r, b->mass, 4), floats(r, b->inv, 4), floats(r, b->min, 4), floats(r, b->max, 4), floats(r, b->angDamp, 4);
            floats(r, b->cm, 16), floats(r, b->freeze, 4);
            b->linDamp = r.f32();
            b->stamp = r.u32();
            b->index = r.i32();
            b->group = r.i32();
            b->flags = r.u32();
            b->inActive = r.flag();
            const uint8_t shape = r.u8();
            if (shape > (uint8_t)Shape::Tree) return cut;
            b->shape = (Shape)shape;
            floats(r, b->size, 3), floats(r, b->treeMax, 3);
            b->user = userOf(r.i32());
            floats(r, b->userForce, 2);
            b->rid = r.i32();
            const int32_t level = r.i32(), index = r.i32();
            if (r.bad || level < 0 || level > 3 || index < 0 || (size_t)index >= o.cells_[level].size()) return cut;
            b->cell = &o.cells_[level][(size_t)index];
        }
        auto body = [&](int32_t slot, bool& bad) -> Body* {
            if (slot == -1) return nullptr;
            if (slot < 0 || (uint32_t)slot >= slots || !o.slots_[(size_t)slot]) {
                bad = true;
                return nullptr;
            }
            return o.slots_[(size_t)slot];
        };
        bool bad = false;
        for (uint32_t i = 0, count = r.u32(); i < count && !r.bad; i++) {
            Body* b = body(r.i32(), bad);
            if (!b) return cut;
            o.active_.emplace(b->addr, b);
        }
        std::vector<Joint*> list;
        std::vector<Node*> nodes;
        // the joints hang on nothing until the rings are in: kept here so a cut state leaks none
        auto drop = [&]() {
            for (Joint* j : list) {
                for (Point* p = j->head; p;) {
                    Point* next = p->next;
                    delete p;
                    p = next;
                }
                delete j;
            }
            for (Node* x : nodes) delete x;
            for (Body* b : o.slots_)
                if (b) b->ring = nullptr;
            clear(o);
            return std::string(cut);
        };
        for (uint32_t i = 0, count = r.u32(); i < count && !r.bad; i++) {
            Joint* j = new Joint();
            list.push_back(j);
            j->type = r.i32();
            j->b0 = body(r.i32(), bad), j->b1 = body(r.i32(), bad);
            j->stamp = r.u32();
            j->rows = r.i32();
            j->collidable = r.flag();
            j->tick = r.u32();
            j->count = r.i32(), j->used = r.i32();
            j->stiffness = r.f32();
            floats(r, j->forces, 6), floats(r, j->local0, 16);
            if (bad || !j->b0 || j->count < 0 || !r.need((size_t)j->count * 128)) {
                j->count = 0;
                return drop();
            }
            for (int k = 0; k < j->count; k++) {
                Point* p = new Point();
                p->prev = j->tail;
                if (j->tail) j->tail->next = p;
                else j->head = p;
                j->tail = p;
                floats(r, p->pos, 4), floats(r, p->normal, 4);
                p->pen = r.f32(), p->unused = r.f32();
                floats(r, p->extra, 4), floats(r, p->t0, 4), floats(r, p->t1, 4);
                p->softness = r.f32(), p->elasticity = r.f32();
                floats(r, p->staticFriction, 2), floats(r, p->kineticFriction, 2), floats(r, p->force, 3);
                p->flags = r.u32();
            }
            Node* a = new Node();
            Node* c = new Node();
            nodes.push_back(a), nodes.push_back(c);
            a->twin = c, c->twin = a;
            a->other = j->b0, c->other = j->b1;
            a->joint = c->joint = j;
            j->node = a;
        }
        auto node = [&](int32_t id) -> Node* {
            if (id < 0 || (size_t)id >= nodes.size()) {
                bad = true;
                return nullptr;
            }
            return nodes[(size_t)id];
        };
        for (Node* x : nodes) {
            x->next = node(r.i32());
            x->prev = node(r.i32());
        }
        if (r.bad || bad) return drop();
        for (uint32_t i = 0; i < slots; i++) {
            const int32_t ring = r.i32();
            if (ring == -1) continue;
            Node* head = node(ring);
            if (!o.slots_[i] || !head) return drop();
            o.slots_[i]->ring = head;
        }
        if (r.bad) return drop();
        for (int level = 0; level < 4; level++)
            for (GridCell& cell : o.cells_[level]) {
                cell.count = r.i32();
                cell.dirty = r.i32();
                const int32_t cur = r.i32();
                if (cur < -1 || cur > 2) return cut;
                cell.cur = cur < 0 ? nullptr : &cell.lists[cur];
                for (GridList& l : cell.lists) {
                    l.count = r.i32();
                    if (l.count < 0 || !r.need((size_t)l.count * 4)) return cut;
                    for (int k = 0; k < l.count; k++) {
                        GridChunk* c = new GridChunk;
                        std::memset(c->b, 0, sizeof c->b);
                        o.chunkAll_.push_back(c);
                        c->prev = l.tail;
                        if (l.tail) l.tail->next = c;
                        else l.head = c;
                        l.tail = c;
                        c->n = r.i32();
                        if (c->n < 0 || c->n > 32) {
                            c->n = 0;
                            return cut;
                        }
                        for (int i = 0; i < c->n; i++) {
                            c->b[i] = body(r.i32(), bad);
                            if (!c->b[i]) {
                                c->n = 0;
                                return cut;
                            }
                        }
                    }
                }
            }
        return r.bad ? cut : std::string();
    }
};

}

namespace bloomoo::objects::newton {

using engine::state::StateIo;

std::string worldBusy(const World& w) { return StateIo<World>::busy(w); }

std::string saveWorld(engine::state::Writer& w, const World& world, const std::function<int32_t(const void*)>& userIndex) {
    return StateIo<World>::save(w, world, userIndex);
}

std::string loadWorld(engine::state::Reader& r, World& world, const std::function<void*(int32_t)>& userOf) {
    return StateIo<World>::load(r, world, userOf);
}

Body* bodyAtSlot(World& w, int slot) {
    return StateIo<World>::slot(w, slot);
}

int slotCount(const World& w) { return StateIo<World>::slotCount(w); }

}
