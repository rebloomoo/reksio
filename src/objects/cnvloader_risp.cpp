// risp's CMC_CNVLoader::load and release (RiSP-piklib61/PIKLib61.dll, read with rea ghidra, decompile and
// instruction listing), GameProfile::cnvLoaderLoad / cnvLoaderRelease. riu's are in cnvloader_riu.cpp, the later
// dlls' in collections.cpp
#include "engine/engine.h"
#include "engine/paths.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "platform/vfs.h"
#include "script/cnv.h"

namespace bloomoo::objects {

// CMC_CNVLoader::load 0x1002e160: CMElementsLoader::load 0x10042df0 of the name; elements and at least one of them
// (vt 0x58): new CMC_Groupped(scene +0x40, a null CMElement) 0x10031ff0, whose CMC_Object(scene, element, type)
// 0x10036d70 copies the element's name (getName 0x10041620: the CXString at element + 0x18) with no test: a read
// through null, before anything is made. what follows never runs: each element through CMC_Scene::resolve
// 0x100395c0, every object it gives addObject 0x10038bc0 and CMC_Groupped::add 0x100321e0, the group addObject, the
// elements deleted; no test for an object of the name, no init, no beh_ behaviours, no tmpBehList. a file that
// does not open or has no element makes nothing
void cnvLoaderLoadRisp(Container* c, const std::string& file) {
    if (!c || !c->engine()) return;
    auto data = platform::vfs().read(engine::resolveFile(file, c->fileDir()));
    if (!data || script::parseCnv(*data).elements.empty()) return;
    if (strictMode()) strictCrash("CMC_Object::CMC_Object 0x10036d70 (getName of a null element)");
}

// CMC_CNVLoader::release 0x1002e2c0: getObject(name) 0x10038c90 from the loader's scene (+0x40); found, its +0x48
// (CMC_Groupped::getList 0x10051410, whatever the type) walked by count (vt 0x58) and at (vt 0x50), each member and
// then the object itself given to CMC_Scene::removeObject, which is the empty body 0x10062de0: nothing leaves the
// scene, no done, nothing deleted
void cnvLoaderReleaseRisp(Container* c, const std::string& name) {
    if (!c) return;
    Object* go = c->getObject(name);
    // +0x48 of another type called as a vector
    if (go && !dynamic_cast<Group*>(go) && strictMode()) strictCrash("CMC_CNVLoader::release 0x1002e2c0 (not a group)");
}

}
