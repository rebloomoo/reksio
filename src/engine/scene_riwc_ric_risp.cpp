// the CMC_Episode and CMC_Scene initialize steps riwc and ric share (RiWC-Patched/BlooMooDLL.dll, RiC-Patched/PIKLIB8.dll,
// read with rea ghidra; ric-scene: CMC_Episode(window, parser, element) 0x100689f0 = riwc 0x1006dcf0, CMC_Scene::initialize
// 0x10094ea0 = riwc 0x1009d080). riwc's own steps are in scene_riwc.cpp, ric's in scene_ric.cpp, the rest in scene.cpp
#include "engine/game_riwc.h"
#include "engine/scene.h"
#include "objects/behaviour.h"
#include "objects/misc.h"
#include "objects/rand.h"
#include "objects/system.h"

namespace bloomoo::engine {

struct RiwcRicScene {
    // CMC_Episode(window, parser, element) 0x1006dcf0: after the scenes are parented and added and
    // STARTWITH is set, CMC_Scene::loadCnv (called directly, at the end of the ctor)
    static void episodeParsed(Episode& ep) { ep.loadCnv(); }
    // CMC_Scene::initialize 0x1009d080, after loadCnv (vt 0xd4) and the unit's names: RANDOM, SYSTEM
    // (CMC_System(this)) and CNVLOADER (CMC_CNVLoader(window, this) 0x10061200, its only caller), each
    // addObject (vt 0x94), before the unit's initialize. the parent's setScene and the parent's parent's
    // (+0x54, +0x54 of that) are called with no null check
    static void sceneAfterCnv(SceneBase& s) {
        s.adopt(std::make_unique<objects::RandomObj>(&s));
        s.adopt(std::make_unique<objects::SystemObj>(&s));
        s.adopt(std::make_unique<objects::CnvLoader>(&s, nullptr));
        objects::Container* p = s.parent();
        if ((!p || !p->parent()) && objects::strictMode())
            objects::strictCrash("CMC_Scene::initialize 0x1009d080 (setScene on a null parent)");
    }
};

void episodeParsedRiwc(Episode& ep) { RiwcRicScene::episodeParsed(ep); }
void sceneAfterCnvRiwc(SceneBase& s) { RiwcRicScene::sceneAfterCnv(s); }

}
