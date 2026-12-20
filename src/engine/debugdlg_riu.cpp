#include "engine/debugdlg_riu.h"

#include "engine/scene.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "script/xstring.h"

namespace bloomoo::engine {

std::vector<objects::Object*> debugObjectListRiu(objects::Container* scene, int kind) {
    std::vector<objects::Object*> out;
    if (!scene) return out;
    // kind 5: new int[5] {3, 4, 1, 2, 0}, else new int[2] {kind, 0}; the walk stops at the 0
    std::vector<int> types = kind == 5 ? std::vector<int>{3, 4, 1, 2} : std::vector<int>{kind};
    for (int t : types) {
        if (t == 0) break;
        for (objects::Object* o : scene->objectsOfType(t)) out.push_back(o);
    }
    return out;
}

DebugBehaviourTexts debugBehaviourRiu(const objects::Behaviour& b) {
    DebugBehaviourTexts r;
    r.name = b.name();
    r.condition = b.getCodition();
    for (const std::string& t : script::tokenize(b.code(), "{};")) r.code += t + "\r";
    return r;
}

std::string sceneVersionTextRiu(const SceneBase& s) {
    return std::to_string(s.cnvVersion[0]) + "." + std::to_string(s.cnvVersion[1]) + "." +
           std::to_string(s.cnvVersion[2]);
}

}
