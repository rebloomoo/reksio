// CMC_Image and its CImage in a save state (engine/state/registry.h). one Image object is both: the script object's
// part is always written, the CImage's only while this object's own is in use (selfLive_): in a scene the IMAGEs of
// one file share one CImage, which the object that made it writes.
//
// IMAGE, version 1:
//   str     the object it is a clone of ("" for none): what the maker reads to make a CLONE's copy again
//   the script object: hasImg_ (+0x54 set), the CImage's object ("" its own), +0x58/+0x5c the reset position
//     (the mouse part, +0x64..+0x67, is INPT's); a text of what the start makes (PRIORITY,
//     TOCANVAS, the collision properties, PRELOAD)
//   flag    selfLive_, then the CImage:
//     the file name, +0x14 the graphics object's, the CPlayable's; +0x7c/+0x80 position, +0x154 visible, +0xf8
//     opacity, +0x84/+0x88 anchor, +0x58..+0x64 clip, +0x8c/+0x8d flips, +0x140 monitored, +0x16d release after
//     use, +0xb4 alpha as mask, +0x60/+0x64 scale, risp's +0x164, +0xc4 compression, +0xa0 alpha size, +0x2c the
//     destiny's size
//     the pixels: u8 0 none, 1 the picture file's as the cache has them, 2 a PIXL id; flag the pixels are this
//       object's copy (owned_); the file's FileRef for 1
//     the validation queue (+0x144) DRAWONTO filled, as graphics objects' ids in its order
//     +0x30 the pixels from before the first queued draw: flag, w, h, count, size, the cursor, the data and the
//       backup (PIXL bytes ids)
//     LINK of another size: the other's buffer (a PIXL id: the same id as that image's pixels), the size
// the canvas's part is GFX's.
//   a CImage no script object is (a LOAD's, made while the object's own was held; the object's CImage is then
//     "L"): the same CImage block after the object's own
//   (w1 types) last the CImages it let go of that live on (leaked_): saveLeaked
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/runtime.h"
#include "engine/state/pixels.h"
#include "objects/container.h"
#include "objects/gfx_state.h"
#include "objects/image.h"
#include "objects/object_state.h"
#include <cstdlib>

namespace bloomoo::engine::state {

using objects::Image;

template <>
struct StateIo<Image> {
    static std::string filePath(const Image& o) {
        return o.file_.empty() ? std::string() : resolveFile(o.file_, o.container_ ? o.container_->fileDir() : "");
    }

    static std::string made(const Image& o) {
        std::string t = std::to_string(o.priority);
        for (bool b : {o.toCanvas, o.monitorCollision, o.monitorCollisionAlpha, o.preload}) t += b ? '1' : '0';
        return t;
    }

