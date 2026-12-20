// riwc's APPLICATION runner handlers (RiWC-Patched/BlooMooDLL.dll, read with rea ghidra, decompile and instruction
// listing). the MOUSE, BUTTON, DATABASE, DOUBLE and number test ones ric shares are in runners_riwc_ric.cpp
#include "engine/game_riwc.h"
#include "engine/scene.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/canvasobserver.h"
#include "objects/database.h"
#include "crt/msvcrt_xp.h"
#include "objects/structure.h"
#include "script/interp.h"

namespace bloomoo::engine {

using script::Value;

// CMC_Scene::getScene 0x1009eeb0 (vt 0xb0): this one when its name equals the text (operator==, case sensitive),
// else each sub scene of +0xf4 in order, vt 0xb0 on it, the first that is not null; none: null
static SceneBase* getSceneRiwc(SceneBase& s, const std::string& name) {
    if (s.name() == name) return &s;
    for (SceneBase* sub : s.subs)
        if (SceneBase* r = sub ? getSceneRiwc(*sub, name) : nullptr) return r;
    return nullptr;
}

// the update interface a handler calls through: the application's +0x130 (vt 0x11c), or with an argument the
// +0x130 of the scene getScene finds by that name (getParameterString(0)); found is false when getScene gives null
static SceneUpdateRiwc* updateIfcFor(Application& app, script::Args& a, bool& found) {
    found = true;
    if (a.empty()) return app.updateIfc.get();
    SceneBase* s = getSceneRiwc(app, a[0].toStr());
    if (!s) {
        found = false;
        return nullptr;
    }
    return s->updateIfc.get();
}

// a +0x130 that is null: the handler calls its vtable through null
static bool nullIfc(SceneUpdateRiwc* ifc, const char* fn) {
    if (ifc) return false;
    if (objects::strictMode()) objects::strictCrash(fn);
    return true;
}

bool applicationCallRiwc(Application& app, const std::string& m, script::Args& a, Value& out) {
    // upgrade 0x10046610 (run case 0xd): vt 0x11c of the application first (0x1004661c); with an argument,
    // getScene of it (vt 0xb0, 0x10046650): null returns null, else its vt 0x11c. then the interface's vt 0x24
    // (0x10046668). the result is null. unreachable in riwc: no riwc script calls UPGRADE
    if (m == "UPGRADE") {
        bool found;
        SceneUpdateRiwc* ifc = updateIfcFor(app, a, found);
        out = {};
        if (!found || nullIfc(ifc, "CMC_Application_Runner::upgrade 0x10046610 (+0x130 null)")) return true;
        ifc->upgrade();
        return true;
    }
    // needsUpgrade 0x10046680 (run case 0xe): the application's vt 0x11c, allocBool; no argument: the bool of its
    // vt 0x1c; with one: getScene, and when it finds one the bool of that scene's interface's vt 0x1c, else the
    // pooled bool unset (FALSE here). unreachable in riwc: no riwc script calls NEEDSUPGRADE
    if (m == "NEEDSUPGRADE") {
        bool found;
        SceneUpdateRiwc* ifc = updateIfcFor(app, a, found);
        out = Value::ofBool(false);
        if (!found || nullIfc(ifc, "CMC_Application_Runner::needsUpgrade 0x10046680 (+0x130 null)")) return true;
        out = Value::ofBool(ifc->needsUpgrade());
        return true;
    }
    return false;
}

// getUpgradeProgress 0x10046710: as needsUpgrade with allocInteger and the interface's vt 0x20. no case of run
// 0x10045a10 calls it and prepareMthHashSet 0x100467a0 gives it no name: unreachable in riwc
Value applicationGetUpgradeProgressRiwc(Application& app, script::Args& a) {
    bool found;
    SceneUpdateRiwc* ifc = updateIfcFor(app, a, found);
    if (!found || nullIfc(ifc, "CMC_Application_Runner::getUpgradeProgress 0x10046710 (+0x130 null)"))
        return Value::ofInt(0);
    return Value::ofInt(ifc->getUpgradeProgress());
}

}
