#pragma once
// World.dll's 69 Sekai.dll imports (isekai.h) bound to the Sekai port's export surface (sekai/isekai.cpp), and the
// windows loader's order when BlooMooDLL loads World.dll: Sekai.dll first (World imports it), then World's entry
#include "sekai/num.h"
#include "world/isekai.h"

namespace bloomoo::riwc::sekai {
BLOOMOO_NUM_BEGIN
class ISekai;
BLOOMOO_NUM_END
}

namespace bloomoo::riwc::world {
BLOOMOO_NUM_BEGIN

// new(4) + ??0ISekai@@QAE@XZ (0x10001115) on the real Sekai: what a host's newSekai() returns. deleting it runs
// ??1ISekai@@QAE@XZ, as CMC_World's dtor 0x10001210 does with operator delete
ISekai* newLinkedSekai();

// the real Sekai behind one of those, for the debug overlay's read only look (objects/sekaistate_riwc.cpp); nullptr for
// any other ISekai (a test's fake)
const sekai::ISekai* linkedSekaiOf(const ISekai* s);

// LoadLibraryA("WORLD") (BlooMooDLL 0x10066e00): Sekai.dll's load (sekai::dllLoad), then World's dll entry
// 0x10010b3b with reason 1 (attach). the result is the entry's
int loadWorldDll();

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::world
