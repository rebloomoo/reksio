// riu's CCollisionInspector (PIKLIB71, decompile and listing read with rea ghidra): no tick (CCollisionInspector::tick
// is not in PIKLIB71, CWindow::Tick 0x100a3c10 calls none); a CMonitoredObject is 8 bytes (+0 the graphic, +4 the
// alpha choice, +5 in a contact), the notifiers +0x10. onPositionChanged 0x10014320 does the whole check when an
// object moves:
//   the moved object's box (vt 0x80) first, then find 0x100141c0; not monitored: nothing. then every entry of +0xc
//   (the count read again each round) but the moved object's own: its box (vt 0x80), CXRect::Common 0x10089c50 of the
//   two. an empty overlap (width or height 0): the entry's +5 set means notify(2, moved, it) 0x10014200 and +5 = 0.
//   an overlap with +5 set: nothing; with +5 clear and the entry's own +4 clear: +5 = 1, notify(1, moved, it). with
//   +4 set the two alpha planes (+0x9c, rows of Width vt 0x68, from each one's position vt 0x7c) are walked over the
//   overlap, x outer and y inner, and the first point where both bytes are greater than 0 as signed chars (1 .. 0x7f)
//   sets +5, notifies (1, moved, it) and returns from onPositionChanged at once: the entries after it are not looked
//   at. no point: nothing.
// the flag is the other entry's, not the pair's: an entry touching two objects is told once, and a contact that ends
// with one of them clears it for both. the moved object's own +5 is never read
// risp's (PIKLib61, read with rea ghidra, the listing of onPositionChanged 0x100135e0 too) is the same code with
// CXRect a CXObject: the box vt 0x78, the position vt 0x74, Width vt 0x64, the alpha plane +0xbc; the overlap test is
// CXRect::IsEmpty 0x1004b230 (Width 0x1004af80 or Height 0x1004af90 zero) of CXRect::Common 0x1004b350 (riu's inline
// compares), the walk asks Width / Height each round (the same values). find 0x10013480, notify 0x100134c0 (+0x1c the
// notifiers), addMonitoredObject 0x10013520 and removeMonitoredObject 0x10013580 are riu's 0x100141c0 / 0x10014200 /
// 0x10014260 / 0x100142c0 with the list reads through its vt (0x54, 0x5c) instead of inline
#include "engine/collision.h"
#include "engine/game.h"
#include "engine/game_core_riu.h"
#include "objects/behaviour.h"

namespace bloomoo::engine {

namespace {

// the alpha walk, 0x100144a1 .. 0x10014558: true at the first point both planes hold a byte > 0 (signed)
// the bytes are what the objects' alpha pointers hold (riu +0x9c, risp +0xbc: Drawable::gfxAlphaBytes): for an
// animo whose current frame is kept rle packed its stream, indexed as if it were the plane (risp's 21most: PAJAK1
// against REKSIO at pass 657 reads 0x03 and 0x62 there). an index past the stream reads the heap behind its block,
// which does not fault: such a byte counts as set (1) here, whatever the heap held: 21most's hits at passes 656 and
// 896 come from such bytes (the spider's 2554 byte stream read near 11000) and come out the original's so; 0 leaves
// them out. the packed bytes are strict mode's only (gfxAlphaBytes); the default walks the decoded planes as before
bool alphaOverlapRiu(gfx::Drawable* a, gfx::Drawable* b, const gfx::Rect& c) {
    size_t na = 0, nb = 0;
    const uint8_t* pa = a->gfxAlphaBytes(na);
    const uint8_t* pb = b->gfxAlphaBytes(nb);
    if (!pa || !pb) {
        // a null +0x9c is read at its offset in the dll: a fault for any overlap
        if (objects::strictMode()) objects::strictCrash("CCollisionInspector::onPositionChanged 0x10014320 (no alpha plane)");
        return false;
    }
    const gfx::Rect ra = a->boundingBox(), rb = b->boundingBox();
    const int wa = a->gfxWidth(), wb = b->gfxWidth();
    for (int x = 0; x < c.x1 - c.x0; x++)
        for (int y = 0; y < c.y1 - c.y0; y++) {
            const int ia = (c.y0 + y - ra.y0) * wa - ra.x0 + c.x0 + x;
            const int ib = (c.y0 + y - rb.y0) * wb - rb.x0 + c.x0 + x;
            const bool outA = ia < 0 || (size_t)ia >= na, outB = ib < 0 || (size_t)ib >= nb;
            const int8_t va = outA ? 1 : (int8_t)pa[ia], vb = outB ? 1 : (int8_t)pb[ib];
            if (va > 0 && vb > 0) return true;
        }
    return false;
}

}

void collisionOnMoveRiu(CollisionInspector& ci, gfx::Drawable* moved) {
    if (!moved) return;
    const gfx::Rect ra = moved->boundingBox();
    if (!ci.find(moved)) return;
    ci.moveDepth++;
    struct Done {
        CollisionInspector& ci;
        ~Done() {
            if (--ci.moveDepth == 0) ci.removedDuringMove.clear();
        }
    } done{ci};
    for (size_t i = 0; i < ci.monitored().size(); i++) {
        CollisionInspector::Monitored* e = ci.monitored()[i].get();
        if (e->freed) {
            // a graphic deleted while monitored: its vt 0x80 on freed memory
            if (objects::strictMode()) objects::strictCrash("CCollisionInspector::onPositionChanged 0x10014320 (vt 0x80 of a deleted graphic)");
            continue;
        }
        gfx::Drawable* other = e->gfx;
        if (other == moved || !other) continue;
        const gfx::Rect c = rectCommon(ra, other->boundingBox());
        if (c.x1 - c.x0 == 0 || c.y1 - c.y0 == 0) {
            if (e->colliding) {
                ci.notify(2, moved, other);
                // written after the call, also when a handler deleted the entry (removedDuringMove holds it)
                e->colliding = false;
            }
            continue;
        }
            if (e->colliding) continue;
        if (!e->alpha) {
            e->colliding = true;
            ci.notify(1, moved, other);
            continue;
        }
        if (alphaOverlapRiu(moved, other, c)) {
            e->colliding = true;
            ci.notify(1, moved, other);
            return;
        }
    }
}

}
