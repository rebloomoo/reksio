#include "objects/filter.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "gfx/canvas.h"
#include "gfx/surface.h"
#include "objects/animo.h"
#include "objects/archive.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/gobjstate.h"
#include "objects/image.h"
#include "objects/msvcr80_sincos.h"
#include "objects/path.h"
#include "objects/vector.h"
#include "objects/structure.h"
#include "objects/x87_math.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::objects {

namespace {

// fistp with the control word's rounding set to truncate (fnstcw, or 0xc00, fldcw): the integer
// indefinite 0x80000000 outside the int range, as cvttsd2si
int fistTrunc(double v) { return x87::ftol(v); }

// riwc and ric (vc6, the same code in both dlls) where rikn / rikwa (vc8) differ: msvcrt's _ftol (riwc 0x10100f1a, ric
// 0x100f7d9a, jumps to the import; fistp of a
// qword, the low half) for _ftol2 and the inline fistp, the fsin / fcos instructions for msvcr80's _CIsin / _CIcos, and
// fsqrt for _CIsqrt (game().filterFtol, filterSinCos; null: rikn's)
int kftol(double v) { return engine::game().filterFtol ? engine::game().filterFtol(v) : x87::ftol(v); }
x87::DD ksin(double a) {
    if (engine::game().filterSinCos) return engine::game().filterSinCos(a, false);
    return msvcr80::sinEntry(a, x87::nowMxcsr(), x87::nowCw());
}
x87::DD kcos(double a) {
    if (engine::game().filterSinCos) return engine::game().filterSinCos(a, true);
    return msvcr80::cosEntry(a, x87::nowMxcsr(), x87::nowCw());
}

// CGraphicsObject::SetOpacity (vt 0x3c, 0x10012f20): +0xf8; TEXT, CANVAS, PATTERN and VGO keep
// the base slot (gobjstate.h)
void setOpacity(gfx::Drawable* d, uint8_t o) {
    if (auto* im = dynamic_cast<Image*>(d)) return void(im->opacity = o);
    if (auto* an = dynamic_cast<Animo*>(d)) return void(an->opacity = o);
    gobjSetOpacity(d, o);
}

// getPosition (vt 0xd4): CGraphicsObject 0x100132c0 is GetPosition (vt 0xd8 0x100132e0: +0x7c,
// +0x80), CAnimo 0x10017d60 its +0x230, +0x234
void getPosition(gfx::Drawable* d, int& x, int& y) {
    if (auto* im = dynamic_cast<Image*>(d)) {
        x = im->x;
        y = im->y;
        return;
    }
    if (auto* an = dynamic_cast<Animo*>(d)) {
        x = an->globalX();
        y = an->globalY();
        return;
    }
    gobjPosition(d, x, y);
}

// setPosition (vt 0x58, 0x100bb760): CGraphicsObject's goes to SetPosition(int, int) (vt 0x64,
// 0x100b93d0: the anchor subtracted), CAnimo 0x100145d0 to SetGlobalPosition 0x100a83c0 (the anchor
// subtracted, the collision inspector told). Invalidate (N vt 0x104, W 0x108) around it is the
// redraw the port does every frame
void setPosition(gfx::Drawable* d, int x, int y) {
    if (auto* im = dynamic_cast<Image*>(d)) {
        im->setPosition(x, y);
        return;
    }
    if (auto* an = dynamic_cast<Animo*>(d)) return an->setGlobalPosition(x, y);
    gobjSetPosition(d, x, y);
}

// GetDataPtr (vt 0x4c, +0x44 with +0xb0 its alpha) and Size (vt 0xcc, +0x38 / +0x3c) of any graphics
// object but an IMAGE: a CAnimo's +0x44 is the buffer of the frame its last redraw drew
// (CAnimo6::redraw 0x100af330), null before one; the others' are gobjstate.h's
formats::Bitmap* pixData(gfx::Drawable* d) {
    if (auto* an = dynamic_cast<Animo*>(d)) return an->gobjData44();
    return gobjData(d);
}
void pixSize(gfx::Drawable* d, int& w, int& h) {
    if (auto* an = dynamic_cast<Animo*>(d)) {
        // CAnimo's +0x38 / +0x3c (updateWithCurrentFrame)
        w = an->imageW();
        h = an->imageH();
        return;
    }
    gobjSize(d, w, h);
}
// Width / Height (vt 0xc4 / 0xc8), which WAVING walks
void pixWH(gfx::Drawable* d, int& w, int& h) {
    if (dynamic_cast<Animo*>(d)) return pixSize(d, w, h);
    w = gobjWidth(d);
    h = gobjHeight(d);
}
// what a WAVING environment keeps of +0x44 / +0xb0: the pointer; a CAnimo's frame by its index
DynamicFilter::Record::Kept pixKeep(gfx::Drawable* d) {
    DynamicFilter::Record::Kept k;
    if (auto* an = dynamic_cast<Animo*>(d)) {
        k.frame = an->gobjData44Frame();
        if (k.frame < 0) k.bmp = an->data44Own_ ? an->data44_ : nullptr;
        k.set = k.frame >= 0 || k.bmp != nullptr;
        return k;
    }
    k.bmp = gobjDataRef(d);
    k.set = k.bmp != nullptr;
    return k;
}
void pixSet(gfx::Drawable* d, const DynamicFilter::Record::Kept& k) {
    if (auto* an = dynamic_cast<Animo*>(d)) return an->setGobjData44(k.frame >= 0 ? nullptr : k.bmp, k.frame);
    gobjSetData(d, k.bmp);
}

}  // namespace

