#include "objects/gfx_state.h"

#include "engine/runtime.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "objects/editbox.h"
#include "objects/misc.h"
#include "objects/image.h"
#include <algorithm>
#include <cstdlib>

namespace bloomoo::engine::state {

namespace {
std::vector<DrawableNames>& drawableNamers() {
    static std::vector<DrawableNames> v;
    return v;
}
std::vector<PlayableNames>& playableNamers() {
    static std::vector<PlayableNames> v;
    return v;
}
}

// the CAnimo6 or CImage a script object holds (its own, another object's, or one of its own making)
static gfx::Drawable* held(objects::Object* o) {
    if (auto* a = dynamic_cast<objects::Animo*>(o)) return a->player();
    if (auto* i = dynamic_cast<objects::Image*>(o)) return i->cimage();
    return nullptr;
}

std::vector<gfx::Drawable*> namedDrawables(Runtime& rt, const ObjectIndex& idx) {
    std::vector<gfx::Drawable*> out;
    auto add = [&](gfx::Drawable* d) {
        if (d && std::find(out.begin(), out.end(), d) == out.end()) out.push_back(d);
    };
    add(&rt.screenObject());
    for (auto& [path, o] : idx.list) {
        add(dynamic_cast<gfx::Drawable*>(o));
        add(held(o));
    }
    for (auto& it : rt.canvas().items()) add(it.d);
    return out;
}

void drawableNames(DrawableNames n) { drawableNamers().push_back(std::move(n)); }
void playableNames(PlayableNames n) { playableNamers().push_back(std::move(n)); }

std::string cloneSource(SaveCtx& c, const objects::Object& o) {
    if (!o.isClone) return {};
    const std::string& n = o.name();
    size_t p = n.rfind('_');
    objects::Object* src = p == std::string::npos || !o.container() ? nullptr : o.container()->getObject(n.substr(0, p));
    if (!src || src->type() != o.type() || !c.index.paths.count(src)) {
        c.notSerialized("a clone whose original is gone (" + c.pathOf(&o) + ")");
        return {};
    }
    return c.pathOf(src);
}

void putGfx(SaveCtx& c, Writer& w, const gfx::Drawable* d, const std::string& holder) {
    std::string id = drawableId(c, d);
    if (id == "?") c.notSerialized("a graphic with no script name (" + holder + ", " + describe(d) + ")");
    w.str(id);
}

gfx::Drawable* getGfx(LoadCtx& c, Reader& r) {
    std::string id = r.str();
    return r.bad ? nullptr : drawableOf(c, id);
}

void putDrawable(SaveCtx& c, Writer& w, const gfx::Drawable& d, const std::string& holder) {
    w.u32((uint32_t)d.validationQueue.size());
    for (const gfx::Drawable* q : d.validationQueue) putGfx(c, w, q, "the validation queue of " + holder);
    w.flag(d.hasBackup), w.flag(d.deletedByDll);
}

void getDrawable(LoadCtx& c, Reader& r, gfx::Drawable& d) {
    std::vector<std::string> ids;
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) ids.push_back(r.str());
    d.hasBackup = r.flag(), d.deletedByDll = r.flag();
    gfx::Drawable* p = &d;
    LoadCtx* cp = &c;
    // (a queued object may be a player a later record makes)
    c.links.push_back([p, cp, ids](LoadCtx&) {
        p->validationQueue.clear();
        for (auto& id : ids)
            if (gfx::Drawable* q = drawableOf(*cp, id)) p->validationQueue.push_back(q);
    });
}

void putRect(Writer& w, const gfx::Rect& r) {
    for (int v : {r.x0, r.y0, r.x1, r.y1}) w.i32(v);
}

gfx::Rect getRect(Reader& r) {
    gfx::Rect x;
    x.x0 = r.i32(), x.y0 = r.i32(), x.x1 = r.i32(), x.y1 = r.i32();
    return x;
}

std::string describe(const gfx::Drawable* d) {
    if (auto* a = dynamic_cast<const objects::Animo*>(d)) return "ANIMO " + a->name() + " " + a->fileName();
    if (auto* i = dynamic_cast<const objects::Image*>(d)) return "IMAGE " + i->name() + " " + i->debugFile();
    if (auto* o = dynamic_cast<const objects::Object*>(d)) return objects::typeToString(o->type()) + " " + o->name();
    return "no script object's";
}

