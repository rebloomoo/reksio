// Sekai.dll's waypoint meshes: the node and mesh vectors, the graph build and FindPath's A* (0x10001400)
#include "sekai/num.h"
#include "sekai/fpu.h"
#include "sekai/host.h"
#include "sekai/internal.h"
#include "sekai/sekai.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::riwc::sekai {
BLOOMOO_NUM_BEGIN

using namespace fpu;

// 0x100028c0 Node ctor (the new[] element ctor): enabled, not open or closed, g h f zero, both vectors empty
void fn_100028c0(Node* n) {
    n->enabled = 1;
    n->open = 0;
    n->closed = 0;
    n->g = 0;
    n->h = 0;
    n->f = 0;
    n->nb = {kVtVecPtr, 0, 0, nullptr};
    n->cost = {kVtVecFloat, 0, 0, nullptr};
}

// 0x100020f0 Node dtor: the cost and neighbour arrays
void fn_100020f0(Node* n) {
    n->cost.vtbl = kVtVecFloat;
    delete[] n->cost.data;
    n->nb.vtbl = kVtVecPtr;
    delete[] n->nb.data;
    n->cost.data = nullptr;
    n->nb.data = nullptr;
}

// new[] of nodes with each constructed (0x1003c446 over 0x100028c0), and the eh vector dtor plus delete
// (0x1003c34c over 0x100020f0, then operator delete of the cookie)
Node* newNodes(int32_t n) {
    Node* a = new Node[(size_t)n];
    for (int32_t i = 0; i < n; i++) fn_100028c0(&a[i]);
    return a;
}
void deleteNodes(Node* a) {
    if (!a) return;
    // the cookie holds the count; new[] here keeps it for us, the dtor runs over every element
    delete[] a;
}

// 0x10002610 Node vector-deleting dtor: flag 2 runs the element dtors over the cookie's count, flag 1 deletes
void fn_10002610(Node* a, int32_t count, uint8_t flags) {
    if (flags & 2) {
        for (int32_t i = count - 1; i >= 0; i--) fn_100020f0(&a[i]);
        if (flags & 1) deleteNodes(a);
        return;
    }
    fn_100020f0(a);
    if (flags & 1) delete a;
}

// the element count new[] stored before an array, which 0x1003c34c reads
static int32_t cookie(const IVector<Node>& v) { return v.cap; }

// 0x10001ff0 Node::operator=: deep copy, the neighbour and cost arrays sized by their capacity
Node* fn_10001ff0(Node* d, const Node* s) {
    if (d == s) return d;
    d->pos[0] = s->pos[0];
    d->pos[1] = s->pos[1];
    d->pos[2] = s->pos[2];
    d->tag = s->tag;
    d->open = s->open;
    d->closed = s->closed;
    d->g = s->g;
    d->h = s->h;
    d->f = s->f;
    if (&s->nb != &d->nb) {
        d->nb.count = s->nb.count;
        d->nb.cap = s->nb.cap;
        if (d->nb.cap == 0) {
            d->nb.data = nullptr;
        } else {
            d->nb.data = new Node*[(size_t)d->nb.cap];
            for (int32_t i = 0; i < d->nb.count; i++) d->nb.data[i] = s->nb.data[i];
        }
    }
    if (&s->cost != &d->cost) {
        d->cost.count = s->cost.count;
        d->cost.cap = s->cost.cap;
        if (d->cost.cap == 0) {
            d->cost.data = nullptr;
        } else {
            d->cost.data = new fR[(size_t)d->cost.cap];
            for (int32_t i = 0; i < d->cost.count; i++) d->cost.data[i] = s->cost.data[i];
        }
    }
    d->parent = s->parent;
    d->enabled = s->enabled;
    return d;
}

// 0x10002160 IVector<ptr>::ctor
void fn_10002160(IVector<Node*>* v) { *v = {kVtVecPtr, 0, 0, nullptr}; }

// 0x10002180 IVector<ptr>::dtor. reached, EH only: reached only through the unwind funclets 0x1003c7f0/0x1003c820 (tail jumps):
// runs only when an exception crosses 0x10001c40, which nothing in sekai throws
void fn_10002180(IVector<Node*>* v) {
    v->vtbl = kVtVecPtr;
    delete[] v->data;
    v->data = nullptr;
}

