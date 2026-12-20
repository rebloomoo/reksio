// ric's CMC_Application and CMC_Episode steps where RiC-Patched/PIKLIB8.dll differs from the other games' dlls
// (read with rea ghidra, the rc job server). the shared steps are in scene.cpp, riwc's in scene_riwc.cpp
#include "engine/game_scene_ric.h"
#include "engine/scene.h"
#include "objects/joystick.h"
#include "objects/net.h"

namespace bloomoo::engine {

struct RicScene {
    // CMC_Application::initialize 0x1003f010: getDefUnit into +0xec, onInit (vt 0x104), then NETSERVER
    // (CMC_NetServer(window +0x12c, app), operator_new(100)) addObject (vt 0x90), then _goto (vt 0xe0) when
    // STARTWITH (+0x130) is set and true, else false. no RANDOM and no NETCLIENT (riwc 0x10044240 makes both), no
    // SYSTEM, no CNVLOADER and no __INIT__ run. the cnv is loaded at the end of the ctor 0x1003e9b0
    // (CMC_Scene::loadCnv), as in riwc, which the shared Application::initialize stands for by loading it first
    static bool applicationInit(Application& app) {
        app.loadCnv();
        app.onInit();
        app.adopt(std::make_unique<objects::NetServer>(&app));
        if (SceneBase* ep = app.start) {
            app.switchTo(ep);
            return true;
        }
        return false;
    }
    // CMC_Episode::initialize 0x10069100: onInit (vt 0x104), then _goto (vt 0xe0) when STARTWITH (+0x12c) is set
    // and true, else +0xf4 = 0 and false. no RANDOM (riwc 0x1006e2f0 adds one). the cnv is loaded by the ctor
    // 0x100689f0 (episodeParsed, riwc's)
    static bool episodeInit(Episode& ep) {
        ep.onInit();
        if (SceneBase* s = ep.start) {
            ep.switchTo(s);
            return true;
        }
        ep.current = nullptr;
        return false;
    }
};

bool applicationInitRic(Application& app) { return RicScene::applicationInit(app); }
bool episodeInitRic(Episode& ep) { return RicScene::episodeInit(ep); }

// CMC_Application::domodal 0x1003f2a0: clearPool, flushTrash, CMC_Scene::domodal, then, when CMC_Joystick::singleton
// is set, its vt 0x9c (CMC_Joystick::tick 0x100794e0, a tail jump). no network instance ticked (riwc 0x10044560)
// and void, so CApplication::domodal has no RELOAD block
void applicationDomodalRic(Application& app) {
    app.domodal();
    if (objects::Joystick* j = objects::Joystick::singletonRiwc) j->tick();
}

}
