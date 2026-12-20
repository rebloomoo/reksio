#include "engine/collision.h"

#include "engine/game.h"
#include "objects/freedgfx.h"

#include <algorithm>

namespace bloomoo::engine {

// CCollisionInspector::addNotifier 0x10003a26: once
// (a freed entry never matches: the dll compares the stale pointer, which only a new object at
// the same address would equal)
void CollisionInspector::addNotifier(CollisionObserver* o) {
    for (auto& n : notifiers_)
        if (!n.freed && n.o == o) return;
    notifiers_.push_back({o, false});
}

// removeNotifier 0x100057d1
void CollisionInspector::removeNotifier(CollisionObserver* o) {
    auto it = std::find_if(notifiers_.begin(), notifiers_.end(), [o](const Notifier& n) { return !n.freed && n.o == o; });
    if (it != notifiers_.end()) notifiers_.erase(it);
}

void CollisionInspector::observerFreed(const CollisionObserver* o) {
    for (auto& n : notifiers_)
        if (!n.freed && n.o == o) {
            n.o = nullptr;
            n.freed = true;
        }
}

size_t CollisionInspector::freedNotifiers() const {
    return (size_t)std::count_if(notifiers_.begin(), notifiers_.end(), [](const Notifier& n) { return n.freed; });
}

size_t CollisionInspector::freedMonitored() const {
    return (size_t)std::count_if(monitored_.begin(), monitored_.end(), [](auto& m) { return m->freed; });
}

bool CollisionInspector::skipQueued(const Monitored* A) const {
    if (!A->active) return true;
    if (!A->freed) return false;
    // the outer loop's vt 0xe8 (N 0x100b1b55, W 0x100b2538, riwc tick 0x10017d00) on freed memory
    if (objects::strictMode()) objects::strictCrash("CCollisionInspector::tick 0x100b1b00 (vt 0xe8 of a deleted monitored object)");
    return true;
}

// find 0x100069bf
CollisionInspector::Monitored* CollisionInspector::find(const gfx::Drawable* g) {
    for (auto& m : monitored_)
        if (!m->freed && m->gfx == g) return m.get();
    return nullptr;
}

// addMonitoredObject 0x10002dc9: a known object only becomes active again (its alpha choice
// stays), a new one is appended; neither is queued
// ric's 0x100179d0 takes no alpha choice: +8 is 1 for a new entry and set to 1 again for a known one, so every
// contact goes through checkAlphaCollision (collisionAlphaAlways)
void CollisionInspector::addMonitoredObject(gfx::Drawable* g, bool alpha) {
    const bool always = game().collisionAlphaAlways;
    if (Monitored* m = find(g)) {
        if (always) m->alpha = true;
        // riu 0x10014260: a known entry's +4 = the alpha choice given now
        if (game().collisionOnMove) m->alpha = alpha;
        m->active = true;
        return;
    }
    auto m = std::make_unique<Monitored>();
    m->gfx = g;
    m->alpha = always || alpha;
    monitored_.push_back(std::move(m));
}

// removeMonitoredObject 0x10005e34: inactive, the next tick drops it if it is queued
void CollisionInspector::removeMonitoredObject(gfx::Drawable* g) {
    Monitored* m = find(g);
    if (!m) return;
    // riu 0x100142c0: out of the list (vt 0x38) and operator delete at once
    if (game().collisionOnMove) {
        auto owned = takeMonitored(m);
        if (moveDepth > 0) removedDuringMove.push_back(std::move(owned));
        return;
    }
    m->active = false;
}

std::unique_ptr<CollisionInspector::Monitored> CollisionInspector::takeMonitored(const Monitored* m) {
    auto it = std::find_if(monitored_.begin(), monitored_.end(), [m](auto& p) { return p.get() == m; });
    if (it == monitored_.end()) return nullptr;
    auto owned = std::move(*it);
    monitored_.erase(it);
    return owned;
}

// onPositionChanged 0x10001c12: queued once (flag 1), inactive entries too
void CollisionInspector::onPositionChanged(gfx::Drawable* g) {
    // riu 0x10014320: the check at once (collision_riu.cpp)
    if (auto f = game().collisionOnMove) return f(*this, g);
    Monitored* m = find(g);
    if (!m || (m->flags & 1)) return;
    m->flags |= 1;
    dirty_.push_back(m);
}

// notify 0x10002da6
// (N 0x100b1530, W 0x100b1f10, riwc 0x100178b0): every entry, the count read again each time; a
// freed observer is a call through freed memory (strictCrash under strict, skipped by default)
void CollisionInspector::notify(int code, gfx::Drawable* a, gfx::Drawable* b) {
    for (size_t i = 0; i < notifiers_.size(); i++) {
        if (code != 1 && code != 2) continue;
        if (notifiers_[i].freed) {
            if (objects::strictMode()) objects::strictCrash("CCollisionInspector::notify 0x100b1530 (vt 0 / 4 of a deleted CCollisionObserver)");
            continue;
        }
        if (code == 1) notifiers_[i].o->onCollision(a, b);
        else notifiers_[i].o->onCollisionFinished(a, b);
    }
}

static bool has(const std::vector<gfx::Drawable*>& v, const gfx::Drawable* g) {
    return std::find(v.begin(), v.end(), g) != v.end();
}

static void drop(std::vector<gfx::Drawable*>& v, const gfx::Drawable* g) {
    auto it = std::find(v.begin(), v.end(), g);
    if (it != v.end()) v.erase(it);
}

// CXRect::Common 0x10004efd (riu 0x10089c50, the same)
gfx::Rect rectCommon(const gfx::Rect& a, const gfx::Rect& b) {
    gfx::Rect r{std::max(a.x0, b.x0), std::max(a.y0, b.y0), std::min(a.x1, b.x1), std::min(a.y1, b.y1)};
    if (r.x0 > r.x1 || r.y0 > r.y1) return {};
    return r;
}

// checkAlphaCollision 0x10003620: eight points of A's rect (corners and edge middles, from
// A's Width/Height) against B's alpha inside B's rect, row stride B's Width. B without an
// alpha plane (or compressed, +0xc4) never collides
bool CollisionInspector::checkAlphaCollision(gfx::Drawable* a, const gfx::Rect& ra, gfx::Drawable* b,
                                             const gfx::Rect& rb) {
    const uint8_t* alpha = b->gfxAlpha();
    if (!alpha) return false;
    int x = ra.x0, y = ra.y0;
    int wa = a->gfxWidth(), ha = a->gfxHeight();
    int wb = b->gfxWidth();
    auto at = [&](int px, int py) {
        if (!rb.contains(px, py)) return false;
        return alpha[(py - rb.y0) * wb - rb.x0 + px] != 0;
    };
    int hw = wa / 2, hh = ha / 2;
    return at(x, y) || at(x + hw, y) || at(x + wa - 1, y) || at(x + wa - 1, y + hh) ||
           at(x + wa - 1, y + ha - 1) || at(x + hw, y + ha - 1) || at(x, y + ha - 1) || at(x, y + hh);
}

// tick 0x100048c7 (N 0x100b1b00, W 0x100b24e0): every queued active object against every
// other active one, then the queued inactive ones dropped. how far the queue is walked and how
// often a new contact is told differ: collision_rikn.cpp, collision_rikwa.cpp
void CollisionInspector::tick() { game().collisionTick(*this); }

// the inner loop's body (N 0x100b1b72..0x100b1d03, W 0x100b2560..0x100b26fe, the same but for
// the notify calls): B inactive or A's own object is skipped; the boxes (vtable 0xe8) are cut
// with Common, a hit is a non zero width and height and, with A's alpha flag, the alpha test;
// when A's list (vtable 0x4c contains) disagrees, a hit adds each to the other's list where it
// is missing, an end removes both (vtable 0x40)
int CollisionInspector::comparePair(Monitored* A, const gfx::Rect& ra, Monitored* B) {
    gfx::Drawable* ga = A->gfx;
    gfx::Drawable* gb = B->gfx;
    if (!B->active || ga == gb) return 0;
    if (B->freed) {
        // the inner loop's vt 0xe8 of B (N 0x100b1b9b, W 0x100b258b) on freed memory
        if (objects::strictMode()) objects::strictCrash("CCollisionInspector::tick 0x100b1b00 (vt 0xe8 of a deleted monitored object)");
        return 0;
    }
    if (A->freed) {
        // A deleted by a handler of this tick: the loop goes on with its pointer and box; only the
        // alpha test (checkAlphaCollision vt 0x2c, A's Width / Height) reads it. the guard (and a
        // contact without the alpha test, whose notify would hand the observers the stale pointer)
        // checks nothing more
        if (A->alpha && objects::strictMode()) {
            gfx::Rect c = rectCommon(ra, gb->boundingBox());
            if (c.x1 - c.x0 != 0 && c.y1 - c.y0 != 0)
                objects::strictCrash("CCollisionInspector::checkAlphaCollision 0x100b1790 (a deleted monitored object)");
        }
        return 0;
    }
    if (!gb || !ga) return 0;
    objects::touchFreedGfx(gb, "CCollisionInspector::tick 0x100b1b00 (vt 0xe8 of a monitored graphic ~CButton 0x100a3130 deleted)");
    gfx::Rect rb = gb->boundingBox();
    gfx::Rect c = rectCommon(ra, rb);
    bool hit = false;
    if (c.x1 - c.x0 != 0 && c.y1 - c.y0 != 0) hit = !A->alpha || checkAlphaCollision(ga, ra, gb, rb);
    if (has(A->with, gb) == hit) return 0;
    if (hit) {
        if (!has(A->with, gb)) A->with.push_back(gb);
        if (!has(B->with, ga)) B->with.push_back(ga);
        return 1;
    }
    drop(A->with, gb);
    drop(B->with, ga);
    return 2;
}

// N 0x100b1d41, W 0x100b2740: the queue count read again each time
void CollisionInspector::tickEnd() {
    for (size_t i = 0; i < dirty_.size(); i++) {
        Monitored* m = dirty_[i];
        if (m->active) continue;
        auto it = std::find_if(monitored_.begin(), monitored_.end(), [m](auto& p) { return p.get() == m; });
        if (it != monitored_.end()) monitored_.erase(it);
    }
    dirty_.clear();
    ticking_ = false;
}

// the entry keeps its place, its active flag and its place in the queue, as the dll's does; only
// the contact lists of the others let go of the pointer (the dll's stale one is only compared)
void CollisionInspector::forget(const gfx::Drawable* g) {
    if (!g) return;
    for (auto& o : monitored_) drop(o->with, g);
    if (Monitored* m = find(g)) {
        m->freed = true;
        m->gfx = nullptr;
    }
}

// CCollisionInspector::tick riwc 0x10017d00 / ric 0x10017e40 (the same code; ric inlines riwc's helpers 0x10017660 /
// 0x10017670 / 0x100176a0 / 0x100176d0 and clears the queue through vt 0x50, riwc's 0x54, one slot lower). the outer
// queue index ([esp+0x1c]) and the inner one ([esp+0x18]) are kept apart, as in RiKwA, so every queued entry is
// checked; a contact change is told once, (1, a, b) at 0x10017e83 or (2, a, b) at 0x10017e9f, as in RiKN. the
// entries are added to each other's lists only where missing (0x10017670) and taken out (0x100176a0), comparePair
void collisionTickRiwc(CollisionInspector& ci) {
    ci.tickBegin();
    auto& queue = ci.queue();
    for (size_t i = 0; i < queue.size(); i++) {
        CollisionInspector::Monitored* A = queue[i];
        if (ci.skipQueued(A)) continue;
        gfx::Rect ra = A->gfx->boundingBox();
        for (size_t j = 0; j < ci.monitored().size(); j++) {
            CollisionInspector::Monitored* B = ci.monitored()[j].get();
            gfx::Drawable* ga = A->gfx;
            gfx::Drawable* gb = B->gfx;
            int code = ci.comparePair(A, ra, B);
            if (code) ci.notify(code, ga, gb);
        }
        // 0x100176d0: +0xc &= ~1
        A->flags &= ~1u;
    }
    ci.tickEnd();
}

}
