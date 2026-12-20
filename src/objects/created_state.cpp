// the objects a script's call made with no element, in a save state (engine/state/objectset.h): the scene's
// CREATEOBJECT (a BUTTON with its CButton, a VGO) and @CREATE (an ANIMO, IMAGE, SOUND or BUTTON with nothing). the
// object set asks these makers for a record the start did not make that is no clone, class member or CNVLOADER
// file's; each makes the object by the same call, so what the call registers elsewhere (the hot spot, the canvas)
// is there as it was, and the record is read over it
#include "engine/scene.h"
#include "engine/state/objectset.h"
#include "script/interp.h"

namespace bloomoo::engine::state {

namespace {

using script::Value;

// @CREATE(type, name) in the container of the path
objects::Object* atCreate(LoadCtx& c, const std::string& path, const char* type) {
    Place at = placeOf(c, path);
    if (!at.box) return nullptr;
    script::Ctx ctx;
    ctx.cont = at.box;
    script::Args args{Value::ofStr(type), Value::ofStr(at.name)};
    script::runBuiltin("CREATE", args, ctx);
    return at.box->getLocal(at.name);
}

// SCENE^CREATEOBJECT(type, name): only a scene makes one
objects::Object* createObject(LoadCtx& c, const std::string& path, const char* type) {
    Place at = placeOf(c, path);
    auto* scene = dynamic_cast<SceneBase*>(at.box);
    if (!scene) return nullptr;
    script::Ctx ctx;
    ctx.cont = scene;
    script::Args args{Value::ofStr(type), Value::ofStr(at.name)};
    scene->call(ctx, "CREATEOBJECT", args);
    return scene->getLocal(at.name);
}

}

void registerCreatedState(Registry& reg) {
    using Block = const std::vector<uint8_t>&;
    reg.maker("ANIMO", [](LoadCtx& c, const std::string& path, Block, uint32_t) { return atCreate(c, path, "ANIMO"); });
    reg.maker("IMAGE", [](LoadCtx& c, const std::string& path, Block, uint32_t) { return atCreate(c, path, "IMAGE"); });
    reg.maker("SOUND", [](LoadCtx& c, const std::string& path, Block, uint32_t) { return atCreate(c, path, "SOUND"); });
    reg.maker("BUTTON", [](LoadCtx& c, const std::string& path, Block block, uint32_t) {
        // the block's first byte: a CButton (CREATEOBJECT) or none (@CREATE)
        return !block.empty() && block[0] ? createObject(c, path, "BUTTON") : atCreate(c, path, "BUTTON");
    });
    reg.maker("VIRTUALGRAPHICSOBJECT", [](LoadCtx& c, const std::string& path, Block, uint32_t) { return createObject(c, path, "VGO"); });
}

}