    static void saveImage(SaveCtx& c, Writer& w, const Image& o, const std::string& path) {
        const std::string file = filePath(o);
        w.str(o.file_), w.str(o.gfxFileName_), w.str(o.playName_);
        w.i32(o.x), w.i32(o.y);
        w.flag(o.visible);
        w.u8(o.opacity);
        w.i32(o.anchorX), w.i32(o.anchorY);
        for (int v : {o.clip.x0, o.clip.y0, o.clip.x1, o.clip.y1}) w.i32(v);
        w.flag(o.flippedH), w.flag(o.flippedV);
        w.flag(o.monitorCollisions), w.flag(o.releaseAfterUse), w.flag(o.alphaAsMask);
        w.f32(o.scaleX), w.f32(o.scaleY);
        w.flag(o.flushedRisp_);
        w.i32(o.comp_);
        w.i64(o.alphaSize_);
        w.i32(o.destW_), w.i32(o.destH_);
        // data_ only keeps the decoded file alive: the pixels are the cache's or they are not
        std::shared_ptr<ImgData> cached = file.empty() || !game().imageNameIsImg(o.file_) ? nullptr : c.rt.resources().cachedImg(file);
        if (cached && !cached->bmp) cached.reset();
        if (!o.bmp_) {
            w.u8(0);
        } else if (cached && o.bmp_ == cached->bmp && !o.owned_) {
            w.u8(1);
        } else {
            w.u8(2);
            PixelOrigin from;
            from.kind = 'I';
            from.path = file;
            if (cached) from.file = cached->bmp.get();
            w.u32(putPixels(c, o.bmp_.get(), &from));
        }
        w.flag(o.owned_);
        (o.bmp_ && cached && o.bmp_ == cached->bmp && !o.owned_ ? refOf(file) : FileRef{}).save(w);
        w.u32((uint32_t)o.queue.size());
        for (gfx::Drawable* d : o.queue) {
            std::string id = drawableId(c, d);
            if (id == "?") c.notSerialized("a graphics object drawn onto " + path + " that is not in the scene tree (" + describe(d) + ")");
            w.str(id);
        }
        w.flag(o.base_.has_value());
        if (o.base_) {
            const gfx::DataBuffer2Dim& b = *o.base_;
            w.i32(b.w), w.i32(b.h), w.i32(b.count), w.i32(b.size);
            w.u64(b.cursor);
            w.u32(putBytes(c, b.data.data(), b.data.size()));
            w.flag(b.backup.has_value());
            if (b.backup) w.u32(putBytes(c, b.backup->data(), b.backup->size()));
        }
        w.u32(putPixels(c, o.linkSrc_.get()));
        w.i32(o.linkW_), w.i32(o.linkH_);
    }

    static void loadImage(LoadCtx& c, Reader& r, Image& o, const std::string& path) {
        const std::string startFile = o.file_;
        o.file_ = r.str(), o.gfxFileName_ = r.str(), o.playName_ = r.str();
        // the fields themselves: no SetPosition, the collision inspector heard of the move when it was made
        o.x = r.i32(), o.y = r.i32();
        o.visible = r.flag();
        o.opacity = r.u8();
        o.anchorX = r.i32(), o.anchorY = r.i32();
        o.clip.x0 = r.i32(), o.clip.y0 = r.i32(), o.clip.x1 = r.i32(), o.clip.y1 = r.i32();
        o.flippedH = r.flag(), o.flippedV = r.flag();
        o.monitorCollisions = r.flag(), o.releaseAfterUse = r.flag(), o.alphaAsMask = r.flag();
        o.scaleX = r.f32(), o.scaleY = r.f32();
        o.flushedRisp_ = r.flag();
        o.comp_ = r.i32();
        o.alphaSize_ = r.i64();
        o.destW_ = r.i32(), o.destH_ = r.i32();
        uint8_t kind = r.u8();
        std::shared_ptr<formats::Bitmap> px = kind == 2 ? getPixels(c, r.u32()) : nullptr;
        o.owned_ = r.flag();
        FileRef ref = FileRef::load(r);
        if (r.bad) return;
        // the file's picture is never the image's own (saveImage writes 1 only for one that is not): an image that
        // took it as its own would write into the cache's picture, which a later load may be handed as the file's
        // (Resources::keepImgs)
        if (kind == 1 && o.owned_) {
            c.why.set(Refusal::Corrupt, "the state is damaged: a file's picture marked as the image's own");
            return;
        }
        if (kind == 1) {
            c.noteFile(ref);
            o.data_ = c.rt.resources().img(ref.path);
            if (!o.data_ || !o.data_->bmp) {
                c.why.set(Refusal::DataChanged, "the game data changed: " + ref.path);
                return;
            }
            px = o.data_->bmp;
        } else if (o.file_ != startFile) {
            o.data_.reset();
        }
        o.bmp_ = px;
        std::vector<std::string> queue;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) queue.push_back(r.str());
        o.base_.reset();
        if (r.flag()) {
            int w = r.i32(), h = r.i32(), count = r.i32(), size = r.i32();
            o.base_.emplace(0, 0, 2);
            gfx::DataBuffer2Dim& b = *o.base_;
            b.w = w, b.h = h, b.count = count, b.size = size;
            b.cursor = (size_t)r.u64();
            b.data = getBytes(c, r.u32());
            b.backup.reset();
            if (r.flag()) b.backup = getBytes(c, r.u32());
        }
        o.linkSrc_ = getPixels(c, r.u32());
        o.linkW_ = r.i32(), o.linkH_ = r.i32();
        o.queue.clear();
        o.queuedImages_.clear();
        Image* self = &o;
        LoadCtx* cp = &c;
        // what a redraw leaves on the CImage (the destiny's size, the clip it wrote back) is the state's, not the
        // load's own redraw's
        c.afterRedraw.push_back([self, w = o.destW_, h = o.destH_, clip = o.clip] { self->destW_ = w, self->destH_ = h, self->clip = clip; });
        later(c, [self, cp, queue] {
            for (auto& id : queue)
                if (gfx::Drawable* d = drawableOf(*cp, id)) {
                    self->queue.push_back(d);
                    if (auto* i = dynamic_cast<Image*>(d)) {
                        i->drawnOnto_.push_back(self);
                        self->queuedImages_.push_back(i);
                    }
                }
        });
    }

