// riu's CMC_CNVLoader (RiU-piklib71/PIKLIB71.dll, read with rea ghidra): LOAD and RELEASE of the runner 0x10045dd0
// (cases 1 / 2), GameProfile::cnvLoaderLoad / cnvLoaderRelease. the later dlls' are in collections.cpp
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "platform/board.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

namespace bloomoo::objects {

// CMC_CNVLoader::load 0x100459f0: CMElementsLoader::load of the name; loaded, getObject(name) from the loader's scene
// (+0x30) and, with none of that name and at least one element, a new GROUP of the name; each element through
// CMC_Scene::resolve 0x10065600, every object it gives addObject to the scene and CMC_Groupped::add to the group; the
// group addObject last; the elements deleted. no init (ONINIT) of what it made, no beh_ behaviours, no tmpBehList
void cnvLoaderLoadRiu(Container* c, const std::string& file) {
    engine::Engine* en = c ? c->engine() : nullptr;
    if (!en) return;
    auto data = platform::vfs().read(engine::resolveFile(file, c->fileDir()));
    if (!data) return;
    auto f = std::make_shared<script::CnvFile>(script::parseCnv(*data));
    if (c->getObject(file) || f->elements.empty()) return;
    en->keepDef(c, f);
    platform::noteBoard(file);  // the debug texts' board (platform/board.h)
    auto g = std::make_unique<Group>(c, file);
    g->madeTemps = script::tempIds();
    for (auto& e : f->elements) {
        auto o = en->create(c, e.get());
        if (!o) continue;
        o->def = e.get();
        Object* p = c->adopt(std::move(o));
        g->add(p, c);
    }
    c->adopt(std::move(g));
}

// CMC_CNVLoader::release 0x10045c20: getObject(name) from the scene; found, each object of its member vector (the
// group's +0x30 read as one whatever the type) removeObject from the scene (0x100644a0), done (vt 0x24) and deleted,
// then the group removeObject, not deleted. no behaviours-first pass and no clones. a BEHAVIOUR member ahead of
// one that holds it is deleted by then: that member's done calls it through the freed pair (riwc's onSignal)
void cnvLoaderReleaseRiu(Container* c, const std::string& name) {
    if (!c) return;
    Object* go = c->getObject(name);
    if (!go) return;
    platform::releaseBoard(name);  // the debug texts' board (platform/board.h)
    auto* g = dynamic_cast<Group*>(go);
    if (!g) {
        if (strictMode()) strictCrash("CMC_CNVLoader::release 0x10045c20 (not a group)");
        return;
    }
    for (auto& x : std::vector<Group::Member>(g->members)) {
        Object* o = g->live(x);
        if (!o) {
            if (strictMode()) strictCrash("CMC_CNVLoader::release 0x10045c20 (a deleted member)");
            continue;
        }
        Container* owner = c->contains(o) ? c : o->container();
        std::unique_ptr<Object> own = owner ? owner->removeObject(o) : nullptr;
        o->done();
    }
    Container* owner = c->contains(g) ? c : g->container();
    if (owner) {
        std::unique_ptr<Object> own = owner->removeObject(g);
        // the dll leaves it undeleted; nothing reaches it any more, so the port frees it with the graveyard
        if (own && c->engine()) c->engine()->graveyard.push_back(std::move(own));
    }
}

}