// 0x100021a0 IVector<ptr>::Reserve: grow to n when n >= cap (also the float vector's: same code, the
// node edge costs are 4 bytes too)
template <class T>
static void reserve4(IVector<T>* v, int32_t n) {
    if (v->cap == 0) {
        v->data = new T[(size_t)n];
        v->cap = n;
    } else if (v->cap <= n) {
        T* a = new T[(size_t)n];
        for (int32_t i = 0; i < v->count; i++) a[i] = v->data[i];
        delete[] v->data;
        v->data = a;
        v->cap = n;
    }
}
void fn_100021a0(IVector<Node*>* v, int32_t n) { reserve4(v, n); }
void fn_100021a0(IVector<fR>* v, int32_t n) { reserve4(v, n); }

// the inline "grow 10, then twice" before a push that most callers carry
template <class V, class R>
static void growForPush(V* v, R reserve) {
    if (v->cap == v->count || v->cap == v->count + 1) reserve(v, v->cap == 0 ? 10 : v->cap * 2);
}

// 0x10002220 IVector<ptr> sorted insert: before the first element e with cmp(e, new) == 1; no cmp puts it in
// front; an empty vector takes it as is
void fn_10002220(IVector<Node*>* v, Node* const* item, int32_t (*cmp)(Node* const*, Node* const*)) {
    const int32_t c = v->cap;
    if (c == v->count || c == v->count + 1) {
        if (c == 0) {
            v->data = new Node*[10];
            v->cap = 10;
        } else if (c <= c * 2) {
            Node** a = new Node*[(size_t)c * 2];
            for (int32_t i = 0; i < v->count; i++) a[i] = v->data[i];
            delete[] v->data;
            v->data = a;
            v->cap = c * 2;
        }
    }
    if (v->count == 0) {
        v->data[0] = *item;
        v->count++;
        return;
    }
    if (!cmp) {
        for (int32_t i = v->count - 1; i >= 0; i--) v->data[i + 1] = v->data[i];
        v->data[0] = *item;
        v->count++;
        return;
    }
    for (int32_t k = 0; k < v->count; k++) {
        if (cmp(&v->data[k], item) == 1) {
            for (int32_t i = v->count - 1; i >= k; i--) v->data[i + 1] = v->data[i];
            v->data[k] = *item;
            v->count++;
            return;
        }
    }
    v->data[v->count] = *item;
    v->count++;
}

// 0x10002370 IVector<float>::ctor
void fn_10002370(IVector<fR>* v) { *v = {kVtVecFloat, 0, 0, nullptr}; }
// 0x10002390 IVector<Node>::ctor
void fn_10002390(IVector<Node>* v) { *v = {kVtVecNode, 0, 0, nullptr}; }

// 0x100023b0 IVector<Node>::dtor. reached, EH only: reached only through the unwind funclet 0x1003c7bb (a tail jump) of
// 0x10001c40's eh map; nothing sekai calls throws
void fn_100023b0(IVector<Node>* v) {
    v->vtbl = kVtVecNode;
    if (v->data) {
        fn_10002610(v->data, cookie(*v), 3);
        v->data = nullptr;
    }
}

// 0x100023e0 IVector<Mesh*>::dtor. reached, EH only: reached only through the unwind funclet 0x1003c7b0 (a tail jump)
void fn_100023e0(IVector<Mesh*>* v) {
    v->vtbl = kVtVecMesh;
    delete[] v->data;
    v->data = nullptr;
}

// 0x10002400 IVector<Mesh*>::Push (grow 10, then twice)
void fn_10002400(IVector<Mesh*>* v, Mesh* const* item) {
    const int32_t c = v->cap;
    if (c == v->count || c == v->count + 1) {
        if (c == 0) {
            v->data = new Mesh*[10];
            v->cap = 10;
        } else if (c <= c * 2) {
            Mesh** a = new Mesh*[(size_t)c * 2];
            for (int32_t i = 0; i < v->count; i++) a[i] = v->data[i];
            delete[] v->data;
            v->data = a;
            v->cap = c * 2;
        }
    }
    v->data[v->count] = *item;
    v->count++;
}

// 0x10002960 IVector<Vec3>::Reserve: grow to n when n >= cap
void fn_10002960(IVector<Vec3>* v, int32_t n) {
    if (v->cap == 0) {
        v->data = new Vec3[(size_t)n];
        v->cap = n;
    } else if (v->cap <= n) {
        Vec3* a = new Vec3[(size_t)n];
        for (int32_t i = 0; i < v->count; i++) a[i] = v->data[i];
        delete[] v->data;
        v->data = a;
        v->cap = n;
    }
}

