// the CRefreshScreen in a save state (engine/state/registry.h): its draw list, its background, itself as a
// graphics object, and the alpha saves mergeAlpha keeps on its masks.
//
// GFX, version 1:
//   i32 +0x168 the redraw counter, flag +0x188 notify, i32 +0x160 flags, the refresh regions (+0x17c: u8 the flag,
//     u32 n, then per rect a flag and the rect), flag a ~CButton deleted the screen, flag + the surface a catch
//     made (+0x170, a PIXL id)
//   u32 n, then the validation queue (+0x190) in its order, which is the draw order among equal priorities: str
//     the graphics object's id (objects/gfx_state.h), i32 priority, i32 +0x1c flags, the bytes +0x10, +0x11
//   the background: flag there is one, i32 x, i32 y, i32 the scroll mode (+0x20), then u8 kind: 0 none, 1 the
//     picture file the scene's start made it of (FileRef: the started game's is kept), 2 pixels (a PIXL id), 3 a
//     picture file's (the scene's or a SETBACKGROUND's) that may have been written into since (FileRef, str the
//     name the call got, a PIXL id of the changes: state/pixels.h putChanged)
//   the screen as a graphics object: flag size set, +0x38, +0x3c, +0x7c, +0x80, +0x44 (a PIXL id), +0xf8, the clip,
//     flag destiny set and its size
//   u32 n, then the merge states, by their object's id: str id, i32 l, t, r, b, flag held, the saved alpha (a PIXL
//     bytes id)
// version 2: then u32 n and the background's rects (risp CBackgroundManager +0x14), flag riu's Invalidate(null)
//   after the redraw (CRefreshScreen reinvalidate), flag + the screen (a PIXL id): only under the refresh regions
//   (strict risp / riu), where the picture is game state
// version 3: then u32 n and the graphics objects that carry a mark (objects/gfx_state.h namedDrawables, in that
//   order): str the id, u8 bit 1 the canvas set (+0x3c, SetCanvas in CRefreshScreen::put, never set back), bit 2
//   invalidated (riu +0x108, ric / riwc +0x11c, read and cleared by __redraw). 0xffffffff: no record (a state of
//   before)
#include "engine/runtime.h"
#include "engine/state/pixels.h"
#include "engine/scene.h"
#include "objects/canvasobserver.h"
#include "objects/gfx_state.h"
#include "objects/image.h"
#include "script/xstring.h"

#include <algorithm>