// ---- CGraphDynamicFilterIfc ---------------------------------------------------------

DynamicFilter::DynamicFilter(engine::Engine* window, Container* container, Kind k)
    : kind(k), window_(window), container_(container) {
    // CXTimer::add(window +0x80, this, 1, +0x10): the CTimerNotificator form
    if (window_) window_->timers().add(this, 1, [this] { tick(); });
    switch (k) {
    case Kind::FadeIn:
    case Kind::FadeInOut:
        // CGraphFilterSettings_FadeIn (vtable N 0x101992a0): id 1, SPEED 0.1, START 0, END 255
        settings.id = 1;
        settings.speed = 0.1;
        settings.start = 0.0;
        settings.end = 255.0;
        break;
    case Kind::FadeOut:
        // CGraphFilterSettings_FadeOut (0x101992ac): id 2, SPEED 0.1, START 255, END 0
        settings.id = 2;
        settings.speed = 0.1;
        settings.start = 255.0;
        settings.end = 0.0;
        break;
    case Kind::Path:
        // 0x1005ad60 (0x101992b8): id 4, SPEED 1, PATHDEF "", LOOPED 0
        settings.id = 4;
        settings.pathSpeed = 1;
        break;
    case Kind::Water:
        // 0x101992d8: id 5, FACTOR 1.1 (0x3ff199999999999a)
        settings.id = 5;
        settings.factor = 1.1;
        break;
    case Kind::Waving:
        // 0x101992f8: id 300, AMPLITUDE 4, DENSITY 1.0
        settings.id = 300;
        settings.amplitude = 4;
        settings.density = 1.0;
        break;
    }
    if (k == Kind::Water) {
        // +0x18 / +0x1c new float[51]: (float)sin and (float)cos of the float i, msvcr80's _CIsin
        // 0x1015b278 and _CIcos 0x1015b272 each stored to a float
        for (int i = 0; i < 0x33; i++) {
            if (engine::game().filterRiu) {
                // riu 0x1004d4a0: fild of the int, the x87's own fsin and fcos (no crt call), each fstp to a float
                x87::DD s, c;
                msvcr80::x87SinCos((double)i, s, c);
                sin51_.push_back(x87::toFloat(s));
                cos51_.push_back(x87::toFloat(c));
                continue;
            }
            const float f = (float)i;
            // ric 0x1006b576..0x1006b592 (riwc 0x100704c0 the same): fild i, fsin / fcos of the register, fstp to a float
            sin51_.push_back(x87::toFloat(ksin((double)f)));
            cos51_.push_back(x87::toFloat(kcos((double)f)));
        }
    }
}

DynamicFilter::~DynamicFilter() {
    if (window_) window_->timers().remove(this);
    notifiers_.clear();
    unlinkAll();
}

void DynamicFilter::dropNotifier(const Filter* f) {
    for (auto& n : notifiers_)
        if (n.f == f) n.dangling = true;
}

DynamicFilter::Record* DynamicFilter::find(const void* d) const {
    // FUN_1005ab10: the first record whose +0x10 is d
    for (auto& r : records_)
        if (r->gfx == d) return r.get();
    return nullptr;
}

bool DynamicFilter::alive(const Record* r) const { return Object::alive(r->owner, r->ownerUid); }

void DynamicFilter::removeRecord(Record* r) {
    // FUN_1005aa70: a record set: out of the list (vt 0x40), deleted
    if (!r) return;
    for (auto it = records_.begin(); it != records_.end(); ++it)
        if (it->get() == r) {
            records_.erase(it);
            return;
        }
}

void DynamicFilter::unlinkAll() {
    // FUN_1005a990: a copy of the list (vt 0x18), vt 0x14 on each, the copy deleted
    std::vector<Record*> copy;
    for (auto& r : records_) copy.push_back(r.get());
    for (Record* r : copy) removeRecord(r);
}

