// the CMElement path of a sequence (objects/seqelements.h)
#include "objects/seqelements.h"

#include "engine/engine.h"
#include "objects/behaviour.h"
#include "objects/container.h"

namespace bloomoo::objects {

MePlayable* meCreatePlayable(Container* window, const script::CnvElement& e, MeBuilt& out) {
    MePlayable* p = nullptr;
    const std::string type = e.get("TYPE");
    if (type == "ANIMO") {
        const std::string file = e.get("FILENAME");
        if (!file.empty()) {
            const bool visible = e.getBool("VISIBLE");
            auto m = std::make_unique<MePlayable>();
            m->animo = Animo::fromFile(window, file);
            // vt 0x9c of the CAnimo6's CPlayable side (0x101933c0: CAnimo::setVisibility 0x10003b93)
            if (visible) m->animo->show();
            else m->animo->hide();
            p = m.get();
            out.all.push_back(std::move(m));
        }
    }
    if (type == "SEQUENCE") {
        auto m = std::make_unique<MePlayable>();
        engine::Engine* en = window ? window->engine() : nullptr;
        m->group = std::make_unique<SeqGroup>(en ? &en->anims() : nullptr);
        p = m.get();
        out.all.push_back(std::move(m));
    }
    return p;
}

MePlayable* meCreate(Container* window, const std::string& name,
                     const std::function<const script::CnvElement*(const std::string&)>& elements, MeBuilt& out) {
    const script::CnvElement* e = elements ? elements(name) : nullptr;
    if (!e) return nullptr;
    MePlayable* p = meCreatePlayable(window, *e, out);
    if (!p) return nullptr;
    for (const script::CnvElement* c : e->children) {
        // CMultimediaSequenceCreator::create N 0x100dd2b0: CMElement::getName of the child with no null test, a read
        // through null; the port's non-strict path skips it
        if (!c) {
            if (strictMode()) strictCrash("CMultimediaSequenceCreator::create 0x100dd2b0 (a null child: getName of null)");
            continue;
        }
        MePlayable* k = meCreate(window, c->name, elements, out);
        if (k) {
            k->parents++;
            p->addChild(k);
        }
    }
    p->name = name;
    return p;
}

}  // namespace bloomoo::objects
