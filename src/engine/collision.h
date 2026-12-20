#pragma once
// CCollisionInspector (CWindow+0x4c): monitored graphics objects, checked once per CWindow::Tick
// when one of them moved
#include "engine/state/io.h"
#include "gfx/canvas.h"

#include <algorithm>
#include <memory>
#include <vector>

namespace bloomoo::engine {

// CCollisionObserver vtable: onCollision (0), onCollisionFinished (4)
class CollisionObserver {
public:
    virtual ~CollisionObserver() = default;
    virtual void onCollision(gfx::Drawable* a, gfx::Drawable* b) = 0;
    virtual void onCollisionFinished(gfx::Drawable* a, gfx::Drawable* b) = 0;
};

class CollisionInspector {
public:
    // CMonitoredObject (FUN_100b1150): gfx +4, alpha test +8, flags +0xc (1 = queued),
    // the objects it touches +0x10, active +0x14
    struct Monitored {
        gfx::Drawable* gfx = nullptr;
        bool alpha = false;
        uint32_t flags = 0;
        std::vector<gfx::Drawable*> with;
        bool active = true;
        // the object was deleted while listed: ~CGraphicsObject N 0x100bd960 / W 0x100bdd60 / riwc
        // 0x1002d380 does not tell the inspector, so the entry keeps its pointer (and +0x14) until a
        // tick drops it queued and inactive. gfx is null here, the entry stays where it was
        bool freed = false;
        // riu's CMonitoredObject +5: the object is in a contact (onPositionChanged 0x10014320 sets and clears it)
        bool colliding = false;
        // N 0x100b1240 / W 0x100b1c20: +0x10's contains (CXVector vt 0x4c), when false its add
        // (vt 0x2c). the tick does the same inline (comparePair). unreachable in RiKN/RiKwA: no
        // reference at all. the dtor N 0x100b1200 / W 0x100b1be0 deletes +0x10 (vt 0 (1)): memory
        // only, the port's destructor frees the same
        void addWith(gfx::Drawable* g) {
            if (std::find(with.begin(), with.end(), g) == with.end()) with.push_back(g);
        }
    };

    // CCollisionInspector::addNotifier 0x10003a26 / removeNotifier 0x100057d1
    void addNotifier(CollisionObserver* o);
    void removeNotifier(CollisionObserver* o);
    // addMonitoredObject 0x10002dc9 / removeMonitoredObject 0x10005e34 / find 0x100069bf
    void addMonitoredObject(gfx::Drawable* g, bool alpha);
    void removeMonitoredObject(gfx::Drawable* g);
    Monitored* find(const gfx::Drawable* g);
    // onPositionChanged 0x10001c12
    void onPositionChanged(gfx::Drawable* g);
    // tick 0x100048c7: the running game's (collision_<game>.cpp), N and W differ
    void tick();

    // the pieces both games' tick share. one pair of the inner loop: B skipped (inactive, A
    // itself), else the boxes' Common, the alpha test, the two lists updated on a change;
    // 0 nothing changed, 1 a new contact, 2 a contact ended
    int comparePair(Monitored* A, const gfx::Rect& ra, Monitored* B);
    // notify 0x10002da6: 1 onCollision, 2 onCollisionFinished, every observer
    void notify(int code, gfx::Drawable* a, gfx::Drawable* b);
    // the start, and the end: queued inactive entries leave the monitored list and are
    // deleted, the queue is emptied (vtable 0x54)
    void tickBegin() { ticking_ = true; }
    void tickEnd();
    std::vector<Monitored*>& queue() { return dirty_; }
    // checkAlphaCollision 0x10003620
    bool checkAlphaCollision(gfx::Drawable* a, const gfx::Rect& ra, gfx::Drawable* b, const gfx::Rect& rb);

    // a monitored object deleted: its entry stays, marked freed (the dll's pointer to freed
    // memory); other entries' contact lists drop it
    void forget(const gfx::Drawable* g);
    // an observer deleted while it is still a notifier (~CMC_Animo N 0x1002dba0, ~CMC_Image
    // N 0x100623f0, ~CMC_VirtualGraphicsObject N 0x100a10e0 and their W / riwc twins never call
    // removeNotifier): its place in +0x14 stays, marked freed
    void observerFreed(const CollisionObserver* o);
    // a queued entry the tick does not check: inactive, or freed (the dll's vt 0xe8 of freed
    // memory: strictCrash under strict, skipped by default)
    bool skipQueued(const Monitored* A) const;
    // for the tests: notifiers listed / of them freed, monitored entries freed
    size_t notifierCount() const { return notifiers_.size(); }
    size_t freedNotifiers() const;
    size_t freedMonitored() const;

    const std::vector<std::unique_ptr<Monitored>>& monitored() const { return monitored_; }

    // riu (collision_riu.cpp): removeMonitoredObject 0x100142c0 takes the entry out and deletes it at once. an
    // onPositionChanged under way (a handler of its notify removed one) still holds it: it waits here until the
    // outermost one returns. moveDepth counts the nested onPositionChanged calls
    int moveDepth = 0;
    std::vector<std::unique_ptr<Monitored>> removedDuringMove;
    std::unique_ptr<Monitored> takeMonitored(const Monitored* m);

private:
    template <class T>
    friend struct state::StateIo;
    std::vector<std::unique_ptr<Monitored>> monitored_;  // +0x10
    // +0x14; freed: the observer was deleted while listed (o is null then)
    struct Notifier {
        CollisionObserver* o;
        bool freed;
    };
    std::vector<Notifier> notifiers_;
    std::vector<Monitored*> dirty_;                      // +0x18
    bool ticking_ = false;
};

// CXRect::Common: the overlap of two boxes, all 0 when they do not meet (collision.cpp)
gfx::Rect rectCommon(const gfx::Rect& a, const gfx::Rect& b);

// tick of riwc 0x10017d00 and ric 0x10017e40 (collision.cpp)
void collisionTickRiwc(CollisionInspector& ci);

}