std::unique_ptr<DynamicFilter::Record> DynamicFilter::createRecord(gfx::Drawable* d, Object* o) {
    auto r = std::make_unique<Record>();
    r->gfx = d;
    r->obj = o;
    r->objUid = o ? o->uid() : 0;
    r->owner = dynamic_cast<Object*>(d);
    r->ownerUid = r->owner ? r->owner->uid() : 0;
    if (kind == Kind::Water) {
        // CGraphFilterEnvironment_Water(settings +0x10, gobj) 0x1005c810: Size (vt 0xcc); a packed
        // CGraphicsObject (+0xc4 == 4) hands its GetDataPtr over and decompresses (vt 0x44), the
        // port keeps no packed pixels; else new[w * h * 2] and a memcpy of GetDataPtr
        if (auto* im = dynamic_cast<Image*>(d)) {
            const formats::Bitmap* b = im->bitmap();
            const int w = b ? b->w : 0, h = b ? b->h : 0;
            if (b) r->orig = b->px;
            r->orig.resize((size_t)std::max(0, w) * (size_t)std::max(0, h), 0);
            waterTables(r.get(), settings.factor, w, h);
            return r;
        }
        // any other graphics object: Size is its +0x38 / +0x3c, GetDataPtr its +0x44 (an ANIMO's
        // is the frame it drew last, null before its first redraw; a TEXT's and a VGO's null)
        int w = 0, h = 0;
        pixSize(d, w, h);
        const formats::Bitmap* b = pixData(d);
        const size_t n = (size_t)std::max(0, w) * (size_t)std::max(0, h);
        if (!b && n > 0 && strictMode()) strictCrash("CGraphFilterEnvironment_Water 0x1005c810 (memcpy from GetDataPtr null)");
        if (b) r->orig = b->px;
        if (b && b->px.size() < n && strictMode())
            strictCrash("CGraphFilterEnvironment_Water 0x1005c810 (the memcpy reads past the frame's buffer)");
        r->orig.resize(n, 0);
        waterTables(r.get(), settings.factor, w, h);
    }
    return r;
}

// FUN_100b71d0 (factor, w, h): with a factor other than +0x10 (which the ctor never writes: the
// heap's double, all but never the same) both tables are made again, new[w * h] floats. cx = w >> 1,
// cy = h >> 1; pixel (c, r): d = (float)_CIsqrt(dx * dx + dy * dy), dx = cx - c, dy = cy - r, then
// (float)_CIsin(d) and (float)_CIcos(d)
void DynamicFilter::waterTables(Record* r, double factor, int w, int h) {
    (void)factor;
    r->wsin.clear();
    r->wcos.clear();
    const size_t n = (size_t)std::max(0, w) * (size_t)std::max(0, h);
    r->wsin.reserve(n);
    r->wcos.reserve(n);
    const int cx = w >> 1, cy = h >> 1;
    for (int row = 0, dy = cy; row < h; row++, dy--)
        for (int col = 0, dx = cx; col < w; col++, dx--) {
            const int sq = dx * dx + dy * dy;
            if (engine::game().waterTablesFsin) {
                // riu 0x10022ce0 (listing): fild, fsqrt, then fsin and fcos of the register as it is (no float
                // in between, no crt call), each fstp to a float
                x87::DD s, c;
                msvcr80::x87SinCos(std::sqrt((double)sq), s, c);
                r->wsin.push_back(x87::toFloat(s));
                r->wcos.push_back(x87::toFloat(c));
                continue;
            }
            // fild, fsqrt at the 53 bits of the control word 0x27f, fstp to a float
            if (engine::game().filterSinCos) {
                // ric 0x10027540 = riwc 0x1002bf30: fild, fsqrt (the precision in force), fsin and fcos of that register, each
                // fstp to a float: the distance is never a float
                double dist = std::sqrt((double)sq);
                if (x87::inStep) dist = x87::round24({dist, 0.0});
                r->wsin.push_back(x87::toFloat(ksin(dist)));
                r->wcos.push_back(x87::toFloat(kcos(dist)));
                continue;
            }
            const float dist = (float)std::sqrt((double)sq);
            r->wsin.push_back(x87::toFloat(ksin((double)dist)));
            r->wcos.push_back(x87::toFloat(kcos((double)dist)));
        }
    r->waterFactor = factor;
}

void DynamicFilter::link(gfx::Drawable* d, Object* o) {
    // FUN_1005a9e0: rec = find(gobj); ONEATTIME: vt 0x14 on list[i] while i < the count read again
    // (every other record goes); rec null: vt 0xc (vt 0x18 (gobj, obj)), getOrCreate 0x1005aad0
    // and apply 0x1005bac0 (the record into the list, not started)
    Record* found = find(d);
    // riu's link 0x1004e1b0 has no ONEATTIME: find, else getOrCreate (vt 0x14) and the add (vt 8)
    if (settings.oneAtTime && !engine::game().filterRiu)
        for (size_t i = 0; i < records_.size(); i++) removeRecord(records_[i].get());
    if (found) return;
    records_.push_back(createRecord(d, o));
}

void DynamicFilter::unlink(gfx::Drawable* d) { removeRecord(find(d)); }

bool DynamicFilter::isRunning(const void* d) const {
    Record* r = find(d);
    return r && r->running;
}

void DynamicFilter::start(const void* d) {
    // FUN_1005b9e0: not running: rec = find; rec: the notifiers' vt 0 (0x1005b920), then the
    // record's vt 0x28 (settings, 1)
    if (isRunning(d)) return;
    Record* r = find(d);
    if (!r) return;
    notify(0, r);
    if (!find(d) || find(d) != r) {
        // a handler unlinked it: the dll goes on with the freed record
        if (strictMode()) strictCrash("CGraphDynamicFilterIfc::start 0x1005b9e0 (record freed by ONSTARTED)");
        return;
    }
    setRunning(r, true);
}