    static void save(SaveCtx& c, Writer& w, const Image& o) {
        const std::string path = c.pathOf(&o);
        w.str(cloneSource(c, o));
        w.flag(o.hasImg_);
        // the CImage: "" its own, a script object's, "L" one of its own making written below, "L:" + the IMAGE that
        // writes the one it shares
        std::string ref;
        if (o.img_ != &o && !c.index.paths.count(o.img_)) {
            for (auto& [p, x] : c.index.list)
                if (auto* i = dynamic_cast<const Image*>(x); ref.empty() && i && i->img_ == o.img_ && i->imgRef_.get() == o.img_ && o.img_->selfLive_)
                    ref = "L:" + p;
            if (ref.empty()) c.notSerialized("the CImage of " + path + " that no script object holds");
            w.str(ref == "L:" + path ? "L" : ref.empty() ? "?" : ref);
        } else {
            w.str(o.img_ == &o ? std::string() : c.pathOf(o.img_));
        }
        w.i32(o.fileX), w.i32(o.fileY);
        w.str(made(o));
        w.flag(o.selfLive_);
        if (o.selfLive_) saveImage(c, w, o, path);
        if (ref == "L:" + path) saveImage(c, w, *o.img_, ref);
        saveLeaked(c, w, o, path);
    }

    // (w1 types) the CImages a LOAD or a done let go of with no delete, which stay on the screen: u32 n, then each
    // as the graphics object's id (objects/gfx_state.h); one that has no other name is "K:PATH:I" and its CImage
    // block follows; "-" one that is no CImage any more
    static std::string leakedId(const std::string& path, size_t i) { return "K:" + path + ":" + std::to_string(i); }
    static void saveLeaked(SaveCtx& c, Writer& w, const Image& o, const std::string& path) {
        w.u32((uint32_t)o.leaked_.size());
        for (size_t i = 0; i < o.leaked_.size(); i++) {
            const Image* q = o.leaked_[i].get();
            std::string id = !q || !q->selfLive_ ? std::string("-") : drawableId(c, q);
            w.str(id);
            if (id == leakedId(path, i)) saveImage(c, w, *q, id);
            else if (id == "?") c.notSerialized("a CImage " + path + " let go of that nothing names");
        }
    }
    static void loadLeaked(LoadCtx& c, Reader& r, Image& o, const std::string& path) {
        uint32_t n = r.u32();
        if (r.bad || n > 4096) {
            r.bad = true;
            return;
        }
        o.leaked_.assign(n, nullptr);
        Image* self = &o;
        LoadCtx* cp = &c;
        for (uint32_t i = 0; i < n && !r.bad && !c.why; i++) {
            std::string id = r.str();
            if (id == leakedId(path, i) || id == "-") {
                auto np = std::make_shared<Image>(o.container_, nullptr);
                np->setName(o.name_);
                np->selfLive_ = id != "-";
                o.leaked_[i] = np;
                if (id != "-") loadImage(c, r, *np, id);
            } else {
                // another object's CImage, or one an IMAGE made: the handle that object holds
                later(c, [self, cp, id, i] {
                    auto* d = dynamic_cast<Image*>(drawableOf(*cp, id));
                    if (!d) return;
                    for (auto& [p, x] : cp->index.list)
                        if (auto* h = dynamic_cast<Image*>(x); h && h->imgRef_.get() == d) self->leaked_[i] = h->imgRef_;
                    if (!self->leaked_[i]) self->leaked_[i] = d->selfRef();
                });
            }
        }
    }
    // a leaked CImage that has no other name, for everything that points at a graphics object
    static std::string leakedName(Ctx& c, const gfx::Drawable* d) {
        for (auto& [path, x] : c.index.list)
            if (auto* o = dynamic_cast<const Image*>(x))
                for (size_t i = 0; i < o->leaked_.size(); i++)
                    if (o->leaked_[i].get() == d && o->leaked_[i]->selfLive_) return leakedId(path, i);
        return {};
    }
    static gfx::Drawable* leakedNamed(LoadCtx& c, const std::string& id) {
        const size_t colon = id.rfind(':');
        if (id.rfind("K:", 0) != 0 || colon < 2) return nullptr;
        auto it = c.index.byPath.find(id.substr(2, colon - 2));
        auto* o = it == c.index.byPath.end() ? nullptr : dynamic_cast<Image*>(it->second);
        const size_t i = (size_t)std::atoi(id.c_str() + colon + 1);
        return o && i < o->leaked_.size() ? o->leaked_[i].get() : nullptr;
    }

