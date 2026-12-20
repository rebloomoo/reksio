// risp's MULTIIMAGE (PIKLib61.dll, read with rea ghidra on the p6 server):
// CMC_Scene::resolveObjects 0x10039d60 (0x1003a8c4 / 0x1003a99f) and resolve 0x100395c0 (0x10039bfd /
// 0x10039cde) make a CMC_Image(CWindow*, CMC_Scene*, CXString, CMElement*) 0x10032b30 per name and add each
// (addObject 0x10038bc0). no RiSP script has a MULTIIMAGE: reached by no data of the game
#include "engine/engine.h"
#include "engine/game.h"
#include "objects/container.h"
#include "objects/object.h"
#include "script/cnv.h"

#include <memory>
#include <string>
#include <vector>

namespace bloomoo::objects {

namespace {
// CMC_Image(window, scene, name, element) 0x10032b30 is the element ctor 0x100326a0 (the listings the same but for
// these) with CMC_Object(CXString name, 0x7d8) for CMC_Object(scene, element, 0x7d8) (only the name and +0x40 the
// scene, set after) and the file name name + ".img" (0x100a1c8c) where 0x100326a0 reads "filename"; the element's
// other properties (toCanvas, visible, priority, preload, flushAfterPlayed, monitorCollision, monitorCollisionAlpha)
// as that ctor reads them. the port's IMAGE of an element with that name and FILENAME
Object* makeImage(engine::Engine& e, Container* c, const script::CnvElement& el, const std::string& name,
                  script::CnvFile& keep) {
    auto img = std::make_unique<script::CnvElement>();
    img->name = name;
    bool hasFile = false;
    for (const auto& p : el.props) {
        if (p.name == "TYPE") {
            img->props.push_back({"TYPE", "IMAGE"});
        } else if (p.name == "FILENAME") {
            if (!hasFile) img->props.push_back({"FILENAME", name + ".img"});
            hasFile = true;
        } else {
            img->props.push_back(p);
        }
    }
    if (!hasFile) img->props.push_back({"FILENAME", name + ".img"});
    const script::CnvElement* ep = img.get();
    keep.elements.push_back(std::move(img));
    auto o = e.create(c, ep);
    if (!o) return nullptr;
    o->def = ep;
    return c->adopt(std::move(o));
}
}

void multiImageRisp(engine::Engine& e, Container* c, const script::CnvElement& el, std::vector<Object*>& out) {
    // the made elements live as long as the definitions (Engine::defs)
    auto keep = std::make_shared<script::CnvFile>();
    e.defs.push_back(keep);
    // "names" (getPropertyListValue: null without it), "from", "to"
    const std::vector<std::string> names = el.has("NAMES") ? el.getList("NAMES") : std::vector<std::string>{};
    const int from = el.getInt("FROM"), to = el.getInt("TO");
    if (names.empty()) {
        // the element's name and the number (CXString::operator+=(int)), from up to to
        for (int i = from; i < to; i++)
            if (Object* o = makeImage(e, c, el, el.name + std::to_string(i), *keep)) out.push_back(o);
        return;
    }
    for (const std::string& n : names)
        if (Object* o = makeImage(e, c, el, n, *keep)) out.push_back(o);
}

}