void DynamicFilter::stop(const void* d) {
    // FUN_1005ba50: running: rec = find; rec: vt 0x28 (settings, 0), then the notifiers' vt 8
    // (0x1005b9a0)
    if (!isRunning(d)) return;
    Record* r = find(d);
    if (!r) return;
    setRunning(r, false);
    notify(8, r);
}

void DynamicFilter::setRunning(Record* r, bool on) {
    if (on && (kind == Kind::FadeIn || kind == Kind::FadeOut || kind == Kind::FadeInOut)) {
        // FUN_1005bfb0: e +8 = START, SetOpacity(fistp truncated & 0xff)
        r->value = settings.start;
        setOpacity(r->gfx, (uint8_t)((engine::game().filterFtol ? kftol(r->value) : fistTrunc(r->value)) & 0xff));
    } else if (on && kind == Kind::Path) {
        // FUN_1005c570: e +8, +0xc = getPosition (vt 0xd4)
        getPosition(r->gfx, r->px, r->py);
    }
    // the Water record (0x1005bef0) and the Waving one (0x1005ce10) only set the flag
    r->running = on;
}

void DynamicFilter::notify(int slot, Record* r) {
    // the count read again each turn; each notifier is given the record
    for (size_t i = 0; i < notifiers_.size(); i++) {
        if (notifiers_[i].dangling) {
            if (strictMode()) strictCrash("CGraphDynamicFilterIfc notify 0x1005b920 (the CMC_Filter is gone)");
            continue;
        }
        bool still = false;
        for (auto& q : records_) still = still || q.get() == r;
        if (!still) {
            if (strictMode()) strictCrash("CGraphDynamicFilterIfc notify 0x1005b920 (the record is freed)");
            return;
        }
        Filter* f = notifiers_[i].f;
        if (slot == 0) f->onStarted(r);
        else if (slot == 4) f->onFinished(r);
        else f->onTick(r);
    }
}

void DynamicFilter::tick() {
    // FUN_1005bbc0: every record (the count read again) with +0x1c 1: e vt 4 (step + 1), the
    // kernel vt 0x38 (record, settings): 1: vt 0x30 with the record (0x1000241e -> 0x1005baa0:
    // record +0x10 into vt 0x34, 0x10003fb7 -> stop 0x1005ba50), the stop of the record's graphics
    // object, so the run ends and ONFINISHED is told; else 0x1005b960, the notifiers' vt 4
    // (ric 0x1006c540 / 0x1006c6c0, riwc 0x10071710 / vt 0x30 0x10071890 the same)
    for (size_t i = 0; i < records_.size(); i++) {
        Record* r = records_[i].get();
        if (!r->running) continue;
        if (!alive(r)) {
            // the linked object was deleted with the record still on: the dll reads freed memory
            if (strictMode()) strictCrash("CGraphDynamicFilterIfc tick 0x1005bbc0 (the graphics object is gone)");
            continue;
        }
        r->step++;
        // riu 0x1004e4b0: a done kernel calls vt 0x2c (0x1004e640), the stop (vt 0x30) of the record's graphics
        // object, so the run ends and the stop's notifier (vt 8) is told
        if (kernel(r)) stop(r->gfx);
        else notify(4, r);
    }
}

void DynamicFilter::setProperty(const std::string& k, const std::string& v) {
    auto toBool = [](const std::string& s) { return script::equalsIgnoreCase(s, "TRUE"); };
    switch (kind) {
    case Kind::FadeIn:
    case Kind::FadeOut:
    case Kind::FadeInOut:  // 0x1005aba0
        if (k == "SPEED") return void(settings.speed = script::toDouble(v));
        if (k == "START") return void(settings.start = script::toDouble(v));
        if (k == "END") return void(settings.end = script::toDouble(v));
        break;
    case Kind::Path:  // 0x1005adc0
        if (k == "SPEED") return void(settings.pathSpeed = script::toNumber(v));
        if (k == "PATHDEF") return void(settings.pathDef = v);
        if (k == "LOOPED") return void(settings.looped = toBool(v));
        break;
    case Kind::Water:  // 0x1005afb0
        if (k == "FACTOR") return void(settings.factor = script::toDouble(v));
        break;
    case Kind::Waving:  // 0x1005b0d0
        if (k == "AMPLITUDE") return void(settings.amplitude = script::toNumber(v));
        if (k == "DENSITY") return void(settings.density = script::toDouble(v));
        break;
    }
    // CGraphFilterSettingsIfc 0x1005a820; riu's settings 0x1004e6b0 / 0x1004edc0 / 0x1004f120 have no base keys
    if (k == "ONEATTIME" && !engine::game().filterRiu) settings.oneAtTime = toBool(v);
}