std::string describe(const Playable* p) {
    if (auto* a = dynamic_cast<const objects::Animo*>(p)) return "ANIMO " + a->name() + " " + a->fileName();
    return "no ANIMO";
}

std::string drawableId(Ctx& c, const gfx::Drawable* d) {
    if (!d) return {};
    if (d == &c.rt.screenObject()) return "screen";
    // the first object of the list that is d, the first that holds it: looked up, made once a build (what an object
    // holds does not change in a save, nor in the load's one call, unitres_state.cpp)
    ObjectIndex& ix = c.index;
    if (!ix.drawableLookups) {
        ix.drawableLookups = true;
        for (auto& [path, o] : ix.list) {
            if (auto* x = dynamic_cast<const gfx::Drawable*>(o)) ix.asDrawable.emplace(x, path);
            if (gfx::Drawable* h = held(o)) ix.asHeld.emplace(h, path);
        }
    }
    // (a pointer that may dangle is only looked up)
    if (auto it = ix.asDrawable.find(d); it != ix.asDrawable.end()) return "O:" + it->second;
    if (auto* f = dynamic_cast<const objects::FrameObject*>(d))
        if (std::string id = playerId(c, &f->animo()); id != "?") return "F:" + id + ":" + std::to_string(f->image());
    if (auto* a = dynamic_cast<const objects::Animo*>(d)) {
        if (std::string id = playerId(c, a); id != "?") return id;
    } else if (auto it = ix.asHeld.find(d); it != ix.asHeld.end()) {
        return "L:" + it->second;
    }
    // an EDITBOX's label, a TEXT no script names
    for (auto& [path, o] : c.index.list)
        if (auto* e = dynamic_cast<objects::EditBox*>(o); e && e->box() && static_cast<gfx::Drawable*>(e->box()->label()) == d) return "E:" + path;
    for (auto& n : drawableNamers())
        if (std::string id = n.name(c, d); !id.empty()) return id;
    return "?";
}

gfx::Drawable* drawableOf(LoadCtx& c, const std::string& id) {
    if (id.empty()) return nullptr;
    if (id == "screen") return &c.rt.screenObject();
    if (id.rfind("O:", 0) == 0)
        if (auto* d = dynamic_cast<gfx::Drawable*>(c.object(id.substr(2)))) return d;
    if (id.rfind("F:", 0) == 0) {
        size_t colon = id.rfind(':');
        // (made when its animation's record has not made it yet: that record keeps it)
        objects::Animo* a = playerById(c, id.substr(2, colon - 2));
        if (gfx::Drawable* d = a ? a->GetFrame(std::atoi(id.c_str() + colon + 1)) : nullptr) return d;
    }
    if (id.rfind("U:", 0) == 0) return playerById(c, id);
    // (w1 types) "K:PATH:I": a player or a CImage the object PATH let go of that lives on; a CImage's by its namer
    if (id.rfind("K:", 0) == 0)
        if (gfx::Drawable* d = playerById(c, id)) return d;
    if (id.rfind("E:", 0) == 0)
        if (auto* e = dynamic_cast<objects::EditBox*>(c.object(id.substr(2))); e && e->box() && e->box()->label()) return e->box()->label();
    if (id.rfind("L:", 0) == 0)
        if (gfx::Drawable* d = held(c.object(id.substr(2)))) return d;
    for (auto& n : drawableNamers())
        if (gfx::Drawable* d = n.find(c, id)) return d;
    c.notSerialized("a graphics object with no script object (" + id + ")");
    return nullptr;
}

std::string playableId(Ctx& c, const Playable* p) {
    if (!p) return {};
    if (auto* a = dynamic_cast<const objects::Animo*>(p))
        if (std::string id = playerId(c, a); id != "?") return (id[1] == ':' ? "" : "A:") + id;
    for (auto& n : playableNamers())
        if (std::string id = n.name(c, p); !id.empty()) return id;
    return "?";
}

Playable* playableOf(LoadCtx& c, const std::string& id) {
    if (id.rfind("A:", 0) == 0)
        if (auto* a = dynamic_cast<objects::Animo*>(c.object(id.substr(2)))) return a;
    if (id.rfind("L:", 0) == 0 || id.rfind("U:", 0) == 0 || id.rfind("K:", 0) == 0) return playerById(c, id);
    for (auto& n : playableNamers())
        if (Playable* p = n.find(c, id)) return p;
    c.notSerialized("an animation with no script object (" + id + ")");
    return nullptr;
}

}
