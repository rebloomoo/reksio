#include "objects/grbuffer.h"

#include "engine/engine.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/canvasobj.h"
#include "objects/container.h"
#include "objects/image.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <algorithm>

namespace bloomoo::objects {

// CMC_GrBuffer::CMC_GrBuffer(container, element) 0x10003904: SOURCE and DESTINY names, 1000
// empty slots; the objects are looked up in init
GrBuffer::GrBuffer(Container* c, const script::CnvElement* e) : GfxScriptObject(c, e ? e->name : "", TGrBuffer) {
    if (!e) return;
    sourceName = e->get("SOURCE");
    destinyName = e->get("DESTINY");
    initHandlers(c, e);
}

void GrBuffer::init() {
    source_ = gfxObject(container_, sourceName);
    destiny_ = destinyName == "BACKGROUND" ? nullptr : gfxObject(container_, destinyName);
}

gfx::Drawable* GrBuffer::src() {
    if (source_ && gfxObject(container_, sourceName) != source_) source_ = nullptr;
    return source_;
}

// DESTINY=BACKGROUND is CRefreshScreen::getBackgroundIfc 0x10005efc, the scene background;
// otherwise the graphics object's GetDataPtr (vtable 0x4c), Width (0xc4), Height (0xc8)
bool GrBuffer::target(Target& t) {
    t = {};
    if (destinyName == "BACKGROUND") {
        auto* en = eng();
        gfx::Surface* s = en ? en->canvas().background() : nullptr;
        if (!s) return false;
        // (a save state's mark: its pixels may be written from here)
        en->canvas().backgroundWritten();
        t = {s->px.data(), s->w, s->h};
        return true;
    }
    if (destiny_ && gfxObject(container_, destinyName) != destiny_) destiny_ = nullptr;
    if (auto* c = dynamic_cast<CanvasObject*>(destiny_)) {
        t = {c->img.px.data(), c->img.w, c->img.h};
        return true;
    }
    // an IMAGE writes into its own copy of the picture (GetDataPtr 0x10002c0c of its CImage)
    if (auto* i = dynamic_cast<Image*>(destiny_)) {
        formats::Bitmap* b = i->writableBitmap();
        if (!b) return false;
        t = {b->px.data(), b->w, b->h};
        return true;
    }
    // ANIMO: CAnimo6+0x44 is the current frame's pixels (updateWithCurrentFrame 0x100015ff),
    // Width/Height +0x38/+0x3c; written in place, so on the animo's own copy of that frame
    if (auto* an = dynamic_cast<Animo*>(destiny_)) {
        formats::Bitmap* b = an->writableFrame();
        if (!b) return false;
        t = {b->px.data(), b->w, b->h};
        return true;
    }
    return false;
}

int GrBuffer::create(int px, int py, gfx::Rect r) {
    gfx::Drawable* s = src();
    Target t;
    if (!s || !target(t)) {
        // a missing SOURCE or DESTINY is a null object in the dll
        if (strictMode()) strictCrash("CMC_GrBuffer::create 0x1005f3e0");
        return -1;
    }
    if (r.x1 == r.x0 || r.y1 == r.y0) {
        // an empty rect means the whole source
        GfxPixels p;
        int sw, sh;
        if (gfxPixels(s, p)) sw = p.bmp->w, sh = p.bmp->h;
        else sw = s->boundingBox().x1 - s->boundingBox().x0, sh = s->boundingBox().y1 - s->boundingBox().y0;
        r = {0, 0, sw, sh};
    }
    int w = r.x1 - r.x0, h = r.y1 - r.y0;
    // the stamp must end strictly inside the destination
    if (px < 0 || py < 0 || t.w <= w + px || t.h <= h + py) return -1;
    if (w < 0 || h < 0) {
        // a negative size makes a huge backup allocation in the dll
        if (strictMode()) strictCrash("CMC_GrBuffer::createBackup 0x1005efa0");
        return -1;
    }
    int i = 0;
    while (i < 1000 && entries[i]) i++;
    if (i == 1000) return -1;
    Entry e;
    e.x = px;
    e.y = py;
    e.rect = r;
    // createBackup 0x10002b58: w x h from the destination at the point
    e.backup.resize((size_t)w * h);
    for (int yy = 0; yy < h; yy++)
        std::copy_n(t.px + (size_t)(py + yy) * t.w + px, w, e.backup.begin() + (size_t)yy * w);
    entries[i] = std::move(e);
    return i;
}

// the source at the entry's point, clipped to the entry's rect (object coordinates)
void GrBuffer::draw(int i) {
    if (i < 0 || i >= 1000 || !entries[i]) return;
    gfx::Drawable* s = src();
    Target t;
    if (!s || !target(t)) {
        if (strictMode()) strictCrash("CMC_GrBuffer::draw 0x1005f5d0");
        return;
    }
    const Entry& e = *entries[i];
    gfx::Surface tmp;
    tmp.w = t.w;
    tmp.h = t.h;
    tmp.px.assign(t.px, t.px + (size_t)t.w * t.h);
    s->drawAt(tmp, e.x, e.y);
    gfx::Rect r = gfx::Rect{e.x + e.rect.x0, e.y + e.rect.y0, e.x + e.rect.x1, e.y + e.rect.y1}.intersect(
        {0, 0, t.w, t.h});
    for (int yy = r.y0; yy < r.y1; yy++)
        for (int xx = r.x0; xx < r.x1; xx++) t.px[(size_t)yy * t.w + xx] = tmp.px[(size_t)yy * t.w + xx];
}

// the backup back at the entry's point
void GrBuffer::undo(int i) {
    if (i < 0 || i >= 1000 || !entries[i]) return;
    Target t;
    if (!target(t)) return;
    const Entry& e = *entries[i];
    int w = e.rect.x1 - e.rect.x0, h = e.rect.y1 - e.rect.y0;
    for (int yy = 0; yy < h; yy++) {
        if (e.y + yy < 0 || e.y + yy >= t.h) continue;
        for (int xx = 0; xx < w; xx++)
            if (e.x + xx >= 0 && e.x + xx < t.w)
                t.px[(size_t)(e.y + yy) * t.w + e.x + xx] = e.backup[(size_t)yy * w + xx];
    }
}

// -1: every entry, from the top slot down; otherwise that one (an empty slot is a null read)
void GrBuffer::flush(int i, bool undoFirst) {
    if (i == -1) {
        for (int k = 999; k >= 0; k--)
            if (entries[k]) {
                if (undoFirst) undo(k);
                entries[k].reset();
            }
        return;
    }
    if (i < 0 || i >= 1000 || !entries[i]) {
        if (strictMode()) strictCrash("CMC_GrBuffer::flush 0x1005faf0");
        return;
    }
    if (undoFirst) undo(i);
    entries[i].reset();
}

// grbuffer__entry::isAt 0x10002559: point plus the rect's size, top slot first
int GrBuffer::findAt(int px, int py) const {
    for (int k = 999; k >= 0; k--) {
        if (!entries[k]) continue;
        const Entry& e = *entries[k];
        gfx::Rect bb{e.x, e.y, e.x + (e.rect.x1 - e.rect.x0), e.y + (e.rect.y1 - e.rect.y0)};
        if (bb.contains(px, py)) return k;
    }
    return -1;
}

// CMC_GrBuffer_Runner (run 0x10003184); invalidating (the bool arguments) is a repaint only
Value GrBuffer::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    auto argInt = [&](size_t i) { return i < a.size() ? a[i].toInt() : 0; };
    auto argBool = [&](size_t i) { return i < a.size() && a[i].toBool(); };
    if (m == "CREATE") {
        needArgs(a, 2);
        // create 0x1000391d: x, y [, x0, y0, x1, y1], read in that order (0x1005fdc2.. 0x1005fe50)
        const int x = argInt(0);
        const int y = argInt(1);
        gfx::Rect r;
        if (a.size() > 2) {
            needArgs(a, 6);
            r = {argInt(2), argInt(3), argInt(4), argInt(5)};
        }
        return Value::ofInt(create(x, y, r));
    }
    if (m == "DRAW") {
        needArgs(a, 2);
        // draw 0x10007aa4: index, invalidate (getParameterInteger 0, getParameterBool 1: 0x1005ff31 / 0x1005ff3f)
        const int i = argInt(0);
        (void)argBool(1);
        draw(i);
        return {};
    }
    if (m == "UNDO") {
        needArgs(a, 2);
        // undo 0x100014f1: index, invalidate (getParameterInteger 0, getParameterBool 1: 0x1005ff91 / 0x1005ff9f)
        const int i = argInt(0);
        (void)argBool(1);
        undo(i);
        return {};
    }
    if (m == "FLUSH") {
        needArgs(a, 3);
        // flush 0x1000701d: index, undo first, invalidate (getParameterInteger 0, getParameterBool 1, 2:
        // 0x1005fff2..0x1006000e)
        const int i = argInt(0);
        const bool undoFirst = argBool(1);
        (void)argBool(2);
        flush(i, undoFirst);
        return {};
    }
    if (m == "FLUSHALL") {
        needArgs(a, 2);
        // flushAll 0x100073ec: flush(-1, undo first, invalidate) (getParameterBool 0, 1: 0x10060071 / 0x1006007f)
        const bool undoFirst = argBool(0);
        (void)argBool(1);
        flush(-1, undoFirst);
        return {};
    }
    if (m == "FINDAT") {
        // findAt 0x10001df2
        needArgs(a, 2);
        // getParameterInteger 0, then 1 (0x100600db / 0x100600e9)
        const int x = argInt(0);
        const int y = argInt(1);
        return Value::ofInt(findAt(x, y));
    }
    // anything else: CMC_GrBuffer_Runner::run has no default case, so CMC_Runner methods return
    // nothing here
    return {};
}

}