bool DynamicFilter::kernel(Record* r) {
    switch (kind) {
    case Kind::FadeIn:
    case Kind::FadeOut:
    case Kind::FadeInOut: {
        // FUN_100b31a0 / FUN_100b3270 / FUN_100b3340: old = _ftol2(e +8); FADEIN e +8 + SPEED,
        // done at END or past it; FADEOUT e +8 - SPEED, done at END or below; FADEINOUT by the
        // direction byte e +0x10: up to END (then down), down to START (then up), never done.
        // a nan compares unordered: never done. the opacity is set only when the new value is
        // not the old integer (fild, fucomp)
        const double v = r->value;
        const int old = kftol(v);
        // ric's 0x1001f9f0 / 0x1001faa0 = riwc's 0x1001ff40 / 0x1001fff0 (fcomp, test ah 0x41) take a nan as at or past the end (FADEOUT done at END,
        // FADEINOUT's way down turned at START), and its fcomp / test ah 0x40 takes a nan as the old integer (no
        // SetOpacity); rikn's never ends on a nan and sets the opacity
        const bool vc6 = engine::game().dynFilterRiwcRic;
        double nv;
        bool done = false;
        if (kind == Kind::FadeIn) {
            nv = v + settings.speed;
            if (settings.end <= nv) nv = settings.end, done = true;
        } else if (kind == Kind::FadeOut) {
            nv = v - settings.speed;
            if (nv <= settings.end || (vc6 && nv != nv)) nv = settings.end, done = true;
        } else {
            if (!r->dirWritten && strictMode())
                strictCrash("FADEINOUT kernel 0x100b3340 (the direction byte e +0x10 is never written)");
            if (r->dir) {
                nv = v + settings.speed;
                if (settings.end <= nv) nv = settings.end, r->dir = false;
            } else {
                nv = v - settings.speed;
                if (nv <= settings.start || (vc6 && nv != nv)) nv = settings.start, r->dir = true;
            }
            r->dirWritten = true;
        }
        if (!((double)old == nv) && !(vc6 && nv != nv)) {
            // SetOpacity(fistp truncated & 0xff), Invalidate (N vt 0x104, W 0x108); riwc / ric: _ftol, the byte
            // parameter's low byte
            setOpacity(r->gfx, (uint8_t)((vc6 ? kftol(nv) : fistTrunc(nv)) & 0xff));
            // ric's 0x1001f9f0 / 0x1001faa0: then Invalidate() (slot 0x100), a region while they run
            if (gfx::regionDll() == 3) gfx::Canvas::gfxInvalidate(*r->gfx);
        }
        r->value = nv;
        return done;
    }
    case Kind::Path: {
        // FUN_100b6f40: step % SPEED (idiv); 0: getObject(PATHDEF) of the filter's container, whose
        // +0x48 vectors and +0x50 it reads with no type check
        if (settings.pathSpeed == 0) {
            if (strictMode()) strictCrash("PATH kernel 0x100b6f40 (idiv by SPEED 0)");
            return false;
        }
        if (r->step % settings.pathSpeed != 0) return false;
        Object* po = container_ ? container_->getObject(settings.pathDef) : nullptr;
        if (!po || po->type() != TPath) {
            // +0x48 read through null, or another type's fields read as a PATH's
            if (strictMode()) strictCrash("PATH kernel 0x100b6f40 (PATHDEF is no PATH object)");
            return false;
        }
        Path* p = static_cast<Path*>(po);
        // lst: the node at e +0x20 (no bounds test), its len (0x1000412e) / DENSITY: the steps
        Object* no = p->node(r->seg, "PATH kernel 0x100b6f40 (the node index outside the nodes)");
        if (!no || no->type() != TVector) {
            if (strictMode()) strictCrash("PATH kernel 0x100b6f40 (a node that is no VECTOR)");
            return false;
        }
        Vector* nv = static_cast<Vector*>(no);
        if (nv->v.size() < 2) {
            if (strictMode()) strictCrash("PATH kernel 0x100b6f40 (v[1] of a node with fewer than two doubles)");
            return false;
        }
        const double steps = x87::fdiv(nv->len(), p->density);
        const double vx = nv->v[0], vy = nv->v[1];
        // getPosition (vt 0xd4) minus the start point (CXPoint::operator- 0x10006fdc)
        int cx = 0, cy = 0;
        getPosition(r->gfx, cx, cy);
        const int dx = cx - r->px, dy = cy - r->py;
        r->fx = x87::fadd(x87::fdiv(vx, steps), r->fx);
        r->fy = x87::fadd(x87::fdiv(vy, steps), r->fy);
        if (kftol(r->fx) == dx && kftol(r->fy) == dy) return false;
        // Invalidate, setPosition (vt 0x58) of start + _ftol2 of each fraction, Invalidate
        // ric's path step 0x10027330: Invalidate() (slot 0x100) around the move, regions while they run
        const bool rr = gfx::regionDll() == 3;
        if (rr) gfx::Canvas::gfxInvalidate(*r->gfx);
        setPosition(r->gfx, kftol(r->fx) + r->px, kftol(r->fy) + r->py);
        if (rr) gfx::Canvas::gfxInvalidate(*r->gfx);
        // the node is done when both |fraction| reach |v| (each truncated)
        if (std::abs(kftol(r->fx)) < std::abs(kftol(vx))) return false;
        if (std::abs(kftol(r->fy)) < std::abs(kftol(vy))) return false;
        if (r->seg < (int)p->nodes.size() - 1) {
            getPosition(r->gfx, r->px, r->py);
            r->fx = r->fy = 0.0;
            r->seg++;
            return false;
        }
        // the last node: LOOPED starts over from the first, else the run is done
        if (!settings.looped) return true;
        getPosition(r->gfx, r->px, r->py);
        r->fx = r->fy = 0.0;
        r->seg = 0;
        return false;
    }
    case Kind::Water: {
        // FUN_100b7370 (record, settings): Size now (vt 0xcc), i = e vt 0xc % 51, data =
        // GetDataPtr (vt 0x4c) written in place, alpha +0xb0. pixel (c, r), k its index: alpha set
        // and 0 there: skipped; else off = _ftol2((sin51[i] * wcos[k] + cos51[i] * wsin[k]) *
        // FACTOR), x = off + c held to 0..w, y = off + r held to 0..h (w and h themselves pass),
        // data[w * r + c] = e +0x18 [y * w + x]. Invalidate; never done
        formats::Bitmap* b = nullptr;
        int w = 0, h = 0;
        if (auto* im = dynamic_cast<Image*>(r->gfx)) {
            b = im->writableBitmap();
            w = b ? b->w : 0;
            h = b ? b->h : 0;
        } else {
            // an ANIMO: the frame buffer its last redraw put at +0x44 is changed itself; TEXT and
            // VGO have none
            b = pixData(r->gfx);
            pixSize(r->gfx, w, h);
            if (!b) {
                // its rows and columns loop while 0 < h and 0 < w
                if (w > 0 && h > 0 && strictMode()) strictCrash("WATER kernel 0x100b7370 (GetDataPtr null)");
                return false;
            }
        }
        const int idx = r->step % 0x33;
        const bool alpha = b && b->hasAlpha();
        for (int row = 0, k = 0; row < h; row++)
            for (int col = 0; col < w; col++, k++) {
                const size_t at = (size_t)w * row + col;
                if (at >= b->px.size()) {
                    // Size is the animo's, the buffer the frame's
                    if (strictMode()) strictCrash("WATER kernel 0x100b7370 (writes past the graphics object's buffer)");
                    continue;
                }
                if (alpha && at < b->alpha.size() && b->alpha[at] == 0) continue;
                if ((size_t)k >= r->wsin.size()) {
                    if (strictMode()) strictCrash("WATER kernel 0x100b7370 (past the tables: the image grew)");
                    continue;
                }
                const double s = (double)sin51_[idx] * (double)r->wcos[k] + (double)cos51_[idx] * (double)r->wsin[k];
                const int off = kftol(s * settings.factor);
                int x = off + col, y = off + row;
                if (x < 0) x = 0;
                if (x > w) x = w;
                if (y < 0) y = 0;
                if (y > h) y = h;
                const size_t from = (size_t)y * w + x;
                if (from >= r->orig.size()) {
                    // the copy is w * h words: the held edge (or a grown image) reads past it
                    if (strictMode()) strictCrash("WATER kernel 0x100b7370 (read past the copy)");
                    b->px[at] = 0;
                    continue;
                }
                b->px[at] = r->orig[from];
            }
        return false;
    }
    case Kind::Waving: {
        // FUN_100b7530: every tenth count (e +8 % 10 == 0): points new[Height * Width]; the kept
        // pixels put back (the current deleted, +0x44 = e +0xc; +0xb0 deleted, AlphaChannel(e
        // +0x10)); each row the same: (0, _ftol2(_CIsin(col * DENSITY + e +8 / 10) * AMPLITUDE));
        // e +0xc / +0x10 kept from the image when unset; displacementFilter(points, 1, 0) keeps
        // the old buffers (they are e's); Invalidate. then e +8 = 100 ? 0 : +1; never done
        auto* im = dynamic_cast<Image*>(r->gfx);
        if (!im) {
            wavingOther(r);
            r->counter = r->counter == 100 ? 0 : r->counter + 1;
            return false;
        }
        if (r->counter % 10 == 0) {
            formats::Bitmap* b = im->writableBitmap();
            if (b && r->savedPx) b->px = *r->savedPx;
            if (b && r->savedAlpha) b->alpha = *r->savedAlpha;
            const int w = b ? b->w : 0, h = b ? b->h : 0;
            std::vector<std::pair<int, int>> pts;
            pts.reserve((size_t)std::max(0, w) * (size_t)std::max(0, h));
            const double phase = (double)(r->counter / 10);
            for (int row = 0; row < h; row++)
                for (int col = 0; col < w; col++) {
                    // fild col; fmul DENSITY; fadd (double)(e +8 / 10); _CIsin; fimul AMPLITUDE; _ftol2
                    const double arg = x87::fadd(x87::fmul((double)col, settings.density), phase);
                    const x87::DD s = ksin(arg);
                    const x87::DD m = x87::atPrecision(x87::mul(s, {(double)settings.amplitude, 0.0}), x87::nowCw());
                    pts.push_back({0, kftol(m.h + m.l)});
                }
            if (b) {
                if (!r->savedPx) r->savedPx = b->px;
                if (!r->savedAlpha && b->hasAlpha()) r->savedAlpha = b->alpha;
                formats::Bitmap out = gfx::displacementFilter(*b, pts, true);
                im->setBitmapRef(std::make_shared<formats::Bitmap>(std::move(out)), true);
            }
        }
        r->counter = r->counter == 100 ? 0 : r->counter + 1;
        return false;
    }
    }
    return false;
}

