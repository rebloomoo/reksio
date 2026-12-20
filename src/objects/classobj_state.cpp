// CMC_Class in a save state (engine/state/registry.h): a definition is the cnv's; an instance is what CLASS^NEW
// made, a container of its own whose objects are objects of the tree like any other (PATH/INSTANCE/NAME). the maker
// makes an instance again from its definition with the temp_N counter of then; no CONSTRUCTOR runs
#include "engine/state/objectset.h"
#include "objects/classobj.h"
#include "objects/object_state.h"
#include "script/interp.h"

namespace bloomoo::engine::state {

using objects::ClassObj;

template <>
struct StateIo<ClassObj> {
    // version 1: whether it is an instance, DEF, BASE, the container its definition was made in (+0x3c, getScene),
    // the parent (+0x58: the definition's container), the temp_N counter newInstance began with
    static void save(SaveCtx& c, Writer& w, const ClassObj& o) {
        w.flag(o.isInstance);
        w.str(o.defFile);
        w.str(o.base);
        w.str(pathFor(c, o.scene3c_, "the scene of the class " + o.name()));
        w.str(pathFor(c, o.parent_, "the parent of the class " + o.name()));
        w.i32(o.madeTemps);
    }
    static void load(LoadCtx& c, Reader& r, ClassObj& o) {
        bool instance = r.flag();
        std::string def = r.str(), base = r.str(), scene = r.str(), parent = r.str();
        r.i32();
        if (r.bad) return;
        if (instance != o.isInstance || def != o.defFile || base != o.base || parent != c.pathOf(o.parent_)) {
            c.why.set(Refusal::GameChanged, "this state has the class " + c.pathOf(&o) + " of another definition than the game");
            return;
        }
        o.scene3c_ = dynamic_cast<objects::Container*>(c.object(scene));
    }
    // CMC_Class::newInstance 0x10006dde and the calling container's addObject
    static objects::Object* make(LoadCtx& c, const std::string& path, const std::vector<uint8_t>& block) {
        Reader r(block);
        bool instance = r.flag();
        std::string def = r.str(), base = r.str(), scene = r.str(), parent = r.str();
        int32_t temps = r.i32();
        Place at = placeOf(c, path);
        if (r.bad || !instance || !at.box) return nullptr;
        // any definition of that file made in the same container gives the same instance
        const ClassObj* cls = nullptr;
        for (auto& [p, o] : c.index.list)
            if (auto* k = dynamic_cast<const ClassObj*>(o); k && !k->isInstance && k->defFile == def && k->base == base && c.pathOf(k->container()) == parent &&
                                                             c.pathOf(k->scene3c_) == scene) {
                cls = k;
                break;
            }
        if (!cls) return nullptr;
        int counter = script::tempIds();
        script::setTempIds(temps);
        auto inst = std::make_unique<ClassObj>(at.box, at.name, *cls);
        script::setTempIds(counter);
        return at.box->adopt(std::move(inst));
    }
};

void registerClassState(Registry& reg) {
    reg.type<ClassObj>("CLASS", 1, kObjs);
    reg.maker("CLASS", [](LoadCtx& c, const std::string& path, const std::vector<uint8_t>& block, uint32_t) { return StateIo<ClassObj>::make(c, path, block); });
}

}