namespace bloomoo::engine::state {

namespace {

// the background as SetBackground(CXString) draws it of a picture file (name: as the call got it); false for what
// is no img picture (an animation's frame takes a CAnimo to make) or does not load
// of: the made canvas, for its mark of the file the pixels are (Canvas::bkgPixelsOf)
bool fileBackground(Runtime& rt, const std::string& name, const std::string& file, formats::Bitmap& out, gfx::Canvas* of = nullptr) {
    const size_t dot = name.rfind('.');
    if (dot == std::string::npos || script::lower(name.substr(dot + 1)) != "img" || !rt.currentScene()) return false;
    gfx::Canvas made;
    objects::setBackgroundFile(made, rt.currentScene(), name, file);
    gfx::Surface* b = made.background();
    if (!b) return false;
    out.w = b->w, out.h = b->h;
    out.px = std::move(b->px), out.alpha = std::move(b->alpha);
    if (of) of->bkgPixelsOf = made.bkgPixelsOf, of->bkgPixelsGen = made.bkgPixelsGen;
    return true;
}

formats::Bitmap bitmapOf(const gfx::Surface& s) {
    formats::Bitmap b;
    b.w = s.w, b.h = s.h;
    b.px = s.px, b.alpha = s.alpha;
    return b;
}

}

template <>
struct StateIo<gfx::Canvas> {
    static void save(SaveCtx& c, Writer& w) {
        gfx::Canvas& cv = c.rt.canvas();
        w.i32(cv.refreshCounter);
        w.flag(cv.notify);
        w.i32(cv.flags);
        w.u8(cv.regions.flag);
        w.u32((uint32_t)cv.regions.rects.size());
        for (auto& q : cv.regions.rects) {
            w.flag(q.has_value());
            putRect(w, q ? *q : gfx::Rect{});
        }
        // (w1 types) +0x170 the surface a catch made and whether a ~CButton deleted the screen. +0x174 and +0x178
        // have no writer: a set one would be a surface of the host's
        if (cv.catchSource || cv.localDestiny) c.notSerialized("the canvas's catch source or local destiny (CRefreshScreen +0x174, +0x178: nothing sets them)");
        w.flag(cv.screenDeleted);
        w.flag(cv.catchSurface != nullptr);
        if (cv.catchSurface) {
            formats::Bitmap b = bitmapOf(*cv.catchSurface);
            w.u32(putPixels(c, &b));
        }
        w.u32((uint32_t)cv.items_.size());
        for (auto& it : cv.items_) {
            std::string id = drawableId(c, it.d);
            if (id == "?") c.notSerialized("a graphics object on the canvas that is not in the scene tree (" + describe(it.d) + ", priority " + std::to_string(it.priority) + ")");
            w.str(id);
            w.i32(it.priority), w.i32(it.flags);
            w.flag(it.x10), w.flag(it.x11);
        }
        w.flag(cv.hasBkg_);
        w.i32(cv.bkgX_), w.i32(cv.bkgY_), w.i32(cv.mode_);
        if (!cv.hasBkg_) {
            w.u8(0);
        } else if (!cv.bkgFile.empty()) {
            w.u8(1);
            refOf(cv.bkgFile).save(w);
        } else if (formats::Bitmap base; !cv.bkgMade.empty() && fileBackground(c.rt, cv.bkgMadeName, cv.bkgMade, base)) {
            w.u8(3);
            refOf(cv.bkgMade).save(w);
            w.str(cv.bkgMadeName);
            w.u32(putChanged(c, bitmapOf(cv.bkg_), base));
        } else {
            w.u8(2);
            formats::Bitmap b = bitmapOf(cv.bkg_);
            w.u32(putPixels(c, &b));
        }
        gfx::ScreenObject& so = c.rt.screenObject();
        w.flag(so.sizeSet);
        w.i32(so.w38), w.i32(so.h3c), w.i32(so.posX), w.i32(so.posY);
        w.u32(putPixels(c, so.data44.get()));
        w.u8(so.opacity);
        putRect(w, so.clip_);
        w.flag(so.hasDest_);
        w.i32(so.destW_), w.i32(so.destH_);
        // the map is ordered by address: written by id
        std::vector<std::pair<std::string, objects::MergeStateView>> merges;
        for (auto& m : objects::mergeStateList()) {
            std::string id = drawableId(c, m.on);
            if (id == "?") c.notSerialized("a merged alpha kept on a graphics object with no script object");
            merges.push_back({id, m});
        }
        std::sort(merges.begin(), merges.end(), [](auto& a, auto& b) { return a.first < b.first; });
        w.u32((uint32_t)merges.size());
        for (auto& [id, m] : merges) {
            w.str(id);
            w.i32(m.l), w.i32(m.t), w.i32(m.r), w.i32(m.b);
            w.flag(m.held);
            w.u32(putBytes(c, m.saved.data(), m.saved.size()));
        }
        // version 2: the background's rects (risp CBackgroundManager +0x14: what the next Redraw blits the background
        // at) and riu's Invalidate(null) after the redraw
        w.u32((uint32_t)cv.bgRects.size());
        for (auto& q : cv.bgRects) putRect(w, q);
        w.flag(cv.reinvalidate);
        // under the refresh regions (strict risp / riu) the screen is game state: the passes draw only their regions
        // on it, so what an earlier pass left (an object shown with no invalidate, alpha edges blended twice) stays
        // there. a picture composed whole at the load would lose it. (a static: putPixels knows buffers by address)
        const bool screen = gfx::regionsActive() && !c.rt.screen.px.empty() && c.screen;
        w.flag(screen);
        if (screen) {
            static formats::Bitmap shot;
            shot = bitmapOf(c.rt.screen);
            w.u32(putPixels(c, &shot));
            shot = formats::Bitmap{};
        }
        // version 3: the marks. a load's start puts only what the scene's start shows, so an object shown since then
        // (or put and taken off again) had no canvas after the load and its frame changes invalidated nothing
        std::vector<std::pair<std::string, uint8_t>> marks;
        for (gfx::Drawable* d : namedDrawables(c.rt, c.index)) {
            const uint8_t bits = (d->canvas3c ? 1 : 0) | (d->invalidated108 ? 2 : 0);
            if (!bits) continue;
            std::string id = drawableId(c, d);
            if (id == "?") c.notSerialized("a graphics object with a canvas mark that is not in the scene tree (" + describe(d) + ")");
            marks.push_back({id, bits});
        }
        w.u32((uint32_t)marks.size());
        for (auto& [id, bits] : marks) {
            w.str(id);
            w.u8(bits);
        }
    }