// FUN_100b7530 on any graphics object but an IMAGE, every tenth count: points of Height * Width
// (vt 0xc8 / 0xc4); e +0xc set: GetDataPtr deleted and +0x44 = e +0xc (+0xb0 the same with e
// +0x10); the points; e +0xc unset: GetDataPtr into it (a null one leaves it unset);
// displacementFilter (this, points, 1, 0) 0x100bc4a0 on +0x44 over Size: a new buffer at +0x44,
// the old one kept. on an ANIMO the next redraw puts the drawn frame's buffer back at +0x44, so
// the wave is never seen, and the put back of the next tenth count deletes that frame's buffer
void DynamicFilter::wavingOther(Record* r) {
    if (r->counter % 10 != 0) return;
    int W = 0, H = 0, w = 0, h = 0;
    pixWH(r->gfx, W, H);
    pixSize(r->gfx, w, h);
    if (r->kept.set) {
        auto* an = dynamic_cast<Animo*>(r->gfx);
        if (an && an->gobjData44Frame() >= 0 && strictMode())
            strictCrash("WAVING kernel 0x100b7530 (deletes the frame buffer the redraw put at +0x44)");
        pixSet(r->gfx, r->kept);
    }
    std::vector<std::pair<int, int>> pts;
    pts.reserve((size_t)std::max(0, W) * (size_t)std::max(0, H));
    const double phase = (double)(r->counter / 10);
    for (int row = 0; row < H; row++)
        for (int col = 0; col < W; col++) {
            const double arg = x87::fadd(x87::fmul((double)col, settings.density), phase);
            const x87::DD s = ksin(arg);
            const x87::DD m = x87::atPrecision(x87::mul(s, {(double)settings.amplitude, 0.0}), x87::nowCw());
            pts.push_back({0, kftol(m.h + m.l)});
        }
    if (!r->kept.set) r->kept = pixKeep(r->gfx);
    const formats::Bitmap* b = pixData(r->gfx);
    const size_t n = (size_t)std::max(0, w) * (size_t)std::max(0, h);
    if (!b) {
        if (n > 0 && strictMode()) strictCrash("displacementFilter 0x100bc4a0 (GetDataPtr null)");
        return;
    }
    formats::Bitmap src = *b;
    if (src.w != w || src.h != h) {
        if (src.px.size() < n && strictMode()) strictCrash("displacementFilter 0x100bc4a0 (Size past the buffer)");
        src.w = w;
        src.h = h;
        src.px.resize(n, 0);
        if (!src.alpha.empty()) src.alpha.resize(n, 0);
    }
    if (pts.size() < n) {
        // Width * Height points (a VGO's are its mask's), Size of them read
        if (strictMode()) strictCrash("displacementFilter 0x100bc4a0 (points past the array)");
        pts.resize(n, {0, 0});
    }
    DynamicFilter::Record::Kept now;
    now.bmp = std::make_shared<formats::Bitmap>(gfx::displacementFilter(src, pts, true));
    now.set = true;
    pixSet(r->gfx, now);
}

