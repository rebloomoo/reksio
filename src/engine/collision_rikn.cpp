#include "engine/collision.h"
#include "objects/freedgfx.h"

namespace bloomoo::engine {

// CCollisionInspector::tick N 0x100b1b00 (RiKN). the outer queue index lives in ECX, which the
// inner loop over the monitored list takes over; after an active queued entry 0x100b1d1e reloads
// ECX from the inner index ([esp+0x1c], where that loop stopped), so the next queued entry looked
// at is the one after it. with the queue no longer than the monitored list the loop ends there:
// later active queued entries keep flag 1 and are not checked. a contact change is told once,
// (1, a, b) or (2, a, b)
void collisionTickRikn(CollisionInspector& ci) {
    ci.tickBegin();
    auto& queue = ci.queue();
    size_t i = 0;
    while (i < queue.size()) {
        CollisionInspector::Monitored* A = queue[i];
        if (ci.skipQueued(A)) {
            i++;
            continue;
        }
        objects::touchFreedGfx(A->gfx, "CCollisionInspector::tick 0x100048c7 (vt 0xe8 of a monitored graphic ~CButton 0x100a3130 deleted)");
        gfx::Rect ra = A->gfx->boundingBox();
        size_t j = 0;
        for (; j < ci.monitored().size(); j++) {
            CollisionInspector::Monitored* B = ci.monitored()[j].get();
            gfx::Drawable* ga = A->gfx;
            gfx::Drawable* gb = B->gfx;
            int code = ci.comparePair(A, ra, B);
            if (code) ci.notify(code, ga, gb);
        }
        A->flags &= ~1u;
        i = j + 1;
    }
    ci.tickEnd();
}

}