// 0x10002490 IVector<Vec3>::Push
void fn_10002490(IVector<Vec3>* v, const fR* p) {
    growForPush(v, fn_10002960);
    const int32_t i = v->count++;
    fn_10001000(v->data[i].v, p);
}

// 0x100024e0 IVector<Vec3>::Reverse: count/2 swaps
void fn_100024e0(IVector<Vec3>* v) {
    const int32_t half = v->count / 2;
    for (int32_t i = 0; i < half; i++) {
        fR* a = v->data[i].v;
        fR* b = v->data[v->count - i - 1].v;
        const fR t0 = a[0], t1 = a[1], t2 = a[2];
        if (b != a) {
            a[0] = b[0];
            a[1] = b[1];
            a[2] = b[2];
        }
        b[0] = t0;
        b[1] = t1;
        b[2] = t2;
    }
}

// 0x10002560 IVector<ptr> scalar deleting dtor (vtbl 0x1003d0b0 slot 0)
void fn_10002560(IVector<Node*>* v, uint8_t flags) {
    v->vtbl = kVtVecPtr;
    delete[] v->data;
    v->data = nullptr;
    if (flags & 1) delete v;
}
// 0x10002590 IVector<float> scalar deleting dtor (vtbl 0x1003d0b8 slot 0)
void fn_10002590(IVector<fR>* v, uint8_t flags) {
    v->vtbl = kVtVecFloat;
    delete[] v->data;
    v->data = nullptr;
    if (flags & 1) delete v;
}
// 0x100025c0 IVector<Node> scalar deleting dtor (vtbl 0x1003d0ac slot 0)
void fn_100025c0(IVector<Node>* v, uint8_t flags) {
    v->vtbl = kVtVecNode;
    if (v->data) {
        fn_10002610(v->data, cookie(*v), 3);
        v->data = nullptr;
    }
    if (flags & 1) delete v;
}
// 0x10002670 IVector<Mesh*> scalar deleting dtor (vtbl 0x1003d0a8 slot 0)
void fn_10002670(IVector<Mesh*>* v, uint8_t flags) {
    v->vtbl = kVtVecMesh;
    delete[] v->data;
    v->data = nullptr;
    if (flags & 1) delete v;
}

// 0x100026a0: dst[i] = src[i] for n dwords, upwards (the pop's move)
void fn_100026a0(Node** dst, Node* const* src, int32_t n) {
    for (int32_t i = 0; i < n; i++) dst[i] = src[i];
}

// 0x10002900 IVector<ptr>::operator= (here on the float costs): count, cap, an array of cap
void fn_10002900(IVector<fR>* d, const IVector<fR>* s) {
    if (s == d) return;
    d->count = s->count;
    d->cap = s->cap;
    if (d->cap == 0) {
        d->data = nullptr;
    } else {
        d->data = new fR[(size_t)d->cap];
        for (int32_t i = 0; i < d->count; i++) d->data[i] = s->data[i];
    }
}

// 0x100026d0 IVector<Node>::Reserve: a new array of n constructed nodes, the old ones copied deep (the same
// fields as 0x10001ff0) and destroyed
void fn_100026d0(IVector<Node>* v, int32_t n) {
    if (v->cap == 0) {
        v->data = newNodes(n);
    } else {
        if (n < v->cap) return;
        Node* a = newNodes(n);
        Node* old = v->data;
        for (int32_t i = 0; i < v->count; i++) {
            Node* d = &a[i];
            const Node* s = &old[i];
            if (d == s) continue;
            d->pos[0] = s->pos[0];
            d->pos[1] = s->pos[1];
            d->pos[2] = s->pos[2];
            d->tag = s->tag;
            d->open = s->open;
            d->closed = s->closed;
            d->g = s->g;
            d->h = s->h;
            d->f = s->f;
            if (&s->nb != &d->nb) {
                d->nb.count = s->nb.count;
                d->nb.cap = s->nb.cap;
                if (d->nb.cap == 0) {
                    d->nb.data = nullptr;
                } else {
                    d->nb.data = new Node*[(size_t)d->nb.cap];
                    fn_100026a0(d->nb.data, s->nb.data, d->nb.count);
                }
            }
            fn_10002900(&d->cost, &s->cost);
            d->parent = s->parent;
            d->enabled = s->enabled;
        }
        if (old) fn_10002610(old, v->cap, 3);
        v->data = a;
    }
    v->cap = n;
}