// ---- CMC_Filter ---------------------------------------------------------------------

namespace {
// filters a serialize replaced: the dll leaks them with their timer entry still on
std::vector<DynamicFilter*>& leakedFilters() {
    static std::vector<DynamicFilter*> v;
    return v;
}
}  // namespace

size_t leakedFilterCount() { return leakedFilters().size(); }

// a null element is the plain ctor N 0x1005d160 / W 0x1005d5e0 (CMC_Scene::loadCnv's binary
// branch): CMC_Object("temp", 0x7de), the notifier vtable, +0x4c 0, ACTION ""
Filter::Filter(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "temp", TFilter) {
    if (!e) return;
    action = e->get("ACTION");
    createFilter();
    initHandlers(c, e);
}

CxBuf Filter::toStringBuf() const { return cxOfText("Filter"); }

Filter::~Filter() {
    for (DynamicFilter* f : leakedFilters()) f->dropNotifier(this);
    delete filter_;
}

void Filter::createFilter() {
    // operator== (case sensitive) FADEIN 0x1005bc70, FADEOUT 0x1005c160, FADEINOUT 0x1005c2c0, PATH
    // 0x1005c420 (window, container), WATER 0x1005c6d0, WAVING 0x1005cbf0, each new'd with the
    // container's +0x5c, the window
    static const std::pair<const char*, DynamicFilter::Kind> kinds[] = {
        {"FADEIN", DynamicFilter::Kind::FadeIn}, {"FADEOUT", DynamicFilter::Kind::FadeOut},
        {"FADEINOUT", DynamicFilter::Kind::FadeInOut}, {"PATH", DynamicFilter::Kind::Path},
        {"WATER", DynamicFilter::Kind::Water}, {"WAVING", DynamicFilter::Kind::Waving}};
    // riu's ctor 0x1004d4a0: FADEIN 0x100f2e58, FADEOUT, FADEINOUT, PATH, WATER; no WAVING
    for (auto& k : kinds)
        if (action == k.first) {
            if (engine::game().filterRiu && k.second == DynamicFilter::Kind::Waving) break;
            if (filter_) leakedFilters().push_back(filter_);
            filter_ = new DynamicFilter(container_ ? container_->engine() : nullptr, container_, k.second);
            break;
        }
    // (+0x4c)+0x14 vt 0x2c: this + 0x48 into the notifiers; +0x4c null reads through null
    if (!filter_) {
        if (strictMode()) strictCrash("createFilter 0x1005cf00 (an unknown ACTION: +0x4c null)");
        return;
    }
    filter_->addNotifier(this);
}