    // (the full picture is drawn once every section is in: savestate.cpp start)
    static void load(LoadCtx& c, Reader& r) {
        gfx::Canvas& cv = c.rt.canvas();
        cv.refreshCounter = r.i32();
        cv.notify = r.flag();
        cv.flags = r.i32();
        cv.regions.flag = r.u8();
        cv.regions.rects.clear();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            bool has = r.flag();
            gfx::Rect q = getRect(r);
            cv.regions.rects.push_back(has ? std::optional<gfx::Rect>(q) : std::nullopt);
        }
        cv.screenDeleted = r.flag();
        cv.catchSurface.reset();
        if (r.flag()) {
            auto b = getPixels(c, r.u32());
            if (!b) return;
            cv.catchSurface = std::make_unique<gfx::Surface>();
            cv.catchSurface->w = b->w, cv.catchSurface->h = b->h;
            cv.catchSurface->px = b->px, cv.catchSurface->alpha = b->alpha;
        }
        // the queue as saved: what the start put and the objects' load left is dropped
        std::vector<gfx::Canvas::Item> items;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            gfx::Canvas::Item it{};
            std::string id = r.str();
            it.priority = r.i32(), it.flags = r.i32();
            it.x10 = r.flag(), it.x11 = r.flag();
            it.d = drawableOf(c, id);
            if (it.d) items.push_back(it);
        }
        bool hasBkg = r.flag();
        int bx = r.i32(), by = r.i32(), mode = r.i32();
        uint8_t kind = r.u8();
        if (r.bad) return;
        if (kind == 1) {
            FileRef f = FileRef::load(r);
            c.noteFile(f);
            if (!cv.hasBkg_ || cv.bkgFile != f.path) c.notSerialized("a background that is another scene's picture (" + f.path + ")");
        } else if (kind == 2 || kind == 3) {
            // (3: the file's picture drawn again, which the changes are of)
            std::string made, name;
            formats::Bitmap base;
            gfx::Canvas mark;
            if (kind == 3) {
                FileRef f = FileRef::load(r);
                name = r.str();
                if (r.bad) return;
                c.noteFile(f);
                made = f.path;
                if (!fileBackground(c.rt, name, made, base, &mark)) {
                    c.why.set(Refusal::DataChanged, "the game data changed: " + made);
                    return;
                }
            }
            auto b = kind == 3 ? getChanged(c, r.u32(), base) : getPixels(c, r.u32());
            if (!b) return;
            cv.bkg_.w = b->w, cv.bkg_.h = b->h;
            cv.bkg_.px = b->px, cv.bkg_.alpha = b->alpha;
            cv.bkgFile.clear();
            cv.bkgMade = made, cv.bkgMadeName = name;
            // the file's picture with no change on it (a MOVEBKG took the scene's mark, nothing was drawn): the
            // file's pixels still
            if (kind == 3 && !mark.bkgPixelsOf.empty() && b->w == base.w && b->h == base.h && b->px == base.px && b->alpha.empty() && base.alpha.empty())
                cv.bkgPixelsOf = mark.bkgPixelsOf, cv.bkgPixelsGen = mark.bkgPixelsGen;
            else cv.bkgPixelsOf.clear();
        } else {
            cv.bkg_ = gfx::Surface{};
            cv.bkgFile.clear(), cv.bkgMade.clear(), cv.bkgPixelsOf.clear();
        }
        cv.hasBkg_ = hasBkg;
        cv.bkgX_ = bx, cv.bkgY_ = by, cv.mode_ = mode;
        gfx::ScreenObject& so = c.rt.screenObject();
        so.sizeSet = r.flag();
        so.w38 = r.i32(), so.h3c = r.i32(), so.posX = r.i32(), so.posY = r.i32();
        so.data44 = getPixels(c, r.u32());
        so.opacity = r.u8();
        so.clip_ = getRect(r);
        so.hasDest_ = r.flag();
        so.destW_ = r.i32(), so.destH_ = r.i32();
        c.afterRedraw.push_back([&so, has = so.hasDest_, w = so.destW_, h = so.destH_] { so.hasDest_ = has, so.destW_ = w, so.destH_ = h; });
        std::vector<objects::MergeStateView> merges;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            objects::MergeStateView m;
            m.on = drawableOf(c, r.str());
            m.l = r.i32(), m.t = r.i32(), m.r = r.i32(), m.b = r.i32();
            m.held = r.flag();
            m.saved = getBytes(c, r.u32());
            merges.push_back(std::move(m));
        }
        std::vector<gfx::Rect> bg;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) bg.push_back(getRect(r));
        const bool reinvalidate = r.flag();
        std::shared_ptr<formats::Bitmap> screen;
        if (r.flag()) screen = getPixels(c, r.u32());
        const uint32_t nMarks = r.u32();
        const bool hasMarks = nMarks != 0xffffffffu;
        std::vector<std::pair<gfx::Drawable*, uint8_t>> marks;
        for (uint32_t i = 0; hasMarks && i < nMarks && !r.bad; i++) {
            gfx::Drawable* d = drawableOf(c, r.str());
            const uint8_t bits = r.u8();
            if (d) marks.push_back({d, bits});
        }
        if (r.bad || c.why) return;
        // the saved screen over the load's whole picture (savestate.cpp start composes it first)
        if (screen && gfx::regionsActive())
            c.afterRedraw.push_back([&rt = c.rt, screen] {
                rt.screen.w = screen->w, rt.screen.h = screen->h;
                rt.screen.px = screen->px;
            });
        cv.items_ = std::move(items);
        // the marks after the load's redraw (which reads and clears the invalidated ones it draws): every named object's
        // as saved, none for the rest. a state of before: the queued objects have the canvas, the rest as the start left
        // them
        c.afterRedraw.push_back([&rt = c.rt, &cv, hasMarks, marks = std::move(marks)] {
            if (!hasMarks) {
                for (auto& it : cv.items_) it.d->canvas3c = &cv;
                return;
            }
            ObjectIndex idx;
            idx.build(rt);
            for (gfx::Drawable* d : namedDrawables(rt, idx)) d->canvas3c = nullptr, d->invalidated108 = false;
            for (auto& [d, bits] : marks) d->canvas3c = bits & 1 ? &cv : nullptr, d->invalidated108 = bits & 2;
        });
        objects::setMergeStateList(merges);
        cv.bgRects = std::move(bg);
        cv.reinvalidate = reinvalidate;
    }
};