// 0x10002a30: calls fn n times (the eh vector iterator's helper shape)
void fn_10002a30(void* a, int32_t size, int32_t n, void (*fn)()) {
    (void)a;
    (void)size;
    for (int32_t i = n - 1; i >= 0; i--) fn();
}

// 0x10001300 C_vt1003d0a4 ctor
MeshSet* fn_10001300(MeshSet* m) {
    m->meshes.cap = 0;
    m->meshes.count = 0;
    m->meshes.data = nullptr;
    m->meshes.vtbl = kVtVecMesh;
    m->loaded = 0;
    m->vtbl = kVtMeshSet;
    return m;
}

// 0x10001340 C_vt1003d0a4 dtor body: every mesh destroyed and deleted, then the array
void fn_10001340(MeshSet* m) {
    m->vtbl = kVtMeshSet;
    for (int32_t i = 0; i < m->meshes.count; i++) {
        Mesh* mesh = m->meshes.data[i];
        if (mesh) {
            mesh->open.vtbl = kVtVecPtr;
            delete[] mesh->open.data;
            mesh->nodes.vtbl = kVtVecNode;
            if (mesh->nodes.data) fn_10002610(mesh->nodes.data, cookie(mesh->nodes), 3);
            delete mesh;
        }
    }
    m->meshes.count = 0;
    m->meshes.vtbl = kVtVecMesh;
    delete[] m->meshes.data;
    m->meshes.data = nullptr;
}

// 0x10001320 C_vt1003d0a4 scalar deleting dtor
MeshSet* fn_10001320(MeshSet* m, uint8_t flags) {
    fn_10001340(m);
    if (flags & 1) delete m;
    return m;
}

// 0x10001a80 the open list's compare: 1 when a.f > b.f, -1 when a.f < b.f or unordered, else 0
int32_t fn_10001a80(Node* const* a, Node* const* b) {
    if (!c0c3((*a)->f, (*b)->f)) return 1;
    if (c0((*a)->f, (*b)->f)) return -1;
    return 0;
}

// 0x10001ac0: no meshes (count 0, the array kept), loaded = 1
void fn_10001ac0(MeshSet* m) {
    m->meshes.count = 0;
    m->loaded = 1;
}

// 0x10001ad0: the enabled node nearest to p. the best distance starts as node 0's even when node 0 is off; node 0
// is taken when enabled, a later enabled node only when strictly nearer (or unordered), so with node 0 off and
// nothing nearer than it the result is null. the best is kept as a float, the candidate unrounded
Node* fn_10001ad0(Mesh* mesh, const fR* p) {
    fR best = (fR)fn_10001090(p, mesh->nodes.data[0].pos);
    Node* r = nullptr;
    for (int32_t i = 0; i < mesh->nodes.count; i++) {
        Node* n = &mesh->nodes.data[i];
        if (!n->enabled) continue;
        if (i == 0) {
            r = mesh->nodes.data;
            continue;
        }
        const dR d = fn_10001090(p, n->pos);
        if (c0(d, best)) {
            best = (fR)d;
            r = n;
        }
    }
    return r;
}

// 0x10001b60: every mesh destroyed (0x10001bb0) and deleted, count 0
void fn_10001b60(MeshSet* m) {
    for (int32_t i = 0; i < m->meshes.count; i++) {
        Mesh* mesh = m->meshes.data[i];
        if (mesh) {
            fn_10001bb0(mesh);
            delete mesh;
        }
    }
    m->meshes.count = 0;
}

// 0x10001bb0 Mesh::dtor
void fn_10001bb0(Mesh* mesh) {
    mesh->open.vtbl = kVtVecPtr;
    delete[] mesh->open.data;
    mesh->open.data = nullptr;
    mesh->nodes.vtbl = kVtVecNode;
    if (mesh->nodes.data) {
        fn_10002610(mesh->nodes.data, cookie(mesh->nodes), 3);
        mesh->nodes.data = nullptr;
    }
}