void Filter::archive(XArchive& ar) {
    serializeBase(ar);
    // riu's CMC_Filter (vtable 0x100b60fc) keeps CMC_Object's serialize
    if (engine::game().filterRiu) return;
    if (ar.storing) {
        ar.putString(action);
        return;
    }
    ar.getString(action);
    createFilter();
}

// the notifier's three slots: the flag of the signal's getBehavioursList index (+0x34 [3] is
// ONSTARTED's, [5] ONTICK's; finished reads [3] too), then NAME^ the record's object name, else
// the plain signal. the record's +0x18 is read through for the name
void Filter::signal(const char* sig, DynamicFilter::Record* r, bool flag) {
    if (!flag) return;
    if (!r->obj || !Object::alive(r->obj, r->objUid)) {
        if (strictMode()) strictCrash("CMC_Filter notifier 0x1005b410 (the record's object, getName)");
        return;
    }
    if (onSignal(std::string(sig) + "^" + r->obj->name())) return;
    onSignal(sig);
}

void Filter::onStarted(DynamicFilter::Record* r) { signal("ONSTARTED", r, signalFlag("ONSTARTED")); }
void Filter::onFinished(DynamicFilter::Record* r) { signal("ONFINISHED", r, signalFlag("ONSTARTED")); }
void Filter::onTick(DynamicFilter::Record* r) { signal("ONTICK", r, signalFlag("ONTICK")); }

// CMC_Filter_Runner::run N 0x1005dc70 / W 0x1005e0f0: 1 SETPROPERTY 0x1005d570, 2 LINK 0x1005d630,
// 3 UNLINK 0x1005d720, 4 START 0x1005d770, 5 STOP 0x1005d7c0, 6 ISRUNNING 0x1005d810; any other id
// returns 0 (CMC_Runner::run is not called)
Value Filter::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    Container* c = ctx.cont ? ctx.cont : container_;
    auto arg = [&](size_t i) -> std::string {
        if (i >= a.size()) {
            if (strictMode()) strictCrash("CMC_Runner::getParameter 0x1007e540 (FILTER)");
            return "";
        }
        return a[i].toStr();
    };
    auto noFilter = [&](const char* fn) {
        if (filter_) return false;
        if (strictMode()) strictCrash(fn);
        return true;
    };
    if (m == "SETPROPERTY") {
        // both parameters first, no argc test; +0x4c's setProperty 0x1005d4b0 (its +8 vt 0)
        std::string k = arg(0), v = arg(1);
        if (noFilter("CGraphFilterIfc::setProperty 0x1005d4b0 (+0x4c null)")) return {};
        filter_->setProperty(k, v);
        return {};
    }
    if (m == "LINK") {
        // getObject and getGraphicsObject of parameter 0; set: +0x4c vt 8 (gobj, obj), no Invalidate
        std::string n = arg(0);
        Object* o = c ? c->getObject(n) : nullptr;
        gfx::Drawable* d = c ? c->getGraphicsObject(n) : nullptr;
        if (!d) return {};
        if (noFilter("CMC_Filter_Runner::link 0x1005d6c6 (+0x4c null)")) return {};
        filter_->link(d, o);
        return {};
    }
    if (m == "UNLINK" || m == "START" || m == "STOP") {
        // getGraphicsObject of parameter 0; set: +0x4c vt 0x10, 0x2c or 0x34
        std::string n = arg(0);
        gfx::Drawable* d = c ? c->getGraphicsObject(n) : nullptr;
        if (!d) return {};
        if (noFilter("CMC_Filter_Runner 0x1005d720 / 0x1005d770 / 0x1005d7c0 (+0x4c null)")) return {};
        if (m == "UNLINK") filter_->unlink(d);
        else if (m == "START") filter_->start(d);
        else filter_->stop(d);
        return {};
    }
    if (m == "ISRUNNING") {
        // a pooled bool (allocBool), set from +0x4c vt 0x24 when the graphics object is found
        std::string n = arg(0);
        gfx::Drawable* d = c ? c->getGraphicsObject(n) : nullptr;
        if (!d) return Value::ofBool(false);
        if (noFilter("CMC_Filter_Runner::isRunning 0x1005d849 (+0x4c null)")) return Value::ofBool(false);
        return Value::ofBool(filter_->isRunning(d));
    }
    return {};
}

}