    static void load(LoadCtx& c, Reader& r, Image& o) {
        const std::string path = c.pathOf(&o);
        r.str();
        o.hasImg_ = r.flag();
        std::string img = r.str();
        o.fileX = r.i32(), o.fileY = r.i32();
        std::string was = r.str();
        if (r.bad) return;
        c.sameAsStart("the picture " + path + " as a script changed what its element gave it (priority, collisions)", was, made(o));
        Image* self = &o;
        LoadCtx* cp = &c;
        // the CImage it holds, and who holds its own, in the records' order
        o.holders_.clear();
        o.drawnOnto_.clear();
        if (img == "L") {
            // a CImage of its own making, as freshImage's
            auto np = std::make_shared<Image>(o.container_, nullptr);
            np->setName(o.name_);
            np->selfLive_ = true;
            o.imgRef_ = np;
            o.img_ = np.get();
            np->holders_.push_back(self);
        } else {
            later(c, [self, cp, img] {
                const bool shared = img.rfind("L:", 0) == 0;
                auto* owner = img.empty() ? self : dynamic_cast<Image*>(cp->object(shared ? img.substr(2) : img));
                if (!owner) return;
                Image* p = shared ? owner->img_ : owner;
                self->img_ = p;
                if (p == self) {
                    self->imgRef_.reset();
                } else {
                    self->imgRef_ = shared ? owner->imgRef_ : p->selfRef();
                    if (self->hasImg_) p->holders_.push_back(self);
                }
            });
        }
        o.selfLive_ = r.flag();
        if (o.selfLive_) {
            loadImage(c, r, o, path);
        } else {
            o.queue.clear();
            o.queuedImages_.clear();
        }
        if (img == "L" && !r.bad && !c.why) loadImage(c, r, *o.img_, "L:" + path);
        if (!r.bad && !c.why) loadLeaked(c, r, o, path);
    }
};

void registerImageState(Registry& reg) {
    reg.type<Image>("IMAGE", 1, kObjs);
    drawableNames({StateIo<Image>::leakedName, StateIo<Image>::leakedNamed});
}

}