// the node an edge's index names. the dll only adds index * 0x44 to the array; an index past the array
// would read the heap past it, which no shipped file does
static Node* nodeAt(Mesh* mesh, uint32_t i) {
    if ((int32_t)i < 0 || (int32_t)i >= mesh->nodes.cap) crash("0x10001c40 (an edge index past the node array)");
    return &mesh->nodes.data[i];
}

// 0x10001c40 (ECX = the mesh set): a mesh from the node and edge records. for node i and every edge e: from == i
// with flag 2 links to e.to, else to == i with flag 1 links to e.from; the cost is the float distance
void fn_10001c40(MeshSet* m, uint32_t id, IVector<Node16>* nodes, IVector<Edge>* edges) {
    // the stack node every record goes through: enabled, not open, g h f zero, its parent never set
    Node tmp;
    tmp.enabled = 1;
    tmp.open = 0;
    tmp.closed = 0;
    tmp.g = tmp.h = tmp.f = 0;
    fn_10002160(&tmp.nb);
    fn_10002370(&tmp.cost);
    Mesh* mesh = new Mesh;
    mesh->id = 0;
    fn_10002390(&mesh->nodes);
    fn_10002160(&mesh->open);
    mesh->id = id;
    for (int32_t i = 0; i < nodes->count; i++) {
        const Node16* r = &nodes->data[i];
        fn_10001000(tmp.pos, r->pos);
        tmp.tag = r->tag;
        tmp.open = 0;
        const int32_t c = mesh->nodes.cap;
        if (c == mesh->nodes.count || c == mesh->nodes.count + 1) fn_100026d0(&mesh->nodes, c == 0 ? 10 : c * 2);
        const int32_t k = mesh->nodes.count++;
        fn_10001ff0(&mesh->nodes.data[k], &tmp);
    }
    for (int32_t i = 0; i < mesh->nodes.count; i++) {
        for (int32_t k = 0; k < edges->count; k++) {
            const Edge* e = &edges->data[k];
            Node* self = &mesh->nodes.data[i];
            Node* other;
            if (e->from == (uint32_t)i && (e->flags & 2)) {
                other = nodeAt(mesh, e->to);
            } else if (e->to == (uint32_t)i && (e->flags & 1)) {
                other = nodeAt(mesh, e->from);
            } else {
                continue;
            }
            growForPush(&self->nb, [](IVector<Node*>* v, int32_t n) { fn_100021a0(v, n); });
            self->nb.data[self->nb.count++] = other;
            const fR cost = (fR)fn_10001090(other->pos, self->pos);
            growForPush(&self->cost, [](IVector<fR>* v, int32_t n) { fn_100021a0(v, n); });
            self->cost.data[self->cost.count++] = cost;
        }
    }
    // the open list reserved for every node
    const int32_t n = mesh->nodes.count;
    if (mesh->open.cap == 0) {
        mesh->open.data = new Node*[(size_t)n];
        mesh->open.cap = n;
    } else if (n >= mesh->open.cap) {
        Node** a = new Node*[(size_t)n];
        fn_100026a0(a, mesh->open.data, mesh->open.count);
        delete[] mesh->open.data;
        mesh->open.data = a;
        mesh->open.cap = n;
    }
    fn_10002400(&m->meshes, &mesh);
    m->loaded = 1;
    fn_100020f0(&tmp);
}

// the path's push where the code inlines it: grow 10, then twice, then copy the point in
static void pushPoint(IVector<Vec3>* path, const fR* p) {
    growForPush(path, fn_10002960);
    const int32_t i = path->count++;
    fn_10001000(path->data[i].v, p);
}

// (1 - dot(normalize(goal - n), 0)) as a float: the "direction" the dot product takes is the zero vector
// 0x100014a3..0x100014bb leave on the stack, so this is 1.0 unless the direction is a nan
static fR headingTerm(const fR* goal, const fR* n, const fR* zero) {
    fR dir[3];
    fn_100019a0(goal, dir, n);
    fn_100019d0(dir, dir);
    const dR dot = add(add(mul(dir[2], zero[2]), mul(dir[1], zero[1])), mul(dir[0], zero[0]));
    return (fR)sub(1.0f, dot);
}

