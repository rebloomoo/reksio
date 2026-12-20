#include "engine/collision.h"
#include "objects/freedgfx.h"

namespace bloomoo::engine {

// CCollisionInspector::tick W 0x100b24e0 (RiKwA). the outer index is kept in [esp+0x20] and
// restored after the inner loop (0x100b2715), so every queued entry is checked. a new contact is
// told twice, (1, a, b) at 0x100b26bb then (1, b, a) at 0x100b26c3, so the other object's
// observers hear of it as well; its end once, (2, a, b) at 0x100b26df
void collisionTickRikwa(CollisionInspector& ci) {
    ci.tickBegin();
    auto& queue = ci.queue();
    for (size_t i = 0; i < queue.size(); i++) {
        CollisionInspector::Monitored* A = queue[i];
        if (ci.skipQueued(A)) continue;
        objects::touchFreedGfx(A->gfx, "CCollisionInspector::tick 0x100048c7 (vt 0xe8 of a monitored graphic ~CButton 0x100a3130 deleted)");
        gfx::Rect ra = A->gfx->boundingBox();
        for (size_t j = 0; j < ci.monitored().size(); j++) {
            CollisionInspector::Monitored* B = ci.monitored()[j].get();
            gfx::Drawable* ga = A->gfx;
            gfx::Drawable* gb = B->gfx;
            int code = ci.comparePair(A, ra, B);
            if (code == 1) {
                ci.notify(1, ga, gb);
                ci.notify(1, gb, ga);
            } else if (code == 2) {
                ci.notify(2, ga, gb);
            }
        }
        A->flags &= ~1u;
    }
    ci.tickEnd();
}

}
