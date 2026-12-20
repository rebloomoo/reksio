// the default unit's CResourcesManager in a save state (engine/state/registry.h), as far as it lists the scene's
// CAnimo6s and CImages: which ANIMOs and IMAGEs share one, and how many hold it, decide what a later LOAD or the
// scene's end deletes.
//
// URES, version 1: u32 n, then the entries that are a script object's CAnimo6 or CImage, in list order: u32 the
//   entry's place in the list, str the file name, u8 the kind, str the resource's id (objects/gfx_state.h: "O:" a
//   script object's own, "L:" one a LOAD made), i32 the use count
// it is read before UNIT (g3 sound), which holds the whole list's names and use counts, the CSound4s and a
// sequence's file animations, and wants the list in the saved shape: this part makes it so for what scripts' LOADs
// changed
#include "engine/runtime.h"
#include "engine/state/pixels.h"
#include "objects/animo.h"
#include "objects/gfx_state.h"
#include "objects/image.h"
#include "objects/sequence.h"

namespace bloomoo::engine::state {

using objects::UnitResources;

template <>
struct StateIo<UnitResources> {
    // the handle the list keeps of a player or CImage: the object's own (selfRef), or the one its holder keeps
    static std::shared_ptr<void> handle(LoadCtx& c, const std::string& id, char kind) {
        objects::Object* o = id.size() > 2 ? c.object(id.substr(2)) : nullptr;
        const bool own = id.rfind("O:", 0) == 0;
        if (auto* a = dynamic_cast<objects::Animo*>(o); a && kind == 'A') return own ? a->selfRef() : a->playerRef_;
        if (auto* i = dynamic_cast<objects::Image*>(o); i && kind == 'I') return own ? i->selfRef() : i->imgRef_;
        return nullptr;
    }

    static void save(SaveCtx& c, Writer& w) {
        UnitResources& ur = objects::unitResources(c.rt);
        // (an entry whose object is gone is dropped by the list's next call too)
        ur.prune();
        Writer body;
        uint32_t n = 0;
        for (size_t at = 0; at < ur.list_.size(); at++) {
            auto& e = ur.list_[at];
            if (e.kind != 'A' && e.kind != 'I') continue;
            const gfx::Drawable* d = e.kind == 'A' ? static_cast<const gfx::Drawable*>(static_cast<const objects::Animo*>(e.ptr))
                                                   : static_cast<const gfx::Drawable*>(static_cast<const objects::Image*>(e.ptr));
            std::string id = drawableId(c, d);
            // (a file animation of a sequence is the unit's own part's, UNIT: the start makes it)
            if (id.rfind("O:", 0) != 0 && id.rfind("L:", 0) != 0) continue;
            body.u32((uint32_t)at);
            body.str(e.name);
            body.u8((uint8_t)e.kind);
            body.str(id);
            body.i32(e.uses);
            n++;
        }
        w.u32(n);
        w.raw(body.b.data(), body.b.size());
    }

    static void load(LoadCtx& c, Reader& r) {
        linksRan(c);
        UnitResources& ur = objects::unitResources(c.rt);
        std::vector<std::pair<uint32_t, UnitResources::Entry>> mine;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            uint32_t at = r.u32();
            std::string name = r.str();
            char kind = (char)r.u8();
            std::string id = r.str();
            int uses = r.i32();
            std::shared_ptr<void> res = handle(c, id, kind);
            if (!res) {
                c.notSerialized("an entry of the unit's resources with no object (" + name + ")");
                continue;
            }
            mine.push_back({at, {name, kind, res, res.get(), uses}});
        }
        if (r.bad || c.why) return;
        // the others (the CSound4s, a sequence's file animations) keep their order, these go to their saved places
        ur.prune();
        std::vector<UnitResources::Entry> list;
        for (auto& e : ur.list_) {
            const gfx::Drawable* d = e.kind == 'A' ? static_cast<const gfx::Drawable*>(static_cast<const objects::Animo*>(e.ptr))
                                     : e.kind == 'I' ? static_cast<const gfx::Drawable*>(static_cast<const objects::Image*>(e.ptr)) : nullptr;
            std::string id = d ? drawableId(c, d) : std::string();
            if (id.rfind("O:", 0) != 0 && id.rfind("L:", 0) != 0) list.push_back(e);
        }
        for (auto& [at, e] : mine) list.insert(list.begin() + (long)std::min<size_t>(at, list.size()), e);
        ur.list_ = std::move(list);
    }
};

void registerUnitResourcesState(Registry& reg) {
    SectionIo s;
    s.tag = tagOf("URES");
    s.version = 1;
    s.save = StateIo<UnitResources>::save;
    s.load = StateIo<UnitResources>::load;
    reg.section(std::move(s));
}

}