// 0x10001400 FindPath's A* over one mesh (thiscall on the mesh set, ret 0x18). al = 1 found, 0 failed
uint8_t fn_10001400(MeshSet* m, uint32_t meshId, const fR* from, const fR* to, IVector<Vec3>* path,
                    fR* cost, uint8_t appendGoal) {
    if (!m->loaded) return 0;
    if (m->meshes.count == 0) return 0;
    int32_t i = m->meshes.count - 1;
    while (m->meshes.data[i]->id != meshId) {
        if (--i < 0) return 0;
    }
    Mesh* mesh = m->meshes.data[i];
    if (!mesh) return 0;
    Node* start = fn_10001ad0(mesh, from);
    Node* goal = fn_10001ad0(mesh, to);
    if (!start || !goal) return 0;
    if (cost) *cost = 0.0f;
    fR zero[3] = {0, 0, 0};
    fn_10001000(zero, zero);
    path->count = 0;
    if (c3(start->pos[0], goal->pos[0]) && c3(start->pos[1], goal->pos[1]) && c3(start->pos[2], goal->pos[2])) return 1;

    // a neighbour of start that is the goal: the goal alone, plus `to`
    for (int32_t k = 0; k < start->nb.count; k++) {
        if (start->nb.data[k] != goal || !goal->enabled) continue;
        // this push grows only from a capacity of 0 or 1
        if (path->cap == 0) fn_10002960(path, 10);
        else if (path->cap == 1) fn_10002960(path, 2);
        if (path->count >= path->cap) crash("0x10001400 (the shortcut's push past the path's capacity)");
        const int32_t j = path->count++;
        fn_10001000(path->data[j].v, goal->pos);
        if (cost) *cost = (fR)add(start->cost.data[k], *cost);
        if (c3(goal->pos[0], to[0]) && c3(goal->pos[1], to[1]) && c3(goal->pos[2], to[2])) return 1;
        if (appendGoal) pushPoint(path, to);
        return 1;
    }

    for (int32_t n = 0; n < mesh->nodes.count; n++) {
        mesh->nodes.data[n].open = 0;
        mesh->nodes.data[n].closed = 0;
    }
    mesh->open.count = 0;
    start->parent = nullptr;
    start->closed = 0;
    start->g = 0;
    start->h = 0;
    start->open = 1;
    {
        const fR t = headingTerm(goal->pos, start->pos, zero);
        start->f = (fR)add(mul(t, 10.0f), fn_10001090(start->pos, goal->pos));
    }
    growForPush(&mesh->open, [](IVector<Node*>* v, int32_t n) { fn_100021a0(v, n); });
    mesh->open.data[mesh->open.count++] = start;
    Node* cur = mesh->open.data[0];
    fn_100026a0(mesh->open.data, mesh->open.data + 1, mesh->open.count - 1);
    mesh->open.count--;
    cur->open = 0;

    while (cur != goal) {
        for (int32_t k = 0; k < cur->nb.count; k++) {
            Node* nb = cur->nb.data[k];
            if (!cur->enabled) continue;
            Node* par = cur->parent;
            if (par && c3(par->pos[0], nb->pos[0]) && c3(par->pos[1], nb->pos[1]) && c3(par->pos[2], nb->pos[2]))
                continue;
            const dR g2 = add(cur->cost.data[k], cur->g);
            if ((nb->closed || nb->open) && !c0(g2, nb->g)) continue;
            nb->parent = cur;
            nb->g = (fR)g2;
            const fR t = headingTerm(goal->pos, nb->pos, zero);
            nb->h = (fR)add(mul(t, 10.0f), fn_10001090(nb->pos, goal->pos));
            nb->f = (fR)add(nb->h, nb->g);
            if (nb->closed) nb->closed = 0;
            if (!nb->open) {
                nb->open = 1;
                nb->closed = 0;
                fn_10002220(&mesh->open, &nb, fn_10001a80);
            }
        }
        cur->closed = 1;
        if (mesh->open.count == 0) {
            if (appendGoal) pushPoint(path, to);
            return 0;
        }
        cur = mesh->open.data[0];
        fn_100026a0(mesh->open.data, mesh->open.data + 1, mesh->open.count - 1);
        mesh->open.count--;
        cur->open = 0;
    }
    if (!(c3(goal->pos[0], to[0]) && c3(goal->pos[1], to[1]) && c3(goal->pos[2], to[2])) && appendGoal)
        pushPoint(path, to);
    for (Node* n = cur; n; n = n->parent) fn_10002490(path, n->pos);
    fn_100024e0(path);
    return 1;
}

BLOOMOO_NUM_END
}
