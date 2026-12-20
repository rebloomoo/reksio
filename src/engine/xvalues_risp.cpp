// risp's CXArray / CResourcesManager code that differs from the other games' (RiSP-piklib61/PIKLib61.dll, read with rea
// ghidra). the rest is xvalues.cpp's and xvalues_riu.cpp's
#include "engine/game_coll_risp.h"
#include "engine/game_coll_riu.h"
#include "engine/xvalues.h"
#include "script/xstring.h"

#include <cstring>
#include <memory>

namespace bloomoo::engine {

// CXArray::insertAt(i, p) 0x10063d60 (CXVector::insertAt 0x10064240 the same body): getRealPosition 0x10063b90 (vt
// 0x24: -1 is getSize - 1), then riu's body: doubleSize while the capacity times the factor is below the count, the
// shift down from getSize, slot i, count + 1
void xarrayInsertAtRisp(XArraySlots& a, int32_t i, void* p) {
    if (i == -1) i = a.count - 1;
    xarrayInsertAtRiu(a, i, p);
}

// CResourcesManager::insertAt(resolver, i) 0x1004da30 (listing): the resolver's name (vt 8); a name of length 0 adds
// nothing; else a new CXPair 0x10063f00 (0x40): the name lowered (CXString::Lower), the resolver at +0x38 and +0x3c
// (no use count), and +0x18's CXVector vt 0x38 (insertAt 0x10064240) at i. unreachable in risp: no reference but
// the export table
ResourceEntry* resourcesInsertAtRisp(ResourcesManager& m, const std::string& resolverName, void* resolver, int32_t i) {
    if (std::strlen(resolverName.c_str()) == 0) return nullptr;
    auto e = std::make_unique<ResourceEntry>();
    e->name = script::lower(resolverName.c_str());
    e->resolver = resolver;
    e->uses = 0;
    ResourceEntry* r = e.get();
    m.owned.push_back(std::move(e));
    xarrayInsertAtRisp(m.entries, i, r);
    return r;
}

}  // namespace bloomoo::engine