void registerCanvasState(Registry& reg) {
    SectionIo s;
    s.tag = kGfx;
    s.version = 3;
    s.save = StateIo<gfx::Canvas>::save;
    s.load = StateIo<gfx::Canvas>::load;
    reg.section(std::move(s));
    // version 1 to 2: a state of before kept no background rects, and its load left the scene start's (the whole
    // screen), so under risp's refresh regions the next Redraw blitted the background over every object outside
    // the regions. they are taken from the saved regions now, as risp's Invalidate 0x1004d0e0 adds each rect to
    // both lists (a region rect null: the whole 800 x 600); not exact where regions merged rects the background
    // list keeps apart. riu's Invalidate(null) flag is false (set and taken in the same frame). no screen
    reg.migrateSection(kGfx, 1, [](Reader& old, Writer& out, Refusal&) {
        std::vector<uint8_t> b(old.left());
        old.raw(b.data(), b.size());
        out.raw(b.data(), b.size());
        Reader head(b);
        head.i32(), head.flag(), head.i32(), head.u8();
        std::vector<gfx::Rect> bg;
        for (uint32_t i = 0, n = head.u32(); i < n && !head.bad; i++) {
            const bool has = head.flag();
            const gfx::Rect q = getRect(head);
            bg.push_back(has ? q : gfx::Rect{0, 0, 800, 600});
        }
        out.u32((uint32_t)bg.size());
        for (auto& q : bg) putRect(out, q);
        out.flag(false);
        out.flag(false);  // no screen: the load composes the picture whole, as it did
    });
    // version 2 to 3: no marks kept; the load gives the queued objects the canvas (what it missed before)
    reg.migrateSection(kGfx, 2, [](Reader& old, Writer& out, Refusal&) {
        std::vector<uint8_t> b(old.left());
        old.raw(b.data(), b.size());
        out.raw(b.data(), b.size());
        out.u32(0xffffffffu);
    });
}

}
